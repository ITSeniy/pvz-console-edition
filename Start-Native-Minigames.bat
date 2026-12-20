@echo off
cd /d "%~dp0"
set "PSModulePath="
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0run.ps1" --pvz_native_render=true --pvz_native_audio=true --pvz_native_io=true --pvz_native_resolution=auto -Mouse -UserDataRoot "runtime-data/minigames-test/user" --pvz_test_unlock=true %*
exit /b %ERRORLEVEL%
