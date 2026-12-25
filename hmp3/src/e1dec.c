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
 *     2026-10-31  created: in-encoder MP3 decoder and 48 kHz resampler
 *     2026-11-25  license and change notices
 *   
 * ***** END LICENSE BLOCK ***** */  

/*
 * e1dec.c - the parts of an MPEG-1 Layer III decoder that E1 needs inside
 * the encoder (dequantization, alias reduction, IMDCT with the four block
 * windows, overlap, frequency inversion, polyphase synthesis), and a
 * rational resampler matching scipy.signal.resample_poly (Kaiser beta 5,
 * half length 10 * max(up, down)), used to bring 32/44.1 kHz to 48 kHz for
 * Zimtohrli.
 *
 * The synthesis window is the standard one: its integer form (window
 * * 2^16, 257 values, the rest by symmetry) was recovered by probing this
 * encoder's own analysis filterbank (sbt.c) with impulses.
 */
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include "e1.h"

#define E1_PI 3.14159265358979323846

static const int enwin[257] = {
#include "e1win.h"
};

static float D[512];                    /* synthesis window */
static float Nmat[64][32];              /* synthesis matrixing */
static float imdct_l[36][18];           /* long IMDCT cos table */
static float imdct_s[12][6];            /* short IMDCT cos table */
static float winl[4][36];               /* block windows (2: unused) */
static float wins[12];                  /* short window */
static float cs[8], ca[8];              /* alias reduction */
static float pow43[8207];
static int dec_ready;

static const int sfb_l[3][23] = {
    {0, 4, 8, 12, 16, 20, 24, 30, 36, 44, 52, 62, 74, 90, 110, 134, 162, 196, 238, 288, 342, 418, 576},
    {0, 4, 8, 12, 16, 20, 24, 30, 36, 42, 50, 60, 72, 88, 106, 128, 156, 190, 230, 276, 330, 384, 576},
    {0, 4, 8, 12, 16, 20, 24, 30, 36, 44, 54, 66, 82, 102, 126, 156, 194, 240, 296, 364, 448, 550, 576}
};
static const int sfb_s[3][14] = {
    {0, 4, 8, 12, 16, 22, 30, 40, 52, 66, 84, 106, 136, 192},
    {0, 4, 8, 12, 16, 22, 28, 38, 50, 64, 80, 100, 126, 192},
    {0, 4, 8, 12, 16, 22, 30, 42, 58, 78, 104, 138, 180, 192}
};
static const int pretab[22] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 3, 3, 3, 2, 0 };

const int *e1d_sfb_long ( int sr_index )
{
    return sfb_l[sr_index];
}

void e1d_init(void)
{
    int i, k;
    static const double Ci[8] = { -0.6, -0.535, -0.33, -0.185, -0.095, -0.041, -0.0142, -0.0037 };
    if (dec_ready)
        return;
    for (i = 0; i < 257; i++) {
        double v = enwin[i] / 65536.0;
        D[i] = (float) v;
        if (i > 0 && i < 256)
            D[512 - i] = (float) ((i & 63) ? -v : v);
    }
    for (i = 0; i < 64; i++)
        for (k = 0; k < 32; k++)
            Nmat[i][k] = (float) cos((16 + i) * (2 * k + 1) * E1_PI / 64.0);
    for (i = 0; i < 36; i++)
        for (k = 0; k < 18; k++)
            imdct_l[i][k] = (float) cos(E1_PI / 72.0 * (2 * i + 1 + 18) * (2 * k + 1));
    for (i = 0; i < 12; i++)
        for (k = 0; k < 6; k++)
            imdct_s[i][k] = (float) cos(E1_PI / 24.0 * (2 * i + 1 + 6) * (2 * k + 1));
    for (i = 0; i < 36; i++)
        winl[0][i] = (float) sin(E1_PI / 36.0 * (i + 0.5));
    for (i = 0; i < 18; i++)
        winl[1][i] = winl[0][i];
    for (i = 18; i < 24; i++)
        winl[1][i] = 1.0f;
    for (i = 24; i < 30; i++)
        winl[1][i] = (float) sin(E1_PI / 12.0 * (i - 18 + 0.5));
    for (i = 30; i < 36; i++)
        winl[1][i] = 0.0f;
    for (i = 0; i < 6; i++)
        winl[3][i] = 0.0f;
    for (i = 6; i < 12; i++)
        winl[3][i] = (float) sin(E1_PI / 12.0 * (i - 6 + 0.5));
    for (i = 12; i < 18; i++)
        winl[3][i] = 1.0f;
    for (i = 18; i < 36; i++)
        winl[3][i] = winl[0][i];
    for (i = 0; i < 12; i++)
        wins[i] = (float) sin(E1_PI / 12.0 * (i + 0.5));
    for (i = 0; i < 8; i++) {
        double sq = sqrt(1.0 + Ci[i] * Ci[i]);
        cs[i] = (float) (1.0 / sq);
        ca[i] = (float) (Ci[i] / sq);
    }
    for (i = 0; i < 8207; i++)
        pow43[i] = (float) pow((double) i, 4.0 / 3.0);
    dec_ready = 1;
}

void e1d_ch_init(E1DecCh *d)
{
    memset(d, 0, sizeof(*d));
}

/* 2^(q4 / 4), exactly as a double rounded once to float (no pow()) */
static float step4(int q4)
{
    static const double frac[4] = {
        1.0, 1.18920711500272106672, 1.41421356237309504880, 1.68179283050742908606
    };
    int hi = (q4 >= 0) ? q4 / 4 : -((-q4 + 3) / 4);    /* floor(q4 / 4) */
    return (float) ldexp(frac[q4 - 4 * hi], hi);
}

/*------------------------------------------------------------------*/
void e1d_dequant(const int ix[576], const unsigned char signx[576],
                 const GR *gr, const SCALEFACT *sf, int sr_index, float out[576])
{
    int b, i, k, w;
    const int sfm4 = gr->scalefac_scale ? 4 : 2;        /* scalefactor step, quarters */
    memset(out, 0, sizeof(float) * 576);
    if (gr->block_type != 2) {
        const int *t = sfb_l[sr_index];
        for (b = 0; b < 22; b++) {
            const int q4 = (gr->global_gain - 210)
                - sfm4 * ((b < 21 ? sf->l[b] : 0) + gr->preflag * pretab[b]);
            const float step = step4(q4);
            for (i = t[b]; i < t[b + 1]; i++) {
                int q = ix[i];
                float v;
                if (q == 0)
                    continue;
                if (q > 8206)
                    q = 8206;
                v = pow43[q] * step;
                out[i] = signx[i] ? -v : v;
            }
        }
    } else {
        /* bitstream order: band, window, line -> [3][192] */
        const int *t = sfb_s[sr_index];
        k = 0;
        for (b = 0; b < 13; b++) {
            for (w = 0; w < 3; w++) {
                const int q4 = (gr->global_gain - 210 - 8 * gr->subblock_gain[w])
                    - sfm4 * (b < 12 ? sf->s[w][b] : 0);
                const float step = step4(q4);
                for (i = t[b]; i < t[b + 1]; i++, k++) {
                    int q = ix[k];
                    float v;
                    if (q == 0)
                        continue;
                    if (q > 8206)
                        q = 8206;
                    v = pow43[q] * step;
                    out[w * 192 + i] = signx[k] ? -v : v;
                }
            }
        }
    }
}

/*------------------------------------------------------------------*/
void e1d_synth_slot(E1DecCh *d, const float sb[32], float pcm[32])
{
    int i, j, k;
    float *v = d->v;
    int off = d->voff = (d->voff - 64) & 1023;
    for (i = 0; i < 64; i++) {
        float s = 0.0f;
        const float *n = Nmat[i];
        for (k = 0; k < 32; k++)
            s += n[k] * sb[k];
        v[(off + i) & 1023] = s;
    }
    for (j = 0; j < 32; j++) {
        float s = 0.0f;
        for (i = 0; i < 8; i++) {
            /* U[64i + j] = V[128i + j], U[64i + 32 + j] = V[128i + 96 + j] */
            s += v[(off + 128 * i + j) & 1023] * D[64 * i + j];
            s += v[(off + 128 * i + 96 + j) & 1023] * D[64 * i + 32 + j];
        }
        pcm[j] = s;
    }
}

/*------------------------------------------------------------------*/
void e1d_granule(E1DecCh *d, const float *X, int block_type, int nsb, float out[576])
{
    float x[576];
    float res[32][18];
    int sb, i, k, w, nproc;

    memcpy(x, X, sizeof(x));
    nproc = nsb + 1;
    if (nproc > 32)
        nproc = 32;
    if (block_type != 2) {
        /* alias reduction on all 31 boundaries (as ffmpeg) */
        for (sb = 1; sb < 32; sb++) {
            float *lo = x + 18 * sb - 1, *hi = x + 18 * sb;
            for (i = 0; i < 8; i++) {
                float a = lo[-i], b = hi[i];
                lo[-i] = a * cs[i] - b * ca[i];
                hi[i] = b * cs[i] + a * ca[i];
            }
        }
        for (sb = 0; sb < 32; sb++) {
            float z[36];
            const float *c = x + 18 * sb;
            int nz = 0;
            if (sb >= nproc) {
                for (i = 0; i < 18; i++) {
                    res[sb][i] = d->ov[sb][i];
                    d->ov[sb][i] = 0.0f;
                }
                continue;
            }
            for (k = 0; k < 18; k++)
                nz |= (c[k] != 0.0f);
            if (!nz) {
                for (i = 0; i < 36; i++)
                    z[i] = 0.0f;
            } else {
                for (i = 0; i < 36; i++) {
                    float s = 0.0f;
                    for (k = 0; k < 18; k++)
                        s += imdct_l[i][k] * c[k];
                    z[i] = s * winl[block_type][i];
                }
            }
            for (i = 0; i < 18; i++) {
                res[sb][i] = z[i] + d->ov[sb][i];
                d->ov[sb][i] = z[i + 18];
            }
        }
    } else {
        for (sb = 0; sb < 32; sb++) {
            float z[36];
            for (i = 0; i < 36; i++)
                z[i] = 0.0f;
            if (sb < nproc) {
                for (w = 0; w < 3; w++) {
                    const float *c = x + 192 * w + 6 * sb;
                    for (i = 0; i < 12; i++) {
                        float s = 0.0f;
                        for (k = 0; k < 6; k++)
                            s += imdct_s[i][k] * c[k];
                        z[6 + 6 * w + i] += s * wins[i];
                    }
                }
            }
            for (i = 0; i < 18; i++) {
                res[sb][i] = z[i] + d->ov[sb][i];
                d->ov[sb][i] = z[i + 18];
            }
        }
    }
    /* frequency inversion */
    for (sb = 1; sb < 32; sb += 2)
        for (i = 1; i < 18; i += 2)
            res[sb][i] = -res[sb][i];
    for (i = 0; i < 18; i++) {
        float s[32];
        for (sb = 0; sb < 32; sb++)
            s[sb] = res[sb][i];
        e1d_synth_slot(d, s, out + 32 * i);
    }
}

/*------------------------------------------------------------------*/
/* resampler */
typedef struct
{
    int up, down, half, ntap;
    float *H;
} RsTab;
static RsTab rstab[4];
static int nrstab;

static double bessel_i0(double x)
{
    double s = 1.0, t = 1.0, q = x * x / 4.0;
    int k;
    for (k = 1; k < 200; k++) {
        t *= q / ((double) k * k);
        s += t;
        if (t < 1e-17 * s)
            break;
    }
    return s;
}

static int gcd(int a, int b)
{
    while (b) {
        int t = a % b;
        a = b;
        b = t;
    }
    return a;
}

static const float *rs_table(int up, int down, int *half_out, int *ntap_out)
{
    int i, r, j, half, N, ntap;
    double *h, sum, fc, beta = 5.0, i0b;
    float *H;
    for (i = 0; i < nrstab; i++)
        if (rstab[i].up == up && rstab[i].down == down) {
            *half_out = rstab[i].half;
            *ntap_out = rstab[i].ntap;
            return rstab[i].H;
        }
    if (nrstab >= 4)
        return NULL;
    half = 10 * (up > down ? up : down);
    N = 2 * half + 1;
    fc = 1.0 / (up > down ? up : down);         /* firwin cutoff, x Nyquist */
    h = (double *) malloc(sizeof(double) * N);
    if (!h)
        return NULL;
    i0b = bessel_i0(beta);
    sum = 0.0;
    for (i = 0; i < N; i++) {
        double m = i - 0.5 * (N - 1);
        double xx = fc * m;
        double sinc = (xx == 0.0) ? 1.0 : sin(E1_PI * xx) / (E1_PI * xx);
        double rr = 2.0 * i / (N - 1) - 1.0;
        double win = bessel_i0(beta * sqrt(1.0 - rr * rr > 0.0 ? 1.0 - rr * rr : 0.0)) / i0b;
        h[i] = fc * sinc * win;
        sum += h[i];
    }
    ntap = (2 * half) / up + 1;
    H = (float *) calloc((size_t) up * ntap, sizeof(float));
    if (!H) {
        free(h);
        return NULL;
    }
    for (r = 0; r < up; r++)
        for (j = 0; j < ntap; j++) {
            int idx = r + j * up;
            H[r * ntap + j] = (idx < N) ? (float) (up * h[idx] / sum) : 0.0f;
        }
    free(h);
    rstab[nrstab].up = up;
    rstab[nrstab].down = down;
    rstab[nrstab].half = half;
    rstab[nrstab].ntap = ntap;
    rstab[nrstab].H = H;
    nrstab++;
    *half_out = half;
    *ntap_out = ntap;
    return H;
}

int e1rs_init(E1Rs *r, int in_rate, int out_rate)
{
    int g = gcd(in_rate, out_rate);
    memset(r, 0, sizeof(*r));
    r->up = out_rate / g;
    r->down = in_rate / g;
    if (r->up == 1 && r->down == 1) {
        r->H = NULL;
        return 1;
    }
    r->H = rs_table(r->up, r->down, &r->half, &r->ntap);
    if (!r->H || r->ntap > 32)
        return 0;
    return 1;
}

int e1rs_push(E1Rs *r, const float *x, int n, float *out)
{
    int k, no = 0;
    if (!r->H) {                        /* same rate */
        memcpy(out, x, sizeof(float) * n);
        r->nin += n;
        r->nout += n;
        return n;
    }
    for (k = 0; k < n; k++) {
        r->ring[r->rw] = r->ring[r->rw + 32] = x[k];
        r->rw = (r->rw + 1) & 31;
        r->nin++;
        for (;;) {
            /* output m needs inputs up to nmax = floor((m*down + half)/up) */
            long long base = r->nout * r->down + r->half;
            long long nmax = base / r->up;
            int rr, j;
            const float *hp, *xp;
            float s = 0.0f;
            if (nmax >= r->nin)
                break;
            rr = (int) (base - nmax * r->up);
            hp = r->H + rr * r->ntap;
            /* ring + rw + 31 is the newest sample (index nin - 1) */
            xp = r->ring + r->rw + 31 - (int) (r->nin - 1 - nmax);
            for (j = 0; j < r->ntap; j++)
                s += hp[j] * xp[-j];
            out[no++] = s;
            r->nout++;
        }
    }
    return no;
}
