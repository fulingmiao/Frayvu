#pragma once
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <dwmapi.h>
#include <unknwn.h>
#include <winrt/base.h>
#include <algorithm>
#include <atomic>
#include <array>
#include <cmath>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <numbers>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace qf {
using std::wstring;
using std::vector;
using std::to_wstring;
using std::abs;
using winrt::com_ptr;
using winrt::check_hresult;
namespace fs = std::filesystem;
using Tick = int64_t; // 100 ns, same unit as Media Foundation and WASAPI QPC timestamps.
constexpr Tick sec = 10'000'000;
constexpr Tick ms = 10'000;
inline Tick clockNow() {
    static auto freq = [] { LARGE_INTEGER v; QueryPerformanceFrequency(&v); return v.QuadPart; }();
    LARGE_INTEGER v;
    QueryPerformanceCounter(&v);
    return v.QuadPart / freq * sec + v.QuadPart % freq * sec / freq;
}
struct Error { wstring reason; HRESULT code; };
[[noreturn]] inline void fail(const wstring& message, HRESULT hr = E_FAIL) { throw Error{message, hr}; }
inline void require(HRESULT hr, const wstring& msg) { if (FAILED(hr)) fail(msg, hr); }
inline wstring hrText(HRESULT hr) {
    wchar_t hex[14]{};
    swprintf_s(hex, L"0x%08X", static_cast<unsigned>(hr));
    return hex;
}
inline wstring describe() {
    try { throw; }
    catch (const Error& e) { return e.reason + (e.code == E_FAIL ? L"" : L"  (" + hrText(e.code) + L")"); }
    catch (const winrt::hresult_error& e) { return wstring(e.message()) + L"  (" + hrText(e.code()) + L")"; }
    catch (const fs::filesystem_error&) { return L"无法读写文件，请检查保存位置和磁盘空间。"; }
    catch (const std::bad_alloc&) { return L"可用内存不足。请关闭部分应用后重试。"; }
    catch (...) { return L"操作未能完成，请重试。"; }
}
template<class Fn> struct Finally {
    Fn fn;
    ~Finally() { fn(); }
    Finally(const Finally&) = delete;
    explicit Finally(Fn f) : fn(std::move(f)) {}
};
struct Dims { int w{}, h{}; };
inline int width(RECT r) { return int(r.right - r.left); }
inline int height(RECT r) { return int(r.bottom - r.top); }
inline Dims sizeOf(RECT r) { return {width(r), height(r)}; }
inline wstring dimsText(Dims s) { return to_wstring(s.w) + L" × " + to_wstring(s.h); }
inline wstring timeText(Tick t, bool fractions = false) {
    wchar_t s[40];
    t = (std::max<Tick>)(0, t);
    auto n = int(t / sec);
    if (n >= 3600) swprintf_s(s, L"%02d:%02d:%02d", n / 3600, n / 60 % 60, n % 60);
    else swprintf_s(s, L"%02d:%02d", n / 60, n % 60);
    if (fractions) return s + wstring(L".") + to_wstring(t / (sec / 10) % 10);
    return s;
}
enum class Mode { Display, Window, Area };
struct Target {
    Mode mode{Mode::Display};
    HMONITOR monitor{};
    HWND window{};
    DWORD pid{};
    RECT screen{}; // Physical desktop coordinates. Area is absolute on the same monitor.
    RECT area{};
    wstring title;
    wstring device;
    bool primary{};
    Dims size() const { return sizeOf(mode == Mode::Area ? area : screen); }
};
struct Device { wstring name, id; };
// Canvas size follows the movie. Each layer has its own aspect-preserving
// scale and an alignment within the remaining space (or within the crop).
struct Backdrop {
    int style{}; // 0 off, 1 & 2 gradients, 3 still, 4 silent movie, 5 charcoal
    int video{90}, zoom{100}, x{50}, y{50}, bx{50}, by{50}, radius{19};
    Tick offset{};
    fs::path file;
    int width{},height{};
    static bool canvasValid(int w,int h) {
        return w>=64 && h>=64 && w<=4096 && h<=4096 && !(w&1) && !(h&1) && int64_t(w)*h<=4096LL*2160;
    }
    Dims output(Dims source) const {
        if(!style || (!width && !height))return source;
        if(!canvasValid(width,height))fail(L"画布宽高需为 64 到 4096 的偶数，总像素不超过 4096 × 2160。");
        return {width,height};
    }
    bool external() const { return style==3 || style==4; }
    bool valid() const {
        auto pos=[](int v){return v>=0 && v<=100;};
        return ((!width && !height) || canvasValid(width,height)) && style>=0 && style<=5 && video>=20 && video<=100 && zoom>=20 && zoom<=300 &&
               pos(x) && pos(y) && pos(bx) && pos(by) && radius>=0 && radius<=100 && offset>=0 && offset<3650LL*24*3600*sec;
    }
    bool operator==(const Backdrop&) const = default;
};
struct Options {
    fs::path folder;
    int fps{30}, maxSide{1920}, quality{1}, countdown{3}, limitMinutes{0};
    bool loopback{true}, mic{false}, camera{false};
    wstring outputId, micId, cameraId;
    int corner{3}, cameraSize{1};
    bool mirror{true};
    bool cursor{true}, ripple{true}, follow{false}, studio{false}, editCursor{false};
    bool review{true};
    bool separateCursor() const { return studio && editCursor; }
    bool reviewFirst() const {return studio && review;}
    int zoomPercent{150};
    Backdrop backdrop;
    fs::path wallFolder;
    int systemLevel{85}, micLevel{100};
    bool toolbar{true}, shortcuts{true}, stopOnLock{true}, gpu{true}, autoSmooth{false};
    int engine{},flowScale{100};
    bool turnGuard{true};
    wstring lsFolder;
    std::array<UINT, 4> keys{'R', 'P', 'Z', 'S'};
};
struct Image {
    int w{}, h{};
    vector<BYTE> bgra;
    explicit operator bool() const { return w > 0 && h > 0 && !bgra.empty(); }
};
struct Clip {
    fs::path file;
    fs::path original; // Available on a freshly interpolated result, for quick A/B playback.
    Tick duration{};
    Dims size{};
    int frames{};
    bool hardware{}, hasAudio{}, png{};
    wstring encoder;
    wstring warning;
    int interpolation{}; // 1 built-in, 2 installed LSFG, 3 built-in fallback
    int turnPairs{}, localFrames{};
    bool edited{},hasProject{},gif{};
    bool still() const { return png||gif; }
    double fps{};
};
struct Pointer {
    float x{.5f}, y{.5f};
    bool inside{}, clicked{};
};
struct State {
#ifdef QF_TEST
    std::function<Pointer(Tick)> pointerFixture;
#endif
    std::atomic<bool> finish{}, pause{}, manual{}, ready{}, saving{}, hiddenTarget{};
    std::atomic<Tick> elapsed{};
    std::atomic<float> level{};
    std::atomic<int> frames{};
    std::atomic<bool> micMuted{}, systemMuted{};
    Clip result;
    wstring error;
    void reset() {
        finish = false; pause = false; manual = false; ready = false; saving = false;
        hiddenTarget = false; elapsed = 0; level = 0; frames = 0;
        micMuted = false; systemMuted = false;
        result = {}; error.clear();
    }
};
struct Effects {
    float originX{}, originY{}, span{1};
    float pulseX{}, pulseY{}, phase{-1};
};
struct Director {
    Tick lastClick{-10*sec}, lastZoom{-10*sec}, previous{};
    float cx{.5f}, cy{.5f}, px{}, py{}, scale{1};
    Effects evaluate(const Options& options, Pointer p, Tick t, bool manual);
};
inline Dims fit(Dims in, int cap, bool even = true) {
    const int bound = cap ? cap : 4096;
    double ratio = std::min({1., double(bound) / std::max(1, std::max(in.w, in.h)),
        std::sqrt((4096.*2160.) / std::max(1., double(in.w)*in.h))});
    int w = int(std::lround(in.w * ratio)), h = int(std::lround(in.h * ratio));
    return even ? Dims{std::max(2,w & ~1),std::max(2,h & ~1)} : Dims{w,h};
}
void capture(const Target&, const Options&, State&, bool png = false);
vector<Device> microphones(bool output);
vector<Device> cameras();
vector<Target> displays();
vector<Target> windows();
bool validate(Target&);
fs::path configPath();
Options loadOptions();
void saveOptions(const Options&);
fs::path newName(const fs::path& folder, bool png, bool trim = false);
void ensureSpace(const fs::path&, uint64_t minBytes);
void savePng(const fs::path&, const Image&);
Image readPng(const fs::path&, int maxSide, Dims* actual=nullptr);
Image readVideo(const fs::path&, Tick when, int maxSide, Clip* info = nullptr);
vector<fs::path> recent(const fs::path&);
wstring fileSizeText(const fs::path&);
void reveal(const fs::path&, bool select);
bool copyFile(HWND, const fs::path&, bool asPath = false);
fs::path pickFolder(HWND, const fs::path&, const wchar_t* title=L"选择视频和截图的保存文件夹");
fs::path pickVideo(HWND);
// A studio recording stores only normalized positions in the captured area.
struct Cue {
    Tick time{};
    float x{},y{};
    unsigned action{}; // 0 movement, 1 click, 2 shortcut, 3 left the captured area
};
struct Shot {
    Tick begin{},end{};
    float x{.5f},y{.5f};
    int percent{175};
    bool follow{};
};
struct Cover {
    Tick begin{},end{};
    float left{},top{},right{},bottom{};
};
struct CursorStyle {
    bool separate{}, pulse{};
    int shape{1}, scale{125}, smooth{1}, color{};
    bool hidden{};
    std::shared_ptr<const Image> art;
    float hotX{},hotY{};
    bool shown() const {return separate && shape!=0 && !hidden;}
};
struct Edits {
    vector<Shot> shots;
    vector<Cover> covers;
    bool halo{},zoomMuted{};
    int easing{360};
    CursorStyle cursor;
    Backdrop backdrop;
};
struct Project {
    vector<Cue> cues;
    Edits edits;
};
struct GifOptions {int fps{15},maxSide{720};bool loop{true};};
struct Export {
    Tick begin{}, end{};
    bool mute{};
    std::atomic<bool> cancel{}, paused{};
    std::atomic<int> progress{};
    std::atomic<Tick> rendered{};
    std::atomic<int> inserted{};
    std::atomic<int> cuts{};
    std::atomic<int> activeEngine{},turns{},localFrames{};
    std::unique_ptr<Project> project;
    bool interpolate{true};
    std::optional<GifOptions> gif;
    wstring fallback;
    Clip result;
    wstring error;
};
void trimVideo(const Clip& original, Export& job, const fs::path& destination={});
void smoothVideo(const Clip&, const Options&, Export&);
void playPreview(const fs::path&,Tick start,std::atomic<bool>& stop,std::function<void(Image&&,Tick)> display);
void renderStill(const Clip&,const Project&,Tick,const fs::path& out);
} // namespace qf
