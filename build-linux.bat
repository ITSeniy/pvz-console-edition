@echo off
rem Cross-build the Linux x86_64 version on Windows, without WSL.
rem   build-linux.bat configure   then   build-linux.bat
rem Prerequisites: LLVM on PATH, tools\linux-sysroot, tools\rexglue-sdk\linux-amd64.
setlocal
cd /d "%~dp0"
if not defined PVZ_VS for /d %%e in ("%ProgramFiles%\Microsoft Visual Studio\*") do for /d %%f in ("%%~e\*") do if exist "%%~f\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" set "PVZ_VS=%%~f"
if not defined PVZ_VS (
    echo Visual Studio with CMake was not found. Set PVZ_VS to its folder. 1>&2
    exit /b 1
)
set "PVZ_CMAKE=%PVZ_VS%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
set "PVZ_NINJA=%PVZ_VS%\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe"
if "%1"=="configure" (
    "%PVZ_CMAKE%" -S . -B out\linux-x86_64 -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_MAKE_PROGRAM=%PVZ_NINJA%" "-DCMAKE_TOOLCHAIN_FILE=%CD%\cmake\linux-x86_64-cross.cmake" "-DCMAKE_PREFIX_PATH=%CD%\tools\rexglue-sdk\linux-amd64" -DREXSDK_VERSION=0.10.0 -DBUILD_TESTING=OFF -DREXGLUE_RECOMP_DEBUG_INFO=none
) else (
    "%PVZ_CMAKE%" --build out\linux-x86_64 --parallel %NUMBER_OF_PROCESSORS% %*
)
exit /b %errorlevel%
