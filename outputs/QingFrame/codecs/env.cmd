@echo off
set "vswhere=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%vswhere%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "vsroot=%%i"
if not defined vsroot exit /b 1
call "%vsroot%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set "sdk=%~dp0"
set "PATH=%sdk%nasm-2.16.03;%vsroot%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%vsroot%\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%;%ProgramFiles%\Git\usr\bin"
set "prefix=%sdk%stage"
cd /d "%sdk%"
