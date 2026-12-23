#include "ui.hpp"
#include <mfapi.h>

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR,int show) {
    using namespace qf;
    i18n::use(0);
    try {
        HANDLE once=CreateMutexW(nullptr,FALSE,L"Local\\QingFrame.Native.Main.1");
        const DWORD status=GetLastError();
        Finally close([&]{if(once) CloseHandle(once);});
        if (once && status==ERROR_ALREADY_EXISTS) {
            if (auto first=FindWindowW(className,nullptr)) {
                DWORD pid{};
                GetWindowThreadProcessId(first,&pid);
                AllowSetForegroundWindow(pid);
                PostMessageW(first,wmRestore,0,0);
            }
            return 0;
        }
        winrt::init_apartment(winrt::apartment_type::single_threaded);
        Finally uninit([]{winrt::uninit_apartment();});
        require(MFStartup(MF_VERSION),tr(L"请安装 Windows 媒体功能包。"));
        Finally shutdown([] {MFShutdown();});
        int count=0;
        auto args=CommandLineToArgvW(GetCommandLineW(),&count);
        fs::path open;
        if (args && count==2) {
            fs::path path=args[1];
            if ((!_wcsicmp(path.extension().c_str(),L".mp4") || !_wcsicmp(path.extension().c_str(),L".qfz")) &&
                fs::is_regular_file(path))
                open=fs::absolute(path);
        }
        if (args) LocalFree(args);
        App app(instance);
        return app.run(show,open);
    } catch (...) { MessageBoxW(nullptr,qf::describe().c_str(),L"WinkNya",MB_ICONERROR);return 1; }
}
