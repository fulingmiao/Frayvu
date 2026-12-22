@echo off
setlocal EnableExtensions
set "sdk=%~f1"
set "dest=%~f2"
if not exist "%sdk%\lib\avformat.lib" (echo Missing codec development libraries & exit /b 1)
if not exist "%dest%" mkdir "%dest%"
set "vswhere=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%vswhere%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "vsroot=%%i"
if not defined vsroot exit /b 1
call "%vsroot%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
rc /nologo /fo "%dest%\media.res" "%~dp0media.rc" || exit /b 1
cl /nologo /LD /MT /std:c++20 /utf-8 /permissive- /EHsc /W4 /O2 /Gy /Gw /DNDEBUG /DWIN32_LEAN_AND_MEAN /DNOMINMAX /D_WIN32_WINNT=0x0A00 /external:I"%sdk%\include" /external:W0 /Fo"%dest%\media.obj" /Fe"%dest%\WinkNyaMedia.dll" "%~dp0media.cpp" "%dest%\media.res" /link /LIBPATH:"%sdk%\lib" /INCREMENTAL:NO /OPT:REF /OPT:ICF /DYNAMICBASE /NXCOMPAT /HIGHENTROPYVA /MAP:"%dest%\WinkNyaMedia.map" /IMPLIB:"%dest%\WinkNyaMedia.lib" avformat.lib avcodec.lib swscale.lib avutil.lib dav1d.lib aom.lib libkvazaar.lib mfuuid.lib ole32.lib strmiids.lib user32.lib bcrypt.lib advapi32.lib
exit /b %errorlevel%
