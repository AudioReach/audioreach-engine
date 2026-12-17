#[[
   @file CMakeLists.txt
   @brief
]]
cmake_minimum_required(VERSION 3.10)

set(ipc_tx_sources
        ${LIB_ROOT}/capi/src/capi_ipc_tx.c
        ${LIB_ROOT}/capi/src/capi_ipc_tx_buffer_mgmt_utils.c
        ${LIB_ROOT}/capi/src/capi_ipc_tx_data_port_utils.c
        ${LIB_ROOT}/capi/src/capi_ipc_tx_data_utils.c
        ${LIB_ROOT}/capi/src/capi_ipc_tx_fwk_extn_handlers.c
        ${LIB_ROOT}/capi/src/capi_ipc_tx_media_fmt_utils.c
        ${LIB_ROOT}/capi/src/capi_ipc_tx_metadata_utils.c
        ${LIB_ROOT}/capi/src/capi_ipc_tx_utils.c
)

set(ipc_tx_includes
        ${LIB_ROOT}/capi/inc
        ${LIB_ROOT}/capi/src
)

spf_module_sources(
        KCONFIG          CONFIG_IPC_TX
        NAME             ipc_tx
        MAJOR_VER        1
        MINOR_VER        0
        AMDB_ITYPE       "capi"
        AMDB_MTYPE       "generic"
        AMDB_MID         "0x07001184"
        AMDB_TAG         "capi_ipc_tx"
        AMDB_MOD_NAME    "MODULE_ID_IPC_TX"
        SRCS             ${ipc_tx_sources}
        INCLUDES         ${ipc_tx_includes}
        H2XML_HEADERS    "${PROJECT_SOURCE_DIR}/fwk/api/modules/ipc_tx_rx_api.h"
        CFLAGS           ""
)