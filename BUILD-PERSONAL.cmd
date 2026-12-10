@echo off
setlocal
set "VT_PERSONAL=1"
call "%~dp0BUILD.cmd"
exit /b %errorlevel%
