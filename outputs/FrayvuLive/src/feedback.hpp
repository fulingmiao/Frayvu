#pragma once
#include <windows.h>
#include <shellapi.h>
#include <string>
#include "language.hpp"

namespace winknya::feedback {
enum class Product { Recorder, Live };
inline constexpr wchar_t recorderVersion[]=L"1.11.0";
inline constexpr wchar_t liveVersion[]=L"1.4.0";

// The only inputs are these release constants. Never pass in a window title,
// filename, device ID or diagnostic data. The browser handles sign-in and submission.
inline std::wstring issueUrl(Product product) {
    const bool live=product==Product::Live;
    const std::wstring name=live?L"WinkNya%20Live":L"WinkNya";
    return L"https://github.com/fulingmiao/WinkNya/issues/new?template=feedback.yml&build="+
           name+L"%20"+(live?liveVersion:recorderVersion)+L"&title=%5B"+name+L"%5D%20";
}

#if defined(QF_TEST) || defined(LIVE_TEST)
inline std::wstring lastDraft;
#endif
inline void open(HWND owner,Product product) {
    const auto url=issueUrl(product);
#if defined(QF_TEST) || defined(LIVE_TEST)
    (void)owner;
    lastDraft=url;
#else
    if(INT_PTR(ShellExecuteW(owner,L"open",url.c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32) {
        auto message=std::wstring(i18n::tr(L"无法打开默认浏览器。请在浏览器中打开下方反馈网址。"))+
                    L"\n\nhttps://github.com/fulingmiao/WinkNya/issues/new?template=feedback.yml\n\n"+
                    i18n::tr(L"反馈公开可见，提交前请遮挡私密信息。按 Ctrl+C 可复制此提示。");
        MessageBoxW(owner,message.c_str(),i18n::tr(L"GitHub 反馈"),MB_ICONINFORMATION|MB_OK);
    }
#endif
}
}
