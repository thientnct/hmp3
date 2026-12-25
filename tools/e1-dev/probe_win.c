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
 *     2026-10  created: test that recovers the synthesis window from the
 *                 encoder's analysis code
 *     2026-11-25  license and change notices
 *   
 * ***** END LICENSE BLOCK ***** */  

/* Probe hmp3's analysis (window + fidct_L3) with impulses and recover the
   standard window C[n]: S[k] = sum_n M[k][n%64] C[n] X[n], X[n] = vbuf[n]. */
#include <stdio.h>
#include <string.h>
#include <math.h>
void window(const float vbuf[]);
void fidct_L3(float c[]);
int fidct_init(void);
int main(void){
  static float vbuf[1024], out[32*18];
  double C[512]; int ok=1;
  fidct_init();
  for(int p=0;p<512;p++){
    memset(vbuf,0,sizeof vbuf); vbuf[p]=1.0f;
    memset(out,0,sizeof out);
    window(vbuf); fidct_L3(out);
    /* least squares C[p] from S[k] = M[k][p%64]*C */
    double num=0,den=0;
    for(int k=0;k<32;k++){ double m=cos((2*k+1)*((p%64)-16)*M_PI/64.0); num+=m*out[18*k]; den+=m*m; }
    C[p]= den>1e-9? num/den : 0.0;
    double res=0, en=0;
    for(int k=0;k<32;k++){ double m=cos((2*k+1)*((p%64)-16)*M_PI/64.0); double r=out[18*k]-m*C[p]; res+=r*r; en+=out[18*k]*(double)out[18*k]; }
    if(den>1e-9 && en>0 && res/en>1e-10){ ok=0; printf("p=%d resid %.3g\n",p,res/en); }
    if(den<=1e-9 && en>1e-20){ printf("p=%d dont-care but energy %.3g\n",p,en); }
  }
  printf("model fit %s\n", ok?"OK":"BAD");
  for(int p=0;p<16;p++) printf("C[%d]=%.9f\n",p,C[p]);
  printf("C[256]=%.9f C[255]=%.9f C[257]=%.9f\n",C[256],C[255],C[257]);
  /* symmetry check: C[512-i] = -C[i] if i%64 else C[i] */
  double maxrel=0;
  for(int i=1;i<256;i++){ if(i%64==48||(512-i)%64==48) continue;
     double s = (i%64)? -C[i] : C[i]; double d=fabs(C[512-i]-s)/(fabs(C[i])+1e-12); if(fabs(C[i])>1e-7 && d>maxrel) maxrel=d; }
  printf("symmetry max rel dev %.3g\n",maxrel);
  FILE*f=fopen("C_hmp3.txt","w"); for(int p=0;p<512;p++) fprintf(f,"%.12e\n",C[p]); fclose(f);
  return 0;
}
