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
#include "../../FrayvuLive/src/language.hpp"

namespace qf {
namespace i18n=winknya::i18n;
using i18n::tr;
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
    catch (const fs::filesystem_error&) { return tr(L"无法读写文件，请检查保存位置和磁盘空间。"); }
    catch (const std::bad_alloc&) { return tr(L"可用内存不足。请关闭部分应用后重试。"); }
    catch (...) { return tr(L"操作未能完成，请重试。"); }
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
inline wstring preciseTime(Tick t) {
    t=std::max<Tick>(0,t);
    wchar_t fragment[8];
    swprintf_s(fragment,L".%03d",int(t/ms%1000));
    return timeText(t)+fragment;
}
// Index every step from zero. Repeatedly adding a rounded period slowly
// loses the boundary of a frame at fractional and high nominal rates.
inline Tick stepTime(Tick at,double fps,int direction) {
    if(!std::isfinite(fps) || fps<=0)fps=30;
    fps=std::clamp(fps,1.,240.);
    Tick frame=Tick(std::floor(double(at)*fps/sec+.0001));
    return std::llround(std::max<Tick>(0,frame+direction)*double(sec)/fps);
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
    wstring handout; // Whiteboard document at recording start, without its path.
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
        if(!canvasValid(width,height))fail(tr(L"画布宽高需为 64 到 4096 的偶数，总像素不超过 4096 × 2160。"));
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
constexpr int minOutputFps=24,maxOutputFps=240;
constexpr std::array<int,16> framePresets{24,30,48,50,60,72,75,90,96,100,120,144,165,180,200,240};
inline bool higherRate(double source,int target){
    // Treat nominal rates such as 59.94 and 60 as one preset.
    return target>=minOutputFps && target<=maxOutputFps && (source<=0 || target>source+std::max(.1,source*.0011));
}
inline int suggestRate(double source,int preferred){
    if(higherRate(source,preferred))return preferred;
    if(!higherRate(source,maxOutputFps))return 0;
    return std::clamp(int(std::lround(source*2)),minOutputFps,maxOutputFps);
}
inline wstring fpsLabel(int fps){return to_wstring(fps)+tr(L" 帧/秒");}
inline wstring sourceFpsLabel(double fps){
    if(fps<=0)return tr(L"跟随原片");
    if(std::abs(fps-std::round(fps))<.005)return fpsLabel(int(std::lround(fps)));
    wchar_t label[40]{};
    swprintf_s(label,L"%.2f",fps);
    return wstring(label)+tr(L" 帧/秒");
}
// 0..3 retain their original INI names. A missing stop key inherits start.
enum ShortcutId : int { RecordStart, RecordPause, ManualZoom, SaveShot, RecordStop, ShortcutCount };
inline constexpr UINT oldModifiers=MOD_CONTROL|MOD_ALT;
struct Binding {
    UINT key{};
    UINT mods=oldModifiers;
    bool operator==(const Binding&) const=default;
    bool valid() const {
        if(mods & ~(MOD_CONTROL|MOD_ALT|MOD_SHIFT))return false;
        if(key>=VK_F1 && key<=VK_F24)return key!=VK_F12 && !(key==VK_F4 && (mods&MOD_ALT));
        return (mods&(MOD_CONTROL|MOD_ALT)) && ((key>='0' && key<='9') || (key>='A' && key<='Z'));
    }
    wstring label() const {
        wstring name;
        if(mods&MOD_CONTROL)name+=L"Ctrl + ";
        if(mods&MOD_ALT)name+=L"Alt + ";
        if(mods&MOD_SHIFT)name+=L"Shift + ";
        if(key>=VK_F1 && key<=VK_F24)return name+L"F"+to_wstring(key-VK_F1+1);
        return name+wchar_t(key);
    }
};
struct Options {
    fs::path folder;
    int storage{}; // 0 mode/content/day, 1 mode/day without titles, 2 legacy flat
    wstring topic; // Optional fixed label, never populated from captured windows.
    int fps{30}, maxSide{1920}, quality{1}, countdown{3}, limitMinutes{0};
    int recordCodec{},exportCodec{}; // 0 AVC, 1 HEVC, 2 AV1. Independent defaults.
    int bitrateMbps{}; // zero selects a resolution, quality and frame-rate based budget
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
    int language{}; // 0 follows the Windows display language.
    int appearance{}; // 0 follows Windows, 1 is light, 2 is dark.
    int smoothFps{60};
    int engine{},flowScale{100};
    bool turnGuard{true};
    wstring lsFolder;
    std::array<Binding,ShortcutCount> keys{{{'R'}, {'P'}, {'Z'}, {'S'}, {'R'}}};
    bool sharedRecordKey() const {return keys[RecordStart]==keys[RecordStop];}
};
inline const wchar_t* codecName(int codec) {
    return codec==0?L"H.264":codec==1?L"HEVC":codec==2?L"AV1":tr(L"视频");
}
inline int videoBudget(Dims size,int fps,int quality,int codec,int fixedMbps) {
    if(fixedMbps>0)return std::clamp(fixedMbps,1,120)*1000000;
    constexpr double bpp[]={.056,.116,.218};
    double scale=codec==1?.72:codec==2?.62:1.;
    double bits=size.w*double(size.h)*30*std::sqrt(std::max(fps,1)/30.)*bpp[std::clamp(quality,0,2)]*scale;
    return int(std::clamp(bits,500000.,65000000.));
}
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
    int codec{-1};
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
// Written by the annotation window and consumed by the capture thread.
// Pixels are premultiplied BGRA in the selected source's coordinate system.
// An idle recorder owns no drawing surface and never takes this lock.
struct InkFeed {
    std::atomic<bool> drawing{}, changed{};
    std::mutex guard;
    Dims size{};
    vector<uint32_t> pixels;
    RECT dirty{};
    bool visible{}, white{};
    void publish(RECT r) { // caller owns guard
        if (!IsRectEmpty(&r)) UnionRect(&dirty,&dirty,&r);
        changed.store(true);
    }
    void dismiss() {
        std::lock_guard lock(guard);
        visible=white=false;drawing=false;
        dirty={};size={};
        vector<uint32_t>{}.swap(pixels);
        changed=true;
    }
    void reset() {
        std::lock_guard lock(guard);
        drawing=false; changed=false;
        white=visible=false; dirty={}; size={};
        vector<uint32_t>{}.swap(pixels);
    }
};
enum class BoardSession { Off, WhiteOnly, WithScreen };
struct State {
    BoardSession board=BoardSession::Off;
    InkFeed ink;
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
    void reset(bool keepBoard=false) {
        if(!keepBoard){ink.reset(); board=BoardSession::Off;}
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
wstring safeSubject(const wstring&,size_t limit=42);
fs::path newName(const fs::path& folder, bool png, bool trim = false);
fs::path recordingName(const Options&,const Target&,BoardSession,bool png,SYSTEMTIME time={});
fs::path recordingExample(const Options&);
fs::path derivedName(const Options&,const fs::path& input,const wstring& suffix,const wstring& extension=L".mp4");
fs::path pendingName(const fs::path&);
struct RecordingLabel {wstring title,when;};
RecordingLabel recordingLabel(const fs::path&);
void ensureSpace(const fs::path&, uint64_t minBytes);
void savePng(const fs::path&, const Image&);
Image readPng(const fs::path&, int maxSide, Dims* actual=nullptr);
Image readVideo(const fs::path&, Tick when, int maxSide, Clip* info = nullptr);
vector<fs::path> recent(const fs::path&);
wstring fileSizeText(const fs::path&);
void reveal(const fs::path&, bool select);
bool copyFile(HWND, const fs::path&, bool asPath = false);
fs::path pickFolder(HWND, const fs::path&, const wchar_t* title=tr(L"选择视频和截图的保存文件夹"));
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
    bool interpolate{true},trim{};
    std::optional<GifOptions> gif;
    wstring fallback;
    Clip result;
    wstring error;
};
void trimVideo(const Clip& original, Export& job, const fs::path& destination={},int storage=0);
void smoothVideo(const Clip&, const Options&, Export&);
void playPreview(const fs::path&,Tick start,std::atomic<bool>& stop,std::function<void(Image&&,Tick)> display);
void renderStill(const Clip&,const Project&,Tick,const fs::path& out);
} // namespace qf
