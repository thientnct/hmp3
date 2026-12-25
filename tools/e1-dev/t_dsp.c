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
 *     2026-10  created: checks of the in-encoder decoder, resampler and
 *                 Zimtohrli port
 *     2026-11-25  license and change notices
 *   
 * ***** END LICENSE BLOCK ***** */  

/* standalone checks of e1dec.c / e1zim.c pieces */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "e1.h"
void window(const float vbuf[]);
void fidct_L3(float c[]);
int fidct_init(void);
static float *readf(const char *p, long *n){ FILE*f=fopen(p,"rb"); fseek(f,0,SEEK_END); long b=ftell(f); fseek(f,0,SEEK_SET); float*x=malloc(b); fread(x,1,b,f); fclose(f); *n=b/4; return x; }
static void writef(const char *p, const float *x, long n){ FILE*f=fopen(p,"wb"); fwrite(x,4,n,f); fclose(f); }
int main(int argc, char **argv){
  long n; float *x;
  if(!strcmp(argv[1],"pr")){            /* analysis (hmp3) -> synthesis (e1) */
    int nsb = atoi(argv[4]);
    x = readf(argv[2], &n);
    long ns = n/32; float *y = calloc(ns*32, 4); float rb[544]; memset(rb,0,sizeof rb);
    E1DecCh d; e1d_init(); e1d_ch_init(&d); fidct_init();
    for(long s=0;s<ns;s++){ float tmp[32*18], sb[32];
      memmove(rb+32, rb, 512*4); for(int j=0;j<32;j++) rb[31-j]=x[32*s+j];
      window(rb); fidct_L3(tmp); for(int k=0;k<32;k++) sb[k]= k<nsb? tmp[18*k]:0.0f;
      e1d_synth_slot(&d, sb, y+32*s); }
    writef(argv[3], y, ns*32);
  } else if(!strcmp(argv[1],"rs")){     /* resample in_rate out_rate */
    E1Rs r; x = readf(argv[2], &n); if(!e1rs_init(&r, atoi(argv[4]), atoi(argv[5]))) { printf("init fail\n"); return 1; }
    float *y = malloc((n*r.up/r.down+64)*4); long no=0;
    for(long k=0;k<n;k+=1000){ int m = (n-k<1000)? (int)(n-k):1000; no += e1rs_push(&r, x+k, m, y+no); }
    float z[64]={0}; no += e1rs_push(&r, z, 32, y+no);
    writef(argv[3], y, no); printf("rs out %ld\n", no);
  } else if(!strcmp(argv[1],"zim")){    /* spectrogram of a 48k signal */
    E1ZAna a; e1z_init(); e1z_ana_init(&a); x = readf(argv[2], &n);
    float *st = malloc(((n/564)+4)*128*4); long ns=0;
    for(long k=0;k<n;k+=777){ int m = (n-k<777)? (int)(n-k):777; ns += e1z_ana_push(&a, x+k, m, st+128*ns); }
    ns += e1z_ana_flush(&a, st+128*ns);
    writef(argv[3], st, ns*128); printf("steps %ld\n", ns);
  } else if(!strcmp(argv[1],"nsim")){   /* distance between two spectrograms (diag) */
    long na, nb; float *a=readf(argv[2],&na), *b=readf(argv[3],&nb); long T=na/128; if(nb/128<T) T=nb/128;
    double tot=0; int chunk=40;
    for(int t0=0;t0<T;t0+=chunk){ int t1=t0+chunk-1; if(t1>T-1) t1=T-1; int tf=t0-14<0?0:t0-14;
      tot += e1z_nsim_local(a+128*tf, b+128*tf, tf, t0, t1, NULL); }
    printf("dist %.9g\n", tot/(T*128.0));
  }
  return 0;
}
