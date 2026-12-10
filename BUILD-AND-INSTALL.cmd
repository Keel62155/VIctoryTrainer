@echo off
setlocal EnableExtensions DisableDelayedExpansion
pushd "%~dp0" || exit /b 1
set "CLASSY_DIR=%~1"
if not defined CLASSY_DIR set /p "CLASSY_DIR=Enter your Classy installation folder: "
if not exist "%CLASSY_DIR%\Classy.exe" exit /b 1
set "VT_NO_PAUSE=1"
set "VT_PERSONAL=0"
call BUILD.cmd
if errorlevel 1 exit /b 1
call "dist\VIctoryTrainer 2.2.0-install\Install Into Classy.cmd" "%CLASSY_DIR%"
exit /b %errorlevel%
