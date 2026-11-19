LOCAL_PATH := $(call my-dir)/..

include $(CLEAR_VARS)
LOCAL_MODULE := lib_capi_spr_headers
LOCAL_EXPORT_C_INCLUDE_DIRS := \
    $(LOCAL_PATH)/api \
    $(LOCAL_PATH)/capi/inc \
    $(LOCAL_PATH)/lib/inc

LOCAL_VENDOR_MODULE := true
include $(BUILD_HEADER_LIBRARY)

include $(CLEAR_VARS)

LOCAL_MODULE := lib_capi_spr
LOCAL_MODULE_TAGS := optional
LOCAL_VENDOR_MODULE := true
LOCAL_C_INCLUDES := \
    $(LOCAL_PATH)/api \
    $(LOCAL_PATH)/capi/inc \
    $(LOCAL_PATH)/capi/src \
    $(LOCAL_PATH)/lib/inc

LOCAL_SRC_FILES := \
    capi/src/capi_spr_avsync_utils.c \
    capi/src/capi_spr_avsync_utils_island.c \
    capi/src/capi_spr_data_utils_island.c \
    capi/src/capi_spr_imc_utils.c \
    capi/src/capi_spr_imc_utils_island.c \
    capi/src/capi_spr_int_buf_utils.c \
    capi/src/capi_spr_int_buf_utils_island.c \
    capi/src/capi_spr_path_delay.c \
    capi/src/capi_spr_path_delay_island.c \
    capi/src/capi_spr_utils.c \
    capi/src/capi_spr_utils_island.c \
    capi/src/capi_spr.c \
    lib/src/cicular_buffer_island.c \
    lib/src/spr_lib_island.c

LOCAL_CFLAGS += -flto -O3 -Wall -ffixed-x18 -std=c17 -g

LOCAL_CFLAGS_32 += -mfpu=neon -fasm -ftree-vectorize -O3
LOCAL_CFLAGS_64 += -fasm -ftree-vectorize -O3 -march=armv8-a+crypto

ifeq ($(TARGET_ARCH_ABI),arm64-v8a)
    LOCAL_CFLAGS += -fsanitize=shadow-call-stack
endif

LOCAL_SHARED_LIBRARIES := \
    liblx-osal \
    libdiag \
    libspf_utils

LOCAL_HEADER_LIBRARIES := libposal_headers libspf_api libspf_interfaces_headers libspf_utils_headers libapm_headers libamdb_headers
LOCAL_STATIC_LIBRARIES := libspf_interfaces libapm libamdb

LOCAL_SPF_MODULE_KCONFIG       := CONFIG_SPR
LOCAL_SPF_MODULE_NAME          := $(LOCAL_MODULE)
LOCAL_SPF_MODULE_MAJOR_VER     := 1
LOCAL_SPF_MODULE_MINOR_VER     := 0
LOCAL_SPF_MODULE_AMDB_ITYPE    := "capi"
LOCAL_SPF_MODULE_AMDB_MTYPE    := "generic"
LOCAL_SPF_MODULE_AMDB_MID      := "0x07001032"
LOCAL_SPF_MODULE_AMDB_TAG      := "capi_spr"
LOCAL_SPF_MODULE_AMDB_MOD_NAME := "MODULE_ID_SPR"
LOCAL_SPF_MODULE_H2XML_HEADERS := "$(LOCAL_PATH)/api/spr_api.h"

include $(BUILD_ARE_MODULES)
