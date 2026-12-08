@echo off
setlocal
pushd "%~dp0" || exit /b 1
set "choice=%~1"
if not defined choice set "choice=heart"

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

if /i "%choice%"=="heart" goto heart
if /i "%choice%"=="orbit" goto orbit
if /i "%choice%"=="butterfly" goto butterfly
if /i "%choice%"=="whale" goto whale
if /i "%choice%"=="all" goto all
echo Usage: build.cmd [heart^|orbit^|butterfly^|whale^|all] [run]
goto failure

:heart
set "number=0"
set "output=HeartCard"
goto one
:orbit
set "number=1"
set "output=OrbitCard"
goto one
:butterfly
set "number=2"
set "output=ButterflyCard"
goto one
:whale
set "number=3"
set "output=WhaleCard"

:one
call :compile %number% %output%
if errorlevel 1 goto failure
if /i "%~2"=="run" start "" "%~dp0build\%output%.exe"
goto success

:all
call :compile 0 HeartCard
if errorlevel 1 goto failure
call :compile 1 OrbitCard
if errorlevel 1 goto failure
call :compile 2 ButterflyCard
if errorlevel 1 goto failure
call :compile 3 WhaleCard
if errorlevel 1 goto failure
goto success

:compile
cl /nologo /utf-8 /std:c++17 /EHsc /W4 /O2 /MT /D CARD_THEME=%~1 /Fo"build\%~2.obj" /Fe"build\%~2.exe" "particle_cards.cpp" "build\greeting.res" /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib shell32.lib
if errorlevel 1 exit /b 1
echo Built: build\%~2.exe
exit /b 0

:missing_tools
echo Install Visual Studio Build Tools with Desktop development with C++ and a Windows SDK.
:failure
popd
exit /b 1
:success
popd
exit /b 0
