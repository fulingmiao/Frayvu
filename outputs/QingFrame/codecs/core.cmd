@echo off
setlocal
call "%~dp0env.cmd" || exit /b 1
set "flags=-G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded -DCMAKE_POLICY_DEFAULT_CMP0091=NEW -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DBUILD_SHARED_LIBS=OFF"
cmake -S libaom-3.15.3 -B aom-encode %flags% -DCMAKE_INSTALL_PREFIX="%prefix%" -DENABLE_NASM=ON -DENABLE_DOCS=OFF -DENABLE_TESTS=OFF -DENABLE_TESTDATA=OFF -DENABLE_EXAMPLES=OFF -DENABLE_TOOLS=OFF -DENABLE_APPS=OFF -DCONFIG_AV1_HIGHBITDEPTH=0 -DCONFIG_AV1_DECODER=0 -DCONFIG_REALTIME_ONLY=1 > aom.log 2>&1 || exit /b 1
cmake --build aom-encode -j 5 --target install >> aom.log 2>&1 || exit /b 2
cmake -S kvazaar-2.3.2 -B kvz %flags% -DCMAKE_INSTALL_PREFIX="%prefix%" -DBUILD_TESTS=OFF -DBUILD_KVAZAAR_BINARY=OFF -DUSE_CRYPTO=OFF > kvz.log 2>&1 || exit /b 3
cmake --build kvz -j 5 --target install >> kvz.log 2>&1 || exit /b 4
exit /b 0
