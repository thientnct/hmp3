# Ultra MP3 Encoder (proof of concept)

Ultra is an experimental MP3 encoder based on hmp3, the Helix MP3 Encoder. It is an unofficial project and is not affiliated with or endorsed by RealNetworks, Inc. RealNetworks and Helix are trademarks of RealNetworks, Inc.; the name Helix is used here only to identify the code this project is based on.

This repository contains a version of the Helix MP3 Encoder with some maintenance work applied to build on modern systems. This targets mostly Linux-based machines (tested on x86-64 and ARM), but project files for Visual Studio 2015 are also included.

## On the license of the Helix MP3 Encoder

This repository contains a source code copy of the Helix MP3 Encoder in the directory [./hmp3](./hmp3). Please study [./hmp3/LICENSE.txt](./hmp3/LICENSE.txt) for licensing information.

The changes made for the Ultra MP3 Encoder are listed, with their dates, in the license block at the top of each changed or added file, and as patches in [./patches](./patches). The source code of this version is available at https://github.com/IgorCv2/hmp3/releases under the RealNetworks Public Source License (RPSL).

If you distribute binaries built from this code, the RPSL (section 2.1(e)) asks for a notice saying that the source code is available under the RPSL and where, and for the Object Code Notice of its Exhibit A: "Helix DNA Client technology included. Copyright (c) RealNetworks, Inc., 1995-2002. All rights reserved." The encoder prints both when it starts.

`hmp3/src/e1zim.c` contains code derived from Zimtohrli, Copyright 2025 The Zimtohrli Authors, used under the Apache License 2.0 ([./hmp3/LICENSE-zimtohrli.txt](./hmp3/LICENSE-zimtohrli.txt)).

## On the license of other files in this repository

Files in this repository outside of the [./hmp3](./hmp3) directory are licensed under the terms of the MIT License ([./LICENSE](./LICENSE)), unless noted otherwise. The C test programs in [./tools/e1-dev](./tools/e1-dev) are built with encoder code and are therefore under the RPSL, as their headers say.

## Compiling

A Makefile tested on Linux is provided in this directory. With the usual build systems installed, a simple `make` should create a `hmp3` program binary in `builds/release`, along with compiled object files.

A binary with debug symbols can be generated with `make debug`.

## Documentation

The encoder is documented over at the [HydrogenAudio Wiki page of the Helix MP3 encoder](https://wiki.hydrogenaud.io/index.php?title=Helix_MP3_Encoder).

## Use examples

* Create a ~128 kbps VBR MP3 file:
  
  `hmp3 input.wav output.mp3`

* Create a 128 kbps CBR MP3 file:
  
  `hmp3 input.wav output.mp3 -B64`

  (Note that `-B` denotes the bitrate **per channel**, thus stereo input files are being encoded with 128 kbps.)

* Create a ~185 kbps VBR MP3 file, encode frequencies above 16 kHz, with a highpass filter of 19 kHz applied:
  
  `hmp3 input.wav output.mp3 -V100 -HF2 -F19000`

## Lossless re-coding (A1)

For MPEG-1 VBR encodes (44.1, 48 and 32 kHz, stereo, joint stereo or mono), every
frame is re-coded after the encoder has made all its decisions: the cheapest
Huffman coding of the same quantized values (big_values boundary, region split,
tables, count1 table) and the cheapest scalefactor side info for the same step
sizes (scalefac_scale, preflag, global_gain, free values, scalefac_compress, and
scfsi chosen for both granules together). The decoded PCM does not change (bit for
bit with ffmpeg and mpg123; see `HMP3_A1=1` for minimp3); files get about 2%
smaller. Frames are re-coded into a second bit reservoir that never runs
emptier than the stock one, so no frame is ever larger than before. Encoding takes
about twice as long. See `hmp3/src/pub/a1pack.h`.

* `HMP3_A1=0` turns it off (output identical to the stock encoder).
* `HMP3_A1=1` also keeps every global_gain as coded, so even decoders that compute
  the step size from two floating-point factors (minimp3) output identical PCM;
  files are about 0.1% larger than with the default.
* `HMP3_A1STATS=1` prints what the re-coding changed.

  `HMP3_A1STATS=1 hmp3 input.wav output.mp3 -V65`

## Zimtohrli-tuned model (ZT1.1)

Helix's psychoacoustic model and bit allocation run on constants that were set by
hand around 1999–2000. ZT1 gathers them, plus a few new offsets, in one
43-entry table (`hmp3/src/ztune.c`, `hmp3/src/pub/ztune.h`) and re-fits 28
entries against the Zimtohrli perceptual metric
(google/zimtohrli with the fixes-v1 patches). The fit was done at
`-V62` (MPEG-1 VBR, joint stereo, 44.1 kHz) on the 40 clips of the 2014 public
multiformat listening test. A1 re-coding stays on and stays lossless on top.

ZT1.1 is ZT1 with one fix: the bitrate calibration (`MNR_OFF`) no longer lowers
the noise target of short blocks, so transients get exactly A1's bits. In ZT1
they got 11% fewer, and a frame-level check found the transient in "Waiting"
at 0:13.4 scoring 1.66 times worse than A1 for about 0.1 s; in ZT1.1 it scores
0.76 times A1.

ZT1.1 is used for MPEG-1 VBR in joint stereo, the default mode. CBR, `-M0`,
`-M2`, `-M3` and MPEG-2/2.5 rates keep the stock constants.

* `HMP3_ZT=0` gives the stock model: output byte-identical to the A1 encoder
  (checked on all 40 clips at -V20, -V62, -V100 -HF2, -V150, -B64, -M0, -M3).
* `HMP3_ZT_PRINT=1` prints the active table.
* `HMP3_ZT_SET="NAME=value,..."` overrides entries, for experiments.

### Results at -V62 on the 40 clips (decoded with ffmpeg, Zimtohrli per channel)

| Clips | A1 kb/s | ZT1.1 kb/s | Zimtohrli distance, geometric mean | Clips better | A1 bitrate for ZT1.1's score |
|---|---|---|---|---|---|
| all 40 | 138.5 | 138.5 | 6.51e-4 → 5.73e-4 (−12.0%) | 34 of 40 | 147.1 kb/s (ZT1.1 saves 5.8%) |
| 27 used in the fit | 137.6 | 137.1 | −10.3% | 23 of 27 | saves 5.3% |
| 13 held out of the fit | 140.9 | 141.9 | −15.5% | 11 of 13 | saves 6.9% |

The table was calibrated (`MNR_OFF`) so that -V62 keeps A1's average bitrate
on these clips. The same table keeps the bitrate of -V40, -V50, -V74 and -V100
within 0.5% and lowers the Zimtohrli distance by 13.8%, 12.6%, 11.9% and 10.9%
there, but only -V62 was fitted. The worst clips are "Only Time" (+6.7%, 4.0%
fewer bits) and "9-Have-big-expensive-car" (+5.8%, 4.3% fewer bits); the best
is 37% better. Encoding is about 10% slower than A1. Block switching, M/S
decisions and the 16 kHz bandwidth are unchanged.

Where the bits moved (noise-to-signal ratio averaged over the clips): about
0.3–0.8 dB less noise and fewer spectral holes from 8 to 16 kHz, paid for by
0.8–1.3 dB more noise between 1.2 and 2.5 kHz and below 200 Hz.

### Frame by frame

Zimtohrli's distance is the plain average, over every 11.75 ms step and every
one of its 128 bands, of a local similarity measured over 94 ms; a short
problem barely moves a clip's score. `tools/zimtohrli-eval/frames.py` splits
each clip's distance into its steps (it reproduces pyohrli's distances to
3e-5). Over 64,616 steps (1,481 half-second blocks): 75% of the blocks are
better than A1; the hardest 1% of moments are 23% better; the hardest 0.1%,
all in the most difficult passage of "girl", are 4% worse. leaving out 11
near-silent blocks, 44 half-second blocks are more than 10% worse, 23 of them
in "Only Time", and 3 more than 25% worse (Only Time 0:00 and 0:18.7, Severance
0:01); none is more than 50% worse.

### What changed

| Entry | Stock | ZT1.1 | In plain words |
|---|---|---|---|
| ATH_DB | 0 | −7.9 dB | Hearing threshold in the model is 7.9 dB lower: quiet detail is kept as if played louder |
| DROP_T, DROP_S | 300, 0.375 | 285, 0.24 | Bands close to their noise limit keep a higher minimum signal-to-noise target: fewer bands drop out |
| MS_SBN, MS_SB, MS_XNT | 16, 200, 300 | 21, 245, 356 | M/S: the extra mid-channel margin now covers all bands up to 16 kHz (was up to 6.2 kHz); the shared M/S noise target is 0.56 dB looser |
| SPR_T1, SPR_T2 | 1.2, 1.2 | 1.62, 1.25 | Masking spreads less far from a loud band, mainly toward higher frequencies |
| SPR_LDT, SPR_HDT | 0.071, 22.5 | 0.119, 21.5 | ... less again below about 700 Hz, and higher bands mask lower ones less from about 8 kHz up (was 10 kHz) |
| SM_SNRMUL, SM_OFF, SM_DVTHR | 1.3, −850, 500 | 0.95, −831, 624 | The per-granule masking offset reacts less strongly to how dense or peaky each granule's spectrum is |
| SM_DMREF, SM_DMDIV, SM_DMSTART | 300, 16, 13 | 482, 26, 16 | The extra masking assumed in the top bands starts above 7.5 kHz (was 4.2 kHz) and depends less on the granule's offset |
| NT_K0..K7 | 0 | −25, −87, −17, +99, −130, −34, −4, +37 mb | Per-band noise targets (80 Hz … 16 kHz), in 1/100 dB; + allows more noise |
| Q0 | 0.0946 | 0.133 | Very small values are rounded to zero a little more often; the bits go elsewhere |
| TON_K | 0 | 0.046 | Bands with a peaky spectrum get a slightly lower noise target |
| PE_FLOOR | 0.1 | 0.096 | Pre-echo control in long blocks, marginally stricter |
| MNR_OFF | 0 | −245 mb | Calibration: -V62 keeps A1's bitrate (long blocks only) |

Kept at stock on purpose, although Zimtohrli would have liked to move them: the
pre-echo growth limit (PE_MUL, never weaker than stock), the short block
threshold and the short-block noise target (Zimtohrli rewards fewer and cheaper
short blocks, which risks pre-echo), and the 16 kHz bandwidth at -V62 (Zimtohrli
rewards content above 16 kHz strongly: the original lowpassed at 16 kHz already
scores about 28% of A1's distance on a typical clip, but whether that is audible
is for a listening test to decide).

### How it was fitted

Each candidate table was first re-calibrated to A1's total bitrate on the 27
fitting clips, then scored as the mean log ratio of its Zimtohrli distance to
A1's per clip (a geometric mean over clips), plus a penalty for every clip that
got worse and a small pull toward the stock values. A CMA-ES search ran 19
generations of 14 candidates over 28 entries; the final table is the mean of the
8 best candidates, rounded, then calibrated on all 40 clips. The 13 held-out
clips were never used in the search. Scripts: `tools/zimtohrli-eval`.

### Caveats

Zimtohrli is one metric with one listener model; ZT1.1 has not been listened
to. At this bitrate its MOS mapping saturates (4.83 → 4.85), so distances are
compared on a log scale. First ABX targets: "Only Time" 0:00 and 0:18,
"girl" 0:10–0:12, "Severance" 0:01, and the clips with the biggest gains
(speech, "Shinsho pool", "Jupiter", "Girl In The Fire").

## Zimtohrli-scored allocation search (E1)

ZT1.1 re-fitted the model's constants once, offline. E1 keeps the model and
lets Zimtohrli judge every granule while encoding. For each long granule the
encoder quantizes the spectrum 8 times, with the noise target shifted by −4,
−3, −2, −1, 0, +1, +2 and +3 dB. Each try is decoded by a small MP3 decoder
inside the encoder and scored against the input by a C port of Zimtohrli
(fixes-v1). The score covers every spectrogram cell the try can change,
about 0.4 s around the granule. The encoder keeps the try with the lowest

    J = Zimtohrli loss of the try / running Zimtohrli distance of the file + mu x bits

`mu` is calibrated so that `-V61` keeps A1's `-V61` bitrate on the 40 clips:
0.44 for `-E1`, 0.39 for `-E1Z`. The granules after the current
one are not coded yet, so their error is taken as zero. That makes E1 a
greedy, single-pass search ("naive E1").

* `-E1` runs E1 on the stock Helix model: A1 + E1.
* `-E1Z` runs E1 on the ZT1.1 model, with the per-band error map (below).
  `HMP3_E1_BANDS=0` gives `-E1Z` without the map, byte-identical to the
  previous `-E1Z`.
* `HMP3_E1=1` does the same as a switch, with the model chosen by `HMP3_ZT`.
  `HMP3_E1STATS=1` prints a summary. The other settings are listed in `-h`.
* MPEG-1 VBR only (32, 44.1 and 48 kHz; stereo, joint stereo and mono). The
  stream is standard MP3; nothing changes on the decoder side.
* Speed, per second of audio on one core with AVX2: `-E1` about 0.65 s and
  `-E1Z` about 0.76 s, against 0.007 s for A1. Without AVX2 about 40% more.
  Both code paths give identical files.
* The encoder holds 10 frames of lookahead internally. Files are not
  affected; gapless information and timing are unchanged.

Checks behind it:

* E1's decoder matches ffmpeg's decode of the same file to −123 dB.
* The Zimtohrli port is within 0.03% of pyohrli on a full clip.
* With only the stock try allowed, E1 writes exactly A1's audio frames.

### Safeguards

Zimtohrli is one metric, and it has blind spots a search could exploit. E1
does not touch the following:

| Risk | Safeguard |
|---|---|
| Weaker pre-echo control | Block switching (attack detector, short-block threshold) and the model's pre-echo limit run before E1, and E1 never changes them |
| Fewer bits for transients | Short-block granules are not searched and keep the model's allocation. Start and stop granules, the long granule after a stop, and long granules next to an attack above half the short-block threshold can only get offsets ≤ 0, that is as many bits or more |
| Bits spent above 16 kHz | Offsets apply only to scalefactor bands that start below 16 kHz. The bands above keep the model's noise target, and the bandwidth is unchanged |
| Spectral holes | A try with fewer bits than the stock try is refused if it empties any band below 16 kHz that the stock try codes |
| Many small gains bought with a few bad moments | A try with fewer bits than the stock try is refused if its local Zimtohrli loss is above 1.25 times the stock try's. The noise target never rises more than 3 dB in a granule |
| Stereo image | The M/S decision is made before E1 and kept. Both channels get the same offset |

Checked on the 40 clips at -V61, against A1:

* Short-block granules got exactly A1's bits.
* Start, stop and after-stop granules got 4–6% more bits, and their local
  Zimtohrli distance fell by 12–14%.
* Noise above 16 kHz is unchanged.
* Below 16 kHz the average noise-to-signal ratio of no band moved by more
  than 0.24 dB: slightly more noise below 2.5 kHz, slightly less from 5 to
  12.5 kHz.
* Spectral holes rose a little from 2.5 to 10 kHz, for example from 1.83% to
  2.07% of cells at 6.3–8 kHz. A hole here is a time–frequency cell decoded
  more than 10 dB below the original.

### Results at -V61 on the 40 clips (decoded with ffmpeg, Zimtohrli per channel, full DTW)

| Encoder | kb/s | Zimtohrli distance, geometric mean | Clips better than A1 | Worst / best clip | A1 bitrate for the same distance | Bitrate saved at equal Zimtohrli |
|---|---|---|---|---|---|---|
| A1 | 137.5 | 6.60e-4 | | | | |
| ZT1.1 | 137.5 | 5.81e-4 (−11.9%) | 35 of 40 | +7.7% / −37.9% | 146.1 kb/s | 5.9% |
| E1 (`-E1`, A1 + E1) | 137.4 | 5.32e-4 (−19.4%) | 37 of 40 | +6.2% / −44.0% | 152.3 kb/s | 9.8% |
| E1 on ZT1.1 without the map (previous `-E1Z`) | 137.5 | 4.81e-4 (−27.1%) | 37 of 40 | +9.5% / −60.8% | 159.6 kb/s | 13.9% |
| E1 on ZT1.1 with the per-band error map (`-E1Z`) | 137.5 | 4.60e-4 (−30.3%) | 39 of 40 | +0.6% / −61.3% | 163.3 kb/s | 15.8% |

The A1 bitrate for the same distance is read off A1's own curve (−V56 …
−V92, interpolated on a log–log scale). E1 was not fitted on these clips; only
`mu` was calibrated, as one number for all 40. On the 13 clips that were held
out of the ZT1 fit, E1 saves 10.5%, E1 on ZT1.1 15.9% without the map and
17.7% with it.

E1 also moves bits between files, as any quality-targeted VBR does. Speech and
sparse clips get up to 10% more bits than with A1, for 28–44% lower distance.
Dense clips get up to 8% fewer. The three clips that end up worse than A1 are
three of those: "9-Have-big-expensive-car" (+6.2%, 6.7% fewer bits), "Can't
Wait Until Tonight" (+4.3%, 8.2% fewer) and "Robots" (+1.2%, 6.5% fewer).

### Frame by frame (1,466 half-second blocks, 15 near-silent ones left out)

| | Median block vs A1 | Blocks >10% worse | >25% worse | >50% worse | Hardest 1% of A1's blocks | Worst 0.1% of steps | Worst step |
|---|---|---|---|---|---|---|---|
| A1 | | | | | | 4.27e-3 | 5.89e-3 |
| ZT1.1 | 0.94 | 36 | 6 | 0 | 22% better | 4.20e-3 | 6.14e-3 |
| E1 | 0.86 | 28 | 3 | 0 | 39% better | 2.87e-3 | 4.25e-3 |
| E1 on ZT1.1, no map | 0.81 | 46 | 1 | 0 | 52% better | 2.67e-3 | 4.10e-3 |
| `-E1Z` (with the map) | 0.77 | 7 | 0 | 0 | 52% better | 2.67e-3 | 4.06e-3 |

E1 mostly improves the worst moments: its worst 0.1% of 11.75 ms steps score
33% better than A1's. Its three blocks more than 25% worse are in "Can't Wait
Until Tonight" (0:08.6 and 0:28.3, 1.28 and 1.26 times A1's distance) and
"Waiting" (0:02.5, 1.25 times).

### Per-band error map (in `-E1Z`)

The 8 tries shift every band below 16 kHz by the same amount. The map lets
bands differ. Every scored try also keeps its Zimtohrli loss per frequency
channel and its bits per scalefactor band (Huffman bits in the tables the
allocator chose, plus the band's scalefactor length). The 128 channels are
mapped onto the bands by centre frequency. Each band then picks, among the
8 tries, the offset with the lowest band loss / running distance + `mu` ×
band bits. Those per-band offsets make a 9th try, which is quantized and
scored exactly like the others and coded only if its J is the lowest of all.

* The safeguards carry over band by band. A transient granule's tries only
  have offsets ≤ 0, so its mixed try has too. Bands at or above 16 kHz keep
  offset 0. As soon as one band has a positive offset, the mixed try counts
  as a try with fewer bits, so the hole and 1.25× local-loss guards apply.
* Cost: one more try, 11% slower than the previous `-E1Z` (0.76 against
  0.69 s per second of audio, measured on 4 clips).
* The mixed try was coded in 42% of the searched granules over the 40 clips
  (23,639 of 56,791).
* Against the previous `-E1Z` at the same bitrate, the distance is 4.4% lower
  (better on all 40 clips, by 0.7% to 8.1%). At equal Zimtohrli that is about
  2% fewer bits: 1.7% read off the previous `-E1Z`'s own curve, 2.2% read off
  A1's.
* Where the noise moved, against the previous `-E1Z`: 0.1–0.24 dB less below
  400 Hz and 0.05–0.14 dB less from 0.8 to 4 kHz, 0.06–0.19 dB more from 4 to
  16 kHz. Nothing changed above 16 kHz. Spectral holes stayed within ±0.1
  points, except 13.45% → 13.89% of cells at 14–16 kHz.
* Short-block granules still get exactly the model's bits (ZT1.1's here).
  Start, stop and after-stop granules get 3–6% more bits than ZT1.1, and
  score 13% better locally.

### Caveats

* Zimtohrli is the only judge, and E1 has not been listened to. The per-band
  map follows Zimtohrli band by band, which nobody has checked against ears
  either. ABX targets:
  the three blocks above, "9-Have-big-expensive-car" 0:00–0:03, and the
  speech clips, which gain the most.
* `mu` is calibrated for -V61 only. At other -V settings the search is the
  same, but the bitrate will not match A1's.
* Greedy and single-pass: each granule is chosen as if the following ones had
  no error. A second pass or a lookahead over the next granules (E2) should do
  better, at a further cost in speed.
* MPEG-1 VBR only; CBR, MPEG-2/2.5 and dual channel are unchanged.
