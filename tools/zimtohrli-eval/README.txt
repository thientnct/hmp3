Scripts used to fit ZT1 and to measure E1 (Python 3 with numpy, scipy and the
pyohrli module from zimtohrli fixes-v1; ffmpeg on PATH). Paths at the
top of the scripts point to the folders of the session that made them; edit
them for your machine.

  zharn.py          encode -> decode (ffmpeg) -> Zimtohrli per channel, per clip
  e1_eval.py        one encoder setting at one -V on all clips (keeps the MP3s)
  report_v61.py     A1 vs ZT1.1 vs E1 table, equal-quality bitrate from A1's curve
  frames_v61.py     per 11.75 ms step and per 0.5 s block, worst moments
  granules_v61.py   bits and local Zimtohrli per granule type (short, start, stop)
  noise_bands_v61.py where the noise moved, per band, and spectral holes
  zopt.py, cma_run.py, calibrate.py, final_eval.py, report.py, noise_bands.py,
  frames.py, shortblocks.py, bitexact.sh: the ZT1 fit and its checks
  split.json        the 27 fitting / 13 held-out clips of the ZT1 fit
  clips.json        maps cNN to file names

tools/e1-dev: probe_win.c recovers the synthesis window from sbt.c; t_dsp.c
checks the filterbank, resampler and Zimtohrli port; t_zim.py compares the
port with pyohrli; t_cal2.py measures the codec delay from HMP3_E1_DUMP files
and compares the in-encoder decode with ffmpeg; t_math.c checks the
CRT-independent log/exp used on Windows.
