"""Encode + score all clips at a given V with one encoder setting.

usage: e1_eval.py TAG BINARY V [ENV=VAL ...]
writes results/v61/TAG.json (per clip: bytes, kbps, dL, dR, d) and keeps
the MP3s in results/v61/TAG/. Full DTW (ZH_DTW_BAND=0).
"""
import json, os, sys, time
os.environ["ZH_DTW_BAND"] = os.environ.get("ZH_DTW_BAND", "0")
sys.path.insert(0, "/path/to/work/eval/tools")
import zharn  # noqa: E402

tag, binary, v = sys.argv[1], sys.argv[2], int(sys.argv[3])
env = dict(a.split("=", 1) for a in sys.argv[4:])
out = f"/path/to/work/eval/results/v61/{tag}"
t0 = time.time()
res = zharn.evaluate(binary, [f"-V{v}"], env_extra=env, keep_dir=out, workers=2)
el = time.time() - t0
json.dump(dict(env=env, binary=binary, V=v, seconds=el, res=res),
          open(f"{out}.json", "w"), indent=1)
s = zharn.summary(res)
print(tag, json.dumps(s), "wall %.0fs" % el, flush=True)
