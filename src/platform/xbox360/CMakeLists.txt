cmake_minimum_required(VERSION 3.20)
# The Xbox 360 build: a separate cross-build with xsdk's toolchain (scripts/build_xbox360.py configures it,
# docs/xbox360.md). It compiles the same translated game and portable machine as the desktop
# (cmake/crusn_sources.cmake) with this frontend as the host. No ROM data is compiled in: the game reads your
# roms/crusnusa.zip at run time, as on the desktop.
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  set(CRUSN_XSDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../extern/xsdk" CACHE PATH "xsdk checkout")
  set(CMAKE_TOOLCHAIN_FILE "${CRUSN_XSDK_DIR}/cmake/xsdk.cmake" CACHE FILEPATH "xsdk toolchain")
endif()
project(cruisin_usa_xbox360 LANGUAGES C CXX)
if(NOT XSDK)
  message(FATAL_ERROR "This directory needs xsdk's toolchain file (cmake/xsdk.cmake), not a desktop compiler: "
          "python3 scripts/build_xbox360.py")
endif()
get_filename_component(CRUSN_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON) # xsdk's headers use GNU C
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
# No -ffast-math, and no contraction into fused multiply-adds, which PowerPC GCC does by default in GNU C: the C3x
# float translation is exact (tools/c3x_probe.c checks it against the PC under qemu), as the Daytona port's rule.
add_compile_options(-fno-fast-math -ffp-contract=off -ffunction-sections -fdata-sections)

set(CRUSN_X360_VERSION "1.0.0.0" CACHE STRING "The .xex's version, four numbers")
# A title ID of our own, so its Aurora entry and XAM data are apart from other titles; 0x4355 is "CU".
set(CRUSN_X360_TITLE_ID 0x43550001 CACHE STRING "The .xex's title ID")

include("${CRUSN_ROOT}/cmake/crusn_sources.cmake")
list(TRANSFORM CRUSN_CORE_SOURCES PREPEND "${CRUSN_ROOT}/")

add_library(x360_miniz STATIC
  "${CRUSN_ROOT}/lib/miniz/miniz.c" "${CRUSN_ROOT}/lib/miniz/miniz_tdef.c"
  "${CRUSN_ROOT}/lib/miniz/miniz_tinfl.c" "${CRUSN_ROOT}/lib/miniz/miniz_zip.c")
# miniz_export.h, as the desktop's generate_export_header makes it for a static build.
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/miniz_export.h"
  "#pragma once\n#define MINIZ_EXPORT\n#define MINIZ_NO_EXPORT\n#define MINIZ_DEPRECATED\n")
target_compile_definitions(x360_miniz PUBLIC MINIZ_STATIC_DEFINE)
target_include_directories(x360_miniz PUBLIC "${CRUSN_ROOT}/lib/miniz" "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_options(x360_miniz PRIVATE -w)

add_library(x360_adsp2100 STATIC "${CRUSN_ROOT}/lib/adsp2100/adsp2100.cpp")
target_include_directories(x360_adsp2100 PUBLIC "${CRUSN_ROOT}/lib")
crusn_adsp2100_byte_order(x360_adsp2100) # MSB_FIRST here
target_compile_definitions(x360_adsp2100 PRIVATE INLINE=inline UINT32=uint32_t HAS_ADSP2101=1 HAS_ADSP2105=1)
target_compile_options(x360_adsp2100 PRIVATE -w)

set(FRONTEND_SOURCES main.c video_xenos.c gpu_quads.c audio_xenos.c input_xenos.c pad_map.c)
set(FRONTEND_SHADERS shaders/blit.vert shaders/blit.frag shaders/overlay.frag shaders/quad.vert shaders/quad.frag)

# "default": the .xex the dashboard and Aurora start from a folder.
add_executable(default ${CRUSN_CORE_SOURCES} ${FRONTEND_SOURCES})
target_include_directories(default PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CRUSN_ROOT}/src" "${CRUSN_ROOT}/src/portable" "${CRUSN_ROOT}/src/game")
target_compile_definitions(default PRIVATE CRUISN_PORTABLE=1 CRUSN_X360_VERSION="${CRUSN_X360_VERSION}"
  CRUSN_SHADERS_HEADER="default_shaders.h" CRUSN_BREADCRUMBS=1)
target_link_libraries(default PRIVATE x360_miniz x360_adsp2100)
target_link_options(default PRIVATE -Wl,--gc-sections)
# The translated game is checked on the desktop; here only what would break on this target is worth a warning.
set_source_files_properties(${CRUSN_CORE_SOURCES} PROPERTIES COMPILE_OPTIONS "-w")
target_compile_options(default PRIVATE $<$<COMPILE_LANGUAGE:C>:-Wall -Wextra -Wno-unused-parameter>)
xsdk_add_shaders(default ${FRONTEND_SHADERS})
xsdk_add_xex(default TITLE_ID ${CRUSN_X360_TITLE_ID} NAME "Cruis'n USA" VERSION ${CRUSN_X360_VERSION})
