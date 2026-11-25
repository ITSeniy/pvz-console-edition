@echo off
cd /d "%~dp0"
set "PSModulePath="
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0run.ps1" --pvz_native_render=true -Mouse %*
exit /b %ERRORLEVEL%
