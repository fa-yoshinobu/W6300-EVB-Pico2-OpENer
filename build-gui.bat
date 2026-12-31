@echo off
rem Windows GUI for the W6300 and ESP32-P4 boards. Requires the .NET 10 SDK.
setlocal
cd /d "%~dp0"
rem The dotnet on PATH may be a 32-bit one without an SDK.
set "DOTNET=dotnet"
if exist "%ProgramFiles%\dotnet\sdk" set "DOTNET=%ProgramFiles%\dotnet\dotnet.exe"
"%DOTNET%" build gui -c Release
set "RC=%ERRORLEVEL%"
echo.
if "%RC%"=="0" (echo OK: %~dp0gui\bin\Release\net10.0-windows\OpENerVirtualIO.exe) else (echo FAILED: see the messages above. Close the app if it is running.)
if not defined NOPAUSE pause
exit /b %RC%
