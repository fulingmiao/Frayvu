#pragma once
#include <windows.h>
#include <dwmapi.h>
#include <windowsx.h>
#include <wrl/client.h>
#include <winrt/base.h>
#include <d3d11_4.h>
#include <dxgi1_6.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <numeric>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>
#include "language.hpp"

namespace live {
namespace i18n=winknya::i18n;
using i18n::tr;
using std::vector;
using std::wstring;
using std::to_wstring;
using winrt::com_ptr;
using winrt::check_hresult;

constexpr wchar_t product[]=L"WinkNya Live";
constexpr wchar_t appClass[]=L"WinkNya.Live.1.Panel";
constexpr wchar_t surfaceClass[]=L"WinkNya.Live.1.Sink";
constexpr UINT msgPresent=WM_APP+1, msgDone=WM_APP+2, msgShow=WM_APP+3;
constexpr UINT hotToggle=0x3101, hotEscape=0x3102, hotAlternate=0x3103;
constexpr int minWidth=160,minHeight=90;
constexpr int toggleMask=MOD_CONTROL|MOD_ALT;
constexpr UINT emergencyMask=MOD_CONTROL|MOD_SHIFT;
constexpr UINT emergencyKey=VK_END;

struct Handle {
    HANDLE h{};
    Handle()=default;
    explicit Handle(HANDLE p):h(p){}
    Handle(const Handle&)=delete;
    Handle& operator=(const Handle&)=delete;
    Handle(Handle&& rhs) noexcept:h(std::exchange(rhs.h,nullptr)){}
    Handle& operator=(Handle&& rhs) noexcept {
        if (this!=&rhs){reset();h=std::exchange(rhs.h,nullptr);}
        return *this;
    }
    void reset(HANDLE p=nullptr){if (h && h!=INVALID_HANDLE_VALUE)CloseHandle(h);h=p;}
    ~Handle(){reset();}
    HANDLE get() const{return h;}
    explicit operator bool()const{return h && h!=INVALID_HANDLE_VALUE;}
};
template<class F> struct AtExit { F f; ~AtExit(){f();} };
template<class F> AtExit(F)->AtExit<F>;
[[noreturn]] inline void fail(const wchar_t* reason){throw winrt::hresult_error(E_FAIL,reason);}
inline void need(BOOL ok,const wchar_t* reason){if(!ok)fail(reason);}
inline wstring currentError(){
    try {throw;}
    catch(const winrt::hresult_error& e){
        wchar_t code[24]{};
        swprintf_s(code,L" (0x%08X)",unsigned(e.code().value));
        return wstring(e.message())+(e.code()==E_FAIL?L"":code);
    }catch(const std::bad_alloc&){return tr(L"内存不足，请降低游戏分辨率后重试。");}
    catch(...){return tr(L"处理画面时遇到错误，请重新启动。");}
}
inline int64_t counter() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }
inline double frequency() {static const double value=[](){LARGE_INTEGER f;QueryPerformanceFrequency(&f);return double(f.QuadPart);}();return value;}
inline double now(){return counter()/frequency();}
inline int width(RECT r){return int(r.right-r.left);}
inline int height(RECT r){return int(r.bottom-r.top);}
struct Size {
    int w{},h{};
    bool operator==(const Size&)const=default;
    bool valid() const {return w>=minWidth && h>=minHeight && w<=8192 && h<=8192;}
    int64_t pixels() const {return int64_t(w)*h;}
};
struct WindowRef {
    HWND hwnd{};
    DWORD pid{};
    static WindowRef from(HWND h){DWORD id=0;if(h)GetWindowThreadProcessId(h,&id);return {h,id};}
    bool alive()const{return hwnd && pid && from(hwnd).pid==pid;}
    bool operator==(const WindowRef&)const=default;
};
enum class Quality:int {Adaptive,Fast,Fine};
struct Options {
    int multiplier=2;
    Quality quality=Quality::Adaptive;
    bool hud=true;
    bool camera=true;
    int target=0;  // 0 = fixed multiplier
    int analysis=0;  // gpu search resolution percentage, 0 = adaptive
    uint64_t adapter{};  // zero follows the monitor of the source window
    int delay=3;
    bool smooth=false;
    bool tray=false;
    bool perApp=false;
    int language{}; // Global UI preference, independent of application profiles.
    UINT key='G';
    UINT mods=toggleMask;
};
struct Result {
    double source{},output{},inserted{},workMs{},refresh{};
    int totalFrames{},generated{},cameras{},cuts{},skipped{},resizes{},duplicates{},presents{},late{};
    Size size;
    double seconds{};
    int factor{},goal{};
    Quality quality{};
    bool reduced{},everReduced{},adapterFallback{};
    uint64_t adapter{};
    wstring gpu,reason;
    bool error{};
};
struct Shared {
    std::mutex lock;
    Result latest;
    void publish(const Result& v){std::lock_guard guard(lock);latest=v;}
    Result get(){std::lock_guard guard(lock);return latest;}
};
struct WindowGeometry { RECT target{}; RECT sample{}; bool valid{}; };
}
