"""Fit hmp3 tuning constants (HMP3_ZT_SET) against Zimtohrli at -V62.

Objective (lower is better), on a clip set, relative to A1 at -V62:
  J = mean_c log(d_c / dA1_c) + LAMBDA * log(R / R_A1)
      + MU * mean_c max(0, log(d_c / dA1_c))
R = total bits / total seconds of the clip set. LAMBDA is A1's own
rate-quality slope around V62 (|d log gm_d / d log R|), so buying quality
with bits along A1's curve scores 0; MU penalises clips that get worse.
"""
import hashlib
import json
import math
import os
import sys
import time

import numpy as np

sys.path.insert(0, "/path/to/work/eval/tools")
import zharn  # noqa: E402

EVAL = "/path/to/work/eval"
ZT = os.environ.get("ZT_BIN", "/path/to/work/hmp3_zt/builds/release/hmp3")
SPLIT = json.load(open(f"{EVAL}/split.json"))
A1 = json.load(open(f"{EVAL}/results/A1_V62.json"))
LAMBDA = 2.15
MU = 0.5
LOG = f"{EVAL}/results/zopt_log.jsonl"

# name: (stock, step for scans / CMA scale, lo, hi, integer?)
SPACE = {
    "MNR_OFF": (0, 50, -1000, 600, True),
    "NT_K0": (0, 60, -400, 300, True),
    "NT_K1": (0, 60, -400, 300, True),
    "NT_K2": (0, 60, -400, 300, True),
    "NT_K3": (0, 60, -400, 300, True),
    "NT_K4": (0, 60, -400, 300, True),
    "NT_K5": (0, 60, -400, 300, True),
    "NT_K6": (0, 60, -400, 300, True),
    "NT_K7": (0, 60, -400, 300, True),
    "SM_SNRMUL": (1.3, 0.3, 0.0, 3.0, False),
    "SM_OFF": (-850, 200, -2000, 500, True),
    "SM_DVTHR": (500, 200, -500, 1500, True),
    "SM_DMIN": (-2000, 500, -4000, 0, True),
    "SM_DMAX": (600, 300, -500, 2000, True),
    "SM_DADD": (300, 100, -500, 1000, True),
    "SM_DMREF": (300, 300, -1000, 1500, True),
    "SM_DMDIV": (16, 8, 2, 64, True),
    "SM_DMSTART": (13, 4, 0, 21, True),
    "SM_SNRFLOOR": (-200, 200, -1000, 300, True),
    "PE_MUL": (2.0, 0.3, 1.0, 2.0, False),
    "PE_FLOOR": (0.1, 0.03, 0.01, 0.2, False),
    "SPR_T1": (1.2, 0.15, 0.8, 2.0, False),
    "SPR_T2": (1.2, 0.2, 0.6, 2.0, False),
    "SPR_LDT": (0.5 / 7, 0.05, 0.0, 0.3, False),
    "SPR_HDT": (22.5, 2.0, 15.0, 26.0, False),
    "ALPHA": (0.30, 0.1, 0.1, 1.0, False),
    "ATH_DB": (0.0, 3.0, -12.0, 3.0, False),
    "TEST1": (6, 4, 0, 16, True),
    "DROP_T": (300, 100, 0, 800, True),
    "DROP_S": (0.375, 0.1, 0.05, 0.6, False),
    "MS_XNT": (300, 50, 150, 450, True),
    "MS_SB": (200, 100, -100, 600, True),
    "MS_SBN": (16, 2, 0, 22, True),
    "MS_BIAS": (0, 3000, -30000, 30000, True),
    "SHORT_MNR": (400, 200, -400, 1200, True),
    "SBT_OFF": (0, 200, -500, 800, True),
    "TON_K": (0.0, 0.2, 0.0, 1.0, False),
    "TON_REF": (500, 200, 0, 1500, True),
    "TON_MAX": (500, 200, 0, 1500, True),
    "Q0": (0.0946, 0.02, 0.05, 0.2, False),
    "FLAT_K": (0.0, 0.3, 0.0, 2.0, False),
    "FLAT_REF": (600, 200, 0, 2000, True),
    "FLAT_MAX": (400, 200, 0, 1500, True),
}


def clamp_params(p):
    out = {}
    for k, v in p.items():
        stock, step, lo, hi, isint = SPACE[k]
        v = min(max(v, lo), hi)
        out[k] = int(round(v)) if isint else float(v)
    return out


def env_string(p):
    return ",".join(f"{k}={v}" for k, v in sorted(p.items()))


def run(p, clips, vbr=62, tag=None, log=True):
    p = clamp_params(p)
    env = {"HMP3_ZT": "1", "HMP3_ZT_SET": env_string(p)}
    t = time.time()
    res = zharn.evaluate(ZT, [f"-V{vbr}"], env_extra=env, clips=clips)
    rec = dict(params=p, vbr=vbr, clips=clips, res=res, secs=time.time() - t, tag=tag)
    rec.update(score(res, clips))
    if log:
        with open(LOG, "a") as f:
            f.write(json.dumps(rec) + "\n")
    return rec


def score(res, clips, base=A1):
    """lr_adj = per-clip log distance ratio moved to A1's total rate along
    A1's slope; J = mean(lr_adj) + MU * mean(max(lr_adj, 0))."""
    lr = np.array([math.log(res[c]["d"] / base[c]["d"]) for c in clips])
    bits = sum(res[c]["bytes"] for c in clips) * 8
    secs = sum(res[c]["dur"] for c in clips)
    bits0 = sum(base[c]["bytes"] for c in clips) * 8
    rate_ratio = bits / bits0
    lra = lr + LAMBDA * math.log(rate_ratio)
    J = lra.mean() + MU * np.maximum(lra, 0).mean()
    return dict(J=float(J), mean_lr=float(lr.mean()), mean_lra=float(lra.mean()),
                worst_lra=float(lra.max()), n_worse=int((lra > 0).sum()),
                rate_ratio=float(rate_ratio), kbps=bits / secs / 1000.0)


DLNR_DMNR = 6.7e-4   # d ln(rate) / d MNR_OFF (per mb), measured at V62


def run_matched(p, clips, vbr=62, tag=None, iters=1):
    """Set MNR_OFF so the clip set's total rate matches A1, then evaluate."""
    p = clamp_params(p)
    bits0 = sum(A1[c]["bytes"] for c in clips)
    for _ in range(iters):
        env = {"HMP3_ZT": "1", "HMP3_ZT_SET": env_string(p)}
        b = zharn.encode_bytes(ZT, [f"-V{vbr}"], env_extra=env, clips=clips)
        rr = sum(b.values()) / bits0
        p["MNR_OFF"] = p["MNR_OFF"] - math.log(rr) / DLNR_DMNR
        p = clamp_params(p)
    return run(p, clips, vbr=vbr, tag=tag)


def stock():
    return {k: v[0] for k, v in SPACE.items()}


def sensitivity(names=None, clips=None):
    clips = clips or SPLIT["train"]
    names = names or list(SPACE)
    out = {}
    for k in names:
        s0, step, lo, hi, isint = SPACE[k]
        row = {}
        for sgn in (-1, 1):
            p = stock()
            if k == "TON_K":
                if sgn < 0:
                    continue
                p["TON_K"] = step
            else:
                p[k] = s0 + sgn * step
            r = run(p, clips, tag=f"sens:{k}:{sgn}")
            row[sgn] = (r["J"], r["mean_lr"], r["rate_ratio"], r["n_worse"])
            print(f"{k:12s} {sgn:+d} -> {p[k]!s:>10}  J={r['J']:+.4f} lr={r['mean_lr']:+.4f} "
                  f"rate={r['rate_ratio']:.4f} worse={r['n_worse']:2d} ({r['secs']:.1f}s)", flush=True)
        out[k] = row
    return out


if __name__ == "__main__":
    mode = sys.argv[1]
    if mode == "sens":
        names = sys.argv[2].split(",") if len(sys.argv) > 2 else None
        res = sensitivity(names)
        json.dump(res, open(f"{EVAL}/results/sens.json", "w"), indent=1)
    elif mode == "eval":
        p = stock()
        for kv in sys.argv[2:]:
            k, v = kv.split("=")
            p[k] = float(v)
        r = run(p, SPLIT["train"] + SPLIT["holdout"], tag="eval")
        print(json.dumps({k: r[k] for k in ("J", "mean_lr", "mean_lra", "worst_lra", "n_worse", "rate_ratio", "kbps")}))
