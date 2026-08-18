@echo off
setlocal
set "exitCode=0"
set "didPushd="

pushd "%~dp0"
if errorlevel 1 (
    set "exitCode=%errorlevel%"
    goto :cleanup
)
set "didPushd=1"

call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64
if errorlevel 1 (
    set "exitCode=%errorlevel%"
    goto :cleanup
)

cmake -S . -B build\release -G Ninja -DCMAKE_BUILD_TYPE=Release
if errorlevel 1 (
    set "exitCode=%errorlevel%"
    goto :cleanup
)

cmake --build build\release --parallel
if errorlevel 1 (
    set "exitCode=%errorlevel%"
    goto :cleanup
)

ctest --test-dir build\release --output-on-failure
if errorlevel 1 set "exitCode=%errorlevel%"

:cleanup
if defined didPushd popd
endlocal & exit /b %exitCode%
