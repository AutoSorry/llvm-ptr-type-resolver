cmake_minimum_required(VERSION 3.13.4)
project(PtrTypeResolver)
find_package(LLVM 18.1 REQUIRED CONFIG)

message(STATUS "Found LLVM ${LLVM_PACKAGE_VERSION}")
message(STATUS "Using LLVMConfig.cmake in: ${LLVM_DIR}")
message(STATUS "LLVM include dirs: ${LLVM_INCLUDE_DIRS}")
message(STATUS "LLVM library dirs: ${LLVM_LIBRARY_DIRS}")
message(STATUS "LLVM definitions: ${LLVM_DEFINITIONS}")

list(APPEND CMAKE_MODULE_PATH "${LLVM_CMAKE_DIR}")
include(AddLLVM)
include_directories(SYSTEM ${LLVM_INCLUDE_DIRS})
add_definitions(${LLVM_DEFINITIONS})

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  add_compile_options(-g -O0)
endif()

set(SOURCES
  src/PtrTypeResolver.cpp
  src/Utils.cpp
  src/Analyzer.cpp
  src/PType.cpp
  src/Printer.cpp
  src/Checker.cpp
)

message(STATUS "Building with sources: ${SOURCES}")

add_library(PtrTypeResolver MODULE ${SOURCES})
llvm_config(PtrTypeResolver USE_SHARED)

target_compile_options(PtrTypeResolver PRIVATE
  -Wall
  -Wextra
)

set_target_properties(PtrTypeResolver PROPERTIES
  OUTPUT_NAME "PtrTypeResolver"
  PREFIX "lib"
  SUFFIX ".so"
  POSITION_INDEPENDENT_CODE ON
)

message(STATUS "Configured OpaquePtrPass for LLVM ${LLVM_PACKAGE_VERSION}")