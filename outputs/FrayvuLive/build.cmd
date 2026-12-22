@echo off
setlocal EnableExtensions
pushd "%~dp0"
set "dest=%~1"
if not defined dest set "dest=%cd%\build"
if not exist "%dest%" mkdir "%dest%"
for %%G in ("%dest%") do set "dest=%%~fG"
set "vswhere=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%vswhere%" goto :missing
for /f "usebackq tokens=*" %%G in (`"%vswhere%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "vs=%%G"
if not defined vs goto :missing
call "%vs%\VC\Auxiliary\Build\vcvars64.bat" >nul || goto :bad
set "cf=/nologo /std:c++20 /permissive- /utf-8 /Zc:__cplusplus /EHsc /W4 /wd4324 /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX /D_WIN32_WINNT=0x0A00 /DWINVER=0x0A00 /O2 /Oi /Gw /Gy /MT /DNDEBUG"
set "libs=user32.lib gdi32.lib advapi32.lib shell32.lib shlwapi.lib ole32.lib oleaut32.lib comctl32.lib uuid.lib windowsapp.lib runtimeobject.lib dwmapi.lib dcomp.lib d3d11.lib dxgi.lib d2d1.lib dwrite.lib windowscodecs.lib winmm.lib avrt.lib"
fxc /nologo /O3 /Ges /T vs_5_0 /E screenVS /Fh "%dest%\triangle.h" /Vn lv_triangle src\live.hlsl >nul || goto :bad
fxc /nologo /O3 /Ges /T vs_5_0 /E scatterVS /Fh "%dest%\scatterVS.h" /Vn lv_scatterVS src\live.hlsl >nul || goto :bad
for %%S in (locate realFrame synth badge shiftCost fixedMask restoreDetail endpointFlow scatterPS) do (
 fxc /nologo /O3 /Ges /T ps_5_0 /E %%S /Fh "%dest%\%%S.h" /Vn lv_%%S src\live.hlsl >nul || goto :bad
)
if /I "%~2"=="shaders" goto :ok
set "entry=src\app.cpp"
set "bin=WinkNyaLive"
set "core=src\adapters.cpp src\gpu.cpp src\session.cpp src\panel.cpp src\settings.cpp"
set "mode=/SUBSYSTEM:WINDOWS /MANIFEST:NO"
set "res="
if /I "%~2"=="adapters" (
 set "cf=%cf% /DLIVE_TEST"
 set "entry=tests\cards.cpp"
 set "core=src\adapters.cpp"
 set "bin=Adapters"
 set "mode=/SUBSYSTEM:CONSOLE"
 goto :compile
)
if /I "%~2"=="capture" (
 set "cf=%cf% /DLIVE_TEST"
 set "entry=tests\capture.cpp"
 set "core=src\adapters.cpp src\gpu.cpp src\session.cpp"
 set "bin=CaptureTest"
 set "mode=/SUBSYSTEM:CONSOLE"
 goto :compile
)
if /I "%~2"=="quality" (
 set "cf=%cf% /DLIVE_TEST"
 set "entry=tests\quality.cpp"
 set "core=src\adapters.cpp src\gpu.cpp"
 set "bin=Quality"
 set "mode=/SUBSYSTEM:CONSOLE"
 goto :compile
)
if /I "%~2"=="bench" (
 set "cf=%cf% /DLIVE_TEST"
 set "entry=tests\bench.cpp"
 set "core=src\adapters.cpp src\gpu.cpp"
 set "bin=Bench"
 set "mode=/SUBSYSTEM:CONSOLE"
 goto :compile
)
rc /nologo /fo "%dest%\app.res" src\app.rc || goto :bad
set res="%dest%\app.res"
if /I "%~2"=="test" (
 set "cf=%cf% /DLIVE_TEST"
 set "entry=tests\test.cpp src\app.cpp"
 set "bin=LiveTests"
 set "mode=/SUBSYSTEM:CONSOLE /MANIFEST:NO"
)
:compile
cl %cf% /MP3 /I"src" /I"%dest%" /Fo"%dest%\\" /Fe"%dest%\%bin%.exe" %entry% %core% %res% /link %mode% /INCREMENTAL:NO /OPT:REF /OPT:ICF /DYNAMICBASE /NXCOMPAT /HIGHENTROPYVA %libs%
if errorlevel 1 goto :bad
echo Built %bin%.exe
:ok
popd
exit /b 0
:missing
echo Install Visual Studio 2022 with the Windows 11 SDK and C++ Desktop tools.
:bad
popd
exit /b 1
