"""Find the MNR_OFF that makes the tuned set's total -V62 bitrate on all 40
clips equal to A1's, then print the parameter set as a C table for ztune.c.

usage: calibrate.py PARAMS.json OUT.json
"""
import json
import math
import sys

sys.path.insert(0, "/path/to/work/eval/tools")
import zharn  # noqa: E402
import zopt  # noqa: E402


def total_bytes(p):
    env = {"HMP3_ZT": "1", "HMP3_ZT_SET": zopt.env_string(p)}
    return sum(zharn.encode_bytes(zopt.ZT, ["-V62"], env_extra=env).values())


def main():
    p = zopt.stock()
    p.update(json.load(open(sys.argv[1])))
    p = zopt.clamp_params(p)
    target = sum(zopt.A1[c]["bytes"] for c in zharn.CLIPS)
    seen = {}
    m = p["MNR_OFF"]
    for _ in range(5):
        p["MNR_OFF"] = int(round(m))
        if p["MNR_OFF"] not in seen:
            seen[p["MNR_OFF"]] = total_bytes(p)
        rr = seen[p["MNR_OFF"]] / target
        print(f"MNR_OFF={p['MNR_OFF']} rate ratio {rr:.5f}", flush=True)
        if abs(rr - 1) < 0.0004:
            break
        m = p["MNR_OFF"] - math.log(rr) / zopt.DLNR_DMNR
    # check the integer neighbours of the best one
    best = min(seen, key=lambda k: abs(seen[k] / target - 1))
    for k in (best - 1, best + 1):
        if k not in seen:
            p["MNR_OFF"] = k
            seen[k] = total_bytes(p)
            print(f"MNR_OFF={k} rate ratio {seen[k]/target:.5f}", flush=True)
    best = min(seen, key=lambda k: abs(seen[k] / target - 1))
    p["MNR_OFF"] = best
    json.dump(p, open(sys.argv[2], "w"), indent=1)
    print("chosen MNR_OFF", best, "rate ratio", seen[best] / target)
    print("C table (every entry, so values that only matter together stay explicit):")
    for k, v in p.items():
        print(f"    {{ ZT_{k}, {v!r} }},")


if __name__ == "__main__":
    main()
