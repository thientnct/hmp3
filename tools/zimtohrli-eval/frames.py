"""Per-frame Zimtohrli: splits each clip's distance into its 11.75 ms steps.

Zimtohrli's distance is 1 - NSIM, and NSIM is the arithmetic mean over every
(time step, frequency channel) cell of intensity x structure, computed from
trailing windows of 8 steps (94 ms) x 5 channels. For time-aligned signals
(codec output) the DTW path is the diagonal, so

    clip distance = mean over steps t of d(t),  d(t) = 1 - mean_c sim(t, c)

This file re-implements that last stage in numpy on the spectrograms that
pyohrli.analyze() returns (same energy rescaling, windows and constants as
zimtohrli.cc, fixes-v1) and checks that the mean of d(t) reproduces
pyohrli's own distance. Stereo frames combine L and R as an RMS, like
zimtohrli-compare does for whole files.
"""
import json
import math
import sys

import numpy as np

sys.path.insert(0, "/path/to/work/eval/tools")
import os
import zharn  # noqa: E402
FDIR = os.environ.get("FRAMES_DIR", "/path/to/work/eval/results/final")

C1, C3, C8 = 26.426389124321354, 1.9522719384622791, 0.6325126087671703
P0, P1 = 1.0500187278772866, 0.25808223975919764
CORA, CORB = 0.5828284197882053, 0.6310239126768997
SW, CW = 8, 5
STEP_S = 564 / 48000.0


def window_mean(x, sw=SW, cw=CW):
    """Trailing sw x cw box sum (partial at the start), divided by sw*cw."""
    p = np.cumsum(x, axis=0)
    a = p.copy()
    a[sw:] = p[sw:] - p[:-sw]
    q = np.cumsum(a, axis=1)
    b = q.copy()
    b[:, cw:] = q[:, cw:] - q[:, :-cw]
    return b / (sw * cw)


def frame_sim(sa, sb):
    """Per-step similarity (mean over channels) of two equal-length spectrograms."""
    a = sa.astype(np.float64).copy()
    b = sb.astype(np.float64).copy()
    ma, mb = float(np.abs(a).max()), float(np.abs(b).max())
    if ma != mb and ma > 0 and mb > 0:
        cora, corb = (CORB, CORA) if ma > mb else (CORA, CORB)
        b *= np.float32((ma / mb) ** cora)
        a *= np.float32((mb / ma) ** corb)
    mu_a, mu_b = window_mean(a), window_mean(b)
    va = window_mean((a - mu_a) ** 2)
    vb = window_mean((b - mu_b) ** 2)
    cov = window_mean((a - mu_a) * (b - mu_b))
    inten = ((2 * np.sqrt(mu_a * mu_b) + C1) / (np.abs(mu_a) + np.abs(mu_b) + C1)) ** P0
    sbase = (cov + C3) / (np.sqrt(va) * np.sqrt(vb) + C3)
    struct = np.maximum(sbase, C8) ** P1
    return (inten * struct).mean(axis=1)


def clip_frames(cid, tag):
    """d(t) per channel and combined, for the decoded file results/final/<tag>/<cid>.mp3."""
    _, nfr = zharn.duration(cid)
    ref = zharn.ref_spec(cid)
    y = zharn.decode(f"{FDIR}/{tag}/{cid}.mp3", nfr)
    deg = zharn.analyze_stereo(y)
    d = []
    for ch in range(2):
        n = max(len(ref[ch]), len(deg[ch]))
        assert len(ref[ch]) == len(deg[ch]) == n
        d.append(1.0 - frame_sim(ref[ch], deg[ch]))
    d = np.array(d)
    return d, np.sqrt((d ** 2).mean(axis=0))


def job(cid):
    out = {}
    for tag in ("a1", "zt"):
        dch, dst = clip_frames(cid, tag)
        out[tag] = dict(dL=dch[0], dR=dch[1], d=dst)
    return cid, out


if __name__ == "__main__":
    from concurrent.futures import ProcessPoolExecutor
    fin = json.load(open(f"{FDIR}/final.json"))
    with ProcessPoolExecutor(2) as ex:
        res = dict(ex.map(job, zharn.CLIPS))
    # check: mean over frames per channel must reproduce pyohrli's distance
    errs = []
    for c in zharn.CLIPS:
        for tag in ("a1", "zt"):
            for ch, key in ((0, "dL"), (1, "dR")):
                mine = float(res[c][tag][key].mean())
                ref = fin[tag][c][key]
                errs.append(abs(mine - ref) / ref)
    print(f"replica vs pyohrli per-channel clip distance: max rel. error {max(errs):.2e}, median {np.median(errs):.2e}")
    np.savez_compressed(f"{FDIR}/frames.npz",
                        **{f"{c}_{t}_{k}": res[c][t][k] for c in res for t in res[c] for k in res[c][t]})
