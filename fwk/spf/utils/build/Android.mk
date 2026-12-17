LOCAL_PATH := $(call my-dir)/..

include $(CLEAR_VARS)
LOCAL_MODULE := libspf_utils_headers
LOCAL_EXPORT_C_INCLUDE_DIRS := \
    $(LOCAL_PATH)/circular_buffer/inc \
    $(LOCAL_PATH)/cmn/api \
    $(LOCAL_PATH)/cmn/inc \
    $(LOCAL_PATH)/inter_proc_metadata/inc \
    $(LOCAL_PATH)/interleaver/inc \
    $(LOCAL_PATH)/list/inc \
    $(LOCAL_PATH)/lpi_pool/inc \
    $(LOCAL_PATH)/thread_pool/inc \
    $(LOCAL_PATH)/thread_pool/src \
    $(LOCAL_PATH)/watchdog_svc/inc

LOCAL_VENDOR_MODULE := true
include $(BUILD_HEADER_LIBRARY)

include $(CLEAR_VARS)

LOCAL_MODULE := libspf_utils
LOCAL_MODULE_TAGS := optional
LOCAL_VENDOR_MODULE := true
LOCAL_C_INCLUDES := \
    $(LOCAL_PATH)/circular_buffer/inc \
    $(LOCAL_PATH)/circular_buffer/src \
    $(LOCAL_PATH)/cmn/api \
    $(LOCAL_PATH)/cmn/inc \
    $(LOCAL_PATH)/inter_proc_metadata/inc \
    $(LOCAL_PATH)/interleaver/inc \
    $(LOCAL_PATH)/list/inc \
    $(LOCAL_PATH)/list/src \
    $(LOCAL_PATH)/lpi_pool/inc \
    $(LOCAL_PATH)/thread_pool/inc \
    $(LOCAL_PATH)/thread_pool/src \
    $(LOCAL_PATH)/watchdog_svc/inc \
    $(LOCAL_PATH)/../../../gpr/api \
    $(LOCAL_PATH)/../containers/cmn/graph_utils/inc \
    $(LOCAL_PATH)/../containers/cmn/topologies/topo_utils/inc \
    $(LOCAL_PATH)/../containers/cmn/topologies/gen_topo/core/inc \
    $(LOCAL_PATH)/../containers/cmn/topologies/gen_topo/core/src \
    $(LOCAL_PATH)/../containers/cmn/topologies/gen_topo/ext/metadata/inc \
    $(LOCAL_PATH)/../containers/cmn/topologies/gen_topo/ext/thin_topo/inc

ifeq ($(CONFIG_APM_THIN_TOPO),y)
    LOCAL_C_INCLUDES += \
          $(LOCAL_PATH)/../containers/cmn/topologies/gen_topo/ext/thin_topo/src
else
    LOCAL_C_INCLUDES += \
          $(LOCAL_PATH)/../containers/cmn/topologies/gen_topo/ext/thin_topo/stub_src
endif

LOCAL_SRC_FILES := \
    circular_buffer/src/spf_circular_buffer.c \
    circular_buffer/src/spf_circular_buffer_island.c \
    circular_buffer/src/spf_circular_buffer_md_utils.c \
    circular_buffer/src/spf_circular_buffer_utils.c \
    interleaver/src/spf_interleaver_island.c \
    inter_proc_metadata/src/spf_inter_proc_md_utils.c \
    list/src/spf_list_utils.c \
    list/src/spf_list_utils_island.c \
    lpi_pool/src/spf_lpi_pool_utils.c \
    lpi_pool/src/spf_lpi_pool_utils_island.c \
    thread_pool/src/spf_thread_pool.c \
    thread_pool/src/spf_thread_pool_island.c \
    watchdog_svc/src/spf_watchdog_svc.c

LOCAL_CFLAGS    += -O3 -Wall -ffixed-x18 -g
LOCAL_CFLAGS    += -DSPF_WATCHDOG_SVC_PERIOD_US=100000
LOCAL_CFLAGS_32 += -mfpu=neon
LOCAL_CFLAGS_64 += -march=armv8-a+crypto

LOCAL_SHARED_LIBRARIES := \
    liblx-osal \
    libar-gpr \
    libdiag \
    liboss_tinyalsa

LOCAL_HEADER_LIBRARIES := libposal_headers libspf_api libspf_interfaces_headers libapm_headers libamdb_headers libirm_headers libdls_headers libspf_utils_cmn_headers libspf_gen_topo_headers libspf_gu_headers libspf_topo_utils_headers
LOCAL_WHOLE_STATIC_LIBRARIES := libspf_utils_cmn lib_spm_cmn_utils
LOCAL_STATIC_LIBRARIES := \
    libamdb \
    libapm \
    libdls \
    libirm \
    libposal \
    libspf_interfaces \
    libspf_cu \
    libspf_gen_cntr \
    libspf_spl_cntr \
    libspf_olc \
    libspf_gen_topo \
    libspf_spl_topo \
    libspf_gu \
    libspf_topo_utils \
    libspf_icb \
    lib_limiter

LOCAL_STATIC_LIBRARIES += $(GLOBAL_SPF_LIBS_LIST)
GLOBAL_SPF_LIBS_LIST :=

include $(BUILD_SHARED_LIBRARY)
