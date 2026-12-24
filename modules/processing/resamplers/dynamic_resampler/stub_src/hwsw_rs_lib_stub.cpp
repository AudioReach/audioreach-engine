/* ======================================================================== */
/**
   @file hwsw_rs_lib_stub.cpp
   Stub implementation of the hw/sw (FIR) dynamic resampler library API.

   The prebuilt libdynamic_resampler.a is not part of this tree. These stubs
   let users of hwsw_rs_lib.h (pcm_mf_cnv: MFC, PCM_CNV, PCM_DEC, PCM_ENC)
   build and run. Resampler creation fails with AR_EUNSUPPORTED, so sample
   rate conversion through this library is rejected cleanly. Use MFC_OSRC
   for sample rate conversion.
*/

/*=========================================================================
Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
SPDX-License-Identifier: BSD-3-Clause
========================================================================= */

/*------------------------------------------------------------------------
 * Include files
 * -----------------------------------------------------------------------*/
#include "hwsw_rs_lib.h"

/*------------------------------------------------------------------------
 * Function definitions
 * -----------------------------------------------------------------------*/
void hwsw_rs_lib_init(hwsw_resampler_lib_t *hwsw_rs_lib)
{
   (void)hwsw_rs_lib;
}

ar_result_t hwsw_rs_lib_deinit(hwsw_resampler_lib_t *hwsw_rs_ptr)
{
   (void)hwsw_rs_ptr;
   return AR_EOK;
}

void hwsw_rs_lib_process_get_hw_process_info(hwsw_resampler_lib_t *hwsw_rs_ptr,
                                             uint32_t              input_actual_samples,
                                             uint32_t              output_max_samples,
                                             uint32_t *            input_samples_to_consume_ptr,
                                             uint32_t *            output_samples_to_generate_ptr)
{
   (void)hwsw_rs_ptr;
   (void)input_actual_samples;
   (void)output_max_samples;

   if (NULL != input_samples_to_consume_ptr)
   {
      *input_samples_to_consume_ptr = 0;
   }
   if (NULL != output_samples_to_generate_ptr)
   {
      *output_samples_to_generate_ptr = 0;
   }
}

ar_result_t hwsw_rs_lib_process(hwsw_resampler_lib_t *hwsw_rs_ptr,
                                capi_buf_t *          input_buf_ptr,
                                capi_buf_t *          output_buf_ptr,
                                uint32_t              input_num_bufs,
                                uint32_t              output_num_bufs,
                                uint32_t              heap_id)
{
   (void)hwsw_rs_ptr;
   (void)input_buf_ptr;
   (void)output_buf_ptr;
   (void)input_num_bufs;
   (void)output_num_bufs;
   (void)heap_id;
   return AR_EUNSUPPORTED;
}

ar_result_t hwsw_rs_lib_check_create_resampler_instance(hwsw_resampler_lib_t *hwsw_rs_ptr, uint32_t heap_id)
{
   (void)hwsw_rs_ptr;
   (void)heap_id;
   AR_MSG(DBG_ERROR_PRIO, "HWSW_RS_STUB: FIR/dynamic resampler not supported in this build, use MFC_OSRC");
   return AR_EUNSUPPORTED;
}

void hwsw_rs_set_lib_mf(hwsw_resampler_lib_t *hwsw_rs_ptr, hwsw_rs_media_fmt_t *inp_mf)
{
   (void)hwsw_rs_ptr;
   (void)inp_mf;
}

void hwsw_rs_lib_set_dm_config(hwsw_resampler_lib_t *hwsw_rs_ptr, uint32_t dm_mode, uint32_t fixed_out_samples)
{
   (void)hwsw_rs_ptr;
   (void)dm_mode;
   (void)fixed_out_samples;
}

void hwsw_rs_lib_set_config(uint32_t              use_hwrs,
                            uint16_t              dyn_mode,
                            uint16_t              delay,
                            hwsw_resampler_lib_t *hwsw_rs_ptr,
                            bool_t *              update_rs)
{
   (void)use_hwrs;
   (void)dyn_mode;
   (void)delay;
   (void)hwsw_rs_ptr;
   (void)update_rs;
}

ar_result_t hwsw_rs_lib_set_hwrs_suspend_resume(bool_t is_suspend, hwsw_resampler_lib_t *hwsw_rs_ptr, uint32_t *create_rs)
{
   (void)is_suspend;
   (void)hwsw_rs_ptr;

   if (NULL != create_rs)
   {
      *create_rs = 0;
   }
   return AR_EOK;
}

uint32_t hwsw_rs_lib_get_kpps(hwsw_resampler_lib_t *hwsw_rs_ptr)
{
   (void)hwsw_rs_ptr;
   return 0;
}

uint32_t hwsw_rs_lib_get_bw(hwsw_resampler_lib_t *hwsw_rs_ptr)
{
   (void)hwsw_rs_ptr;
   return 0;
}

uint32_t hwsw_rs_lib_get_alg_delay(hwsw_resampler_lib_t *hwsw_rs_ptr)
{
   (void)hwsw_rs_ptr;
   return 0;
}

ar_result_t hwsw_rs_lib_algo_reset(hwsw_resampler_lib_t *hwsw_rs_ptr)
{
   (void)hwsw_rs_ptr;
   return AR_EOK;
}

int32 resamp_calc_fixedout(void *pRS, int32 out_samples)
{
   (void)pRS;
   (void)out_samples;
   return 0;
}
