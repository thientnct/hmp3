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
 *     2026-10-31  created: Zimtohrli-scored allocation search with
 *                 safeguards (-E1, -E1Z)
 *     2026-11-06  per-band error map in -E1Z
 *     2026-11-25  license and change notices
 *   
 * ***** END LICENSE BLOCK ***** */  

/*
 * e1.c - E1 search controller.
 *
 * Timeline (per channel):
 *   n      input sample index (encoder input, 0 = first sample)
 *   n_dec  decoder output index; granule g decodes to n_dec in [576g, 576g+576)
 *   n_dec = n + E1_D   (encoder + decoder delay; measured by decoding the
 *                       unquantized spectrum against the input: 2209)
 *
 * The distorted signal Zimtohrli sees is z[n] = xbl[n] + e[n + D], where
 * xbl is the encoder's (DC filtered) input passed through the analysis and
 * synthesis filterbanks with the subbands above the coded bandwidth removed,
 * and e is the decoded quantization error (decoder applied to
 * dequantized - unquantized spectrum). Since the decoder is linear this is
 * the decoded MP3, and it lets a try for granule g be scored before the
 * following granules exist: their error is taken as zero.
 *
 * A try changes z on [576g - D, 576g - D + 1632) (two IMDCT halves plus the
 * synthesis filter memory). Its score is the Zimtohrli loss sum(1 - nsim)
 * over every spectrogram cell those samples can reach, both channels:
 * the steps the changed samples fall in, E1_KD steps of filter ring-down,
 * and the 14 steps after them that NSIM windows look back from.
 *
 * Choice per granule: J = loss / dbar + mu * bits, dbar = running mean loss
 * per cell of the clip so far (so mu is a relative, scale-free weight; the
 * clip-level optimum for a geometric-mean distance), bits = Huffman bits as
 * counted by the allocator + scalefactor bits.
 *
 * Per-band error map (part of -E1Z; HMP3_E1_BANDS=0/1 to change): every
 * scored try also keeps its Zimtohrli loss per channel, summed over the
 * cells it can change, and its bits per scalefactor band (the Huffman
 * tables the allocator chose, plus the band's scalefactor length). With the
 * channels mapped onto the bands below 16 kHz, each band picks the offset
 * whose band loss / dbar + mu x band bits was lowest among the uniform
 * tries. Those per-band offsets make one more try, quantized and scored
 * exactly like the others; it is coded only if its J is the lowest. All
 * safeguards hold band by band (a transient granule's tries, so also the
 * mix, only have offsets <= 0; bands at or above 16 kHz keep offset 0; the
 * mix counts as a try with fewer bits, for the two guards below, as soon as
 * one band has a positive offset).
 *
 * Safeguards: block types and the M/S decision are made before E1 and kept;
 * short granules are not searched; start, stop, the long granule after a
 * stop, and long granules next to an attack only get offsets <= 0 (as many
 * or more bits); offsets are not applied at or above 16 kHz; the largest
 * offset is +3 dB; a try with fewer bits than the stock try is refused if it
 * empties a band below 16 kHz that the stock try codes, or if its local
 * Zimtohrli loss exceeds HMP3_E1_GUARD x the stock try's.
 *
 * Settings (command line -E1 / -E1Z, or environment):
 *   HMP3_E1=1          enable (model as selected by HMP3_ZT)
 *   HMP3_E1_MU=x       weight of one bit against the normalized loss;
 *                      default 0.44 (-E1) / 0.39 (-E1Z, with the per-band
 *                      map) / 0.40 (ZT1.1 model without the map), where
 *                      -V61 keeps A1's -V61 bitrate on the 40 test clips
 *   HMP3_E1_BANDS=0/1  per-band error map try (default: on with the ZT1.1
 *                      model, i.e. -E1Z; off with the stock model, -E1)
 *   HMP3_E1_CAND=list  noise target offsets in mb, e.g. -400,-200,0,200
 *   HMP3_E1_GUARD=x    a try with fewer bits may lose at most this factor
 *                      of the stock try's local Zimtohrli loss (1.25)
 *   HMP3_E1_ATT=x      attack measure, as a fraction of the short block
 *                      threshold, from which a long granule counts as
 *                      transient (0.5)
 *   HMP3_E1_KD=n       ring-down steps scored after the changed samples (2)
 *   HMP3_E1STATS=1     print statistics at the end
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "e1.h"

void window ( const float vbuf[] );     /* sbt.c */
void fidct_L3 ( float c[] );
int fidct_init ( void );
const int *e1d_sfb_long ( int sr_index );

#define RING      32768         /* xbl ring (samples), power of 2 */
#define SRING     256           /* step rings, power of 2 */
#define ERRLEN    1728          /* decoded error span of one try: 3 granules */
#define MAXCAND   16
#define E1_D      2209          /* n_dec - n: encoder + decoder delay (measured) */
#define E1_DAS    481           /* analysis + synthesis filterbank delay */
#define E1_MU_A1  0.44          /* default bit weight, A1 model */
#define E1_MU_ZT  0.40          /* default bit weight, ZT1.1 model */
#define E1ZB_MU   0.39          /* default bit weight, ZT1.1 model with the
                                   per-band error map (-E1Z) */

struct E1
{
    int nch, sr, sr_index, nsb, hfband;
    int D, Das, kd;
    float in_scale;             /* encoder pcm -> [-1, 1] */
    float x_scale;              /* xr -> dequantized scale */
    int ncand_all, cand_all[MAXCAND];
    double mu, guard, attfrac;
    int sbt;
    int trace;
    long long ntrunc;
    /* fifo of input frames */
    int fifo_frames, fifo_count, fifo_head;
    float *fifo;
    /* input side */
    long long nin;
    int dc_on;
    float dc_alpha, dc_d[2];
    float rb[2][544];
    E1DecCh as[2];
    float *xbl[2];
    long long nas;
    float slot[2][32];
    int nslot;
    E1Rs rsx[2];
    E1ZAna zx[2];
    float *ref[2];              /* [SRING][128] */
    long long nref;
    /* committed decode side */
    long long g;
    E1DecCh dec[2];
    E1Rs rsz[2];
    E1ZAna zz[2];
    float *dis[2];
    long long ndis, nfin;
    double csum, ccount;
    /* granule */
    float X[2][576];
    float sigb[2][ERRLEN * 4 + 8192];   /* base filtered samples */
    int mbase, L, nskip;
    int bt, prot;
    int ncand, cand[MAXCAND], scored[MAXCAND];
    double J[MAXCAND], Dl[MAXCAND];
    int bits[MAXCAND];
    unsigned int act[MAXCAND][2];
    int best;
    /* per-band error map (-E1B): loss per Zimtohrli channel and bits per
       scalefactor band of every scored try, both audio channels summed */
    int bands;                  /* 1 = build the mixed try */
    int chan_band[E1Z_NCH];     /* scalefactor band of each channel, -1 none */
    double lc[MAXCAND][E1Z_NCH];
    int bb[MAXCAND][22];
    int pos[MAXCAND];           /* try lowers the noise target nowhere: has an offset > 0 */
    int kmix;                   /* index of the mixed try, -1 none */
    int mixoff[22];
    /* debug dumps (HMP3_E1_DUMP=prefix) */
    FILE *fy0, *fyq, *fz, *fxf;
    E1DecCh dec0[2], decq[2];
    double sc_num, sc_den;
    /* stats */
    long long ngr, nsearch, nprot, nguard, nhole;
    long long nmix_built, nmix_chosen, nmix_same;
    long long hist[MAXCAND];
    double bits_sum, bits0_sum;
};

static void base_prepare(E1 *e);
static void sf_band_bits(const GR *gr, const SCALEFACT *sf, int hb[22]);

static int env_int(const char *n, int d)
{
    const char *s = getenv(n);
    return (s && *s) ? atoi(s) : d;
}

static double env_dbl(const char *n, double d)
{
    const char *s = getenv(n);
    return (s && *s) ? atof(s) : d;
}

/*------------------------------------------------------------------*/
static void ref_push(E1 *e, int ch, const float *x, int n)
{
    float x48[1152 * 2 + 64];
    float st[8 * E1Z_NCH];
    int m, ns, i;
    m = e1rs_push(&e->rsx[ch], x, n, x48);
    ns = e1z_ana_push(&e->zx[ch], x48, m, st);
    for (i = 0; i < ns; i++)
        memcpy(e->ref[ch] + (size_t) ((e->nref + i) & (SRING - 1)) * E1Z_NCH,
               st + i * E1Z_NCH, sizeof(float) * E1Z_NCH);
    if (ch == e->nch - 1)
        e->nref += ns;
}

static void as_slot(E1 *e)
{
    int ch, k;
    for (ch = 0; ch < e->nch; ch++) {
        float tmp[32 * 18], sb[32], pcm[32];
        float *rb = e->rb[ch];
        memmove(rb + 32, rb, 512 * sizeof(float));
        for (k = 0; k < 32; k++)
            rb[31 - k] = e->slot[ch][k];
        window(rb);
        fidct_L3(tmp);
        for (k = 0; k < 32; k++)
            sb[k] = (k < e->nsb) ? tmp[18 * k] : 0.0f;
        e1d_synth_slot(&e->as[ch], sb, pcm);
        for (k = 0; k < 32; k++)
            e->xbl[ch][(e->nas + k) & (RING - 1)] = pcm[k] * e->in_scale;
    }
    e->nas += 32;
}

static void input_frame(E1 *e, const float *pcm)
{
    int ch, i;
    float xs[2][1152];
    for (i = 0; i < 1152; i++) {
        for (ch = 0; ch < e->nch; ch++) {
            float v = pcm[i * e->nch + ch];
            xs[ch][i] = v * e->in_scale;
            if (e->dc_on) {
                float t = v - e->dc_d[ch];
                e->dc_d[ch] = e->dc_d[ch] + e->dc_alpha * t;
                v = t;
            }
            e->slot[ch][e->nslot] = v;
            if (e->fxf) {
                float o = v * e->in_scale;
                fwrite(&o, 4, 1, e->fxf);
            }
        }
        if (++e->nslot == 32) {
            as_slot(e);
            e->nslot = 0;
        }
    }
    for (ch = 0; ch < e->nch; ch++)
        ref_push(e, ch, xs[ch], 1152);
    e->nin += 1152;
}

/*------------------------------------------------------------------*/
static int e1_cli_on;

void e1_cli(int on)
{
    e1_cli_on = on;
}

E1 *e1_create(int nchan, int samprate, int sr_index, int nsb_limit,
              int filter_select, float dc_alpha, int short_block_threshold,
              int model)
{
    E1 *e;
    int ch, i;
    const char *cs;
    if (!e1_cli_on && !env_int("HMP3_E1", 0))
        return NULL;
    if (nchan < 1 || nchan > 2 || sr_index < 0 || sr_index > 2)
        return NULL;
    e = (E1 *) calloc(1, sizeof(E1));
    if (!e)
        return NULL;
    e->nch = nchan;
    e->sr = samprate;
    e->sr_index = sr_index;
    e->nsb = nsb_limit;
    e->D = env_int("HMP3_E1_D", E1_D);
    e->Das = E1_DAS;
    e->kd = env_int("HMP3_E1_KD", 2);
    e->in_scale = 1.0f / 32768.0f;
    e->x_scale = (float) env_dbl("HMP3_E1_XSCALE", 1.0 / 32768.0);
    /* bit weight: calibrated so that -V61 keeps A1's -V61 bitrate on the
       40 test clips, separately for the stock (A1) and the ZT1.1 model */
    /* the per-band error map is part of -E1Z (ZT1.1 model); HMP3_E1_BANDS=0
       gives E1Z without it, =1 adds it to the stock model */
    e->bands = env_int("HMP3_E1_BANDS", model ? 1 : 0);
    /* the stock model with the map (HMP3_ZT=0 HMP3_E1_BANDS=1) has no
       switch and keeps -E1's weight, not calibrated */
    e->mu = env_dbl("HMP3_E1_MU", model ? (e->bands ? E1ZB_MU : E1_MU_ZT) : E1_MU_A1);
    e->guard = env_dbl("HMP3_E1_GUARD", 1.25);
    e->attfrac = env_dbl("HMP3_E1_ATT", 0.5);
    e->sbt = short_block_threshold;
    e->trace = env_int("HMP3_E1_TRACE", 0);
    e->dc_on = (filter_select == 1);
    e->dc_alpha = dc_alpha;
    /* bands whose lower edge is below 16 kHz */
    {
        const int *t = e1d_sfb_long(sr_index);
        e->hfband = 0;
        for (i = 0; i < 22; i++)
            if (t[i] * (samprate * 0.5) / 576.0 < 16000.0)
                e->hfband = i + 1;
    }
    /* per-band map: Zimtohrli channel -> scalefactor band below hfband */
    {
        const int *t = e1d_sfb_long(sr_index);
        int c, b;
        for (c = 0; c < E1Z_NCH; c++) {
            double line = e1z_channel_hz(c) / (samprate * 0.5) * 576.0;
            e->chan_band[c] = -1;
            for (b = 0; b < e->hfband; b++)
                if (line >= t[b] && line < t[b + 1])
                    e->chan_band[c] = b;
        }
    }
    /* candidates */
    cs = getenv("HMP3_E1_CAND");
    if (!cs || !*cs)
        cs = "-400,-300,-200,-100,0,100,200,300";
    e->ncand_all = 0;
    while (*cs && e->ncand_all < MAXCAND) {
        char *end;
        long v = strtol(cs, &end, 10);
        if (end == cs)
            break;
        e->cand_all[e->ncand_all++] = (int) v;
        cs = (*end == ',') ? end + 1 : end;
    }
    if (e->ncand_all == 0) {
        e->cand_all[0] = 0;
        e->ncand_all = 1;
    }

    e1z_init();
    e1d_init();
    fidct_init();
    for (ch = 0; ch < nchan; ch++) {
        e->xbl[ch] = (float *) calloc(RING, sizeof(float));
        e->ref[ch] = (float *) calloc((size_t) SRING * E1Z_NCH, sizeof(float));
        e->dis[ch] = (float *) calloc((size_t) SRING * E1Z_NCH, sizeof(float));
        if (!e->xbl[ch] || !e->ref[ch] || !e->dis[ch]) {
            e1_free(e);
            return NULL;
        }
        e1d_ch_init(&e->as[ch]);
        e1d_ch_init(&e->dec[ch]);
        if (!e1rs_init(&e->rsx[ch], samprate, 48000) || !e1rs_init(&e->rsz[ch], samprate, 48000)) {
            e1_free(e);
            return NULL;
        }
        e1z_ana_init(&e->zx[ch]);
        e1z_ana_init(&e->zz[ch]);
    }
    /* lookahead the scoring needs, in input samples past the start of the
       granule being coded: error span, ring-down, 14 steps of NSIM windows,
       resampler and FIR edges */
    {
        double r = samprate / 48000.0;
        double need = ERRLEN - e->D + (e->kd + 16) * E1Z_STEP * r + 64 + e->Das;
        e->fifo_frames = (int) ceil(need / 1152.0) + 1;
        if (e->fifo_frames < 1)
            e->fifo_frames = 1;
    }
    e->fifo = (float *) calloc((size_t) (e->fifo_frames + 1) * 1152 * nchan, sizeof(float));
    if (!e->fifo) {
        e1_free(e);
        return NULL;
    }
    /* debug: HMP3_E1_DUMP=prefix writes the decode of the unquantized
       spectrum (.y0), of the coded one (.yq), both in decoder time, and the
       band-limited (.z) and DC-filtered (.xf) input, as float32 */
    cs = getenv("HMP3_E1_DUMP");
    if (cs && *cs) {
        char fn[1024];
        sprintf(fn, "%.900s.y0.f32", cs);
        e->fy0 = fopen(fn, "wb");
        sprintf(fn, "%.900s.yq.f32", cs);
        e->fyq = fopen(fn, "wb");
        sprintf(fn, "%.900s.z.f32", cs);
        e->fz = fopen(fn, "wb");
        sprintf(fn, "%.900s.xf.f32", cs);
        e->fxf = fopen(fn, "wb");
        if (!e->fy0 || !e->fyq || !e->fz || !e->fxf) {
            if (e->fy0) fclose(e->fy0);
            if (e->fyq) fclose(e->fyq);
            if (e->fz) fclose(e->fz);
            if (e->fxf) fclose(e->fxf);
            e->fy0 = e->fyq = e->fz = e->fxf = NULL;
        }
        for (ch = 0; ch < nchan; ch++) {
            e1d_ch_init(&e->dec0[ch]);
            e1d_ch_init(&e->decq[ch]);
        }
    }
    return e;
}

void e1_free(E1 *e)
{
    int ch;
    if (!e)
        return;
    for (ch = 0; ch < 2; ch++) {
        free(e->xbl[ch]);
        free(e->ref[ch]);
        free(e->dis[ch]);
    }
    free(e->fifo);
    if (e->fy0) {
        fclose(e->fy0);
        fclose(e->fyq);
        fclose(e->fz);
        fclose(e->fxf);
        fprintf(stderr, "\n E1 dump: xr / dequantized scale %.9g\n",
                e->sc_den > 0 ? e->sc_num / e->sc_den : 0.0);
    }
    free(e);
}

int e1_fifo_frames(const E1 *e)
{
    return e->fifo_frames;
}

/* push one frame of encoder input; returns the frame to encode now, or
   NULL while the lookahead fills */
const float *e1_input(E1 *e, const float *pcm)
{
    const int fs = 1152 * e->nch;
    const int nslots = e->fifo_frames + 1;
    int w = (e->fifo_head + e->fifo_count) % nslots;
    memcpy(e->fifo + (size_t) w * fs, pcm, sizeof(float) * fs);
    input_frame(e, pcm);
    if (e->fifo_count < e->fifo_frames) {
        e->fifo_count++;
        return NULL;
    }
    {
        const float *out = e->fifo + (size_t) e->fifo_head * fs;
        e->fifo_head = (e->fifo_head + 1) % nslots;
        return out;
    }
}

/*------------------------------------------------------------------*/
static void spectrum_dq(E1 *e, const int ix[2][576], const unsigned char signx[2][576],
                        const GR gr[2], const SCALEFACT sf[2], int ms, float out[2][576])
{
    int ch, i;
    for (ch = 0; ch < e->nch; ch++)
        e1d_dequant(ix[ch], signx[ch], &gr[ch], &sf[ch], e->sr_index, out[ch]);
    if (ms && e->nch == 2) {
        const float r = 0.70710678118654752f;
        for (i = 0; i < 576; i++) {
            float m = out[0][i], s = out[1][i];
            out[0][i] = (m + s) * r;
            out[1][i] = (m - s) * r;
        }
    }
}

static float xbl_at(E1 *e, int ch, long long n)
{
    long long j = n + e->Das;
    if (n < 0 || j >= e->nas)
        return 0.0f;
    return e->xbl[ch][j & (RING - 1)];
}

/* NSIM loss over cells [t0, t1] of channel ch; the distorted steps are the
   committed ring below ndis, nw new steps from ndis on, and the reference
   above that */
static double loss_cells(E1 *e, int ch, const float *newst, int nw, long long t0, long long t1,
                         double *chan_sum)
{
    static float A[E1Z_MAXWIN * E1Z_NCH], B[E1Z_MAXWIN * E1Z_NCH];
    long long tf = t0 - 14, t;
    if (tf < 0)
        tf = 0;
    if (t1 > e->nref - 1) {
        t1 = e->nref - 1;
        if (newst)
            e->ntrunc++;
    }
    if (t1 < t0)
        return 0.0;
    if (t1 - tf + 1 > E1Z_MAXWIN)
        t1 = tf + E1Z_MAXWIN - 1;
    for (t = tf; t <= t1; t++) {
        const float *r = e->ref[ch] + (size_t) (t & (SRING - 1)) * E1Z_NCH;
        const float *d;
        if (t < e->ndis)
            d = e->dis[ch] + (size_t) (t & (SRING - 1)) * E1Z_NCH;
        else if (t < e->ndis + nw)
            d = newst + (size_t) (t - e->ndis) * E1Z_NCH;
        else
            d = r;
        memcpy(A + (t - tf) * E1Z_NCH, r, sizeof(float) * E1Z_NCH);
        memcpy(B + (t - tf) * E1Z_NCH, d, sizeof(float) * E1Z_NCH);
    }
    return e1z_nsim_local(A, B, (int) tf, (int) t0, (int) t1, NULL, chan_sum);
}

static void finalize_cells(E1 *e)
{
    int ch;
    long long t0 = e->nfin, t1 = e->ndis - 1;
    if (t1 > e->nref - 1)
        t1 = e->nref - 1;
    while (t0 <= t1) {
        long long tb = t0 + 40 < t1 ? t0 + 40 : t1;
        for (ch = 0; ch < e->nch; ch++)
            e->csum += loss_cells(e, ch, NULL, 0, t0, tb, NULL);
        e->ccount += (double) (tb - t0 + 1) * E1Z_NCH * e->nch;
        t0 = tb + 1;
    }
    e->nfin = t0;
}

static double dbar(const E1 *e)
{
    const double prior = 6.5e-4, np = 2.0 * 85 * E1Z_NCH * 2;
    return (e->csum + prior * np) / (e->ccount + np);
}

/*------------------------------------------------------------------*/
void e1_granule_begin(E1 *e, const float X[2][576], const GR gr[2],
                      int att_cur, int att_next)
{
    int ch, k;
    for (ch = 0; ch < e->nch; ch++)
        memcpy(e->X[ch], X[ch], sizeof(float) * 576);
    e->bt = gr[0].block_type;
    /* transient protection: short/start/stop granules, the long granule
       after a stop, and long granules next to an attack that stayed below
       the short block threshold */
    e->prot = (gr[0].block_type != 0) || (gr[0].block_type_prev != 0)
        || (att_cur > e->attfrac * e->sbt) || (att_next > e->attfrac * e->sbt);
    e->ncand = 0;
    if (gr[0].block_type == 2) {
        e->cand[e->ncand++] = 0;       /* short: never searched */
    } else {
        /* the stock try (0) first: the others are compared against it */
        e->cand[e->ncand++] = 0;
        for (k = 0; k < e->ncand_all; k++) {
            int d = e->cand_all[k];
            if (d == 0 || (e->prot && d > 0))
                continue;               /* transients only get more bits */
            e->cand[e->ncand++] = d;
        }
    }
    for (k = 0; k < MAXCAND; k++)
        e->scored[k] = 0;
    for (k = 0; k < e->ncand; k++)
        e->pos[k] = e->cand[k] > 0;
    e->kmix = -1;
    e->best = -1;
    e->ngr++;
    if (e->prot)
        e->nprot++;
    if (e->ncand > 1) {
        e->nsearch++;
        base_prepare(e);
    }
}

int e1_candidates(E1 *e, int *offsets, int max, int *hfband)
{
    int k;
    for (k = 0; k < e->ncand && k < max; k++)
        offsets[k] = e->cand[k];
    *hfband = e->hfband;
    return e->ncand;
}

static unsigned int active_bands(E1 *e, const int ix[576], int bt)
{
    const int *t = e1d_sfb_long(e->sr_index);
    unsigned int m = 0;
    int b, i;
    if (bt == 2)
        return 0;
    for (b = 0; b < e->hfband && b < 22; b++)
        for (i = t[b]; i < t[b + 1]; i++)
            if (ix[i]) {
                m |= 1u << b;
                break;
            }
    return m;
}

/* part 2 bits: smallest MPEG-1 scalefac_compress that holds the values */
static int sf_bits(const GR *gr, const SCALEFACT *sf)
{
    static const int s1[16] = { 0, 0, 0, 0, 3, 1, 1, 1, 2, 2, 2, 3, 3, 3, 4, 4 };
    static const int s2[16] = { 0, 1, 2, 3, 0, 1, 2, 3, 1, 2, 3, 1, 2, 3, 2, 3 };
    int m1 = 0, m2 = 0, b, w, c, best = 1 << 30;
    if (!gr->aux_not_null)
        return 0;
    if (gr->block_type == 2) {
        for (w = 0; w < 3; w++)
            for (b = 0; b < 12; b++) {
                if (b < 6) {
                    if (sf->s[w][b] > m1)
                        m1 = sf->s[w][b];
                } else if (sf->s[w][b] > m2)
                    m2 = sf->s[w][b];
            }
    } else {
        for (b = 0; b < 21; b++) {
            if (b < 11) {
                if (sf->l[b] > m1)
                    m1 = sf->l[b];
            } else if (sf->l[b] > m2)
                m2 = sf->l[b];
        }
    }
    for (c = 0; c < 16; c++) {
        int bits;
        if (m1 >= (1 << s1[c]) || m2 >= (1 << s2[c]))
            continue;
        bits = (gr->block_type == 2) ? 18 * (s1[c] + s2[c]) : 11 * s1[c] + 10 * s2[c];
        if (bits < best)
            best = bits;
    }
    return best == (1 << 30) ? 74 : best;
}

/* Per granule, the part of the distorted signal no try can change: the
   delayed-band-limited input plus the decoded error tails of the committed
   granules, taken through the committed resampler and FIR/resonator state
   (filtered samples sig_base). A try only adds its own error, which goes
   through zero-state copies of the same linear stages; the rotators, which
   are not linear in energy, then run on the sum. */
static void base_prepare(E1 *e)
{
    static const float zero[576] = { 0 };
    static float tail[ERRLEN], zb[ERRLEN + 4096], z48[(ERRLEN + 4096) * 2];
    long long n0 = 576 * e->g - e->D;
    int ch, i;
    e->L = ERRLEN + (int) ((e->kd + 1) * E1Z_STEP * (e->sr / 48000.0)) + 64;
    for (ch = 0; ch < e->nch; ch++) {
        E1DecCh dc = e->dec[ch];
        E1Rs rs = e->rsz[ch];
        E1ZAna an = e->zz[ch];
        int nz = 0, m;
        e1d_granule(&dc, zero, 0, e->nsb, tail);
        e1d_granule(&dc, zero, 0, e->nsb, tail + 576);
        e1d_granule(&dc, zero, 0, e->nsb, tail + 1152);
        e->nskip = 0;
        for (i = 0; i < e->L; i++) {
            long long n = n0 + i;
            if (n < 0) {
                e->nskip++;
                continue;
            }
            zb[nz++] = xbl_at(e, ch, n) + (i < ERRLEN ? tail[i] : 0.0f);
        }
        m = e1rs_push(&rs, zb, nz, z48);
        e->mbase = e1z_fir_push(&an, z48, m, e->sigb[ch]);
    }
}

double e1_score(E1 *e, int k, const int ix[2][576], const unsigned char signx[2][576],
                const GR gr[2], const SCALEFACT sf[2], int ms)
{
    int bits = 0;
    float dq[2][576], dX[576];
    static float err[ERRLEN + 32], r48[(ERRLEN + 64) * 2], sig[ERRLEN * 4 + 8192];
    static float st[16 * E1Z_NCH];
    static const float zero[576] = { 0 };
    int ch, i;
    double Dl = 0.0;
    for (ch = 0; ch < e->nch; ch++)
        bits += gr[ch].aux_bits + sf_bits(&gr[ch], &sf[ch]);
    e->bits[k] = bits;
    e->act[k][0] = active_bands(e, ix[0], e->bt);
    e->act[k][1] = (e->nch == 2) ? active_bands(e, ix[1], e->bt) : 0;
    /* hole guard: a try with fewer bits may not empty a band below 16 kHz
       that the stock try (scored first) codes; such tries are not scored */
    if (k > 0 && e->cand[0] == 0 && e->scored[0] && e->pos[k]
        && ((e->act[0][0] & ~e->act[k][0]) || (e->act[0][1] & ~e->act[k][1]))) {
        e->nhole++;
        e->J[k] = 1e300;
        return e->J[k];
    }

    if (e->bands) {
        /* bits per band: Huffman bits in the tables the allocator chose,
           plus the band's scalefactor length */
        int b, c;
        for (b = 0; b < 22; b++)
            e->bb[k][b] = 0;
        for (c = 0; c < E1Z_NCH; c++)
            e->lc[k][c] = 0.0;
        for (ch = 0; ch < e->nch; ch++) {
            int hb[22];
            if (gr[ch].block_type == 2 || !gr[ch].aux_not_null)
                continue;
            L3_huff_band_bits(&gr[ch], ix[ch], e1d_sfb_long(e->sr_index), hb);
            if (e->trace) {
                int sum = 0;
                for (b = 0; b < 22; b++)
                    sum += hb[b];
                if (sum != gr[ch].aux_bits)
                    fprintf(stderr, "band bits %d != huff bits %d\n", sum, gr[ch].aux_bits);
            }
            sf_band_bits(&gr[ch], &sf[ch], hb);
            for (b = 0; b < 22; b++)
                e->bb[k][b] += hb[b];
        }
    }

    spectrum_dq(e, ix, signx, gr, sf, ms, dq);
    for (ch = 0; ch < e->nch; ch++) {
        E1DecCh dz;
        E1Rs rs = e->rsz[ch];
        E1ZAna an = e->zz[ch];
        int m, mf, ns, ne;
        for (i = 0; i < 576; i++)
            dX[i] = dq[ch][i] - e->X[ch][i] * e->x_scale;
        /* this try's error alone, from zero decoder state */
        e1d_ch_init(&dz);
        e1d_granule(&dz, dX, e->bt, e->nsb, err);
        e1d_granule(&dz, zero, 0, e->nsb, err + 576);
        e1d_granule(&dz, zero, 0, e->nsb, err + 1152);
        for (i = ERRLEN; i < ERRLEN + 32; i++)
            err[i] = 0.0f;
        ne = ERRLEN + 32 - e->nskip;    /* samples at n >= 0 */
        if (ne < 0)
            ne = 0;
        /* resampler and FIR with the committed counters, zeroed memory */
        memset(rs.ring, 0, sizeof(rs.ring));
        m = e1rs_push(&rs, err + (ERRLEN + 32 - ne), ne, r48);
        memset(an.fir, 0, sizeof(an.fir));
        an.res0 = an.res1 = 0.0f;
        if (m > e->mbase)
            m = e->mbase;
        mf = e1z_fir_push(&an, r48, m, sig);
        /* 32 more zero inputs clear the FIR window, then resonator only */
        if (mf < e->mbase) {
            int extra = e->mbase - mf > 32 ? 32 : e->mbase - mf;
            mf += e1z_fir_push(&an, zero, extra, sig + mf);
        }
        if (mf < e->mbase) {
            e1z_res_tail(&an, e->mbase - mf, sig + mf);
            mf = e->mbase;
        }
        for (i = 0; i < e->mbase; i++)
            sig[i] += e->sigb[ch][i];
        an = e->zz[ch];
        ns = e1z_rot_push(&an, sig, e->mbase, st);
        Dl += loss_cells(e, ch, st, ns, e->ndis, e->ndis + ns - 1 + 14,
                         e->bands ? e->lc[k] : NULL);
    }
    e->Dl[k] = Dl;
    e->J[k] = Dl / dbar(e) + e->mu * bits;
    e->scored[k] = 1;
    return e->J[k];
}

/* part 2 bits per band: the slen of the band's group in the smallest
   scalefac_compress that holds the values (long blocks) */
static void sf_band_bits(const GR *gr, const SCALEFACT *sf, int hb[22])
{
    static const int s1[16] = { 0, 0, 0, 0, 3, 1, 1, 1, 2, 2, 2, 3, 3, 3, 4, 4 };
    static const int s2[16] = { 0, 1, 2, 3, 0, 1, 2, 3, 1, 2, 3, 1, 2, 3, 2, 3 };
    int m1 = 0, m2 = 0, b, c, best = -1, bestbits = 1 << 30;
    for (b = 0; b < 21; b++) {
        if (b < 11) {
            if (sf->l[b] > m1)
                m1 = sf->l[b];
        } else if (sf->l[b] > m2)
            m2 = sf->l[b];
    }
    for (c = 0; c < 16; c++) {
        int bits;
        if (m1 >= (1 << s1[c]) || m2 >= (1 << s2[c]))
            continue;
        bits = 11 * s1[c] + 10 * s2[c];
        if (bits < bestbits) {
            bestbits = bits;
            best = c;
        }
    }
    if (best < 0)
        best = 15;
    (void) gr;
    for (b = 0; b < 21; b++)
        hb[b] += (b < 11) ? s1[best] : s2[best];
}

/* The per-band error map: for each band below 16 kHz, the uniform try
   whose loss in that band's Zimtohrli channels plus mu x that band's bits
   is lowest; their offsets together make one more try. Returns its index
   (the caller quantizes with offsets[] and scores it with e1_score), or -1
   when there is none (map off, no search, or the mix equals a uniform try). */
int e1_mix(E1 *e, int offsets[22])
{
    double Lb[MAXCAND][22];
    int k, b, c, n = 0, allsame = 1;
    const double inv = 1.0 / dbar(e);
    if (!e->bands || e->ncand < 2 || e->ncand >= MAXCAND)
        return -1;
    for (k = 0; k < e->ncand; k++) {
        if (!e->scored[k])
            continue;
        n++;
        for (b = 0; b < 22; b++)
            Lb[k][b] = 0.0;
        for (c = 0; c < E1Z_NCH; c++)
            if (e->chan_band[c] >= 0)
                Lb[k][e->chan_band[c]] += e->lc[k][c];
    }
    if (n < 2)
        return -1;
    for (b = 0; b < 22; b++)
        offsets[b] = 0;
    for (b = 0; b < e->hfband && b < 22; b++) {
        int kb = -1;
        double jb = 0.0;
        for (k = 0; k < e->ncand; k++) {
            double j;
            if (!e->scored[k])
                continue;
            j = Lb[k][b] * inv + e->mu * e->bb[k][b];
            if (kb < 0 || j < jb) {
                kb = k;
                jb = j;
            }
        }
        offsets[b] = e->cand[kb];
        if (b > 0 && offsets[b] != offsets[0])
            allsame = 0;
    }
    if (allsame) {
        e->nmix_same++;
        return -1;
    }
    e->kmix = e->ncand;
    e->cand[e->kmix] = 0;       /* not a uniform offset; see mixoff */
    e->pos[e->kmix] = 0;
    for (b = 0; b < 22; b++) {
        e->mixoff[b] = offsets[b];
        if (offsets[b] > 0)
            e->pos[e->kmix] = 1;
    }
    e->scored[e->kmix] = 0;
    e->ncand++;
    e->nmix_built++;
    return e->kmix;
}

int e1_choice(E1 *e)
{
    int k, k0 = -1, best = -1;
    if (e->cand[0] == 0 && e->scored[0])
        k0 = 0;                 /* the stock try is always scored first */
    for (k = 0; k < e->ncand; k++) {
        if (!e->scored[k])
            continue;
        if (k0 >= 0 && e->pos[k]) {
            /* fewer bits than stock somewhere: local Zimtohrli loss guard */
            if (e->Dl[k] > e->guard * e->Dl[k0]) {
                e->nguard++;
                continue;
            }
        }
        if (best < 0 || e->J[k] < e->J[best])
            best = k;
    }
    if (best < 0)
        best = (k0 >= 0) ? k0 : 0;
    e->best = best;
    if (e->kmix >= 0 && best == e->kmix)
        e->nmix_chosen++;
    if (e->trace) {
        fprintf(stderr, "g%ld bt%d prot%d dbar %.3g:", (long) e->g, e->bt, e->prot, dbar(e));
        for (k = 0; k < e->ncand; k++)
            fprintf(stderr, " [%s%d b%d D%.2f J%.1f]%s", k == e->kmix ? "mix:" : "",
                    k == e->kmix ? 0 : e->cand[k], e->bits[k], e->Dl[k],
                    e->J[k], k == best ? "*" : "");
        fprintf(stderr, "\n");
    }
    return best;
}

void e1_granule_commit(E1 *e, const int ix[2][576], const unsigned char signx[2][576],
                       const GR gr[2], const SCALEFACT sf[2], int ms)
{
    float dq[2][576], dX[576], blk[576];
    float zb[576], z48[576 * 2 + 64], st[4 * E1Z_NCH];
    int ch, i, k, ns = 0;
    long long n0 = 576 * e->g - e->D;
    spectrum_dq(e, ix, signx, gr, sf, ms, dq);
    for (ch = 0; ch < e->nch; ch++) {
        int nz = 0, m;
        for (i = 0; i < 576; i++)
            dX[i] = dq[ch][i] - e->X[ch][i] * e->x_scale;
        e1d_granule(&e->dec[ch], dX, e->bt, e->nsb, blk);
        for (i = 0; i < 576; i++) {
            long long n = n0 + i;
            if (n < 0)
                continue;
            zb[nz++] = xbl_at(e, ch, n) + blk[i];
        }
        m = e1rs_push(&e->rsz[ch], zb, nz, z48);
        ns = e1z_ana_push(&e->zz[ch], z48, m, st);
        for (k = 0; k < ns; k++)
            memcpy(e->dis[ch] + (size_t) ((e->ndis + k) & (SRING - 1)) * E1Z_NCH,
                   st + k * E1Z_NCH, sizeof(float) * E1Z_NCH);
    }
    e->ndis += ns;
    finalize_cells(e);
    if (e->fy0) {
        float y0[2][576], yq[2][576];
        float xs[576];
        for (ch = 0; ch < e->nch; ch++) {
            for (i = 0; i < 576; i++) {
                xs[i] = e->X[ch][i] * e->x_scale;
                if (dq[ch][i] != 0.0f && fabsf(dq[ch][i]) > 1e-3f) {
                    e->sc_num += (double) e->X[ch][i] * dq[ch][i];
                    e->sc_den += (double) dq[ch][i] * dq[ch][i];
                }
            }
            e1d_granule(&e->dec0[ch], xs, e->bt, e->nsb, y0[ch]);
            e1d_granule(&e->decq[ch], dq[ch], e->bt, e->nsb, yq[ch]);
        }
        for (i = 0; i < 576; i++)
            for (ch = 0; ch < e->nch; ch++) {
                long long n = n0 + i;
                fwrite(&y0[ch][i], 4, 1, e->fy0);
                fwrite(&yq[ch][i], 4, 1, e->fyq);
                if (n >= 0) {
                    float zz = xbl_at(e, ch, n);
                    fwrite(&zz, 4, 1, e->fz);
                }
            }
    }
    if (e->best >= 0 && e->best != e->kmix) {
        int d = e->cand[e->best], idx = 0;
        for (k = 0; k < e->ncand_all; k++)
            if (e->cand_all[k] == d)
                idx = k;
        e->hist[idx]++;
    }
    if (e->best >= 0 && e->cand[0] == 0 && e->scored[0]) {
        e->bits_sum += e->bits[e->best];
        e->bits0_sum += e->bits[0];
    }
    e->g++;
}

void e1_print_stats(E1 *e, void *file)
{
    FILE *f = (FILE *) file;
    int k;
    if (!e || !f)
        return;
    fprintf(f, "\n E1: %ld granules, %ld searched, %ld transient-protected, "
            "guard %ld, hole %ld, est. distance %.6g",
            (long) e->ngr, (long) e->nsearch, (long) e->nprot, (long) e->nguard, (long) e->nhole,
            e->ccount > 0 ? e->csum / e->ccount : 0.0);
    fprintf(f, "\n E1: truncated scoring windows %ld, lookahead %d frames", (long) e->ntrunc, e->fifo_frames);
    fprintf(f, "\n E1: offsets");
    for (k = 0; k < e->ncand_all; k++)
        fprintf(f, " %d:%ld", e->cand_all[k], (long) e->hist[k]);
    if (e->bits0_sum > 0)
        fprintf(f, "\n E1: bits of chosen tries / stock tries %.4f", e->bits_sum / e->bits0_sum);
    if (e->bands)
        fprintf(f, "\n E1: per-band mixed try built %ld (same as a uniform try %ld), chosen %ld",
                (long) e->nmix_built, (long) e->nmix_same, (long) e->nmix_chosen);
}
