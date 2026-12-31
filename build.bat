@echo off
rem W6300 firmware that gets its IP address from DHCP.
rem Builds only; no board is flashed.
setlocal
set "OPENER_ROOT=%~dp0"
rem Optional: a script that puts the build tools on PATH. Skipped when it does not exist.
if not defined OPENER_ENV set "OPENER_ENV=D:\tools\env.ps1"
powershell -NoProfile -ExecutionPolicy Bypass -Command "$ErrorActionPreference='Stop'; if(Test-Path -LiteralPath $env:OPENER_ENV){. $env:OPENER_ENV}; & (Join-Path $env:OPENER_ROOT 'build.ps1'); exit $LASTEXITCODE"
set "RC=%ERRORLEVEL%"
echo.
if "%RC%"=="0" (echo OK: %~dp0build\zephyr\zephyr.uf2) else (echo FAILED: see the messages above.)
if not defined NOPAUSE pause
exit /b %RC%
