@echo off
setlocal
set "root=%~dp0"
set "root=%root:~0,-1%"
set "devcmd=C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\Common7\Tools\VsDevCmd.bat"
if not exist "%devcmd%" exit /b 1
call "%devcmd%" -arch=x64 -host_arch=x64
if errorlevel 1 exit /b %errorlevel%

set "juce=C:\Users\Administrator\Documents\_Controlador\StomperAYRES_JUCE\build\release\_deps\juce-src"
set "smoke=OFF"
if "%PADS_BUILD_SMOKE%"=="1" set "smoke=ON"
if exist "%juce%\CMakeLists.txt" (
  cmake -S "%root%" -B "%root%\build\release" -G Ninja -DCMAKE_BUILD_TYPE=Release "-DPADS_BUILD_SMOKE=%smoke%" "-DJUCE_SOURCE_DIR=%juce%"
) else (
  cmake -S "%root%" -B "%root%\build\release" -G Ninja -DCMAKE_BUILD_TYPE=Release "-DPADS_BUILD_SMOKE=%smoke%"
)
if errorlevel 1 exit /b %errorlevel%
if "%PADS_BUILD_SMOKE%"=="1" (
  cmake --build "%root%\build\release" --target PadsWorshipVST3_VST3 PadsWorshipSmoke --parallel 4
  if errorlevel 1 exit /b 1
  exit /b 0
)
cmake --build "%root%\build\release" --target PadsWorshipVST3_VST3 --parallel 4
if errorlevel 1 exit /b 1
exit /b 0
