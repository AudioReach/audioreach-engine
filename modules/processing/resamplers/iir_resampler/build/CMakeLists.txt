#[[
   @file CMakeLists.txt

   @brief
   Builds the stub for the IIR resampler library.
   The prebuilt libiir_resampler.a is not part of this tree; this stub
   provides the iir_rs_lib_* API used by pcm_mf_cnv (MFC, PCM_CNV, PCM_DEC,
   PCM_ENC). Use MFC_OSRC for sample rate conversion.

]]
cmake_minimum_required(VERSION 3.10)

#Include directories
set(lib_incs_list
    ${LIB_ROOT}/inc
)

#Add the source files
set(lib_srcs_list
    ${LIB_ROOT}/stub_src/iir_rs_lib_stub.cpp
)

#Call spf_build_static_library to generate the static library
spf_build_static_library(iir_resampler_stub
                         "${lib_incs_list}"
                         "${lib_srcs_list}"
                         "${lib_defs_list}"
                         "${lib_flgs_list}"
                         "${lib_link_libs_list}"
                        )
