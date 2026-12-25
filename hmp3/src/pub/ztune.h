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
 *                 flatness tuning entries
 *     2026-10-31  Zimtohrli-scored allocation search with safeguards (-E1,
 *                 -E1Z)
 *     2026-11-25  comment edits; license and change notices
 *   
 * ***** END LICENSE BLOCK ***** */  

/*
 * ztune.h - tuning constants of the Helix MP3 encoder's psychoacoustic model
 * and bit allocation, gathered in one table so they can be re-fitted.
 *
 * The "stock" set reproduces hmp3 5.2.4 + A1 bit for bit. The "zt" set was
 * fitted in October 2026 against the Zimtohrli perceptual metric
 * (google/zimtohrli with the fixes-v1 patches) at -V62, MPEG-1 VBR,
 * joint stereo, 44.1 kHz, on the 40 clips of the 2014 public multiformat
 * listening test, with a third of the clips held out of the fit.
 *
 * Selection (environment, read once per encoder init):
 *   HMP3_ZT=0          stock constants (output identical to A1)
 *   HMP3_ZT=1          Zimtohrli-tuned constants (default for MPEG-1 VBR)
 *   HMP3_ZT_SET="NAME=value,NAME=value"   override single entries (testing)
 *   HMP3_ZT_PRINT=1    print the active table to stderr
 * CBR, MPEG-2/2.5 and every mode other than MPEG-1 VBR always use stock.
 */
#ifndef _ZTUNE_H_
#define _ZTUNE_H_

#ifdef __cplusplus
extern "C"
{
#endif

    enum
    {
        ZT_MNR_OFF = 0,     /* VBR MNR offset in mb (100 mb = 1 dB), + = more bits, like a higher -V */
        ZT_NT_K0,           /* long-block noise target offset (mb) at sfb 0; + = more noise */
        ZT_NT_K1,           /* ... at sfb 3 */
        ZT_NT_K2,           /* ... at sfb 6 */
        ZT_NT_K3,           /* ... at sfb 9 */
        ZT_NT_K4,           /* ... at sfb 12 */
        ZT_NT_K5,           /* ... at sfb 15 */
        ZT_NT_K6,           /* ... at sfb 18 */
        ZT_NT_K7,           /* ... at sfb 21; linear in between */
        ZT_SM_SNRMUL,       /* masking offset d = SNRMUL*mean_snr + OFF + ... (1.3) */
        ZT_SM_OFF,          /* (-850 mb) */
        ZT_SM_DVTHR,        /* snr ripple threshold (500 mb) */
        ZT_SM_DMIN,         /* lower clamp of d (-2000 mb) */
        ZT_SM_DMAX,         /* upper clamp of d (600 mb) */
        ZT_SM_DADD,         /* constant added to d (300 mb) */
        ZT_SM_DMREF,        /* high-band tilt dm0 = (DMREF - d) / DMDIV (300) */
        ZT_SM_DMDIV,        /* (16) */
        ZT_SM_DMSTART,      /* tilt starts above this coder band (13) */
        ZT_SM_SNRFLOOR,     /* per-partition snr floor in the mean (-200 mb) */
        ZT_PE_MUL,          /* pre-echo: allowed mask growth vs previous granule (2.0) */
        ZT_PE_FLOOR,        /* pre-echo: floor as fraction of current mask (0.1) */
        ZT_SPR_T1,          /* spreading slope factor, lower masks higher (1.2) */
        ZT_SPR_T2,          /* spreading slope factor, higher masks lower (1.2) */
        ZT_SPR_LDT,         /* low-frequency slope increase per bark below 7 bark (0.5/7) */
        ZT_SPR_HDT,         /* bark above which the downward slope steepens (22.5) */
        ZT_ALPHA,           /* non-linear (power law) mask summation exponent (0.30) */
        ZT_ATH_DB,          /* absolute threshold offset in dB (0) */
        ZT_TEST1,           /* noise target smoothing f/16 toward band average (6) */
        ZT_DROP_T,          /* dropout prevention below this target snr (300 mb) */
        ZT_DROP_S,          /* dropout prevention slope (0.375) */
        ZT_MS_XNT,          /* M/S noise target over min(L,R) target (300 mb) */
        ZT_MS_SB,           /* extra mid-channel margin when side is below target (200 mb) */
        ZT_MS_SBN,          /* ... applied to coder bands below this (16) */
        ZT_MS_BIAS,         /* bias of the M/S decision (0; + = more M/S) */
        ZT_SHORT_MNR,       /* VBR short-block MNR over long-block MNR (400 mb) */
        ZT_SBT_OFF,         /* offset added to the short block threshold (0 mb) */
        ZT_TON_K,           /* tonality: noise target lowered by TON_K*(peak/mean - TON_REF) */
        ZT_TON_REF,         /*   peak-to-mean ratio (mb) treated as noise-like */
        ZT_TON_MAX,         /*   largest reduction (mb) */
        ZT_Q0,              /* quantizer: 0 -> 1 threshold is 0.5 + Q0 in x^(3/4) units (0.0946) */
        ZT_FLAT_K,          /* flatness: noise target lowered by FLAT_K*(-sfm - FLAT_REF) */
        ZT_FLAT_REF,        /*   spectral flatness (mb below 0) treated as noise-like */
        ZT_FLAT_MAX,        /*   largest reduction (mb) */
        ZT_N
    };

    extern double zt[ZT_N];
    extern int zt_mode;         /* 0 = stock, 1 = Zimtohrli-tuned */

    /* select the table; call once per encoder init before the model tables
       are built. mpeg1_vbr = 1 for MPEG-1 VBR; returns zt_mode */
    int zt_setup ( int mpeg1_vbr );

    /* command line choice of the table: -1 = default (tuned for MPEG-1 VBR
       unless HMP3_ZT=0), 0 = stock, 1 = tuned; overrides HMP3_ZT */
    void zt_force ( int mode );

    /* sets the quantizer's zero threshold (l3math.c) */
    void l3math_set_q0 ( float q0 );

    /* long-block noise target offset (mb) of coder band i (0..21) */
    int zt_nt_offset ( int i );

#ifdef __cplusplus
}
#endif

#endif /* _ZTUNE_H_ */
