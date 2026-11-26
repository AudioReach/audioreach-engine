#[[
   @file CMakeLists.txt
   @brief
]]
cmake_minimum_required(VERSION 3.10)

#Include directories
include_directories(
                    ../dls/inc
                    ../apm/core/inc
                    ../apm/ext/inc
                    ../apm/ext/offload/inc
                    ../apm/cmn/inc
                    ../apm/graph_utils/inc
                    ../amdb/core/inc
                    ../containers/cmn/graph_utils/inc
                    ../containers/cmn/topologies/gen_topo/core/inc
                    ../containers/cmn/topologies/topo_interface/inc
                    ../containers/cmn/topologies/topo_utils/inc
                    ../containers/cmn/topologies/gen_topo/ext/module_bypass/inc
                    ../containers/cmn/topologies/gen_topo/ext/global_shmem_msg/inc
                    ../containers/cmn/topologies/gen_topo/ext/path_delay/inc
                    ../containers/cmn/topologies/gen_topo/ext/pcm_fwk_ext/inc
                    ../containers/cmn/topologies/gen_topo/ext/thin_topo/inc
                    ../containers/cmn/topologies/gen_topo/ext/thin_topo/src
                    ../containers/cmn/topologies/gen_topo/ext/sync_fwk_ext/inc
                    ../containers/cmn/topologies/gen_topo/ext/pure_st_topo/inc
                    ../containers/cmn/topologies/gen_topo/ext/prof/inc
                    ../containers/cmn/topologies/gen_topo/ext/mod_buf_access_ext/inc
                    ../containers/cmn/topologies/gen_topo/ext/metadata/inc
                    ../containers/cmn/topologies/gen_topo/ext/island_exit/inc
                    ../containers/cmn/topologies/gen_topo/ext/ipc_fwk_ext/inc
                    ../containers/cmn/topologies/gen_topo/ext/dm_ext/inc
                    ../containers/cmn/topologies/gen_topo/ext/data_port_ops_intf_ext/inc
                    ../containers/cmn/topologies/gen_topo/ext/ctrl_port/inc
                    ../interfaces/module/offload/api
                    ../interfaces/module/capi_cmn/ctrl_port/inc
                    ../modules/data_logging/api
                    ../modules/irm/inc
                    ../modules/irm/inc/hexagon
                    ../modules/irm/api
                    ../modules/rat/api
                    ../modules/sh_mem_pull_push_mode/api
                    ../utils/thread_pool/inc
                    ../utils/watchdog_svc/inc
                    ../utils/inter_proc_metadata/inc
                   )

#[[
   Define USES_THIN_TOPO for:
   1. Libraries compiled statically and linked later to spf target.
   2. Modules compiled directly as part of spf target
      (e.g. wr_sh_mem_ep, rd_sh_mem_ep)
]]
add_compile_definitions(USES_THIN_TOPO)
target_compile_definitions(spf PUBLIC USES_THIN_TOPO)

#Add the sub directories
add_subdirectory(../dls/build dls)
add_subdirectory(../amdb/build amdb)
add_subdirectory(../apm/build apm)
add_subdirectory(../containers/build containers)
add_subdirectory(../interfaces/build interfaces)
add_subdirectory(../modules/build modules)
add_subdirectory(../utils/build utils)
