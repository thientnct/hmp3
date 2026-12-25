"""Scoring harness: encode clips with an hmp3 build, decode with ffmpeg,
score each channel with Zimtohrli (fixes-v1) against the original.

Per clip: bytes, kbps, per-channel distance, combined distance = RMS of the
two channel distances (as zimtohrli-compare does for stereo).
"""
import json
import os
import subprocess
import sys
import tempfile
import wave
from concurrent.futures import ProcessPoolExecutor

import numpy as np
from scipy.signal import resample_poly

ZIM_PY = "/path/to/work/zim_bin/zimtohrli-fixes-v1-linux-x86_64/python"
sys.path.insert(0, ZIM_PY)
import pyohrli  # noqa: E402

EVAL = "/path/to/work/eval"
CLIPDIR = f"{EVAL}/clips"
REFDIR = f"{EVAL}/refspec"
CLIPS = sorted(json.load(open(f"{EVAL}/clips.json")).keys())
NAMES = json.load(open(f"{EVAL}/clips.json"))
FFMPEG = "/usr/local/bin/ffmpeg"

_z = None


def zim():
    global _z
    if _z is None:
        _z = pyohrli.Pyohrli()
        _z.dtw_band = int(os.environ.get("ZH_DTW_BAND", "32"))
    return _z


def load_wav(path):
    with wave.open(path, "rb") as w:
        n = w.getnframes()
        ch = w.getnchannels()
        assert w.getsampwidth() == 2 and w.getframerate() == 44100
        x = np.frombuffer(w.readframes(n), dtype="<i2").reshape(-1, ch)
    return x.astype(np.float32) / 32768.0


def to48(x):
    return resample_poly(x, 160, 147, axis=0).astype(np.float32)


def analyze_stereo(x44):
    x = to48(x44)
    z = zim()
    return [z.analyze(np.ascontiguousarray(x[:, c])) for c in range(x.shape[1])]


def duration(cid):
    with wave.open(f"{CLIPDIR}/{cid}.wav", "rb") as w:
        return w.getnframes() / w.getframerate(), w.getnframes()


def ref_spec(cid):
    os.makedirs(REFDIR, exist_ok=True)
    p = f"{REFDIR}/{cid}.npy"
    if not os.path.exists(p):
        specs = analyze_stereo(load_wav(f"{CLIPDIR}/{cid}.wav"))
        np.save(p, np.stack(specs))
    return np.load(p)


def decode(mp3, nframes):
    out = subprocess.run(
        [FFMPEG, "-v", "error", "-i", mp3, "-f", "f32le", "-c:a", "pcm_f32le", "-"],
        check=True, capture_output=True).stdout
    y = np.frombuffer(out, dtype="<f4").reshape(-1, 2)
    if len(y) < nframes:
        y = np.vstack([y, np.zeros((nframes - len(y), 2), np.float32)])
    return np.ascontiguousarray(y[:nframes])


def _job(args):
    (cid, hmp3, encargs, env_extra, keep_dir, check_lag) = args
    dur, nfr = duration(cid)
    env = dict(os.environ)
    env.update(env_extra or {})
    td = keep_dir or tempfile.mkdtemp(prefix="zh_", dir=f"{EVAL}/tmp")
    mp3 = f"{td}/{cid}.mp3"
    r = subprocess.run([hmp3, f"{CLIPDIR}/{cid}.wav", mp3] + list(encargs) + ["-D"],
                       env=env, capture_output=True, text=True)
    if r.returncode != 0 or not os.path.exists(mp3):
        raise RuntimeError(f"encode failed {cid}: {r.stdout[-500:]} {r.stderr[-500:]}")
    nbytes = os.path.getsize(mp3)
    y = decode(mp3, nfr)
    lag = None
    if check_lag:
        x = load_wav(f"{CLIPDIR}/{cid}.wav")
        seg = slice(0, min(len(x), 44100 * 8))
        _, lag = pyohrli.align(x[seg, 0], y[seg, 0], max_shift_seconds=0.1, sample_rate=44100)
    ref = ref_spec(cid)
    specs = analyze_stereo(y)
    z = zim()
    d = [float(z.spectrogram_distance(ref[c], specs[c])) for c in range(2)]
    if not keep_dir:
        os.remove(mp3)
        try:
            os.rmdir(td)
        except OSError:
            pass
    return cid, dict(bytes=nbytes, kbps=nbytes * 8 / dur / 1000.0, dur=dur,
                     dL=d[0], dR=d[1], d=float(np.sqrt((d[0] ** 2 + d[1] ** 2) / 2)),
                     lag=lag)


def evaluate(hmp3, encargs, env_extra=None, clips=None, workers=2, keep_dir=None,
             check_lag=False):
    clips = clips or CLIPS
    os.makedirs(f"{EVAL}/tmp", exist_ok=True)
    if keep_dir:
        os.makedirs(keep_dir, exist_ok=True)
    jobs = [(c, hmp3, encargs, env_extra, keep_dir, check_lag) for c in clips]
    res = {}
    if workers > 1:
        with ProcessPoolExecutor(workers) as ex:
            for cid, r in ex.map(_job, jobs):
                res[cid] = r
    else:
        for j in jobs:
            cid, r = _job(j)
            res[cid] = r
    return res


def summary(res, clips=None):
    clips = clips or sorted(res)
    b = sum(res[c]["bytes"] for c in clips)
    t = sum(res[c]["dur"] for c in clips)
    lg = np.array([np.log(res[c]["d"]) for c in clips])
    return dict(kbps_total=b * 8 / t / 1000.0,
                kbps_mean=float(np.mean([res[c]["kbps"] for c in clips])),
                gm_d=float(np.exp(lg.mean())), n=len(clips))


def _enc_job(args):
    (cid, hmp3, encargs, env_extra) = args
    env = dict(os.environ)
    env.update(env_extra or {})
    fd, mp3 = tempfile.mkstemp(suffix=".mp3", dir=f"{EVAL}/tmp")
    os.close(fd)
    r = subprocess.run([hmp3, f"{CLIPDIR}/{cid}.wav", mp3] + list(encargs) + ["-D"],
                       env=env, capture_output=True, text=True)
    n = os.path.getsize(mp3) if r.returncode == 0 else -1
    os.remove(mp3)
    return cid, n


def encode_bytes(hmp3, encargs, env_extra=None, clips=None, workers=2):
    """Encode only; returns {clip: bytes}."""
    clips = clips or CLIPS
    jobs = [(c, hmp3, encargs, env_extra) for c in clips]
    with ProcessPoolExecutor(workers) as ex:
        return dict(ex.map(_enc_job, jobs))


if __name__ == "__main__":
    import argparse
    ap = argparse.ArgumentParser()
    ap.add_argument("hmp3")
    ap.add_argument("out_json")
    ap.add_argument("encargs", nargs=argparse.REMAINDER)
    a = ap.parse_args()
    res = evaluate(a.hmp3, a.encargs, check_lag=True)
    json.dump(res, open(a.out_json, "w"), indent=1)
    print(json.dumps(summary(res)))
