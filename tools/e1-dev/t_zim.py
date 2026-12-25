import numpy as np, subprocess, sys, time
sys.path.insert(0,'/path/to/work/eval/tools')
import zharn, pyohrli
cid='c05'
x=zharn.load_wav(f'{zharn.CLIPDIR}/{cid}.wav')
nfr=len(x)
y=zharn.decode(f'/path/to/work/eval/results/final11/a1/{cid}.mp3', nfr)
z=pyohrli.Pyohrli()
for ch in (0,):
    x48=zharn.to48(x)[:,ch].copy(); y48=zharn.to48(y)[:,ch].copy()
    x48.tofile('zx.f32'); y48.tofile('zy.f32')
    t=time.time(); subprocess.run(['./t_dsp','zim','zx.f32','zx.spec'],check=True); subprocess.run(['./t_dsp','zim','zy.f32','zy.spec'],check=True); tc=time.time()-t
    a=np.fromfile('zx.spec',dtype=np.float32).reshape(-1,128); b=np.fromfile('zy.spec',dtype=np.float32).reshape(-1,128)
    t=time.time(); A=z.analyze(x48); B=z.analyze(y48); tp=time.time()-t
    print('steps C',a.shape,'py',A.shape, 'time C %.2fs py %.2fs'%(tc,tp))
    print('max abs diff ref spec',np.abs(a-A).max(),'mean abs',np.abs(a-A).mean(), 'value range',A.min(),A.max())
    print('max abs diff dec spec',np.abs(b-B).max())
    out=subprocess.run(['./t_dsp','nsim','zx.spec','zy.spec'],capture_output=True,text=True).stdout
    dC=float(out.split()[1])
    z.dtw_band=0
    dP=z.spectrogram_distance(A,B)
    # no-dtw distance via frames.py replica
    import frames
    print('C local-NSIM dist %.7g   pyohrli (DTW) %.7g' % (dC, dP))
    try:
        fs=frames.frame_sim(A,B)
        print('frames.py diag dist %.7g' % (1-fs.mean()))
    except Exception as e:
        print('frames.py', e)
