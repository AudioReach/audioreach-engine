LOCAL_PATH := $(call my-dir)/..
include $(CLEAR_VARS)
LOCAL_MODULE := libspf_utils_cmn_headers
LOCAL_EXPORT_C_INCLUDE_DIRS := \
    $(LOCAL_PATH)/api \
    $(LOCAL_PATH)/inc
LOCAL_VENDOR_MODULE := true
include $(BUILD_HEADER_LIBRARY)
include $(CLEAR_VARS)
LOCAL_MODULE := libspf_utils_cmn
LOCAL_MODULE_TAGS := optional
LOCAL_VENDOR_MODULE := true
LOCAL_C_INCLUDES := \
    $(LOCAL_PATH)/api \
    $(LOCAL_PATH)/inc
LOCAL_SRC_FILES := \
    src/spf_bufmgr.c \
    src/spf_bufmgr_island.c \
    src/spf_debug_info_dump.c \
    src/spf_hashtable.c \
    src/spf_main.c \
    src/spf_msg_utils.c \
    src/spf_msg_utils_island.c \
    src/spf_ref_counter.c \
    src/spf_svc_calib.c \
    src/spf_svc_utils.c \
    src/spf_sys_util.c

LOCAL_CFLAGS += -flto -O3 -Wall -ffixed-x18 -std=c17 -g -DUSES_SPF_THREAD_POOL
LOCAL_CFLAGS_32 += -mfpu=neon -fasm -ftree-vectorize -O3
LOCAL_CFLAGS_64 += -fasm -ftree-vectorize -O3 -march=armv8-a+crypto
LOCAL_HEADER_LIBRARIES := libposal_headers libspf_api libspf_interfaces_headers libapm_headers libamdb_headers libirm_headers libdls_headers lib_gain_headers libspf_utils_headers
LOCAL_SHARED_LIBRARIES := \
    liblx-osal \
    libar-gpr

include $(BUILD_STATIC_LIBRARY)
