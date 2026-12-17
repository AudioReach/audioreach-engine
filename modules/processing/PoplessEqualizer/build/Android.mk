LOCAL_PATH := $(call my-dir)/..

include $(CLEAR_VARS)
LOCAL_MODULE := lib_capi_popless_equalizer_headers
LOCAL_EXPORT_C_INCLUDE_DIRS := \
    $(LOCAL_PATH)/api \
    $(LOCAL_PATH)/capi/inc \
    $(LOCAL_PATH)/lib/inc

LOCAL_VENDOR_MODULE := true
include $(BUILD_HEADER_LIBRARY)

include $(CLEAR_VARS)

LOCAL_MODULE := lib_capi_popless_equalizer
LOCAL_MODULE_TAGS := optional
LOCAL_VENDOR_MODULE := true
LOCAL_C_INCLUDES := \
    $(LOCAL_PATH)/api \
    $(LOCAL_PATH)/capi/inc \
    $(LOCAL_PATH)/capi/src \
    $(LOCAL_PATH)/lib/inc \
    $(LOCAL_PATH)/lib/src \
    $(PROJECT_SOURCE_DIR)/modules/cmn/api \
    $(PROJECT_SOURCE_DIR)/modules/cmn/common/internal_api \
    $(PROJECT_SOURCE_DIR)/modules/cmn/common/utils/inc \
    $(PROJECT_SOURCE_DIR)/modules/processing/filters/multi_stage_iir/lib/inc

LOCAL_SRC_FILES := \
    capi/src/capi_popless_equalizer.cpp \
    capi/src/capi_popless_equalizer_kpps.cpp \
    capi/src/capi_popless_equalizer_utils.cpp \
    lib/src/equalizer.c \
    lib/src/equalizer_filter_design.c \
    lib/src/equalizer_preset.c \
    lib/src/tangent.c


LOCAL_CFLAGS += -flto -O3 -Wall
LOCAL_CONLYFLAGS += -std=c17

LOCAL_CFLAGS_32 += -mfpu=neon -fasm -ftree-vectorize -O3
LOCAL_CFLAGS_64 += -fasm -ftree-vectorize -O3 -march=armv8-a+crypto -ffixed-x18

ifeq ($(TARGET_ARCH_ABI),arm64-v8a)
    LOCAL_CFLAGS += -fsanitize=shadow-call-stack
endif

LOCAL_SHARED_LIBRARIES := \
    liblx-osal \
    libar-gpr \
    libspf_utils

LOCAL_HEADER_LIBRARIES := libposal_headers libspf_interfaces_headers libspf_api libspf_utils_headers
LOCAL_STATIC_LIBRARIES := libspf_interfaces libspf_utils_cmn
LOCAL_WHOLE_STATIC_LIBRARIES := lib_msiir lib_spm_cmn_utils

LOCAL_SPF_MODULE_KCONFIG          := CONFIG_POPLESS_EQUALIZER
LOCAL_SPF_MODULE_NAME             := $(LOCAL_MODULE)
LOCAL_SPF_MODULE_MAJOR_VER        := 1
LOCAL_SPF_MODULE_MINOR_VER        := 0
LOCAL_SPF_MODULE_AMDB_ITYPE       := "capi"
LOCAL_SPF_MODULE_AMDB_MTYPE       := "pp"
LOCAL_SPF_MODULE_AMDB_MID         := "0x07001045"
LOCAL_SPF_MODULE_AMDB_TAG         := "capi_p_eq"
LOCAL_SPF_MODULE_AMDB_MOD_NAME    := "MODULE_ID_POPLESS_EQUALIZER"
LOCAL_SPF_MODULE_QACT_MODULE_TYPE := ""
LOCAL_SPF_MODULE_AMDB_FMT_ID1     := "MEDIA_FMT_ID_PCM"
LOCAL_SPF_MODULE_H2XML_HEADERS    := "$(LOCAL_PATH)/api/popless_equalizer_api.h"

include $(BUILD_ARE_MODULES)
