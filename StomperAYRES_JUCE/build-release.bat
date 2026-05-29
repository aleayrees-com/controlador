@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64
cmake -S "%~dp0" -B "%~dp0build\release" -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build "%~dp0build\release" --parallel
ctest --test-dir "%~dp0build\release" --output-on-failure
