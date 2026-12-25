import numpy as np, subprocess, sys
pre, mp3, nch = sys.argv[1], sys.argv[2], int(sys.argv[3])
ld = lambda s: np.fromfile(pre + s, dtype=np.float32).reshape(-1, nch)
y0, yq, xf, xbl = ld('.y0.f32'), ld('.yq.f32'), ld('.xf.f32'), ld('.z.f32')
o = subprocess.run(['/usr/local/bin/ffmpeg', '-v', 'error', '-i', mp3, '-f', 'f32le', '-'], capture_output=True).stdout
ff = np.frombuffer(o, dtype='<f4').reshape(-1, nch)
seg = slice(20000, 150000)
def best_lag(a, b, lo, hi):
    best = None
    for d in range(lo, hi):
        e = a[seg.start + d:seg.stop + d, 0] - b[seg, 0]
        r = np.sum(e ** 2) / np.sum(b[seg, 0] ** 2)
        if best is None or r < best[1]:
            best = (d, r)
    return best
d, r = best_lag(y0, xf, 1500, 3000)
d2, r2 = best_lag(yq, ff, 1500, 3000)
D = 2209
n = min(len(xbl), len(yq) - D, len(ff))
z = xbl[:n] + (yq - y0)[D:D + n]
err = z[seg] - ff[seg]
print(f'{pre}: D(y0 vs xf) = {d}, D(yq vs ffmpeg) = {d2} (yq vs ffmpeg {10*np.log10(r2):.1f} dB); '
      f'z (D=2209) vs ffmpeg {10*np.log10(np.sum(err**2)/np.sum(ff[seg]**2)):.1f} dB')
