/* ***** BEGIN LICENSE BLOCK *****  
 *   
 * Portions Copyright (c) 1995-2005 RealNetworks, Inc. All Rights Reserved.  
 * Portions Copyright (c) 2026 Igor (https://github.com/IgorCv2). All Rights Reserved.  
 * Portions Copyright 2025 The Zimtohrli Authors: this file contains code
 * derived from Zimtohrli, used under the Apache License 2.0; see the
 * notice below and hmp3/LICENSE-zimtohrli.txt.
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
 *     2026-10-31  created: C port of the Zimtohrli analysis; Zimtohrli
 *                 copyright and Apache-2.0 notice
 *     2026-11-06  per-band error map in -E1Z
 *     2026-11-25  comment edits; license and change notices
 *   
 * ***** END LICENSE BLOCK ***** */  

/*
 * e1zim.c - plain C port of the Zimtohrli analysis (fixes-v1) used by
 * the E1 search: the 128-channel rotator filterbank with its FIR/resonator
 * front end, the loudness mapping, and a local version of the NSIM
 * aggregation that scores a range of spectrogram steps.
 *
 * Derived from zimtohrli/cpp/zimt/zimtohrli.{h,cc}:
 *
 *   Copyright 2025 The Zimtohrli Authors. All Rights Reserved.
 *
 *   Licensed under the Apache License, Version 2.0 (the "License");
 *   you may not use this file except in compliance with the License.
 *   You may obtain a copy of the License at
 *
 *        http://www.apache.org/licenses/LICENSE-2.0
 *
 *   Unless required by applicable law or agreed to in writing, software
 *   distributed under the License is distributed on an "AS IS" BASIS,
 *   WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *   See the License for the specific language governing permissions and
 *   limitations under the License.
 *
 * Changes from the original: rewritten in C without Highway or the C++
 * library; the analyzer state is a plain struct (a candidate is scored from
 * a copy of the committed state); the rotator loop runs in blocks of 8
 * channels per chunk of samples; NSIM is computed over a window of steps
 * instead of a whole file (no DTW, no energy rescaling). Constants are
 * unchanged. The full license text is in LICENSE-zimtohrli.txt.
 */
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "e1.h"

static const float kFreq[130] = {
    17.858f, 24.349f, 33.199f, 42.359f, 51.839f, 61.651f, 71.805f, 82.315f,
    93.192f, 104.449f, 116.099f, 128.157f, 140.636f, 153.552f, 166.919f, 180.754f,
    195.072f, 209.890f, 225.227f, 241.099f, 257.527f, 274.528f, 292.124f, 310.336f,
    329.183f, 348.690f, 368.879f, 389.773f, 411.398f, 433.778f, 456.941f, 480.914f,
    505.725f, 531.403f, 557.979f, 585.484f, 613.950f, 643.411f, 673.902f, 705.459f,
    738.119f, 771.921f, 806.905f, 843.111f, 880.584f, 919.366f, 959.503f, 1001.04f,
    1044.03f, 1088.53f, 1134.58f, 1182.24f, 1231.57f, 1282.62f, 1335.46f, 1390.14f,
    1446.73f, 1505.31f, 1565.93f, 1628.67f, 1693.60f, 1760.80f, 1830.35f, 1902.34f,
    1976.84f, 2053.94f, 2133.74f, 2216.33f, 2301.81f, 2390.27f, 2481.83f, 2576.58f,
    2674.65f, 2776.15f, 2881.19f, 2989.91f, 3102.43f, 3218.88f, 3339.40f, 3464.14f,
    3593.23f, 3726.84f, 3865.12f, 4008.23f, 4156.35f, 4309.64f, 4468.30f, 4632.49f,
    4802.43f, 4978.31f, 5160.34f, 5348.72f, 5543.70f, 5745.49f, 5954.34f, 6170.48f,
    6394.18f, 6625.70f, 6865.32f, 7113.31f, 7369.97f, 7635.61f, 7910.53f, 8195.06f,
    8489.53f, 8794.30f, 9109.73f, 9436.18f, 9774.04f, 10123.7f, 10485.6f, 10860.1f,
    11247.8f, 11648.9f, 12064.2f, 12493.9f, 12938.7f, 13399.0f, 13875.3f, 14368.4f,
    14878.7f, 15406.8f, 15953.4f, 16519.1f, 17104.5f, 17710.4f, 18337.6f, 18986.6f,
    19658.3f, 20352.7f,
};

static const float kMul[128] = {
    0.69111f, 0.68478f, 0.68763f, 0.68845f, 0.68595f, 0.68576f, 0.68883f, 0.68932f,
    0.68713f, 0.69239f, 0.68762f, 0.68928f, 0.68449f, 0.69143f, 0.69494f, 0.69796f,
    0.69697f, 0.70122f, 0.72878f, 0.79911f, 0.85713f, 0.88063f, 0.88563f, 0.87561f,
    0.81948f, 0.70435f, 0.63479f, 0.58382f, 0.52065f, 0.48390f, 0.46452f, 0.47952f,
    0.52686f, 0.63677f, 0.75972f, 0.89449f, 0.97411f, 1.01874f, 1.01105f, 0.99306f,
    0.93613f, 0.92825f, 0.93149f, 0.98687f, 1.05782f, 1.16461f, 1.25028f, 1.30768f,
    1.31484f, 1.28574f, 1.23002f, 1.15336f, 1.08800f, 1.01472f, 0.94610f, 0.91856f,
    0.87797f, 0.85825f, 0.82836f, 0.82198f, 0.81394f, 0.82724f, 0.84235f, 0.86009f,
    0.88276f, 0.89349f, 0.92543f, 0.94822f, 0.98526f, 0.99730f, 1.00532f, 1.02506f,
    1.03689f, 1.04897f, 1.05307f, 1.05817f, 1.05174f, 1.04766f, 1.03553f, 1.03437f,
    1.03238f, 1.05164f, 1.08115f, 1.13753f, 1.21037f, 1.31175f, 1.44154f, 1.52549f,
    1.60840f, 1.67304f, 1.71593f, 1.72853f, 1.76630f, 1.70865f, 1.68923f, 1.65506f,
    1.57241f, 1.51275f, 1.37840f, 1.28644f, 1.23809f, 1.21714f, 1.30432f, 1.30430f,
    1.33396f, 1.34255f, 1.33987f, 1.35309f, 1.35169f, 1.35219f, 1.35385f, 1.35851f,
    1.34995f, 1.20201f, 1.17218f, 1.19284f, 1.23571f, 1.34281f, 1.16209f, 0.89999f,
    0.89264f, 1.08696f, 0.78787f, 0.78445f, 1.12917f, 0.65317f, 1.02086f, 1.11196f,
};

static const float kBaseNoiseSlope[32] = {
    -427.1872751241109f, -370.2893289163535f, -357.01506023770378f,
    -301.28879097655118f, -216.78500670398833f, -168.07806679629724f,
    -168.71805754864141f, -159.53956835871321f, -268.72445005379404f,
    -311.16419962879075f, -277.03504398276948f, -288.39213525341091f,
    -305.32237068568082f, -258.6335011904703f, -254.78634459132866f,
    -181.46038594163568f, -93.950223670617163f, -88.818104801961908f,
    -26.156023442931389f, -38.752447643769138f, -47.906764099227942f,
    -21.676071849485375f, 10.884646488419072f, 21.595865980708961f,
    -52.559415237056015f, -57.62886752507012f, -80.132855392693315f,
    -84.248190048411175f, -87.193989053900296f, -134.86546270102167f,
    -146.23587896776439f, -211.30970199319108f,
};

static const float reso_kernel[32] = {
    -0.0076247065632976318f, 0.0039104155534537069f, 0.0006684663662401936f,
    0.0071559704794996589f, -0.0027931528839390098f, 0.0001368658992949717f,
    -0.0065802540559526824f, -0.006574266432654235f, 0.0034740030608061525f,
    0.0030263702264320012f, -0.0029378401470635364f, 0.0034368516858611412f,
    0.0020915727560313845f, -0.001541122014895714f, 0.0033152434154573407f,
    0.0015489639154823477f, -0.012691890416423556f, -0.00027840484849307723f,
    -0.0010427818083574192f, -0.0087889956707155811f, -0.0066266333272295289f,
    -0.00080043637110705163f, -0.0072998536521213225f, 0.0036816757141278035f,
    -0.00031555808271841742f, 0.00099264355318687508f, -0.0012897138783731826f,
    0.0013771982014390573f, 0.0070121198631592861f, -0.0016488166452599629f,
    -0.00727301918260589f, 0.010964231292090421f,
};

static const float linear_kernel[32] = {
    -0.19947158175459692f, 0.020092596724127186f, -0.065549345816240306f,
    0.059315467827374985f, 0.24679907672434401f, -0.14582584331716622f,
    -0.083626881941168935f, 0.31874018187263292f, 0.22397287387339976f,
    0.036279108994617872f, -0.13919343535956649f, 0.04950990842192754f,
    -0.027271514202057801f, -0.00099846257278084238f, -0.10798654028268029f,
    -0.10489917207275569f, -0.095906755569884164f, -0.21168952706515187f,
    0.83249555081867532f, 0.58484205043268755f, -0.21828800943250842f,
    0.080106893472851701f, 0.93016317182367492f, -0.49663918345960828f,
    -1.6197347842868257f, -0.18383066061195377f, 0.6236802270978099f,
    1.1976849288800944f, -0.70212522492743401f, 0.90598962344860279f,
    -0.0018858573753579057f, -0.41452533138089309f,
};

/* constants shared by every analyzer */
static float zw_window[E1Z_NCH];
static float zw_gain[E1Z_NCH];
static float zw_rot0[2][E1Z_NCH];       /* rotation step (cos, -sin) */
static float zw_dw[E1Z_STEP];           /* overlap weight within a step */
static int zw_ready;

static float zfreq(int i)
{
    return kFreq[i + 1];
}

double e1z_channel_hz(int c)
{
    return zfreq(c);
}

void e1z_ana_init(E1ZAna *a)
{
    int i;
    memset(a, 0, sizeof(*a));
    for (i = 0; i < E1Z_NCH; i++)
        a->rot[0][i] = zw_gain[i];      /* rot[2] in zimtohrli: phasor */
}

/* Natural log and exp in double precision (about 1 ulp, float results equal
   glibc's on 2 million test values) without the C library. Used on Windows,
   so the Windows build does not depend on msvcrt's math for the results or
   the speed (the NSIM below needs about 7 million powers per second of
   audio); elsewhere glibc's are a little faster. Only for positive, finite,
   normal arguments, which is all they get here. */
#ifdef _WIN32
#define E1_OWN_MATH 1
#endif
#ifdef E1_OWN_MATH
typedef union
{
    double d;
    unsigned long long u;
} E1DU;

static double e1_log(double x)
{
    const double ln2_hi = 6.93147180369123816490e-01;
    const double ln2_lo = 1.90821492927058770002e-10;
    E1DU v;
    int e;
    double m, f, f2, s;
    v.d = x;
    e = (int) ((v.u >> 52) & 0x7ff) - 1023;
    v.u = (v.u & 0x000fffffffffffffULL) | 0x3ff0000000000000ULL;      /* [1, 2) */
    m = v.d;
    if (m > 1.4142135623730951) {
        m *= 0.5;
        e++;
    }
    f = (m - 1.0) / (m + 1.0);          /* |f| < 0.1716 */
    f2 = f * f;
    s = f2 * (1.0 / 3 + f2 * (1.0 / 5 + f2 * (1.0 / 7 + f2 * (1.0 / 9 + f2 * (1.0 / 11
        + f2 * (1.0 / 13 + f2 * (1.0 / 15 + f2 * (1.0 / 17 + f2 * (1.0 / 19
        + f2 * (1.0 / 21))))))))));
    return e * ln2_hi + ((2.0 * f + 2.0 * f * s) + e * ln2_lo);
}

static double e1_exp(double y)
{
    const double ln2_hi = 6.93147180369123816490e-01;
    const double ln2_lo = 1.90821492927058770002e-10;
    const double inv_ln2 = 1.44269504088896338700e+00;
    double t = y * inv_ln2, kf, r, p;
    long long k = (long long) (t < 0.0 ? t - 0.5 : t + 0.5);
    E1DU v;
    kf = (double) k;
    r = (y - kf * ln2_hi) - kf * ln2_lo;        /* |r| <= 0.347 */
    p = 1.0 + r * (1.0 + r * (1.0 / 2 + r * (1.0 / 6 + r * (1.0 / 24 + r * (1.0 / 120
        + r * (1.0 / 720 + r * (1.0 / 5040 + r * (1.0 / 40320 + r * (1.0 / 362880
        + r * (1.0 / 3628800 + r * (1.0 / 39916800 + r * (1.0 / 479001600
        + r * (1.0 / 6227020800.0)))))))))))));
    v.u = (unsigned long long) (k + 1023) << 52;
    return p * v.d;
}
#else
static double e1_log(double x)
{
    return log(x);
}

static double e1_exp(double y)
{
    return exp(y);
}
#endif

static void loudness(float *ch)
{
    int k;
    float noise = 766068.03396368888f;
    for (k = 0; k < E1Z_NCH; k++) {
        ch[k] = (float) e1_log((double) (ch[k] + noise)) * kMul[k];
        noise += kBaseNoiseSlope[k >> 2];
    }
}

/* Rotators over a chunk of filtered samples, in blocks of RB channels so a
   block's state stays in registers for the whole chunk. Same arithmetic,
   per channel and per sample, as zimtohrli's IncrementAndAccumulate (the
   order of channels does not matter, they are independent). Completed steps
   (energies, before the loudness mapping) go to steps; returns their count. */
#define RB 8
#define ROT_CHUNK_BODY \
{ \
    int b, ns = 0, dix_end = a->dix; \
    for (b = 0; b < E1Z_NCH; b += RB) { \
        float pr[RB], pi[RB], c0[RB], c1[RB], c2[RB], c3[RB], c4[RB], c5[RB]; \
        float cu[RB], nx[RB], w[RB], r0[RB], r1[RB], gn[RB]; \
        int j, k, dix = a->dix, nsb = 0; \
        for (j = 0; j < RB; j++) { \
            pr[j] = a->rot[0][b + j]; \
            pi[j] = a->rot[1][b + j]; \
            c0[j] = a->accu[0][b + j]; \
            c1[j] = a->accu[1][b + j]; \
            c2[j] = a->accu[2][b + j]; \
            c3[j] = a->accu[3][b + j]; \
            c4[j] = a->accu[4][b + j]; \
            c5[j] = a->accu[5][b + j]; \
            cu[j] = a->cur[b + j]; \
            nx[j] = a->nxt[b + j]; \
            w[j] = zw_window[b + j]; \
            r0[j] = zw_rot0[0][b + j]; \
            r1[j] = zw_rot0[1][b + j]; \
            gn[j] = zw_gain[b + j]; \
        } \
        for (k = 0; k < m; k++) { \
            const float s = sig[k]; \
            const float w8 = zw_dw[dix]; \
            const float iw = 1.0f - w8; \
            for (j = 0; j < RB; j++) { \
                const float a0 = c0[j] * w[j]; \
                const float a1 = c1[j] * w[j]; \
                const float a2 = c2[j] * w[j] + a0; \
                const float a3 = c3[j] * w[j] + a1; \
                const float a4 = c4[j] * w[j] + a2; \
                const float a5 = c5[j] * w[j] + a3; \
                const float r2 = pr[j], r3 = pi[j]; \
                float en; \
                c0[j] = r2 * s + a0; \
                c1[j] = r3 * s + a1; \
                c2[j] = a2; \
                c3[j] = a3; \
                c4[j] = a4; \
                c5[j] = a5; \
                pr[j] = r0[j] * r2 - r1[j] * r3; \
                pi[j] = r0[j] * r3 + r1[j] * r2; \
                en = a4 * a4 + a5 * a5; \
                cu[j] += w8 * en; \
                nx[j] += iw * en; \
            } \
            if (++dix == E1Z_STEP) { \
                float *o = steps + (size_t) nsb * E1Z_NCH + b; \
                for (j = 0; j < RB; j++) { \
                    float norm; \
                    o[j] = cu[j]; \
                    cu[j] = nx[j]; \
                    nx[j] = 0.0f; \
                    norm = gn[j] / sqrtf(pr[j] * pr[j] + pi[j] * pi[j]); \
                    pr[j] *= norm; \
                    pi[j] *= norm; \
                } \
                dix = 0; \
                nsb++; \
            } \
        } \
        for (j = 0; j < RB; j++) { \
            a->rot[0][b + j] = pr[j]; \
            a->rot[1][b + j] = pi[j]; \
            a->accu[0][b + j] = c0[j]; \
            a->accu[1][b + j] = c1[j]; \
            a->accu[2][b + j] = c2[j]; \
            a->accu[3][b + j] = c3[j]; \
            a->accu[4][b + j] = c4[j]; \
            a->accu[5][b + j] = c5[j]; \
            a->cur[b + j] = cu[j]; \
            a->nxt[b + j] = nx[j]; \
        } \
        ns = nsb; \
        dix_end = dix; \
    } \
    a->dix = dix_end; \
    a->nsteps += ns; \
    return ns; \
}
 \
 \
static int rot_chunk_base(E1ZAna *a, const float *sig, int m, float *steps)
ROT_CHUNK_BODY

#if (defined(__GNUC__) || defined(__clang__)) && (defined(__x86_64__) || defined(__i386__))
#define E1_HAVE_AVX2_PATH 1
/* same operations, 8 lanes: no FMA, so results equal the base path */
__attribute__((target("avx2")))
static int rot_chunk_avx2(E1ZAna *a, const float *sig, int m, float *steps)
ROT_CHUNK_BODY
#include <cpuid.h>
static int cpu_avx2(void)
{
    unsigned int ea, eb, ec, ed;
    unsigned int xlo, xhi;
    if (!__get_cpuid(1, &ea, &eb, &ec, &ed))
        return 0;
    if (!(ec & (1u << 27)) || !(ec & (1u << 28)))      /* OSXSAVE, AVX */
        return 0;
    __asm__ volatile ("xgetbv" : "=a" (xlo), "=d" (xhi) : "c" (0));
    if ((xlo & 6) != 6)                                 /* XMM and YMM state */
        return 0;
    if (!__get_cpuid_count(7, 0, &ea, &eb, &ec, &ed))
        return 0;
    return (eb & (1u << 5)) != 0;                       /* AVX2 */
}
#endif

static int (*rot_chunk)(E1ZAna *, const float *, int, float *) = rot_chunk_base;

void e1z_init(void)
{
    int i;
    const double kWindow = 0.9996073584827937;
    const double kBandwidthMagic = 0.73227703638356523;
    const double kScale = 931912404783.44507;
    const float kHzToRad = (float) (2.0f * 3.14159265358979323846 / 48000.0f);
    float gainer;

    if (zw_ready)
        return;
    gainer = (float) sqrt(kScale / E1Z_STEP);
    for (i = 0; i < E1Z_NCH; i++) {
        /* float products and float sqrt, as in CalculateBandwidthInHz */
        float bw = (float) sqrt((double) (zfreq(i + 1) * zfreq(i)))
                   - (float) sqrt((double) (zfreq(i - 1) * zfreq(i)));
        float wm1, f;
        zw_window[i] = (float) pow(kWindow, bw * kBandwidthMagic);
        wm1 = 1.0f - zw_window[i];
        f = zfreq(i) * kHzToRad;
        zw_gain[i] = gainer * (wm1 * wm1 * wm1) * zfreq(i) / bw;
        zw_rot0[0][i] = (float) cos((double) f);
        zw_rot0[1][i] = (float) -sin((double) f);
    }
    for (i = 0; i < E1Z_STEP; i++) {
        float arg = 8.0246040186567118f * ((2.0f / E1Z_STEP) * (i + 0.5f) - 1.0f);
        zw_dw[i] = 1.0f / (1.0f + (float) exp((double) arg));
    }
#ifdef E1_HAVE_AVX2_PATH
    if (cpu_avx2() && !getenv("HMP3_E1_NOAVX2"))
        rot_chunk = rot_chunk_avx2;
#endif
    zw_ready = 1;
}


/* FIR kernels and resonator: one output per input once 32 samples have been
   seen (zimtohrli's forward 32-sample window); returns outputs written */
int e1z_fir_push(E1ZAna *a, const float *x, int n, float *sig)
{
    int k, i, m = 0;
    for (k = 0; k < n; k++) {
        float *in, d1, d2;
        float p1[8], p2[8];
        a->fir[a->firw] = a->fir[a->firw + 32] = x[k];
        a->firw = (a->firw + 1) & 31;
        if (a->nfill < 32) {
            if (++a->nfill < 32)
                continue;
        }
        in = a->fir + a->firw;          /* 32 newest samples, oldest first */
        /* 8 partial sums, then their total (vectorizes, and is the order
           zimtohrli's Dot32 uses with 8 lanes) */
        for (i = 0; i < 8; i++) {
            p1[i] = in[i] * reso_kernel[i];
            p2[i] = in[i] * linear_kernel[i];
        }
        for (i = 8; i < 32; i += 8) {
            int j;
            for (j = 0; j < 8; j++) {
                p1[j] += in[i + j] * reso_kernel[i + j];
                p2[j] += in[i + j] * linear_kernel[i + j];
            }
        }
        d1 = ((p1[0] + p1[4]) + (p1[2] + p1[6])) + ((p1[1] + p1[5]) + (p1[3] + p1[7]));
        d2 = ((p2[0] + p2[4]) + (p2[2] + p2[6])) + ((p2[1] + p2[5]) + (p2[3] + p2[7]));
        a->res0 = 0.97018703367139569f * a->res0 + -0.02209312182872265f * a->res1 + d1;
        a->res1 += a->res0;
        sig[m++] = a->res0 + d2;
    }
    return m;
}

/* n more outputs with an all-zero FIR window: the resonator ringing only */
void e1z_res_tail(E1ZAna *a, int n, float *sig)
{
    int k;
    for (k = 0; k < n; k++) {
        a->res0 = 0.97018703367139569f * a->res0 + -0.02209312182872265f * a->res1;
        a->res1 += a->res0;
        sig[k] = a->res0;
    }
}

/* rotators and loudness on filtered samples; returns steps completed */
int e1z_rot_push(E1ZAna *a, const float *sig, int m, float *steps)
{
    int ns = rot_chunk(a, sig, m, steps), t;
    for (t = 0; t < ns; t++)
        loudness(steps + (size_t) t * E1Z_NCH);
    return ns;
}

/* steps must have room for (a->dix + n) / E1Z_STEP + 1 steps */
int e1z_ana_push(E1ZAna *a, const float *x, int n, float *steps)
{
    float sig[1024];
    int ns = 0;
    while (n > 0) {
        int chunk = n > 1024 ? 1024 : n;
        int m = e1z_fir_push(a, x, chunk, sig);
        ns += e1z_rot_push(a, sig, m, steps + (size_t) ns * E1Z_NCH);
        x += chunk;
        n -= chunk;
    }
    return ns;
}

/* emits the partially accumulated step after 31 zeros (end of stream) */
int e1z_ana_flush(E1ZAna *a, float *steps)
{
    static const float zeros[31] = { 0 };
    int ns = 0;
    if (a->nfill > 0)
        ns = e1z_ana_push(a, zeros, 31, steps);
    if (a->dix > 0) {
        int i;
        for (i = 0; i < E1Z_NCH; i++)
            a->cur[i] += a->nxt[i];
        memcpy(steps + E1Z_NCH * ns, a->cur, sizeof(float) * E1Z_NCH);
        loudness(steps + E1Z_NCH * ns);
        ns++;
        a->dix = 0;
    }
    return ns;
}

/*------------------------------------------------------------------------
 * Local NSIM.
 *
 * ref/dis hold steps [t_first, t_last] (128 floats each), t_first >= 0.
 * Cells t in [t0, t1] are scored; the windows reach 14 steps back (the mean
 * of a value is taken over its own trailing 8 x 5 window, the variance over
 * the trailing window of those deviations), so t_first must be
 * <= max(0, t0 - 14). Windows at the start of the signal and at the low
 * channel edge are truncated but still divided by 40, as in zimtohrli.
 * Returns sum over cells of (1 - nsim); if given, cell_sum_out[t - t0] gets
 * each step's sum and chan_sum_out[c] (not cleared) each channel's.
 */
#define NSIM_SW 8
#define NSIM_CW 5

static double e1_pow(double x, double p)
{
#ifdef E1_OWN_MATH
    return e1_exp(p * e1_log(x));
#else
    return pow(x, p);
#endif
}

double e1z_nsim_local(const float *ref, const float *dis, int t_first,
                      int t0, int t1, double *cell_sum_out, double *chan_sum_out)
{
    /* workspace: up to E1Z_MAXWIN steps (not reentrant) */
    static float ma[E1Z_MAXWIN][E1Z_NCH], mb[E1Z_MAXWIN][E1Z_NCH];
    static float da[E1Z_MAXWIN][E1Z_NCH], db[E1Z_MAXWIN][E1Z_NCH];
    float rowa[E1Z_NCH], rowb[E1Z_NCH];
    const int nmean0 = (t0 - (NSIM_SW - 1) > 0) ? t0 - (NSIM_SW - 1) : 0;
    const float rc = 1.0f / (NSIM_SW * NSIM_CW);
    const float C1 = 26.426389124321354f, C3 = 1.9522719384622791f;
    const float C8 = 0.6325126087671703f;
    const double P0 = 1.0500187278772866, P1 = 0.25808223975919764;
    int t, c, tt;
    double total = 0.0;

    if (t1 - t_first + 1 > E1Z_MAXWIN)
        return -1.0;
    /* means and deviations for steps nmean0..t1 */
    for (t = nmean0; t <= t1; t++) {
        const int it = t - t_first;
        for (c = 0; c < E1Z_NCH; c++) {
            rowa[c] = 0.0f;
            rowb[c] = 0.0f;
        }
        for (tt = t - (NSIM_SW - 1); tt <= t; tt++) {
            const float *ra, *rb;
            if (tt < 0)
                continue;
            ra = ref + (size_t) (tt - t_first) * E1Z_NCH;
            rb = dis + (size_t) (tt - t_first) * E1Z_NCH;
            for (c = 0; c < E1Z_NCH; c++) {
                rowa[c] += ra[c];
                rowb[c] += rb[c];
            }
        }
        {
            float sa = 0.0f, sb = 0.0f;
            const float *va = ref + (size_t) it * E1Z_NCH;
            const float *vb = dis + (size_t) it * E1Z_NCH;
            for (c = 0; c < E1Z_NCH; c++) {
                sa += rowa[c];
                sb += rowb[c];
                if (c >= NSIM_CW) {
                    sa -= rowa[c - NSIM_CW];
                    sb -= rowb[c - NSIM_CW];
                }
                ma[it][c] = sa * rc;
                mb[it][c] = sb * rc;
                da[it][c] = va[c] - ma[it][c];
                db[it][c] = vb[c] - mb[it][c];
            }
        }
    }
    /* variance, covariance and the cell value for t0..t1 */
    for (t = t0; t <= t1; t++) {
        float va_r[E1Z_NCH], vb_r[E1Z_NCH], cv_r[E1Z_NCH];
        const int it = t - t_first;
        double rowsum = 0.0;
        for (c = 0; c < E1Z_NCH; c++)
            va_r[c] = vb_r[c] = cv_r[c] = 0.0f;
        for (tt = t - (NSIM_SW - 1); tt <= t; tt++) {
            const int j = tt - t_first;
            if (tt < 0)
                continue;
            for (c = 0; c < E1Z_NCH; c++) {
                va_r[c] += da[j][c] * da[j][c];
                vb_r[c] += db[j][c] * db[j][c];
                cv_r[c] += da[j][c] * db[j][c];
            }
        }
        {
            float sva = 0.0f, svb = 0.0f, scv = 0.0f;
            for (c = 0; c < E1Z_NCH; c++) {
                float var_a, var_b, cov, mua, mub, inten_b, st;
                double inten, struc;
                sva += va_r[c];
                svb += vb_r[c];
                scv += cv_r[c];
                if (c >= NSIM_CW) {
                    sva -= va_r[c - NSIM_CW];
                    svb -= vb_r[c - NSIM_CW];
                    scv -= cv_r[c - NSIM_CW];
                }
                var_a = sva * rc;
                var_b = svb * rc;
                cov = scv * rc;
                mua = ma[it][c];
                mub = mb[it][c];
                inten_b = (2.0f * sqrtf(mua * mub) + C1)
                    / (fabsf(mua) + fabsf(mub) + C1);
                inten = e1_pow(inten_b, P0);
                st = (cov + C3) / (sqrtf(var_a) * sqrtf(var_b) + C3);
                if (st < C8)
                    st = C8;
                struc = e1_pow(st, P1);
                {
                    const double cl = 1.0 - (double) (float) inten * (double) (float) struc;
                    rowsum += cl;
                    if (chan_sum_out)
                        chan_sum_out[c] += cl;
                }
            }
        }
        if (cell_sum_out)
            cell_sum_out[t - t0] = rowsum;
        total += rowsum;
    }
    return total;
}
