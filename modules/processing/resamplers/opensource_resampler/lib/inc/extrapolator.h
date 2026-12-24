////////////////////////////////////////////////////////////////////////////
//                        **** EXTRAPOLATOR ****                          //
//                        LPC-Based Extrapolator                          //
//                   Copyright (c) 2025 David Bryant                      //
//                         All Rights Reserved                            //
//      Distributed under the BSD Software License (see license.txt)      //
////////////////////////////////////////////////////////////////////////////

/*
 * Changes from Qualcomm Technologies, Inc. are provided under the following license:
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 * SPDX-License-Identifier: BSD-3-Clause
 */

/*
 * Derived from audio-resampler (https://github.com/dbry/audio-resampler).
 * The license.txt referenced in the original notice above is reproduced
 * in the NOTICES section of the top-level LICENSE file of this project.
 */

// extrapolator.h
// SPF adaptation: removed <stdlib.h>/<stdio.h> and _USE_MATH_DEFINES —
// these are provided by osrc_resampler_port.h included via resampler.h.

#ifndef EXTRAPOLATOR_H
#define EXTRAPOLATOR_H

#include <stdint.h>
#include <string.h>
#include <math.h>

#if defined(PATH_WIDTH) && (PATH_WIDTH==64)
typedef double artsample_t;
#else
typedef float artsample_t;
#endif

#ifndef NCOEFFS
#define NCOEFFS 4
#endif

#ifndef MAXLOOPS
#define MAXLOOPS 100000
#endif

#ifdef __cplusplus
extern "C" {
#endif

double extrapolate_forward (artsample_t *values, int nvalues, int num_to_extrapolate);
double extrapolate_reverse (artsample_t *values, int nvalues, int num_to_extrapolate);

#ifdef __cplusplus
}
#endif

#endif
