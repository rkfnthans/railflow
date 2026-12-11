@echo off
setlocal EnableExtensions DisableDelayedExpansion
if "%~1"=="--help" (
    echo Usage: BUILD_RAILFLOW.cmd [--core] [CMake -D options]
    echo Default: build all programs, fetch OpenCV if needed, run tests.
    exit /b 0
)
where cmake.exe >nul 2>&1
if errorlevel 1 (
    echo Install CMake and Visual Studio C++ Build Tools with the Windows SDK.
    echo Then reopen the terminal or use Developer PowerShell for VS 2022.
    exit /b 1
)
if "%~1"=="--core" goto core
cmake.exe -DRAILFLOW_BUILD_CAMERA=ON %* -P "%~dp0build-native.cmake"
exit /b %ERRORLEVEL%
:core
rem Percent-star is unaffected by SHIFT; forward only the remaining arguments.
set "options="
:next
shift
if "%~1"=="" goto buildCore
set "options=%options% %1"
goto next
:buildCore
cmake.exe -DRAILFLOW_BUILD_CAMERA=OFF %options% -P "%~dp0build-native.cmake"
exit /b %ERRORLEVEL%
