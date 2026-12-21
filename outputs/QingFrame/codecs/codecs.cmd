@echo off
setlocal
call "%~dp0env.cmd" || exit /b 1
set "VSLANG=1033"
set "INCLUDE=%prefix%\include;%sdk%nv-codec-headers-n13.0.19.0\include;%INCLUDE%"
set "LIB=%prefix%\lib;%LIB%"
set "MSYS2_PATH_TYPE=inherit"
set "CHERE_INVOKING=1"
set "LC_ALL=C"
"%ProgramFiles%\Git\bin\bash.exe" --noprofile --norc ./build-ff.sh %* > ffbuild.log 2>&1
exit /b %errorlevel%
