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
 *     2026-10-30  created: model and allocation constants gathered in one
 *                 tuning table; quantizer zero-threshold and in-band
 *                 flatness tuning entries; Zimtohrli-tuned table values
 *                 (ZT1); short blocks keep the stock noise target;
 *                 recalibration (ZT1.1)
 *     2026-10-31  Zimtohrli-scored allocation search with safeguards (-E1,
 *                 -E1Z)
 *     2026-11-25  license and change notices
 *   
 * ***** END LICENSE BLOCK ***** */  

/*
 * ztune.c - tuning tables for the Helix MP3 encoder, see pub/ztune.h
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ztune.h"

typedef struct
{
    const char *name;
    double stock;
} ZT_DEF;

static const ZT_DEF zt_def[ZT_N] = {
    { "MNR_OFF", 0.0 },
    { "NT_K0", 0.0 }, { "NT_K1", 0.0 }, { "NT_K2", 0.0 }, { "NT_K3", 0.0 },
    { "NT_K4", 0.0 }, { "NT_K5", 0.0 }, { "NT_K6", 0.0 }, { "NT_K7", 0.0 },
    { "SM_SNRMUL", 1.3 },
    { "SM_OFF", -850.0 },
    { "SM_DVTHR", 500.0 },
    { "SM_DMIN", -2000.0 },
    { "SM_DMAX", 600.0 },
    { "SM_DADD", 300.0 },
    { "SM_DMREF", 300.0 },
    { "SM_DMDIV", 16.0 },
    { "SM_DMSTART", 13.0 },
    { "SM_SNRFLOOR", -200.0 },
    { "PE_MUL", 2.0 },
    { "PE_FLOOR", 0.1 },
    { "SPR_T1", 1.2 },
    { "SPR_T2", 1.2 },
    { "SPR_LDT", 0.5 / 7.0 },
    { "SPR_HDT", 22.5 },
    { "ALPHA", 0.30 },
    { "ATH_DB", 0.0 },
    { "TEST1", 6.0 },
    { "DROP_T", 300.0 },
    { "DROP_S", 0.375 },
    { "MS_XNT", 300.0 },
    { "MS_SB", 200.0 },
    { "MS_SBN", 16.0 },
    { "MS_BIAS", 0.0 },
    { "SHORT_MNR", 400.0 },
    { "SBT_OFF", 0.0 },
    { "TON_K", 0.0 },
    { "TON_REF", 0.0 },
    { "TON_MAX", 0.0 },
    { "Q0", 0.0946 },
    { "FLAT_K", 0.0 },
    { "FLAT_REF", 600.0 },
    { "FLAT_MAX", 0.0 },
};

/* Zimtohrli-tuned values: entries not listed here keep their stock value.
   Filled in from the fit (see the README for how it was made). */
typedef struct
{
    int id;
    double value;
} ZT_SETV;

static const ZT_SETV zt_tuned[] = {
    { ZT_MNR_OFF, -245.0 },   /* calibration: -V62 keeps A1's bitrate on the 40 clips, stock 0.0 */
    { ZT_NT_K0, -25.0 },   /* noise target offset, mb (+ = more noise): sfb 0, ~80 Hz, stock 0 */
    { ZT_NT_K1, -87.0 },   /* ... sfb 3, ~0.5 kHz, stock 0 */
    { ZT_NT_K2, -17.0 },   /* ... sfb 6, ~1.0 kHz, stock 0 */
    { ZT_NT_K3, 99.0 },   /* ... sfb 9, ~1.8 kHz, stock 0 */
    { ZT_NT_K4, -130.0 },   /* ... sfb 12, ~3.1 kHz, stock 0 */
    { ZT_NT_K5, -34.0 },   /* ... sfb 15, ~5.7 kHz, stock 0 */
    { ZT_NT_K6, -4.0 },   /* ... sfb 18, ~10 kHz, stock 0 */
    { ZT_NT_K7, 37.0 },   /* ... sfb 21, 16 kHz; linear in between, stock 0 */
    { ZT_SM_SNRMUL, 0.95 },   /* granule masking offset: weight of mean snr, stock 1.3 */
    { ZT_SM_OFF, -831.0 },   /* granule masking offset: constant, mb, stock -850 */
    { ZT_SM_DVTHR, 624.0 },   /* granule masking offset: snr ripple threshold, mb, stock 500 */
    { ZT_SM_DMREF, 482.0 },   /* high-band masking tilt reference, mb, stock 300 */
    { ZT_SM_DMDIV, 26.0 },   /* high-band masking tilt divisor, stock 16 */
    { ZT_SM_DMSTART, 16.0 },   /* high-band masking tilt start band, stock 13 */
    { ZT_PE_FLOOR, 0.096 },   /* pre-echo floor (fraction of mask), stock 0.1 */
    { ZT_SPR_T1, 1.62 },   /* spreading slope, lower bands masking higher, stock 1.2 */
    { ZT_SPR_T2, 1.25 },   /* spreading slope, higher bands masking lower, stock 1.2 */
    { ZT_SPR_LDT, 0.119 },   /* spreading slope increase below 7 bark, stock 0.07142857142857142 */
    { ZT_SPR_HDT, 21.5 },   /* bark above which the downward slope steepens, stock 22.5 */
    { ZT_ATH_DB, -7.9 },   /* absolute threshold of hearing in the model, dB, stock 0.0 */
    { ZT_DROP_T, 285.0 },   /* dropout protection threshold, mb, stock 300 */
    { ZT_DROP_S, 0.24 },   /* dropout protection slope, stock 0.375 */
    { ZT_MS_XNT, 356.0 },   /* M/S: noise target over min(L,R), mb, stock 300 */
    { ZT_MS_SB, 245.0 },   /* M/S: extra mid margin when side is below target, mb, stock 200 */
    { ZT_MS_SBN, 21.0 },   /* M/S: ... applied below this coder band, stock 16 */
    { ZT_TON_K, 0.046 },   /* tonal bands: noise target reduction per mb of peak/mean, stock 0.0 */
    { ZT_TON_REF, 500.0 },   /* tonal bands: peak/mean treated as noise-like, mb, stock 0 */
    { ZT_TON_MAX, 500.0 },   /* tonal bands: largest reduction, mb, stock 0 */
    { ZT_Q0, 0.133 },   /* quantizer 0 -> 1 threshold offset, stock 0.0946 */
    { -1, 0.0 }                 /* end */
};

double zt[ZT_N];
int zt_mode = 0;
static int zt_forced = -1;

void
zt_force ( int mode )
{
    zt_forced = mode;
}

static int nt_off[22];

static void
zt_apply_env_set ( const char *s )
{
    char buf[4096];
    char *tok, *end, *eq;
    int i, n;

    if ( s == NULL )
        return;
    strncpy ( buf, s, sizeof ( buf ) - 1 );
    buf[sizeof ( buf ) - 1] = 0;
    n = ( int ) strlen ( buf );
    for ( i = 0; i < n; i++ )
        if ( buf[i] == ',' || buf[i] == ';' || buf[i] == ' ' )
            buf[i] = 0;
    for ( tok = buf; tok < buf + n; tok = end + 1 )
    {
        end = tok + strlen ( tok );
        if ( *tok == 0 )
            continue;
        eq = strchr ( tok, '=' );
        if ( eq == NULL )
            continue;
        *eq = 0;
        for ( i = 0; i < ZT_N; i++ )
        {
            if ( strcmp ( tok, zt_def[i].name ) == 0 )
            {
                zt[i] = atof ( eq + 1 );
                break;
            }
        }
        if ( i == ZT_N )
            fprintf ( stderr, "\n HMP3_ZT_SET: unknown name %s", tok );
    }
}

int
zt_setup ( int mpeg1_vbr )
{
    int i, k;
    const char *e;
    static const int knot[8] = { 0, 3, 6, 9, 12, 15, 18, 21 };

    for ( i = 0; i < ZT_N; i++ )
        zt[i] = zt_def[i].stock;

    zt_mode = mpeg1_vbr ? 1 : 0;
    e = getenv ( "HMP3_ZT" );
    if ( e != NULL && e[0] == '0' )
        zt_mode = 0;
    if ( zt_forced >= 0 )
        zt_mode = mpeg1_vbr ? zt_forced : 0;

    if ( zt_mode )
    {
        for ( i = 0; zt_tuned[i].id >= 0; i++ )
            zt[zt_tuned[i].id] = zt_tuned[i].value;
        zt_apply_env_set ( getenv ( "HMP3_ZT_SET" ) );
    }

    l3math_set_q0 ( ( float ) zt[ZT_Q0] );

    /* noise target offsets per coder band, linear between knots */
    for ( k = 0; k < 7; k++ )
    {
        for ( i = knot[k]; i <= knot[k + 1]; i++ )
        {
            double a = zt[ZT_NT_K0 + k], b = zt[ZT_NT_K0 + k + 1];
            double f = ( double ) ( i - knot[k] ) / ( knot[k + 1] - knot[k] );
            double v = a + f * ( b - a );
            nt_off[i] = ( int ) ( v < 0 ? v - 0.5 : v + 0.5 );
        }
    }

    e = getenv ( "HMP3_ZT_PRINT" );
    if ( e != NULL && e[0] == '1' )
    {
        fprintf ( stderr, "\n ztune mode %d:", zt_mode );
        for ( i = 0; i < ZT_N; i++ )
            fprintf ( stderr, "%s%s=%g", ( i % 6 ) ? " " : "\n   ",
                      zt_def[i].name, zt[i] );
        fprintf ( stderr, "\n" );
    }
    return zt_mode;
}

int
zt_nt_offset ( int i )
{
    if ( i < 0 )
        i = 0;
    if ( i > 21 )
        i = 21;
    return nt_off[i];
}
