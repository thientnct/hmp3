"""Where did the bits go? Per-band noise-to-signal ratio and spectral holes,
A1 vs ZT, from the decoded files kept by final_eval.py.

NSR(band) = sum |X - Y|^2 / sum |X|^2 over the clip (STFT 2048/512, Hann),
holes(band) = share of STFT cells with |X|^2 above -60 dBFS-ish where the
decoded energy fell below 10% (-10 dB) of the original.
"""
import json
import subprocess
import sys

import numpy as np

sys.path.insert(0, "/path/to/work/eval/tools")
import zharn  # noqa: E402

EVAL = "/path/to/work/eval"
import os
FIN = "/path/to/work/eval/results/v61"
TAGS = (os.environ.get("NB_REF", "a1"), os.environ.get("NB_NEW", "e1_mu044"))
EDGES = [0, 100, 200, 400, 800, 1200, 1600, 2000, 2500, 3150, 4000, 5000, 6300,
         8000, 10000, 12500, 14000, 16000, 22050]


def stft(x, n=2048, hop=512):
    w = np.hanning(n).astype(np.float32)
    frames = (len(x) - n) // hop + 1
    idx = np.arange(n)[None, :] + hop * np.arange(frames)[:, None]
    return np.fft.rfft(x[idx] * w, axis=1)


def clip_stats(cid):
    x = zharn.load_wav(f"{zharn.CLIPDIR}/{cid}.wav")
    nfr = len(x)
    out = {}
    f = np.fft.rfftfreq(2048, 1 / 44100.0)
    band = np.digitize(f, EDGES) - 1
    for tag in TAGS:
        y = zharn.decode(f"{FIN}/{tag}/{cid}.mp3", nfr)
        nsr = np.zeros(len(EDGES) - 1)
        sig = np.zeros(len(EDGES) - 1)
        holes = np.zeros(len(EDGES) - 1)
        cells = np.zeros(len(EDGES) - 1)
        for ch in range(2):
            X = stft(x[:, ch])
            Y = stft(y[:, ch])
            P = np.abs(X) ** 2
            N = np.abs(X - Y) ** 2
            Q = np.abs(Y) ** 2
            thr = P.max() * 1e-6
            for b in range(len(EDGES) - 1):
                m = band == b
                nsr[b] += N[:, m].sum()
                sig[b] += P[:, m].sum()
                act = P[:, m] > thr
                holes[b] += (act & (Q[:, m] < 0.1 * P[:, m])).sum()
                cells[b] += act.sum()
        out[tag] = dict(nsr_db=(10 * np.log10(nsr / np.maximum(sig, 1e-30))).tolist(),
                        holes=(holes / np.maximum(cells, 1)).tolist())
    return cid, out


if __name__ == "__main__":
    from concurrent.futures import ProcessPoolExecutor
    with ProcessPoolExecutor(2) as ex:
        res = dict(ex.map(clip_stats, zharn.CLIPS))
    json.dump(dict(edges=EDGES, clips=res), open(f"{FIN}/noise_bands_{TAGS[0]}_{TAGS[1]}.json", "w"), indent=1)
    a = np.array([res[c][TAGS[0]]["nsr_db"] for c in zharn.CLIPS])
    z = np.array([res[c][TAGS[1]]["nsr_db"] for c in zharn.CLIPS])
    ha = np.array([res[c][TAGS[0]]["holes"] for c in zharn.CLIPS])
    hz = np.array([res[c][TAGS[1]]["holes"] for c in zharn.CLIPS])
    print("band Hz            NSR A1   NSR ZT   delta   holes A1  holes ZT")
    for b in range(len(EDGES) - 1):
        print(f"{EDGES[b]:5d}-{EDGES[b+1]:5d}  {a[:, b].mean():8.2f} {z[:, b].mean():8.2f} "
              f"{(z[:, b] - a[:, b]).mean():+7.2f}   {100*ha[:, b].mean():7.2f}% {100*hz[:, b].mean():7.2f}%")
