@echo off
setlocal EnableExtensions DisableDelayedExpansion
call "%~dp0scripts\build-native.cmd" %*
set "result=%ERRORLEVEL%"
if "%~1"=="" pause
exit /b %result%
