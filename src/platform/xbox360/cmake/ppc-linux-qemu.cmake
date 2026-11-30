# The core and its probes built for 32-bit big-endian PowerPC Linux (Debian/Ubuntu's powerpc-linux-gnu cross
# compiler) and run under qemu-ppc: the Xbox 360's byte order and word size on a PC (docs/xbox360.md,
# "Big-endian checks"). Not the console's toolchain: that is xsdk's (scripts/build_xbox360.py).
#   cmake -S . -B build-be -DCRUSN_DESKTOP_APP=OFF -DCMAKE_TOOLCHAIN_FILE=src/platform/xbox360/cmake/ppc-linux-qemu.cmake
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR powerpc)
set(CMAKE_C_COMPILER powerpc-linux-gnu-gcc)
set(CMAKE_CXX_COMPILER powerpc-linux-gnu-g++)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
# Static, so qemu-ppc runs the probes without a PowerPC sysroot.
set(CMAKE_EXE_LINKER_FLAGS_INIT "-static")
set(CMAKE_CROSSCOMPILING_EMULATOR qemu-ppc-static)
