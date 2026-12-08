@echo off
setlocal
pushd "%~dp0" || exit /b 1

set "vswhere=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "vs_install="
if not exist "%vswhere%" goto missing_tools
for /f "usebackq delims=" %%I in (`"%vswhere%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "vs_install=%%I"
if not defined vs_install goto missing_tools

call "%vs_install%\Common7\Tools\VsDevCmd.bat" -no_logo -arch=x64 -host_arch=x64
if errorlevel 1 goto failure
if not exist "build" mkdir "build"

rc /nologo /fo "build\greeting.res" "greeting.rc"
if errorlevel 1 goto failure
cl /nologo /utf-8 /std:c++17 /EHsc /W4 /O2 /MT /Fo"build\christmas.obj" /Fe"build\ChristmasCard.exe" "christmas.cpp" "build\greeting.res" /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib shell32.lib
if errorlevel 1 goto failure

echo Built: build\ChristmasCard.exe
if /i "%~1"=="run" start "" "%~dp0build\ChristmasCard.exe"
popd
exit /b 0

:missing_tools
echo Install Visual Studio Build Tools with Desktop development with C++ and a Windows SDK.
:failure
popd
exit /b 1
