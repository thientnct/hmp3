"""Frame-level comparison at -V61: per 11.75 ms step and per 0.5 s block.

usage: frames_v61.py TAG [TAG...]   (first tag is the reference, e.g. a1)
Reads results/v61/<tag>/cNN.mp3, writes results/v61/frames_<tags>.json.
"""
import json, os, sys
import numpy as np
os.environ["FRAMES_DIR"] = "/path/to/work/eval/results/v61"
sys.path.insert(0, "/path/to/work/eval/tools")
import frames, zharn  # noqa: E402
from concurrent.futures import ProcessPoolExecutor

TAGS = sys.argv[1:]
BLK = 43          # steps per block, 0.505 s


def job(cid):
    out = {}
    for t in TAGS:
        _, d = frames.clip_frames(cid, t)
        out[t] = d
    return cid, out


if __name__ == "__main__":
    with ProcessPoolExecutor(2) as ex:
        res = dict(ex.map(job, zharn.CLIPS))
    ref = TAGS[0]
    summ = {}
    allsteps = {t: np.concatenate([res[c][t] for c in zharn.CLIPS]) for t in TAGS}
    blocks = {t: [] for t in TAGS}
    for c in zharn.CLIPS:
        n = len(res[c][ref]) // BLK
        for t in TAGS:
            blocks[t].append(res[c][t][:n * BLK].reshape(n, BLK).mean(axis=1))
    blocks = {t: np.concatenate(blocks[t]) for t in TAGS}
    for t in TAGS:
        s = allsteps[t]
        b = blocks[t]
        e = dict(steps=len(s), step_mean=float(s.mean()),
                 step_p99=float(np.percentile(s, 99)), step_p999=float(np.percentile(s, 99.9)),
                 step_max=float(s.max()), blocks=len(b), block_p99=float(np.percentile(b, 99)),
                 block_max=float(b.max()))
        if t != ref:
            r = b / blocks[ref]
            e.update(block_ratio_median=float(np.median(r)),
                     block_ratio_p01=float(np.percentile(r, 1)),
                     block_ratio_p99=float(np.percentile(r, 99)),
                     block_ratio_max=float(r.max()),
                     blocks_worse_10pct=int((r > 1.10).sum()),
                     blocks_worse_25pct=int((r > 1.25).sum()),
                     blocks_better_10pct=int((r < 1 / 1.10).sum()))
            # worst moments: the 1% of blocks that are worst under the reference
            k = np.argsort(blocks[ref])[-max(1, len(b) // 100):]
            e["worst1pct_blocks_ratio_gm"] = float(np.exp(np.log(r[k]).mean()))
            # and the 1% worst under this encoder, vs the reference's same blocks
            k2 = np.argsort(b)[-max(1, len(b) // 100):]
            e["own_worst1pct_blocks_ratio_gm"] = float(np.exp(np.log(r[k2]).mean()))
        summ[t] = e
    name = "_".join(TAGS)
    json.dump(dict(summary=summ), open(f"/path/to/work/eval/results/v61/frames_{name}.json", "w"), indent=1)
    np.savez_compressed(f"/path/to/work/eval/results/v61/frames_{name}.npz",
                        **{f"{c}_{t}": res[c][t] for c in res for t in TAGS})
    for t in TAGS:
        print(t, json.dumps({k: round(v, 6) if isinstance(v, float) else v for k, v in summ[t].items()}))
