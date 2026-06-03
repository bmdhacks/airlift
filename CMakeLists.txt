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
  core support bitreader irreader bitwriter analysis)

# --- Vendored SPIRV stack ---------------------------------------------------
# airlift is fully self-contained: it builds its own SPIRV-Headers, SPIRV-Tools,
# and SPIRV-Cross from the git submodules under vendor/, all pinned to the
# vulkan-sdk-1.4.350.0 snapshot (the same SPIRV-Cross revision family darling
# uses, so downstream GLSL-ES stays comparable). We do NOT use the system
# spirv-tools-libs: it ships no headers and an unpinned version. See CLAUDE.md.
#
# Building these also gives us the spirv-as/dis/val/opt and spirv-cross CLIs
# that are otherwise absent on this box — used by tests/run_golden.sh.

# Keep the vendored builds lean: no unit tests (avoids a googletest checkout),
# no install/examples, and never let upstream warnings fail our build.
set(SPIRV_SKIP_TESTS            ON  CACHE BOOL "" FORCE)  # SPIRV-Tools
set(SPIRV_WERROR                OFF CACHE BOOL "" FORCE)  # SPIRV-Tools
set(SPIRV_HEADERS_ENABLE_TESTS  OFF CACHE BOOL "" FORCE)
set(SPIRV_HEADERS_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_TESTS    OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_CLI             ON  CACHE BOOL "" FORCE)

# SPIRV-Tools' external/CMakeLists.txt locates the grammar via this variable.
# Pointing it at our vendored headers makes SPIRV-Tools reuse the submodule we
# add below instead of demanding a copy at its own external/spirv-headers.
set(SPIRV-Headers_SOURCE_DIR "${CMAKE_SOURCE_DIR}/vendor/SPIRV-Headers"
    CACHE PATH "" FORCE)

add_subdirectory(vendor/SPIRV-Headers)
add_subdirectory(vendor/SPIRV-Tools)
add_subdirectory(vendor/SPIRV-Cross)

# --- airlift_core library ---------------------------------------------------
# All translation logic compiles into a static lib so the CLI *and* tests/tools
# can link the engine. Everything under src/ except the CLI entry point.
file(GLOB_RECURSE AIRLIFT_CORE_SOURCES CONFIGURE_DEPENDS
  "${CMAKE_SOURCE_DIR}/src/*.cpp")
list(REMOVE_ITEM AIRLIFT_CORE_SOURCES "${CMAKE_SOURCE_DIR}/src/main.cpp")

add_library(airlift_core STATIC ${AIRLIFT_CORE_SOURCES})
# Public API lives in include/airlift/; private (cross-module) headers in src/.
target_include_directories(airlift_core
  PUBLIC  "${CMAKE_SOURCE_DIR}/include"
  PRIVATE "${CMAKE_SOURCE_DIR}/src")
# SPIRV-Tools brings spirv-tools/libspirv.hpp + optimizer.hpp; SPIRV-Headers
# brings spirv/unified1/spirv.hpp + GLSL.std.450.h — both via INTERFACE includes
# on the linked targets, so no manual include paths are needed. Linked PUBLIC so
# the boundary is stable; M1 itself pulls no SPIRV symbols (dormant until M2).
target_link_libraries(airlift_core PUBLIC
  ${AIRLIFT_LLVM_LIBS}
  SPIRV-Tools-static
  SPIRV-Tools-opt
  SPIRV-Headers::SPIRV-Headers)
# `airlift build` finishes lifted SPIR-V to GLSL ES + reflection via SPIRV-Cross.
# Only src/build/GlslEmit.cpp includes these headers (its bundled spv:: enum
# clashes with our SPIRV-Headers spv::, so it is the sole SPIRV-Cross TU).
target_link_libraries(airlift_core PUBLIC
  spirv-cross-glsl
  spirv-cross-reflect)
target_compile_options(airlift_core PRIVATE -Wall -Wextra)

# --- airlift binary ---------------------------------------------------------
# Thin CLI shell over airlift_core.
add_executable(airlift "${CMAKE_SOURCE_DIR}/src/main.cpp")
target_link_libraries(airlift PRIVATE airlift_core)
# airlift_core's public include/ propagates; the CLI also reaches a few private
# src/ headers (e.g. spirv/Translator.h) until they are promoted in M2.
target_include_directories(airlift PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_compile_options(airlift PRIVATE -Wall -Wextra)
