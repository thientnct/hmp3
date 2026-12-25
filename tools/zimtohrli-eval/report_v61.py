"""A1 vs ZT1.1 vs E1 (and E1 on ZT1.1) at -V61 on the 40 clips.

usage: report_v61.py E1_TAG [E1Z_TAG]
Equal-quality saving: the bitrate A1 needs for the same geometric-mean
Zimtohrli distance, read off A1's own curve (-V56 ... -V84, log-log,
interpolated between the two points around the target).
"""
import json, math, sys
import numpy as np

R = "/path/to/work/eval/results/v61"
names = json.load(open("/path/to/work/eval/clips.json"))
split = json.load(open("/path/to/work/eval/split.json"))
tags = [("A1", "a1"), ("ZT1.1", "zt11"), ("E1", sys.argv[1])]
if len(sys.argv) > 2:
    tags.append(("E1 on ZT1.1", sys.argv[2]))
if len(sys.argv) > 3:
    tags.append(("E1Z + per-band map", sys.argv[3]))
OUTNAME = sys.argv[3] if len(sys.argv) > 3 else sys.argv[1]
runs = {lab: json.load(open(f"{R}/{t}.json")) for lab, t in tags}
res = {lab: runs[lab]["res"] for lab, _ in tags}
clips = sorted(res["A1"])


def agg(r, cl):
    bits = sum(r[c]["bytes"] for c in cl) * 8
    secs = sum(r[c]["dur"] for c in cl)
    return bits / secs / 1000.0, float(np.exp(np.mean([math.log(r[c]["d"]) for c in cl])))


# A1 curve
curve = []
for v in (56, 59, 61, 65, 68, 71, 74, 77, 80, 84, 88, 92):
    t = "a1" if v == 61 else f"a1_V{v}"
    try:
        r = json.load(open(f"{R}/{t}.json"))["res"]
    except FileNotFoundError:
        continue
    curve.append((v, r))


def a1_rate_for(dtarget, cl):
    pts = sorted((agg(r, cl) for _, r in curve), key=lambda p: p[0])
    xs = np.log([p[0] for p in pts])
    ys = np.log([p[1] for p in pts])
    yt = math.log(dtarget)
    # ys decreases with xs; find the bracketing pair
    for i in range(len(pts) - 1):
        if ys[i] >= yt >= ys[i + 1]:
            f = (yt - ys[i]) / (ys[i + 1] - ys[i])
            return math.exp(xs[i] + f * (xs[i + 1] - xs[i])), False
    # outside: extrapolate with the end segment
    i = 0 if yt > ys[0] else len(pts) - 2
    b = (ys[i + 1] - ys[i]) / (xs[i + 1] - xs[i])
    return math.exp(xs[i] + (yt - ys[i]) / b), True


out = {}
for sub in ("all", "train", "holdout"):
    cl = clips if sub == "all" else split[sub]
    o = {}
    ka, da = agg(res["A1"], cl)
    for lab, _ in tags:
        k, d = agg(res[lab], cl)
        r = np.array([res[lab][c]["d"] / res["A1"][c]["d"] for c in cl])
        rb = np.array([res[lab][c]["bytes"] / res["A1"][c]["bytes"] for c in cl])
        req, extrap = a1_rate_for(d, cl)
        o[lab] = dict(kbps=k, gm_d=d, gm_ratio=float(np.exp(np.log(r).mean())),
                      median_ratio=float(np.median(r)), better=int((r < 1).sum()), n=len(cl),
                      worst=float(r.max()), best=float(r.min()),
                      bytes_ratio_min=float(rb.min()), bytes_ratio_max=float(rb.max()),
                      a1_kbps_same_quality=req, extrapolated=extrap,
                      saving=1 - k / req)
    out[sub] = o
json.dump(out, open(f"{R}/report_{OUTNAME}.json", "w"), indent=1)

L = ["| Encoder (-V61) | kb/s | Zimtohrli distance (geo-mean) | vs A1 | Clips better than A1 | Worst / best clip | A1 kb/s for the same distance | Bitrate saving at equal quality |",
     "|---|---|---|---|---|---|---|---|"]
for lab, _ in tags:
    o = out["all"][lab]
    L.append(f"| {lab} | {o['kbps']:.2f} | {o['gm_d']:.3e} | {100 * (o['gm_ratio'] - 1):+.1f}% | "
             f"{o['better']}/{o['n']} | {o['worst']:.3f} / {o['best']:.3f} | {o['a1_kbps_same_quality']:.1f}"
             f"{' (extrap.)' if o['extrapolated'] else ''} | {100 * o['saving']:.1f}% |")
L.append("")
L.append("| Set | " + " | ".join(f"{lab} vs A1" for lab, _ in tags[1:]) + " |")
L.append("|---|" + "---|" * (len(tags) - 1))
for sub in ("all", "train", "holdout"):
    L.append(f"| {sub} ({out[sub]['A1']['n']}) | " + " | ".join(
        f"{100 * (out[sub][lab]['gm_ratio'] - 1):+.1f}%, saves {100 * out[sub][lab]['saving']:.1f}%"
        for lab, _ in tags[1:]) + " |")
L.append("")
L.append("| Clip | File | A1 kb/s | A1 d | " + " | ".join(f"{lab} kb/s | {lab} vs A1" for lab, _ in tags[1:]) + " |")
L.append("|---|---|---|---|" + "---|---|" * (len(tags) - 1))
for c in clips:
    a = res["A1"][c]
    L.append(f"| {c} | {names[c]} | {a['kbps']:.1f} | {a['d']:.3e} | " + " | ".join(
        f"{res[lab][c]['kbps']:.1f} | {100 * (res[lab][c]['d'] / a['d'] - 1):+.1f}%" for lab, _ in tags[1:]) + " |")
open(f"{R}/report_{OUTNAME}.md", "w").write("\n".join(L) + "\n")
print("\n".join(L[:len(tags) + 2 + 6]))
