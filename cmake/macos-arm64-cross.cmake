# Build the Apple Silicon version on an Intel Mac. build-macos.sh uses this file
# for PVZ_ARCH=arm64. Naming the system makes CMake treat it as a cross build.
set(CMAKE_SYSTEM_NAME Darwin)
set(CMAKE_SYSTEM_VERSION "${CMAKE_HOST_SYSTEM_VERSION}")
set(CMAKE_SYSTEM_PROCESSOR arm64)
set(CMAKE_OSX_ARCHITECTURES arm64 CACHE STRING "")

# Codegen runs on this Mac, so it needs the Intel build of the same SDK version.
# build-macos.sh passes REXGLUE_CODEGEN_EXECUTABLE.
