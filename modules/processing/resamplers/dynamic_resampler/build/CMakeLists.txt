#[[
   @file CMakeLists.txt

   @brief
   Builds the stub for the hw/sw (FIR) dynamic resampler library.
   The prebuilt libdynamic_resampler.a is not part of this tree; this stub
   provides the hwsw_rs_lib_* / resamp_calc_fixedout API used by pcm_mf_cnv
   (MFC, PCM_CNV, PCM_DEC, PCM_ENC). Use MFC_OSRC for sample rate conversion.

]]
cmake_minimum_required(VERSION 3.10)

#Include directories
set(lib_incs_list
    ${LIB_ROOT}/inc
)

#Add the source files
set(lib_srcs_list
    ${LIB_ROOT}/stub_src/hwsw_rs_lib_stub.cpp
)

#Call spf_build_static_library to generate the static library
spf_build_static_library(dynamic_resampler_stub
                         "${lib_incs_list}"
                         "${lib_srcs_list}"
                         "${lib_defs_list}"
                         "${lib_flgs_list}"
                         "${lib_link_libs_list}"
                        )
