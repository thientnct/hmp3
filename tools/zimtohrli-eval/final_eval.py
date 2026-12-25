"""Final comparison: A1 vs the Zimtohrli-tuned encoder at -V62 on all 40 clips.

Writes results/final/{a1,zt}/cXX.mp3, results/final/final.json and a CSV.
Distances use full DTW (dtw_band = 0), the zimtohrli-compare default.
"""
import csv
import json
import math
import os
import subprocess
import sys

import numpy as np

sys.path.insert(0, "/path/to/work/eval/tools")
os.environ["ZH_DTW_BAND"] = os.environ.get("ZH_DTW_BAND", "0")
import zharn  # noqa: E402
import pyohrli  # noqa: E402

EVAL = "/path/to/work/eval"
OUT = os.environ.get("FINAL_OUT", f"{EVAL}/results/final")
A1BIN = "/path/to/work/hmp3_A1/hmp3-exhaustive-huffman-partition/builds/release/hmp3"
ZTBIN = sys.argv[1] if len(sys.argv) > 1 else "/path/to/work/hmp3_zt/builds/release/hmp3"
V = int(os.environ.get("FINAL_V", "62"))
SPLIT = json.load(open(f"{EVAL}/split.json"))


def ffmpeg_errors(mp3):
    r = subprocess.run([zharn.FFMPEG, "-v", "error", "-xerror", "-i", mp3, "-f", "null", "-"],
                       capture_output=True, text=True)
    return (r.returncode, r.stderr.strip())


def main():
    os.makedirs(OUT, exist_ok=True)
    runs = {}
    for tag, binary, env in (("a1", A1BIN, {}), ("zt", ZTBIN, {"HMP3_ZT": "1"})):
        d = f"{OUT}/{tag}"
        res = zharn.evaluate(binary, [f"-V{V}"], env_extra=env, keep_dir=d, check_lag=True)
        for c in res:
            rc, err = ffmpeg_errors(f"{d}/{c}.mp3")
            res[c]["ffmpeg_rc"] = rc
            res[c]["ffmpeg_err"] = err
            res[c]["mos"] = float(pyohrli.mos_from_zimtohrli(res[c]["d"]))
        runs[tag] = res
        print(tag, json.dumps(zharn.summary(res)), flush=True)
    json.dump(runs, open(f"{OUT}/final.json", "w"), indent=1)

    names = zharn.NAMES
    with open(f"{OUT}/per_clip.csv", "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["clip", "file", "set", "kbps_A1", "kbps_ZT", "zimtohrli_A1", "zimtohrli_ZT",
                    "ratio_ZT_over_A1", "mos_A1", "mos_ZT"])
        for c in zharn.CLIPS:
            a, z = runs["a1"][c], runs["zt"][c]
            w.writerow([c, names[c], "holdout" if c in SPLIT["holdout"] else "train",
                        f"{a['kbps']:.2f}", f"{z['kbps']:.2f}", f"{a['d']:.7f}", f"{z['d']:.7f}",
                        f"{z['d'] / a['d']:.4f}", f"{a['mos']:.4f}", f"{z['mos']:.4f}"])
    for sub in ("all", "train", "holdout"):
        cl = zharn.CLIPS if sub == "all" else SPLIT[sub]
        r = np.array([runs["zt"][c]["d"] / runs["a1"][c]["d"] for c in cl])
        sa, sz = zharn.summary(runs["a1"], cl), zharn.summary(runs["zt"], cl)
        print(f"{sub:8s} n={len(cl)} kbps A1 {sa['kbps_total']:.2f} ZT {sz['kbps_total']:.2f} "
              f"gm_d A1 {sa['gm_d']:.6g} ZT {sz['gm_d']:.6g} gm_ratio {np.exp(np.log(r).mean()):.4f} "
              f"median {np.median(r):.4f} better {int((r < 1).sum())}/{len(cl)} worst {r.max():.3f}")


if __name__ == "__main__":
    main()
