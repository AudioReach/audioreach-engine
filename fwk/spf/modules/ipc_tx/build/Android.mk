LOCAL_PATH := $(call my-dir)/..

include $(CLEAR_VARS)
LOCAL_MODULE := lib_capi_ipc_tx_headers
LOCAL_EXPORT_C_INCLUDE_DIRS := \
    $(LOCAL_PATH)/capi/inc \
    $(LOCAL_PATH)/capi/src

LOCAL_VENDOR_MODULE := true
include $(BUILD_HEADER_LIBRARY)

include $(CLEAR_VARS)

LOCAL_MODULE := lib_capi_ipc_tx
LOCAL_MODULE_TAGS := optional
LOCAL_VENDOR_MODULE := true
LOCAL_C_INCLUDES := \
    $(LOCAL_PATH)/capi/inc \
    $(LOCAL_PATH)/capi/src

LOCAL_SRC_FILES := \
    capi/src/capi_ipc_tx.c \
    capi/src/capi_ipc_tx_buffer_mgmt_utils.c \
    capi/src/capi_ipc_tx_data_port_utils.c \
    capi/src/capi_ipc_tx_data_utils.c \
    capi/src/capi_ipc_tx_fwk_extn_handlers.c \
    capi/src/capi_ipc_tx_media_fmt_utils.c \
    capi/src/capi_ipc_tx_metadata_utils.c \
    capi/src/capi_ipc_tx_utils.c

LOCAL_CFLAGS += -flto -O3 -Wall -ffixed-x18 -std=c17

LOCAL_CFLAGS_32 += -mfpu=neon -fasm -ftree-vectorize -O3
LOCAL_CFLAGS_64 += -fasm -ftree-vectorize -O3 -march=armv8-a+crypto

ifeq ($(TARGET_ARCH_ABI),arm64-v8a)
    LOCAL_CFLAGS += -fsanitize=shadow-call-stack
endif

LOCAL_SHARED_LIBRARIES := \
    liblx-osal \
    libar-gpr

LOCAL_HEADER_LIBRARIES := libposal_headers libspf_api libspf_interfaces_headers libspf_utils_headers libspf_gu_headers libapm_headers libspf_topo_utils_headers
LOCAL_STATIC_LIBRARIES := libposal libspf_interfaces libspf_utils libspf_gu libapm libspf_topo_utils

LOCAL_SPF_MODULE_KCONFIG          := CONFIG_IPC_TX
LOCAL_SPF_MODULE_NAME             := $(LOCAL_MODULE)
LOCAL_SPF_MODULE_MAJOR_VER        := 1
LOCAL_SPF_MODULE_MINOR_VER        := 0
LOCAL_SPF_MODULE_AMDB_ITYPE       := "capi"
LOCAL_SPF_MODULE_AMDB_MTYPE       := "generic"
LOCAL_SPF_MODULE_AMDB_MID         := "0x07001184"
LOCAL_SPF_MODULE_AMDB_TAG         := "capi_ipc_tx"
LOCAL_SPF_MODULE_AMDB_MOD_NAME    := "MODULE_ID_IPC_TX"
LOCAL_SPF_MODULE_QACT_MODULE_TYPE := ""
LOCAL_SPF_MODULE_AMDB_FMT_ID1     := "MODULE_ID_IPC_TX"
LOCAL_SPF_MODULE_H2XML_HEADERS    := "$(MY_LOCAL_PATH_ARE)/fwk/api/modules/ipc_tx_rx_api.h"

include $(BUILD_ARE_MODULES)
