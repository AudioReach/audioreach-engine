#[[
   @file CMakeLists.txt

   @brief


]]
cmake_minimum_required(VERSION 3.10)

#Add the sub directories
add_subdirectory(../gen_topo/build gen_topo)
add_subdirectory(../spl_topo/build spl_topo)
add_subdirectory(../topo_utils/build topo_utils)
