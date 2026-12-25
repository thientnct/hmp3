"""Bits and local Zimtohrli distance at short-block (transient) granules, A1 vs ZT1."""
import json, struct, sys
import numpy as np
BR = [0,32,40,48,56,64,80,96,112,128,160,192,224,256,320]
def granules(path):
    d = open(path,'rb').read(); i = 0; out = []; first = True
    while i + 4 <= len(d):
        h = struct.unpack('>I', d[i:i+4])[0]
        if (h >> 21) & 0x7ff != 0x7ff: i += 1; continue
        br = (h>>12)&15; pad = (h>>9)&1; prot = (h>>16)&1
        size = 144000*BR[br]//44100 + pad
        if first and (b'Xing' in d[i:i+64] or b'Info' in d[i:i+64]): first = False; i += size; continue
        first = False
        side = d[i+4+(0 if prot else 2): i+4+(0 if prot else 2)+32]; bits = ''.join(f'{x:08b}' for x in side)
        p = 20
        for g in range(2):
            gb = 0; short = False
            for ch in range(2):
                p23 = int(bits[p:p+12],2); p += 12+9+8+4
                wsf = bits[p]=='1'; p += 1; bt = int(bits[p:p+2],2) if wsf else 0; p += 22+3
                gb += p23; short |= (bt == 2)
            out.append((gb, short))
        i += size
    return out
def stats(final_dir, frames_npz, clips):
    z = np.load(frames_npz); STEP = 564/48000.0; G = 576/44100.0
    res = {}
    for c in clips:
        ga = granules(f'{final_dir}/a1/{c}.mp3'); gz = granules(f'{final_dir}/zt/{c}.mp3')
        n = min(len(ga), len(gz)); fa, fz = z[f'{c}_a1_d'], z[f'{c}_zt_d']
        for k in range(n):
            if ga[k][1] != gz[k][1]: raise SystemExit('block types differ')
            # decoder output is aligned to the input (gapless); granule k covers input time ~ k*G .. (k+1)*G
            s, e = int(k*G/STEP), int((k+1)*G/STEP) + 8   # + the 94 ms window that sees it
            e = min(e, len(fa))
            key = 'short' if ga[k][1] else 'long'
            r = res.setdefault(key, dict(bits_a1=0, bits_zt=0, da=[], dz=[]))
            r['bits_a1'] += ga[k][0]; r['bits_zt'] += gz[k][0]
            if s < e:
                r['da'].append(fa[s:e].mean()); r['dz'].append(fz[s:e].mean())
    for key, r in res.items():
        da, dz = np.array(r['da']), np.array(r['dz'])
        lr = np.log(dz/da)
        print(f"{key:5s} granules {len(da):6d}: bits ZT1/A1 {r['bits_zt']/r['bits_a1']:.3f}  local Zimtohrli ZT1/A1 geo-mean {np.exp(lr.mean()):.3f}  "
              f"worse {100*(lr>0).mean():.0f}%  worse >25%: {100*(lr>np.log(1.25)).mean():.1f}%")
if __name__ == '__main__':
    clips = sorted(json.load(open('/path/to/work/eval/clips.json')))
    stats(sys.argv[1], sys.argv[2], clips)
