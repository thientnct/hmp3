/* ***** BEGIN LICENSE BLOCK *****  
 *   
 * Portions Copyright (c) 1995-2005 RealNetworks, Inc. All Rights Reserved.  
 * Portions Copyright (c) 2026 Igor (https://github.com/IgorCv2). All Rights Reserved.  
 *       
 * The contents of this file, and the files included with this file, 
 * are subject to the current version of the RealNetworks Public 
 * Source License (the "RPSL") available at 
 * http://www.helixcommunity.org/content/rpsl unless you have licensed 
 * the file under the current version of the RealNetworks Community 
 * Source License (the "RCSL") available at 
 * http://www.helixcommunity.org/content/rcsl, in which case the RCSL 
 * will apply. You may also obtain the license terms directly from 
 * RealNetworks.  You may not use this file except in compliance with 
 * the RPSL or, if you have a valid RCSL with RealNetworks applicable 
 * to this file, the RCSL.  Please see the applicable RPSL or RCSL for 
 * the rights, obligations and limitations governing use of the 
 * contents of the file. 
 *   
 * This file is part of the Helix DNA Technology. RealNetworks is the 
 * developer of the Original Code and owns the copyrights in the 
 * portions it created. 
 *   
 * This file, and the files included with this file, is distributed 
 * and made available on an 'AS IS' basis, WITHOUT WARRANTY OF ANY 
 * KIND, EITHER EXPRESS OR IMPLIED, AND REALNETWORKS HEREBY DISCLAIMS 
 * ALL SUCH WARRANTIES, INCLUDING WITHOUT LIMITATION, ANY WARRANTIES 
 * OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE, QUIET 
 * ENJOYMENT OR NON-INFRINGEMENT. 
 *  
 * Technology Compatibility Kit Test Suite(s) Location:  
 *    http://www.helixcommunity.org/content/tck  
 *  
 * Contributor(s):  
 *   Igor (https://github.com/IgorCv2), for the Ultra MP3 Encoder.
 *   Changes to this file:
 *     2026-10-31  created: interfaces of the in-encoder decoder, resampler
 *                 and Zimtohrli port
 *     2026-11-06  per-band error map in -E1Z
 *     2026-11-25  license and change notices
 *   
 * ***** END LICENSE BLOCK ***** */  

/*
 * e1.h - E1: per-granule allocation search scored by Zimtohrli.
 *
 * E1 keeps a small MP3 decoder inside the encoder. For every long granule it
 * quantizes the spectrum a few times with the noise target shifted by
 * different amounts, decodes each try, scores it with Zimtohrli against the
 * input over the window that try can affect, and keeps the one with the
 * lowest  Zimtohrli loss / running clip distance + mu * bits.
 *
 * Only MPEG-1 VBR (joint stereo, stereo, mono) uses it; enabled with
 * HMP3_E1=1 (see e1.c for the other HMP3_E1_* settings).
 */
#ifndef E1_H_
#define E1_H_

#include "l3e.h"

#ifdef __cplusplus
extern "C" {
#endif

/*----------------------- Zimtohrli port (e1zim.c) ----------------------*/
#define E1Z_NCH    128          /* rotator channels */
#define E1Z_STEP   564          /* samples per spectrogram step at 48 kHz */
#define E1Z_MAXWIN 72           /* steps a local NSIM call can span */

typedef struct
{
    float rot[2][E1Z_NCH];      /* phasor re, im */
    float accu[6][E1Z_NCH];
    float cur[E1Z_NCH];
    float nxt[E1Z_NCH];
    float fir[64];              /* last 32 input samples, stored twice */
    int firw;
    int nfill;
    int dix;
    float res0, res1;           /* resonator */
    long long nsteps;
} E1ZAna;

void e1z_init ( void );
void e1z_ana_init ( E1ZAna * a );
int e1z_ana_push ( E1ZAna * a, const float *x, int n, float *steps );
int e1z_fir_push ( E1ZAna * a, const float *x, int n, float *sig );
void e1z_res_tail ( E1ZAna * a, int n, float *sig );
int e1z_rot_push ( E1ZAna * a, const float *sig, int m, float *steps );
int e1z_ana_flush ( E1ZAna * a, float *steps );
double e1z_nsim_local ( const float *ref, const float *dis, int t_first,
                        int t0, int t1, double *cell_sum_out,
                        double *chan_sum_out );

/*----------------------- decoder pieces (e1dec.c) ----------------------*/
typedef struct
{
    float ov[32][18];           /* second half of the last IMDCT */
    float v[1024];              /* synthesis V ring */
    int voff;
} E1DecCh;

void e1d_init ( void );
void e1d_ch_init ( E1DecCh * d );
/* X: long: 576 lines; short: [3][192] window-major (encoder/xr layout) */
void e1d_granule ( E1DecCh * d, const float *X, int block_type, int nsb,
                   float out[576] );
/* polyphase synthesis of one slot of 32 subband samples -> 32 PCM */
void e1d_synth_slot ( E1DecCh * d, const float sb[32], float pcm[32] );
/* dequantize one channel; out in xr layout (short: [3][192]) */
void e1d_dequant ( const int ix[576], const unsigned char signx[576],
                   const GR * gr, const SCALEFACT * sf, int sr_index,
                   float out[576] );

typedef struct
{
    int up, down, half, ntap;
    const float *H;             /* [up][ntap] */
    float ring[64];             /* last 32 inputs, stored twice */
    int rw;
    long long nin, nout;          /* 64-bit: nout * down overflows 32 bits */
} E1Rs;

/* returns 0 if up/down not supported */
int e1rs_init ( E1Rs * r, int in_rate, int out_rate );
/* out must hold n * up / down + 2 samples; returns outputs written */
int e1rs_push ( E1Rs * r, const float *x, int n, float *out );

/*----------------------- controller (e1.c) -----------------------------*/
typedef struct E1 E1;

/* command line: on = 1 enables E1 like HMP3_E1=1 */
void e1_cli ( int on );

/* NULL if E1 is off (no -E1, HMP3_E1 unset/0) or the format is not
   supported; model = 1 if the Zimtohrli-tuned (ZT1.1) table is in use */
E1 *e1_create ( int nchan, int samprate, int sr_index, int nsb_limit,
                int filter_select, float dc_alpha, int short_block_threshold,
                int model );
void e1_free ( E1 * e );
int e1_fifo_frames ( const E1 * e );    /* added encoder delay in frames */
/* pushes one frame of the encoder's float PCM (interleaved) into the
   lookahead; returns the frame to encode now, NULL while it fills */
const float *e1_input ( E1 * e, const float *pcm );

/* per granule; X = xr of the channels before allocation (L/R);
   att_* = attack measure of this granule and of the next one */
void e1_granule_begin ( E1 * e, const float X[2][576], const GR gr[2],
                        int att_cur, int att_next );
/* candidate noise target offsets (mb); *hfband = bands they apply to */
int e1_candidates ( E1 * e, int *offsets, int max, int *hfband );
/* score try k (bits counted from gr/sf); returns J, lower is better */
double e1_score ( E1 * e, int k, const int ix[2][576],
                  const unsigned char signx[2][576], const GR gr[2],
                  const SCALEFACT sf[2], int ms );
/* per-band error map: after the uniform tries, the per-band offsets of one
   more try (index returned; quantize with offsets[] and score it), or -1 */
int e1_mix ( E1 * e, int offsets[22] );
int e1_choice ( E1 * e );       /* after scoring every try */
/* Zimtohrli channel centre frequency, Hz (e1zim.c) */
double e1z_channel_hz ( int c );
/* Huffman bits of a long granule per scalefactor band (l3pack.c) */
void L3_huff_band_bits ( const GR * gr_data, const int ix[576],
                         const int bounds[23], int band_bits[22] );
const int *e1d_sfb_long ( int sr_index );
/* the coded granule (the chosen try, or the only one) */
void e1_granule_commit ( E1 * e, const int ix[2][576],
                         const unsigned char signx[2][576], const GR gr[2],
                         const SCALEFACT sf[2], int ms );
void e1_print_stats ( E1 * e, void *file );

#ifdef __cplusplus
}
#endif
#endif
