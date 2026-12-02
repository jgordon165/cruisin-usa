cmake_minimum_required(VERSION 3.20)

option(CRUSN_MACOS_BUNDLE "Build a macOS application bundle" OFF)
if(APPLE AND CRUSN_MACOS_BUNDLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
endif()

project(cruisin_usa_port LANGUAGES C CXX)

find_package(Python3 COMPONENTS Interpreter REQUIRED)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

option(CRUSN_TRACE "Enable native trace logging" ON)
option(C3X_USE_HOST_FLOAT "Use native host floating point for translated C3x float operations" OFF)
option(CRUSN_ENABLE_ASAN "Enable AddressSanitizer in Debug builds" OFF)
# OFF: only the core and its probes, without SDL or curl, as the big-endian PowerPC build under qemu uses it
# (src/platform/xbox360/cmake/ppc-linux-qemu.cmake, docs/xbox360.md).
option(CRUSN_DESKTOP_APP "Build the SDL application (crusn) and its host tools" ON)

set(CRUSN_ROM_URL "https://archive.org/download/crusnusa/crusnusa.zip" CACHE STRING "ROM download URL (empty disables automatic download)")
if(NOT EMSCRIPTEN AND CRUSN_DESKTOP_APP)
  find_package(SDL2 CONFIG QUIET)
  if(NOT SDL2_FOUND)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(SDL2 REQUIRED sdl2)
  endif()
  find_package(CURL 7.68 REQUIRED)
  if(APPLE)
    # Only native_download.c uses curl. FindCURL can expose the SDK's entire
    # usr/include directory, which breaks libc++'s include_next header lookup
    # when explicitly added to C++ compilation.
    get_target_property(CRUSN_CURL_INCLUDE_DIRS CURL::libcurl INTERFACE_INCLUDE_DIRECTORIES)
    if(CRUSN_CURL_INCLUDE_DIRS)
      set_property(TARGET CURL::libcurl PROPERTY INTERFACE_INCLUDE_DIRECTORIES
        "$<$<COMPILE_LANGUAGE:C>:${CRUSN_CURL_INCLUDE_DIRS}>")
    endif()
  endif()
endif()

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/crusn_sources.cmake)
set(CRUSN_SOURCES
  ${CRUSN_CORE_SOURCES}
  src/portable/startup.c
  src/portable/startup_ui.c
  src/portable/input.c
  src/platform/sdl_main.c
  src/platform/sdl_audio.c
  src/platform/sdl_video.c
)

add_library(miniz STATIC
  lib/miniz/miniz.c
  lib/miniz/miniz_tdef.c
  lib/miniz/miniz_tinfl.c
  lib/miniz/miniz_zip.c
)
include(GenerateExportHeader)
generate_export_header(miniz)
target_compile_definitions(miniz PUBLIC MINIZ_STATIC_DEFINE)
target_compile_definitions(miniz PRIVATE
  $<$<PLATFORM_ID:Linux>:_POSIX_C_SOURCE=200809L>
)
target_include_directories(miniz PUBLIC lib/miniz ${CMAKE_CURRENT_BINARY_DIR})

add_library(adsp2100 STATIC
  lib/adsp2100/adsp2100.cpp
)
target_include_directories(adsp2100 PUBLIC lib)
crusn_adsp2100_byte_order(adsp2100)
target_compile_definitions(adsp2100 PRIVATE
  INLINE=inline
  UINT32=uint32_t
  HAS_ADSP2101=1
  HAS_ADSP2105=1
)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
  target_compile_options(adsp2100 PRIVATE $<$<CONFIG:Debug>:-O2>)
endif()

# Compile the same translated core for deterministic native/Wasm comparisons.
if(CRUSN_DESKTOP_APP)
  set(CRUSN_PROBE_EXCLUDE EXCLUDE_FROM_ALL)
endif()
add_executable(game-probe ${CRUSN_PROBE_EXCLUDE} tools/game_probe.c ${CRUSN_CORE_SOURCES})
target_include_directories(game-probe PRIVATE src src/portable src/game)
target_compile_definitions(game-probe PRIVATE CRUISN_PORTABLE=1)
target_link_libraries(game-probe PRIVATE miniz adsp2100)
if(C3X_USE_HOST_FLOAT)
  target_compile_definitions(game-probe PRIVATE C3X_USE_HOST_FLOAT=1)
endif()
if(EMSCRIPTEN)
  set_target_properties(game-probe PROPERTIES SUFFIX ".js")
  target_compile_options(game-probe PRIVATE -fexceptions)
  target_link_options(game-probe PRIVATE -fexceptions -sENVIRONMENT=node -sNODERAWFS=1
    -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=134217728 -sSTACK_SIZE=8388608)
endif()

# ROM-free checks whose output must be the same on every host: CI runs them on the PC and as 32-bit big-endian
# PowerPC under qemu, the Xbox 360's byte order and word size (docs/xbox360.md, "Big-endian checks").
add_executable(c3x-probe ${CRUSN_PROBE_EXCLUDE} tools/c3x_probe.c src/portable/c3x_float.c)
target_include_directories(c3x-probe PRIVATE src/portable)
add_executable(rom-lane-probe ${CRUSN_PROBE_EXCLUDE} tools/rom_lane_probe.c src/portable/rom.c)
target_include_directories(rom-lane-probe PRIVATE src src/portable src/game)
target_link_libraries(rom-lane-probe PRIVATE miniz)
# The Xbox 360 frontend's controller mapping (src/platform/xbox360/pad_map.c), which needs no xsdk.
add_executable(x360-pad-test ${CRUSN_PROBE_EXCLUDE} tools/x360_pad_test.c src/platform/xbox360/pad_map.c)
target_include_directories(x360-pad-test PRIVATE src src/portable src/game)
# The Xbox 360's quad shader (its C twin) against the CPU rasterizer, through the display list: no ROM, no GPU.
add_executable(gpu-quad-test ${CRUSN_PROBE_EXCLUDE} tools/gpu_quad_test.c ${CRUSN_CORE_SOURCES} tools/probe_host_stubs.c)
target_include_directories(gpu-quad-test PRIVATE src src/portable src/game lib)
target_compile_definitions(gpu-quad-test PRIVATE CRUISN_PORTABLE=1)
target_link_libraries(gpu-quad-test PRIVATE miniz adsp2100)
# The ADSP-2105's boot loader on a synthetic image (no ROM), and the whole DCS board from your ROM set.
add_executable(dcs-boot-probe ${CRUSN_PROBE_EXCLUDE} tools/dcs_boot_probe.cpp)
target_link_libraries(dcs-boot-probe PRIVATE adsp2100)
target_include_directories(dcs-boot-probe PRIVATE lib)
add_executable(dcs-probe ${CRUSN_PROBE_EXCLUDE} tools/dcs_probe.c src/portable/dcs_board.cpp)
target_include_directories(dcs-probe PRIVATE src/portable lib)
target_link_libraries(dcs-probe PRIVATE adsp2100 miniz)
if(NOT EMSCRIPTEN)
  foreach(target c3x-probe rom-lane-probe x360-pad-test gpu-quad-test)
    if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
      # Exact rounding is the point: no contraction into fused multiply-adds (PowerPC GCC's default otherwise).
      target_compile_options(${target} PRIVATE -ffp-contract=off)
    endif()
    target_link_libraries(${target} PRIVATE $<$<NOT:$<PLATFORM_ID:Windows>>:m>)
  endforeach()
  enable_testing()
  add_test(NAME c3x-probe COMMAND c3x-probe 200000)
  add_test(NAME rom-lane-probe COMMAND rom-lane-probe ${CMAKE_CURRENT_BINARY_DIR}/rom-lane-probe.zip)
  add_test(NAME x360-pad-test COMMAND x360-pad-test)
  add_test(NAME dcs-boot-probe COMMAND dcs-boot-probe)
  add_test(NAME gpu-quad-test COMMAND gpu-quad-test 150)
endif()

if(NOT CRUSN_DESKTOP_APP)
  return()
endif()

add_executable(crusn)
target_sources(crusn PRIVATE ${CRUSN_SOURCES})
target_link_libraries(crusn PRIVATE miniz adsp2100)
target_compile_definitions(crusn PRIVATE CRUISN_PORTABLE=1 CRUSN_ROM_URL="${CRUSN_ROM_URL}")
if(EMSCRIPTEN)
  target_sources(crusn PRIVATE src/platform/web_download.c)
  target_compile_options(crusn PRIVATE -sUSE_SDL=2 -fexceptions)
  target_link_options(crusn PRIVATE
    -sUSE_SDL=2 -sFETCH=1 -sALLOW_MEMORY_GROWTH=1
    -sINITIAL_MEMORY=134217728 -sMAXIMUM_MEMORY=536870912
    -sSTACK_SIZE=8388608 -sFORCE_FILESYSTEM=1 -lidbfs.js -fexceptions
    "-sEXPORTED_RUNTIME_METHODS=['FS','callMain']"
    "--shell-file=${CMAKE_SOURCE_DIR}/src/platform/web/shell.html"
  )
  set_target_properties(crusn PROPERTIES SUFFIX ".html")
  set_property(TARGET crusn APPEND PROPERTY LINK_DEPENDS "${CMAKE_SOURCE_DIR}/src/platform/web/shell.html")
else()
  target_sources(crusn PRIVATE src/platform/native_download.c)
  target_link_libraries(crusn PRIVATE CURL::libcurl)
  add_executable(startup-probe EXCLUDE_FROM_ALL
    tools/startup_probe.c src/portable/startup.c src/portable/rom.c
    src/portable/dcs_board.cpp src/platform/native_download.c)
  target_include_directories(startup-probe PRIVATE src src/portable src/game)
  target_link_libraries(startup-probe PRIVATE miniz adsp2100 CURL::libcurl)
endif()

if(APPLE AND CRUSN_MACOS_BUNDLE)
  set_target_properties(crusn PROPERTIES
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_BUNDLE_NAME "Cruis'n USA"
    MACOSX_BUNDLE_GUI_IDENTIFIER "com.1amstudios.cruisn-usa"
    OUTPUT_NAME "Cruis'n USA"
  )
endif()

add_custom_target(check-game-portable-boundary
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/check_game_portable_boundary.py
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
  COMMENT "Checking game code uses only portable host interfaces"
  VERBATIM
)

add_custom_target(check-c3x-translation
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/check_c3x_translation.py
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
  COMMENT "Checking translated C3X floating-point operations"
  VERBATIM
)

add_custom_target(check-asm-source-sync
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/check_asm_source_sync.py
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
  COMMENT "Checking ordered ASM source comments"
  VERBATIM
)

target_include_directories(crusn PRIVATE src src/portable src/platform src/game)

if(NOT EMSCRIPTEN)
  if(TARGET SDL2::SDL2main)
    target_link_libraries(crusn PRIVATE SDL2::SDL2main)
  endif()
  if(TARGET SDL2::SDL2)
    target_link_libraries(crusn PRIVATE SDL2::SDL2)
  else()
    target_include_directories(crusn PRIVATE ${SDL2_INCLUDE_DIRS})
    target_link_libraries(crusn PRIVATE ${SDL2_LINK_LIBRARIES})
  endif()
endif()

if(CRUSN_TRACE)
  target_compile_definitions(crusn PRIVATE CRUSN_TRACE=1)
endif()

if(C3X_USE_HOST_FLOAT)
  target_compile_definitions(crusn PRIVATE C3X_USE_HOST_FLOAT=1)
endif()

if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
  target_compile_options(crusn PRIVATE
    $<$<CONFIG:Debug>:-fno-omit-frame-pointer>
    -Werror=return-type
  )
  if(CRUSN_ENABLE_ASAN)
    foreach(target crusn game-probe)
      target_compile_options(${target} PRIVATE $<$<CONFIG:Debug>:-fsanitize=address>)
      target_link_options(${target} PRIVATE $<$<CONFIG:Debug>:-fsanitize=address>)
    endforeach()
  endif()
endif()

if(EMSCRIPTEN)
  # Native linker-map syntax is not accepted by wasm-ld.
elseif(APPLE)
  target_link_options(crusn PRIVATE "LINKER:SHELL:-map ${CMAKE_BINARY_DIR}/port.map")
else()
  target_link_options(crusn PRIVATE "LINKER:-Map=${CMAKE_BINARY_DIR}/port.map")
endif()

if(CMAKE_C_COMPILER_ID MATCHES "Clang")
  target_compile_options(crusn PRIVATE -Werror=literal-conversion)
endif()
