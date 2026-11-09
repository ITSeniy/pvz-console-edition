# Cross-compile the Linux x86_64 build with LLVM on a non-Linux host.
# The sysroot comes from scripts/make_linux_sysroot.py.

set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

get_filename_component(PVZ_REPO_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(CMAKE_SYSROOT "${PVZ_REPO_ROOT}/tools/linux-sysroot")

set(CMAKE_C_COMPILER clang)
set(CMAKE_CXX_COMPILER clang++)
set(CMAKE_C_COMPILER_TARGET x86_64-linux-gnu)
set(CMAKE_CXX_COMPILER_TARGET x86_64-linux-gnu)

# The SDK's shared libraries need GTK, Vulkan and the like, which exist only on
# the machine that runs the game.
set(CMAKE_EXE_LINKER_FLAGS_INIT "-fuse-ld=lld -Wl,--allow-shlib-undefined")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "-fuse-ld=lld -Wl,--allow-shlib-undefined")
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

# Codegen runs on this host, so it needs the host build of the same SDK version.
set(REXGLUE_CODEGEN_EXECUTABLE
    "${PVZ_REPO_ROOT}/tools/rexglue-sdk/win-amd64/bin/rexglue.exe" CACHE FILEPATH "")

# The SDK package is outside the sysroot.
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY BOTH)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE BOTH)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE BOTH)
