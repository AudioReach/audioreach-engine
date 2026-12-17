#[[
   @file CMakeLists.txt

   @brief


   // clang-format off
   // clang-format on
]]
cmake_minimum_required(VERSION 3.10)

#Include directories
include_directories()

#Add the sub directories
if (NOT DEFINED CONFIG_DISABLE_PLATFORM)
add_subdirectory(../core_drv/build core_drv)
add_subdirectory(../init/build init)
endif()

add_subdirectory(../modules/build modules)

if (DEFINED CONFIG_COMPILE_POSAL)
add_subdirectory(../posal/build posal)
endif()
