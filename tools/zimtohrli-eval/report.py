"""Summary numbers and per-clip table for A1 vs ZT1 at -V62.

Equal-quality saving: A1's geometric-mean distance is fitted against bitrate
on a log-log line through its V56..V68 points (curve_A1.json); the bitrate at
which A1 would match ZT1's distance is read off that line.
"""
import json
import math
import sys

import numpy as np

EVAL = "/path/to/work/eval"
import os
FIN = os.environ.get("FINAL_OUT", f"{EVAL}/results/final")
runs = json.load(open(f"{FIN}/final.json"))
names = json.load(open(f"{EVAL}/clips.json"))
split = json.load(open(f"{EVAL}/split.json"))
curve = json.load(open(f"{EVAL}/results/curve_A1.json"))
clips = sorted(names)


def agg(tag, cl):
    r = runs[tag]
    bits = sum(r[c]["bytes"] for c in cl) * 8
    secs = sum(r[c]["dur"] for c in cl)
    return dict(kbps=bits / secs / 1000, kbps_mean=float(np.mean([r[c]["kbps"] for c in cl])),
                gm=float(np.exp(np.mean([math.log(r[c]["d"]) for c in cl]))),
                mos=float(np.mean([r[c]["mos"] for c in cl])))


def fit_curve(cl):
    xs, ys = [], []
    for v in ("56", "59", "62", "65", "68"):
        res = curve[v]["res"]
        bits = sum(res[c]["bytes"] for c in cl) * 8
        secs = sum(res[c]["dur"] for c in cl)
        xs.append(math.log(bits / secs / 1000))
        ys.append(np.mean([math.log(res[c]["d"]) for c in cl]))
    b, a = np.polyfit(xs, ys, 1)
    return a, b


out = {}
for sub in ("all", "train", "holdout"):
    cl = clips if sub == "all" else split[sub]
    A, Z = agg("a1", cl), agg("zt", cl)
    ratios = np.array([runs["zt"][c]["d"] / runs["a1"][c]["d"] for c in cl])
    a, b = fit_curve(cl)
    r_eq = math.exp((math.log(Z["gm"]) - a) / b)       # A1 kb/s with ZT1's distance
    out[sub] = dict(n=len(cl), A1=A, ZT=Z, gm_ratio=float(np.exp(np.log(ratios).mean())),
                    median_ratio=float(np.median(ratios)), better=int((ratios < 1).sum()),
                    worse=int((ratios > 1).sum()), worst_ratio=float(ratios.max()),
                    best_ratio=float(ratios.min()), slope=float(b),
                    a1_kbps_for_same_quality=r_eq,
                    equal_quality_saving=1 - Z["kbps"] / r_eq)
json.dump(out, open(f"{FIN}/summary.json", "w"), indent=1)

L = []
L.append("| Set | Clips | A1 kb/s | ZT1 kb/s | A1 Zimtohrli (geo-mean) | ZT1 Zimtohrli | ZT1/A1 distance | Clips better | Equal-quality saving |")
L.append("|---|---|---|---|---|---|---|---|---|")
for sub in ("all", "train", "holdout"):
    o = out[sub]
    L.append(f"| {sub} | {o['n']} | {o['A1']['kbps']:.2f} | {o['ZT']['kbps']:.2f} | {o['A1']['gm']:.3e} | "
             f"{o['ZT']['gm']:.3e} | {o['gm_ratio']:.3f} ({100*(o['gm_ratio']-1):+.1f}%) | "
             f"{o['better']}/{o['n']} | {100*o['equal_quality_saving']:.1f}% |")
L.append("")
L.append("| Clip | File | Set | A1 kb/s | ZT1 kb/s | A1 distance | ZT1 distance | Change |")
L.append("|---|---|---|---|---|---|---|---|")
for c in clips:
    a, z = runs["a1"][c], runs["zt"][c]
    L.append(f"| {c} | {names[c]} | {'held out' if c in split['holdout'] else 'fit'} | {a['kbps']:.1f} | "
             f"{z['kbps']:.1f} | {a['d']:.3e} | {z['d']:.3e} | {100*(z['d']/a['d']-1):+.1f}% |")
open(f"{FIN}/summary.md", "w").write("\n".join(L) + "\n")
print("\n".join(L[:5]))
for sub in ("all", "train", "holdout"):
    o = out[sub]
    print(sub, "slope", round(o["slope"], 3), "A1 kb/s for ZT1 quality", round(o["a1_kbps_for_same_quality"], 2),
          "median", round(o["median_ratio"], 4), "worst", round(o["worst_ratio"], 4), "best", round(o["best_ratio"], 4),
          "MOS A1", round(o["A1"]["mos"], 4), "MOS ZT", round(o["ZT"]["mos"], 4))
