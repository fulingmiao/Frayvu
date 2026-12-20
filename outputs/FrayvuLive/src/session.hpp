#pragma once
#include "common.hpp"

namespace live {
bool isTarget(WindowRef ref,bool allowSelf=false);
bool foreground(WindowRef ref);
wstring windowTitle(WindowRef ref);
double refreshRate(HMONITOR monitor);
WindowGeometry geometry(HWND hwnd,Size surface);
HWND createSink(HINSTANCE instance);

class Playback {
    HWND owner{},sink{};
    WindowRef source{};
    Handle stop;
    std::thread task;
    std::atomic<bool> done{false};
    std::atomic<bool> requested{false};
    std::atomic<int64_t> lastFrame{0};
    std::atomic<uint64_t> latestSize{0};
    Shared result;
    RECT placed{};
    bool visible{};
    std::atomic<bool> checkFocus{true};
    void run(Options options);
    void ready(Size s);
public:
    Playback(HWND panel,WindowRef ref,Options options);
    ~Playback();
    Playback(const Playback&)=delete;
    Playback& operator=(const Playback&)=delete;
    void cancel();
    void position();
    bool stopping()const{return requested;}
    bool finished()const{return done;}
    Result stats(){return result.get();}
    WindowRef target()const{return source;}
#ifdef LIVE_TEST
    HWND testSink()const{return sink;}
    void testRequireFocus(){checkFocus=true;}
    static uint64_t testSignature(const BYTE* pixels,UINT pitch);
    static int testVisual(HWND window,int ms,const vector<uint64_t>& sourceSignatures);
#endif
};
}
