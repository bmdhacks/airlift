cmake_minimum_required(VERSION 3.20)
project(airlift CXX C)  # C enabled because LLVM's CMake config runs C-language probes

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug)
endif()

# --- LLVM -------------------------------------------------------------------
# airlift reads Apple AIR, which is LLVM bitcode. We use LLVM's own bitcode
# reader + in-memory IR. Verified against LLVM 20 on this machine.
find_package(LLVM REQUIRED CONFIG)
message(STATUS "Found LLVM ${LLVM_PACKAGE_VERSION} (${LLVM_DIR})")
list(APPEND CMAKE_MODULE_PATH ${LLVM_CMAKE_DIR})
include_directories(SYSTEM ${LLVM_INCLUDE_DIRS})
add_definitions(${LLVM_DEFINITIONS})

# Map the LLVM components we use to concrete link libraries.
llvm_map_components_to_libnames(AIRLIFT_LLVM_LIBS
  core support bitreader irreader bitwriter)

# --- SPIRV-Tools (OPTIONAL, for emission/validation) ------------------------
# Not yet required. When the `lift` path lands, prefer linking libSPIRV-Tools
# for building + validating modules in-process. CLIs are NOT installed on this
# box (only spirv-tools-libs); see CLAUDE.md. Left here as a documented hook:
#   find_package(SPIRV-Tools CONFIG)

# --- airlift binary ---------------------------------------------------------
file(GLOB_RECURSE AIRLIFT_SOURCES CONFIGURE_DEPENDS
  "${CMAKE_SOURCE_DIR}/src/*.cpp")

add_executable(airlift ${AIRLIFT_SOURCES})
target_include_directories(airlift PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(airlift PRIVATE ${AIRLIFT_LLVM_LIBS})
target_compile_options(airlift PRIVATE -Wall -Wextra)
