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
 *     2026-10  created: accuracy check of the encoder's fast log/exp/pow
 *     2026-11-25  license and change notices
 *   
 * ***** END LICENSE BLOCK ***** */  

/* accuracy of e1_log / e1_exp / e1_pow vs libm, as float results */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
double e1_log_x(double), e1_exp_x(double), e1_pow_x(double,double);
int main(void){
  long n=0, dl=0, dp0=0, dp1=0; double maxrel=0;
  srand(1);
  for(int i=0;i<2000000;i++){
    double x = 1e5 * (0.5 + rand()/(double)RAND_MAX) * pow(10.0, (rand()%3)-1);
    float a=(float)log(x), b=(float)e1_log_x(x); if(a!=b) dl++;
    double y = 0.3 + 1.2*rand()/(double)RAND_MAX;
    float c=(float)pow(y,1.0500187278772866), d=(float)e1_pow_x(y,1.0500187278772866); if(c!=d) dp0++;
    float e2=(float)pow(y,0.25808223975919764), f=(float)e1_pow_x(y,0.25808223975919764); if(e2!=f) dp1++;
    double r=fabs(e1_pow_x(y,0.25808223975919764)/pow(y,0.25808223975919764)-1); if(r>maxrel) maxrel=r;
    n++;
  }
  printf("float results differing from libm: log %ld, pow(P0) %ld, pow(P1) %ld of %ld; max rel err (double) %.3g\n", dl, dp0, dp1, n, maxrel);
  return 0;
}
