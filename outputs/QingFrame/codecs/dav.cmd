@echo off
setlocal
call "%~dp0env.cmd" || exit /b 1
set "PYTHONPATH=%CD%\meson-tools"
py -m mesonbuild.mesonmain setup --buildtype release --default-library static -Db_vscrt=mt -Denable_tools=false -Denable_tests=false -Denable_examples=false --prefix="%prefix%" dav dav1d-1.5.5 >dav.log 2>&1 || exit /b 1
ninja -C dav -j 5 install >>dav.log 2>&1 || exit /b 2
copy /Y "%prefix%\lib\libdav1d.a" "%prefix%\lib\dav1d.lib" > nul || exit /b 3
