#[[
   @file CMakeLists.txt
   @brief
]]
cmake_minimum_required(VERSION 3.10)

set(ipc_rx_sources
        ${LIB_ROOT}/capi/src/capi_ipc_rx.c
        ${LIB_ROOT}/capi/src/capi_ipc_rx_data_port_utils.c
        ${LIB_ROOT}/capi/src/capi_ipc_rx_data_utils.c
        ${LIB_ROOT}/capi/src/capi_ipc_rx_fwk_extn_handlers.c
        ${LIB_ROOT}/capi/src/capi_ipc_rx_metadata_utils.c
        ${LIB_ROOT}/capi/src/capi_ipc_rx_utils.c
)

set(ipc_rx_includes
        ${LIB_ROOT}/capi/inc
        ${LIB_ROOT}/capi/src
)

spf_module_sources(
        KCONFIG          CONFIG_IPC_RX
        NAME             ipc_rx
        MAJOR_VER        1
        MINOR_VER        0
        AMDB_ITYPE       "capi"
        AMDB_MTYPE       "generic"
        AMDB_MID         "0x07001185"
        AMDB_TAG         "capi_ipc_rx"
        AMDB_MOD_NAME    "MODULE_ID_IPC_RX"
        SRCS             ${ipc_rx_sources}
        INCLUDES         ${ipc_rx_includes}
        H2XML_HEADERS    "${PROJECT_SOURCE_DIR}/fwk/api/modules/ipc_tx_rx_api.h"
        CFLAGS           ""
)
