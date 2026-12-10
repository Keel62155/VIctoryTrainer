@echo off
setlocal EnableExtensions DisableDelayedExpansion
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Install-Trainer.ps1" -ClassyDir "%~1"
set "result=%errorlevel%"
if not "%TRAINER_INSTALL_NO_PAUSE%"=="1" pause
exit /b %result%
