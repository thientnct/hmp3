"""CMA-ES over a subset of the ztune table (normalised: x = stock + z*step).

usage: cma_run.py STATE.json NAMES(comma) GENERATIONS [sigma0] [popsize]
Resumes from STATE.json if it exists. Every evaluation is logged by zopt.
"""
import json
import math
import os
import sys
import time

import numpy as np

sys.path.insert(0, "/path/to/work/eval/tools")
import zopt  # noqa: E402


KAPPA = float(os.environ.get("CMA_KAPPA", "0.0005"))   # pull toward stock, per step^2


class CMA:
    def __init__(self, n, sigma, lam=None, mean=None):
        self.n = n
        self.lam = lam or (4 + int(3 * math.log(n)))
        self.mu = self.lam // 2
        w = np.log(self.mu + 0.5) - np.log(np.arange(1, self.mu + 1))
        self.w = w / w.sum()
        self.mueff = 1.0 / (self.w ** 2).sum()
        n_ = float(n)
        self.cs = (self.mueff + 2) / (n_ + self.mueff + 5)
        self.ds = 1 + 2 * max(0.0, math.sqrt((self.mueff - 1) / (n_ + 1)) - 1) + self.cs
        self.cc = (4 + self.mueff / n_) / (n_ + 4 + 2 * self.mueff / n_)
        self.c1 = 2 / ((n_ + 1.3) ** 2 + self.mueff)
        self.cmu = min(1 - self.c1, 2 * (self.mueff - 2 + 1 / self.mueff) / ((n_ + 2) ** 2 + self.mueff))
        self.chin = math.sqrt(n_) * (1 - 1 / (4 * n_) + 1 / (21 * n_ * n_))
        self.m = np.zeros(n) if mean is None else np.array(mean, float)
        self.sigma = sigma
        self.C = np.eye(n)
        self.ps = np.zeros(n)
        self.pc = np.zeros(n)
        self.gen = 0

    def ask(self, rng):
        D2, B = np.linalg.eigh(self.C)
        D = np.sqrt(np.maximum(D2, 1e-20))
        self.B, self.D = B, D
        Z = rng.standard_normal((self.lam, self.n))
        Y = Z @ (B * D).T
        return self.m + self.sigma * Y, Y

    def tell(self, X, Y, f):
        idx = np.argsort(f)
        Ysel = Y[idx[: self.mu]]
        yw = (self.w[:, None] * Ysel).sum(0)
        self.m = self.m + self.sigma * yw
        Cinvsqrt = self.B @ np.diag(1 / self.D) @ self.B.T
        self.ps = (1 - self.cs) * self.ps + math.sqrt(self.cs * (2 - self.cs) * self.mueff) * (Cinvsqrt @ yw)
        self.gen += 1
        hs = (np.linalg.norm(self.ps) / math.sqrt(1 - (1 - self.cs) ** (2 * self.gen)) / self.chin) < (1.4 + 2 / (self.n + 1))
        self.pc = (1 - self.cc) * self.pc + hs * math.sqrt(self.cc * (2 - self.cc) * self.mueff) * yw
        rank_mu = (self.w[:, None, None] * (Ysel[:, :, None] * Ysel[:, None, :])).sum(0)
        self.C = ((1 - self.c1 - self.cmu) * self.C
                  + self.c1 * (np.outer(self.pc, self.pc) + (1 - hs) * self.cc * (2 - self.cc) * self.C)
                  + self.cmu * rank_mu)
        self.sigma *= math.exp((self.cs / self.ds) * (np.linalg.norm(self.ps) / self.chin - 1))

    def state(self):
        return dict(m=self.m.tolist(), sigma=self.sigma, C=self.C.tolist(), ps=self.ps.tolist(),
                    pc=self.pc.tolist(), gen=self.gen, lam=self.lam)

    def load(self, s):
        self.m = np.array(s["m"]); self.sigma = s["sigma"]; self.C = np.array(s["C"])
        self.ps = np.array(s["ps"]); self.pc = np.array(s["pc"]); self.gen = s["gen"]


def to_params(names, z, base):
    p = dict(base)
    for k, zi in zip(names, z):
        stock, step, lo, hi, isint = zopt.SPACE[k]
        p[k] = base[k] + zi * step
    return zopt.clamp_params(p)


def main():
    state_path, names, ngen = sys.argv[1], sys.argv[2].split(","), int(sys.argv[3])
    sigma0 = float(sys.argv[4]) if len(sys.argv) > 4 else 0.5
    lam = int(sys.argv[5]) if len(sys.argv) > 5 else None
    base_path = os.environ.get("CMA_BASE")
    base = zopt.stock()
    if base_path:
        base.update(json.load(open(base_path)))
    clips = zopt.SPLIT["train"]
    es = CMA(len(names), sigma0, lam)
    best = None
    if os.path.exists(state_path):
        st = json.load(open(state_path))
        es.load(st["cma"]); best = st.get("best")
    rng = np.random.default_rng(1234 + es.gen)
    for g in range(ngen):
        t = time.time()
        X, Y = es.ask(rng)
        f = []
        for i in range(es.lam):
            p = to_params(names, X[i], base)
            r = zopt.run_matched(p, clips, tag=f"cma:{os.path.basename(state_path)}:{es.gen}:{i}")
            reg = KAPPA * sum(((r["params"][k] - zopt.SPACE[k][0]) / zopt.SPACE[k][1]) ** 2
                              for k in names)
            Jr = r["J"] + reg
            f.append(Jr)
            if best is None or Jr < best["Jr"]:
                best = dict(Jr=Jr, J=r["J"], params=r["params"], mean_lra=r["mean_lra"],
                            rate_ratio=r["rate_ratio"], n_worse=r["n_worse"],
                            worst_lra=r["worst_lra"], gen=es.gen)
        es.tell(X, Y, np.array(f))
        mp = to_params(names, es.m, base)
        json.dump(dict(cma=es.state(), best=best, names=names, mean_params=mp, base=base),
                  open(state_path, "w"), indent=1)
        print(f"gen {es.gen:3d} fmin={min(f):+.4f} fmed={np.median(f):+.4f} best={best['Jr']:+.4f} (J {best['J']:+.4f}) "
              f"sigma={es.sigma:.3f} ({time.time()-t:.0f}s)", flush=True)


if __name__ == "__main__":
    main()
