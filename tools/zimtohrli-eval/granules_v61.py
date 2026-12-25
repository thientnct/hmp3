"""Granule-level check of the E1 safeguards at -V61, against A1.

For every granule: bits (part2_3_length, both channels) and block type, from
the side info; local Zimtohrli distance = mean frame distance over the steps
the granule's output reaches (its own 13 ms plus the 94 ms window after).
Groups: short, start, stop, the long granule after a stop, other long.

usage: granules_v61.py REF_TAG TAG FRAMES_NPZ   (tags as in results/v61)
"""
import json, struct, sys
import numpy as np

BR = [0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320]
R = "/path/to/work/eval/results/v61"


def granules(path):
    d = open(path, "rb").read()
    i, out, first = 0, [], True
    while i + 4 <= len(d):
        h = struct.unpack(">I", d[i:i + 4])[0]
        if (h >> 21) & 0x7ff != 0x7ff:
            i += 1
            continue
        br, pad, prot, mode = (h >> 12) & 15, (h >> 9) & 1, (h >> 16) & 1, (h >> 6) & 3
        if br in (0, 15):
            i += 1
            continue
        size = 144000 * BR[br] // 44100 + pad
        if first and (b"Xing" in d[i:i + 64] or b"Info" in d[i:i + 64]):
            first = False
            i += size
            continue
        first = False
        nch = 1 if mode == 3 else 2
        off = i + 4 + (0 if prot else 2)
        bits = "".join(f"{x:08b}" for x in d[off:off + (17 if nch == 1 else 32)])
        p = 9 + (5 if nch == 1 else 3) + 4 * nch
        for g in range(2):
            gb, bt = 0, 0
            for ch in range(nch):
                p23 = int(bits[p:p + 12], 2)
                p += 12 + 9 + 8 + 4
                wsf = bits[p] == "1"
                p += 1
                if wsf:
                    t = int(bits[p:p + 2], 2)
                    if ch == 0:
                        bt = t
                    p += 22
                else:
                    p += 15 + 4 + 3
                p += 3
                gb += p23
            out.append((gb, bt))
        i += size
    return out


ref, tag, npz = sys.argv[1], sys.argv[2], sys.argv[3]
z = np.load(npz)
clips = sorted(json.load(open("/path/to/work/eval/clips.json")))
STEP, G = 564 / 48000.0, 576 / 44100.0
acc = {}
for c in clips:
    ga, gb = granules(f"{R}/{ref}/{c}.mp3"), granules(f"{R}/{tag}/{c}.mp3")
    n = min(len(ga), len(gb))
    fa, fb = z[f"{c}_{ref}"], z[f"{c}_{tag}"]
    prev = 0
    for k in range(n):
        bt = ga[k][1]
        if bt != gb[k][1]:
            raise SystemExit(f"block types differ in {c} granule {k}")
        key = {2: "short", 1: "start", 3: "stop"}.get(bt, "long after stop" if prev == 3 else "long")
        prev = bt
        # the granule's coded error reaches input samples 576k - 2209 ... + 1632
        # (encoder + decoder delay 2209, the decode is gapless-aligned); the
        # NSIM window then looks back 8 steps
        t0 = (576 * k - 2209) / 44100.0
        s = max(0, int(t0 / STEP))
        e = min(int((t0 + 1632 / 44100.0) / STEP) + 1 + 8, len(fa))
        r = acc.setdefault(key, dict(n=0, bits_ref=0, bits_new=0, fewer=0, da=[], db=[]))
        r["n"] += 1
        r["bits_ref"] += ga[k][0]
        r["bits_new"] += gb[k][0]
        r["fewer"] += gb[k][0] < ga[k][0]
        if s < e:
            r["da"].append(fa[s:e].mean())
            r["db"].append(fb[s:e].mean())
out = {}
for key, r in acc.items():
    da, db = np.array(r["da"]), np.array(r["db"])
    out[key] = dict(granules=r["n"], bits_ratio=r["bits_new"] / max(1, r["bits_ref"]),
                    share_with_fewer_bits=r["fewer"] / r["n"],
                    local_distance_ratio=float(np.exp(np.mean(np.log(np.maximum(db, 1e-9) / np.maximum(da, 1e-9))))),
                    local_worse_than_ref_10pct=float(np.mean(db > 1.1 * da)))
    print(f"{key:16s} {r['n']:6d} granules  bits {tag}/{ref} {out[key]['bits_ratio']:.3f}  "
          f"fewer bits in {100 * out[key]['share_with_fewer_bits']:.1f}%  local Zimtohrli ratio "
          f"{out[key]['local_distance_ratio']:.3f}  >10% worse in {100 * out[key]['local_worse_than_ref_10pct']:.1f}%")
json.dump(out, open(f"{R}/granules_{ref}_{tag}.json", "w"), indent=1)
