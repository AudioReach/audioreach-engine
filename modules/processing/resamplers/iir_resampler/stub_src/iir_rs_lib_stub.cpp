/* ======================================================================== */
/**
   @file iir_rs_lib_stub.cpp
   Stub implementation of the IIR resampler library API.

   The prebuilt libiir_resampler.a is not part of this tree. These stubs
   let users of iir_rs_lib.h (pcm_mf_cnv: MFC, PCM_CNV, PCM_DEC, PCM_ENC)
   build and run. Resampler memory allocation fails with AR_EUNSUPPORTED,
   so sample rate conversion through this library is rejected cleanly.
   Use MFC_OSRC for sample rate conversion.
*/

/*=========================================================================
Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
SPDX-License-Identifier: BSD-3-Clause
========================================================================= */

/*------------------------------------------------------------------------
 * Include files
 * -----------------------------------------------------------------------*/
#include "iir_rs_lib.h"

/*------------------------------------------------------------------------
 * Function definitions
 * -----------------------------------------------------------------------*/
void iir_rs_lib_deinit(iir_rs_lib_t *iir_rs_ptr)
{
   (void)iir_rs_ptr;
}

ar_result_t iir_rs_process(iir_rs_lib_t *iir_rs_ptr,
                           int8 **       input_data_ptr,
                           int8 **       output_data_ptr,
                           uint32        num_in_samples,
                           uint32        num_out_samples)
{
   (void)iir_rs_ptr;
   (void)input_data_ptr;
   (void)output_data_ptr;
   (void)num_in_samples;
   (void)num_out_samples;
   return AR_EUNSUPPORTED;
}

ar_result_t iir_rs_lib_clear_algo_memory(iir_rs_lib_t *iir_rs_ptr)
{
   (void)iir_rs_ptr;
   return AR_EOK;
}

ar_result_t iir_rs_lib_allocate_memory(iir_rs_lib_t *iir_rs_ptr,
                                       uint32_t      inp_sampling_rate,
                                       uint32_t      out_sampling_rate,
                                       uint32_t      num_channels,
                                       uint32_t      bits_per_sample,
                                       uint32_t      frame_length_ms,
                                       uint32_t      heap_id)
{
   (void)iir_rs_ptr;
   (void)num_channels;
   (void)bits_per_sample;
   (void)frame_length_ms;
   (void)heap_id;
   AR_MSG(DBG_ERROR_PRIO,
          "IIR_RS_STUB: IIR resampler not supported in this build (%lu -> %lu Hz), use MFC_OSRC",
          inp_sampling_rate,
          out_sampling_rate);
   return AR_EUNSUPPORTED;
}

uint32_t iir_rs_lib_get_kpps(iir_rs_lib_t *iir_rs_ptr, uint32_t input_samp_rate, uint32_t output_samp_rate)
{
   (void)iir_rs_ptr;
   (void)input_samp_rate;
   (void)output_samp_rate;
   return 0;
}

uint32_t iir_rs_lib_get_delay(iir_rs_lib_t *iir_rs_ptr, uint32_t input_samp_rate, uint32_t output_samp_rate)
{
   (void)iir_rs_ptr;
   (void)input_samp_rate;
   (void)output_samp_rate;
   return 0;
}

uint32_t iir_rs_lib_get_bw(iir_rs_lib_t *iir_rs_ptr, uint32_t input_samp_rate)
{
   (void)iir_rs_ptr;
   (void)input_samp_rate;
   return 0;
}
