@echo off
rem W6300 firmware with a fixed IP address (mask 255.255.255.0).
rem Builds only; no board is flashed.
setlocal
set "OPENER_ROOT=%~dp0"
rem The address can also be given as the first argument.
set "ADDRESS=%~1"
if not defined ADDRESS set /p "ADDRESS=Board IP address (example 192.168.250.100): "
rem Optional: a script that puts the build tools on PATH. Skipped when it does not exist.
if not defined OPENER_ENV set "OPENER_ENV=D:\tools\env.ps1"
powershell -NoProfile -ExecutionPolicy Bypass -Command "$ErrorActionPreference='Stop'; if(Test-Path -LiteralPath $env:OPENER_ENV){. $env:OPENER_ENV}; & (Join-Path $env:OPENER_ROOT 'build.ps1') -Address $env:ADDRESS; exit $LASTEXITCODE"
set "RC=%ERRORLEVEL%"
echo.
if "%RC%"=="0" (echo OK: %~dp0build-static\zephyr\zephyr.uf2) else (echo FAILED: see the messages above.)
if not defined NOPAUSE pause
exit /b %RC%
