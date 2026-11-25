#[[
   @file CMakeLists.txt

   @brief


]]

cmake_minimum_required(VERSION 3.10)

#Include directories
include_directories(
                   )

#Add the sub directories
add_subdirectory(../generic/build generic)
add_subdirectory(../nxp/build nxp)
