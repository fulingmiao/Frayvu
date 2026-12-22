@echo off
setlocal EnableExtensions
pushd "%~dp0"
set "obj=%~1"
if not defined obj set "obj=%cd%\build"
if not exist "%obj%" mkdir "%obj%"
for %%P in ("%obj%") do set "obj=%%~fP"
set "vswhere=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%vswhere%" goto :needvs
for /f "usebackq tokens=*" %%i in (`"%vswhere%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "vsroot=%%i"
if not defined vsroot goto :needvs
call "%vsroot%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 goto :failed
set "CFLAGS=/nologo /std:c++20 /utf-8 /permissive- /Zc:__cplusplus /EHsc /W4 /wd4324 /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX /O2 /Oi /Gy /Gw /MT /DNDEBUG /D_WIN32_WINNT=0x0A00 /DWINVER=0x0A00"
set "libs=user32.lib gdi32.lib shell32.lib shlwapi.lib advapi32.lib comctl32.lib ole32.lib oleaut32.lib propsys.lib uuid.lib windowsapp.lib runtimeobject.lib dwmapi.lib d3d11.lib dxgi.lib d2d1.lib dwrite.lib windowscodecs.lib mfplat.lib mf.lib mfreadwrite.lib mfuuid.lib evr.lib wmcodecdspuuid.lib winmm.lib avrt.lib wtsapi32.lib"
rem Share the capture-independent interpolation core, never the Live executable.
set "live=%cd%\..\FrayvuLive\src"
fxc /nologo /O3 /Ges /T vs_5_0 /E screenVS /Fh "%obj%\triangle.h" /Vn lv_triangle "%live%\live.hlsl" >nul || goto :failed
fxc /nologo /O3 /Ges /T vs_5_0 /E scatterVS /Fh "%obj%\scatterVS.h" /Vn lv_scatterVS "%live%\live.hlsl" >nul || goto :failed
for %%S in (locate realFrame synth badge shiftCost fixedMask restoreDetail endpointFlow scatterPS) do (
 fxc /nologo /O3 /Ges /T ps_5_0 /E %%S /Fh "%obj%\%%S.h" /Vn lv_%%S "%live%\live.hlsl" >nul || goto :failed
)
for %%S in (composite studioFrame planeY planeUV packed) do (
 fxc /nologo /O3 /Ges /T ps_5_0 /E %%S /Fh "%obj%\%%S.h" /Vn qf_%%S src\screen.hlsl >nul || goto :failed
)
for %%S in (stationary expandUI residual endpoint reproject) do (
 fxc /nologo /O3 /Ges /T ps_5_0 /E %%S /Fh "%obj%\%%S.h" /Vn qf_%%S src\turn.hlsl >nul || goto :failed
)
for %%S in (original estimate interpolate) do (
 fxc /nologo /O3 /Ges /T ps_5_0 /E %%S /Fh "%obj%\%%S.h" /Vn qf_%%S src\flow.hlsl >nul || goto :failed
)
fxc /nologo /O3 /Ges /T vs_5_0 /E quad /Fh "%obj%\quad.h" /Vn qf_quad src\screen.hlsl >nul || goto :failed
rc /nologo /fo "%obj%\app.res" src\app.rc || goto :failed
set "entry=src\main.cpp"
set "bin=WinkNya"
if /I "%~2"=="test" (
 set "entry=tests\checks.cpp"
 set "bin=QingFrameTests"
 set "CFLAGS=%CFLAGS% /DQF_TEST"
)
cl %CFLAGS% /MP4 /I"%obj%" /I"src" /Fo"%obj%\\" /Fe"%obj%\%bin%.exe" %entry% src\audio.cpp src\camera.cpp src\graphics.cpp src\recorder.cpp src\movie.cpp src\codec.cpp src\files.cpp src\storage.cpp src\draw.cpp src\illustration.cpp src\ui.cpp src\sketch.cpp src\board.cpp src\handout.cpp src\office.cpp src\openxml.cpp src\actions.cpp src\views.cpp src\picker.cpp src\editor.cpp src\flow.cpp "%live%\gpu.cpp" src\ls_local.cpp src\smooth.cpp src\focus.cpp src\studio.cpp src\wallpaper.cpp src\decor.cpp src\pointer.cpp "%obj%\app.res" /link /SUBSYSTEM:WINDOWS /MANIFEST:NO /INCREMENTAL:NO /OPT:REF /OPT:ICF /DYNAMICBASE /NXCOMPAT /HIGHENTROPYVA %libs%
if errorlevel 1 goto :failed
set "media=%~3"
if not defined media set "media=%cd%\build\media"
if exist "%media%\WinkNyaMedia.dll" (
 copy /Y "%media%\WinkNyaMedia.dll" "%obj%\WinkNyaMedia.dll" >nul || goto :failed
 copy /Y "%media%\ThirdParty.txt" "%obj%\ThirdParty.txt" >nul || goto :failed
) else (
 echo H.264 only. Build the codec library before packaging or running codec tests.
)
echo Built "%obj%\%bin%.exe"
popd
exit /b 0
:needvs
echo Install Visual Studio 2022 Desktop development with C++ and Windows 11 SDK.
:failed
popd
exit /b 1
