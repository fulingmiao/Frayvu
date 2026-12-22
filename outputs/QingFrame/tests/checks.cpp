#include "media.hpp"
#include "raster.hpp"
#include <imm.h>
#pragma comment(lib,"imm32.lib")
#include "ui.hpp"
#include "../../FrayvuLive/src/feedback.hpp"
#include <fstream>
#include <sstream>
#include <iomanip>
#ifdef QF_TEST
using namespace qf;
namespace {
fs::path dir;
std::ofstream logFile;
void logLine(const wstring& s) {
    logFile << winrt::to_string(s) << std::endl;
}
void expect(bool condition,const wchar_t* why) {
    if (!condition) fail(wstring(L"FAILED  ")+why);
}
void fill(HDC dc,RECT box,COLORREF c) {
    HBRUSH b=CreateSolidBrush(c); FillRect(dc,&box,b); DeleteObject(b);
}
LRESULT CALLBACK fixtureProc(HWND h,UINT m,WPARAM wp,LPARAM lp) {
    if (m==WM_ERASEBKGND) return 1;
    if (m==WM_TIMER) { InvalidateRect(h,nullptr,FALSE); return 0; }
    if (m==WM_PAINT) {
        PAINTSTRUCT ps{};
        auto target=BeginPaint(h,&ps);
        RECT r{}; GetClientRect(h,&r);
        auto dc=CreateCompatibleDC(target);
        auto bitmap=CreateCompatibleBitmap(target,r.right,r.bottom);
        auto old=SelectObject(dc,bitmap);
        fill(dc,r,RGB(9,39,45));
        fill(dc,{0,0,120,86},RGB(246,70,47));
        fill(dc,{0,r.bottom-86,120,r.bottom},RGB(46,110,238));
        fill(dc,{r.right-120,0,r.right,86},RGB(32,214,128));
        const int msNow=int(GetTickCount64()%3000);
        int x=80+int((r.right-160)*(.5+.5*std::sin(msNow*.0020943951)));
        fill(dc,{x-35,132,x+35,196},RGB(255,203,86));
        fill(dc,{0,226,r.right*msNow/3000,232},RGB(52,216,176));
        HFONT font=CreateFontW(-24,0,0,0,FW_SEMIBOLD,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        auto base=SelectObject(dc,font);
        SetTextColor(dc,RGB(235,255,250)); SetBkMode(dc,TRANSPARENT);
        wstring title=L"WinkNya    /    "+to_wstring(msNow)+L" ms";
        RECT label{28,252,r.right-28,320};
        DrawTextW(dc,title.c_str(),-1,&label,DT_CENTER|DT_SINGLELINE|DT_VCENTER);
        SelectObject(dc,base); DeleteObject(font);
        BitBlt(target,0,0,r.right,r.bottom,dc,0,0,SRCCOPY);
        SelectObject(dc,old); DeleteObject(bitmap); DeleteDC(dc);
        EndPaint(h,&ps);
        return 0;
    }
    return DefWindowProcW(h,m,wp,lp);
}
void note(const Clip& c) {
    logLine(L"  "+c.file.filename().wstring()+L"   "+dimsText(c.size)+L"   "+to_wstring(c.duration/ms)+L" ms  "+
        to_wstring(c.frames)+L" frames   "+fileSizeText(c.file)+L"  "+c.encoder+L"   HW="+to_wstring(c.hardware)+L"  "+c.warning);
}
void colors(const Image& image) {
    expect(bool(image),L"empty image");
    auto pixel=[&](int x,int y,int ch){return image.bgra[(size_t(y)*image.w+x)*4+ch];};
    logLine(L"  Top left R,G,B = "+to_wstring(pixel(24,24,2))+L", "+to_wstring(pixel(24,24,1))+L", "+to_wstring(pixel(24,24,0)));
    expect(pixel(24,24,2)>200 && pixel(24,24,0)<90,L"red tile");
    expect(pixel(image.w-24,24,1)>160,L"green tile");
    expect(pixel(24,image.h-24,0)>190 && pixel(24,image.h-24,2)<90,L"blue tile or upside-down");
}
#include "board.hpp"
#include "lesson.hpp"
#include "workflow.hpp"
#include "studio.hpp"
#include "backdrops.hpp"
#include "pointer.hpp"
#include "artwork.hpp"
#include "icon.hpp"
#include "handouts.hpp"
#include "paper.hpp"
#include "display.hpp"
#include "rates.hpp"
#include "quality.hpp"
#include "encoders.hpp"
#include "storage.hpp"
#include "endurance.hpp"
void encodeTone(const Target& target, Options o, bool gpu) {
    // Only synthesize the stereo waveform. No WASAPI endpoint is opened by this test.
    o.gpu=gpu; o.mic=true; o.loopback=false; o.follow=true;
    o.backdrop.style=1; o.fps=30;
    Clip clip;
    clip.file=dir/(gpu?L"tone-device.mp4":L"tone-memory.mp4");
    CaptureGraph g(target,o,false);
    State st;
    expect(g.update(true,st),L"demo frame");
    g.render({});
    clip.size=g.size();
    Director d;
    Movie movie(clip.file,o,g,clip);
    Tick audioTime=0;
    for (int i=0;i<90;i++) {
        auto t=i*sec/30;
        if (i>0) {
            expect(g.update(false,st),L"window remained open");
            g.render(d.evaluate(o,{float(.28+i*.004),.39f,true,i==12},t,false));
            movie.video(g,t,sec/30);
        }
        while (audioTime<(i+1)*sec/30) {
            AudioBlock samples{};
            for (int j=0;j<audioBlock;j++) {
                double time=double(audioTime)/sec+double(j)/audioRate;
                samples[2*j]=int16_t(9000*std::sin(6.283185307*440*time));
                samples[2*j+1]=int16_t(8000*std::sin(6.283185307*660*time));
            }
            movie.audio(samples,audioTime);
            audioTime+=10*ms;
        }
    }
    movie.close();
    clip.frames=90;
    Image thumb=readVideo(clip.file,sec,500,&clip);
    note(clip);
    expect(bool(thumb)&&clip.hasAudio && abs(clip.duration-3*sec)<150*ms,L"AAC round trip");
    Export job;
    job.begin=500*ms; job.end=1850*ms; job.mute=!gpu;
    trimVideo(clip,job);
    if (!job.error.empty()) fail(job.error);
    Clip test;
    auto cut=readVideo(job.result.file,0,500,&test);
    note(test);
    expect(cut && abs(test.duration-1350*ms)<150*ms && test.hasAudio==gpu,L"trim length and mute");
}
void conversion(const fs::path& filename,bool sound) {
    Options o; o.folder=dir;
    Clip src;
    auto before=readVideo(filename,0,320,&src);
    expect(before && abs(src.fps-30.)<.1 && src.hasAudio==sound,L"test clip source");
    Export job;
    auto start=clockNow();
    smoothVideo(src,o,job);
    if (!job.error.empty()) fail(job.error);
    note(job.result);
    logLine(L"  Flow pass "+to_wstring((clockNow()-start)/ms)+L" ms, estimated frames "+to_wstring(job.inserted.load())+
        L", cuts "+to_wstring(job.cuts.load()));
    Clip actual;
    auto frame=readVideo(job.result.file,0,320,&actual);
    expect(frame && abs(actual.fps-60.)<.1 && actual.hasAudio==sound && abs(actual.duration-src.duration)<120*ms,L"60 fps export");
    expect(job.inserted>0,L"generated intermediate frames");
}
void knownMotion() {
    logLine(L"GPU motion at a geometric midpoint");
    CaptureGraph graph({768,432});
    Flow flow(graph);
    auto data=[](int x,UINT rgb=0xff0c292d) {
        Image im{768,432,vector<BYTE>(768*432*4)};
        auto pixels=reinterpret_cast<UINT*>(im.bgra.data());
        std::fill_n(pixels,768*432,rgb);
        for (int y=120;y<200;y++) std::fill_n(pixels+y*768+x,80,0xffffcb56u);
        for (int y=210;y<230;y++) for (int i=64;i<640;i+=9)
            std::fill_n(pixels+y*768+i,3,0xffe1eee8u);
        return im;
    };
    auto a=data(240),b=data(256);
    flow.push(a);flow.push(b);
    expect(flow.render(.5f),L"not a cut");
    auto mid=graph.pixels();
    savePng(dir/L"intermediate.png",mid);
    int n=0,wrong=0,staticDiff=0;
    double center=0;
    for(int y=0;y<mid.h;y++) for(int x=0;x<mid.w;x++) {
        int idx=(y*mid.w+x)*4;
        bool here=mid.bgra[idx+2]>175 && mid.bgra[idx]<150;
        if (here) {n++;center+=x;}
        if (here!=(x>=248&&x<328&&y>=120&&y<200)) wrong++;
        if (y>=210 && mid.bgra[idx]!=a.bgra[idx]) staticDiff++;
    }
    center/=std::max(1,n);
    logLine(L"  center X = "+to_wstring(center)+L" expected 287.5, wrong = "+to_wstring(wrong)+
        L" / 6400, static diff = "+to_wstring(staticDiff));
    flow.push(b);
    expect(!flow.cut() && !flow.render(.5f),L"unchanged pictures bypass estimation");
    expect(graph.pixels().bgra==b.bgra,L"unchanged pictures preserve the last frame");
    flow.push(a);
    expect(flow.render(.5f),L"motion resumes after a static interval");
    flow.push(data(0,0xffeeeedd));
    expect(flow.cut() && !flow.render(.5f),L"no blend across hard cut");
    // These textures have identical box-filtered mipmaps, but none of the
    // full-resolution colours agree. A solid shot must not bleed into the grid.
    auto pattern=data(0),neutral=data(0),flash=data(0);
    for(int y=0;y<432;y++)for(int x=0;x<768;x++){
        size_t index=(size_t(y)*768+x)*4;
        int base=((x/48+y/48)&1)?96:40;
        for(int c=0;c<3;c++){
            pattern.bgra[index+c]=((x+y)&1)?240:16;
            neutral.bgra[index+c]=128;
            flash.bgra[index+c]=BYTE(base);
        }
    }
    flow.push(pattern);flow.push(neutral);
    expect(flow.cut() && !flow.render(.5f) && graph.pixels().bgra==pattern.bgra,L"cut hidden by downsampling");
    auto brighter=flash;
    for(size_t i=0;i<brighter.bgra.size();i++)if(i%4!=3)brighter.bgra[i]+=90;
    flow.push(flash);flow.push(brighter);
    expect(!flow.cut() && flow.render(.5f),L"exposure ramp retains structure");
    auto illumination=graph.pixels();
    expect(illumination.bgra[0]>60 && illumination.bgra[0]<112,L"gradual flash interpolation");
    expect(abs(center-287.5)<2 && wrong<450 && staticDiff==0,L"intermediate position, preserved bars");
}
void testWindow(Target t) {
    logLine(L"Synthetic WASAPI packets, mixing, mute, limiter and rate conversion");
    Mix::checkSynthetic();
    logLine(L"Offscreen crop, four camera positions, mirroring and click effects");
    CaptureGraph::checkComposition();
    checkInkRaster();
    Options opts;
    opts.folder=dir; opts.loopback=false; opts.mic=false; opts.cursor=false;
    opts.camera=false; opts.ripple=false;
    State st;
    logLine(L"PNG from fixture window only");
    capture(t,opts,st,true);
    if (!st.error.empty()) fail(st.error);
    note(st.result); colors(readPng(st.result.file,0));
    logLine(L"MP4 from fixture with 650 ms pause");
    st.reset();
    std::atomic<bool> done{};
    auto worker=std::thread([&] { capture(t,opts,st,false); done=true; });
    for (int i=0;!st.ready&&!done&&i<1500;i++) Sleep(10);
    if (st.ready) {
        Sleep(1100);
        st.pause=true;
        Sleep(650);
        st.pause=false;
        Sleep(1300);
    }
    st.finish=true;
    worker.join();
    if (!st.error.empty()) fail(st.error);
    note(st.result);
    expect(st.result.warning.empty(),L"capture stopped prematurely");
    Clip measured;
    auto frame=readVideo(st.result.file,700*ms,0,&measured);
    logLine(L"  Decoded duration = "+to_wstring(measured.duration/ms)+L" ms");
    expect(abs(measured.duration-2400*ms)<230*ms,L"pause excluded");
    colors(frame);
    expect(!measured.hasAudio,L"no audio track if disabled");
    logLine(L"Synthetic stereo, GPU preference");
    encodeTone(t,opts,true);
    logLine(L"Synthetic stereo, software encoding");
    encodeTone(t,opts,false);
    knownMotion();
    conversion(dir/L"tone-device.mp4",true);
    conversion(st.result.file,false);
    logLine(L"Preference and file checks");
    opts.fps=60; opts.micId=L"选项 A"; opts.limitMinutes=3;
    saveOptions(opts);
    auto check=loadOptions();
    expect(check.folder==opts.folder && check.fps==60 && check.micId==opts.micId &&
        check.limitMinutes==3 && !check.loopback,L"preferences round trip");
    expect(recent(dir).size()>=2,L"library");
}
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR args,int) {
    // Window placement tests never move, maximize or change focus on the user's desktop.
    if(wstring(args)==L"display"){
        auto name=L"QingFrameTests_"+to_wstring(GetCurrentProcessId());
        auto desktop=CreateDesktopW(name.c_str(),nullptr,nullptr,0,GENERIC_ALL,nullptr);
        if(!desktop)return 11;
        Finally closeDesk([&]{CloseDesktop(desktop);});
        wchar_t exe[32768]{};
        if(!GetModuleFileNameW(nullptr,exe,UINT(std::size(exe))))return 12;
        auto command=L"\""+wstring(exe)+L"\" display-child";
        STARTUPINFOW si{};si.cb=sizeof si;si.lpDesktop=name.data();
        si.dwFlags=STARTF_USESHOWWINDOW;si.wShowWindow=SW_SHOWNOACTIVATE;
        PROCESS_INFORMATION process{};
        if(!CreateProcessW(exe,command.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&si,&process))return 13;
        CloseHandle(process.hThread);
        Finally closeProcess([&]{CloseHandle(process.hProcess);});
        if(WaitForSingleObject(process.hProcess,60000)!=WAIT_OBJECT_0) {
            TerminateProcess(process.hProcess,14);return 14;
        }
        DWORD exitCode=15;GetExitCodeProcess(process.hProcess,&exitCode);
        return int(exitCode);
    }
    // This private desktop has no text service host. The checks send only
    // literal virtual keys. Leave normal desktops and the installed app alone.
    if(wstring(args)==L"display-child")ImmDisableIME(GetCurrentThreadId());
    winrt::init_apartment(winrt::apartment_type::single_threaded);
    if (FAILED(MFStartup(MF_VERSION))) return 10;
    dir=fs::current_path()/L"test-clips";
    fs::create_directories(dir);
    logFile.open(dir/L"result.txt",std::ios::trunc);
    if(wstring(args)==L"codecs" || wstring(args)==L"motion" || wstring(args)==L"storage"){
        int code=0;
        std::thread test([&]{
            try{
                winrt::init_apartment(winrt::apartment_type::multi_threaded);
                Finally release([]{winrt::uninit_apartment();});
                if(wstring(args)==L"motion")knownMotion();
                else if(wstring(args)==L"storage")storageTests();
                else codecTests();
                logLine(L"PASS");
            }catch(...){logLine(L"ERROR  "+describe());code=1;}
        });
        test.join();MFShutdown();winrt::uninit_apartment();return code;
    }
    if(wstring(args)==L"quality" || wstring(args)==L"quality4") {
        int code=0;
        try{scoreClips(wstring(args)==L"quality4"?4:2);logLine(L"PASS");}
        catch(...){logLine(L"ERROR  "+describe());code=1;}
        MFShutdown();winrt::uninit_apartment();return code;
    }
    if (wstring(args)==L"display-child") {
        int code=0;
        try{displayChecks(instance);logLine(L"PASS");}
        catch(...) {logLine(L"ERROR  "+describe());code=1;}
        MFShutdown();winrt::uninit_apartment();return code;
    }
    if (wstring(args)==L"walls") {
        int code=0;
        try {
            const auto walls=wallpapers();
            size_t movies=0,previews=0,thumbs=0,playable=0;
            for(auto& wall:walls) {
                movies+=wall.movie;previews+=wall.previewOnly;
                try {
                    if(stillFormat(wall.thumb) && readPng(wall.thumb,220))thumbs++;
                    if(wall.movie) {
                        Backdrop b;b.style=4;b.file=wall.media;
                        BackdropSource src;
                        if(src.frame(b,0,320))playable++;
                    }
                }catch(...){ /* Report counts only, never write paths or personal wallpaper images. */ }
            }
            logLine(L"Wallpaper Engine total "+to_wstring(walls.size())+L" movies "+to_wstring(movies)+
                L" previews "+to_wstring(previews)+L" thumbs "+to_wstring(thumbs)+L" playable "+to_wstring(playable));
            logLine(L"PASS");
        } catch(...) {logLine(L"ERROR  "+describe());code=1;}
        MFShutdown();winrt::uninit_apartment();return code;
    }
    if (wstring(args)==L"project") {
        int status=0;
        try {
            auto folder=dir/L"example";
            Clip example;
            auto thumbnail=readVideo(folder/L"source.mp4",0,500,&example);
            Project project;
            std::ifstream trace(folder/L"cursor.tsv");
            int t=0,click=0;float x=0,y=0;
            while(trace>>t>>x>>y>>click)sampleCursor(project,{x,y,true,click==1},ms*t,click==2);
            expect(!project.cues.empty(),L"read cursor.tsv");
            generateShots(project,example.duration,175);
            project.edits.halo=true;
            if(fs::exists(folder/L"clean.txt")) {
                auto& s=project.edits.cursor;
                s.separate=true;s.pulse=true;s.smooth=1;s.scale=125;
            }
            if(fs::exists(folder/L"personalize.txt")){
                auto& e=project.edits;
                e.cursor=importPointer(dir/L"art"/L"pointer.png");
                e.cursor.pulse=true;e.cursor.smooth=1;e.cursor.scale=150;
                e.backdrop.style=3;e.backdrop.file=dir/L"art"/L"sample.png";
                e.backdrop.video=81;e.backdrop.zoom=126;e.backdrop.radius=30;
                e.halo=false;
                chooseShots(project,example.duration,175);
            }
            saveProject(example,project,fs::exists(focusPath(example.file)));
            Project saved;expect(loadProject(example,saved),L"sample project");
            Options o;o.folder=folder;o.quality=2;
            Export job;job.project=std::make_unique<Project>(saved);
            std::thread task([&]{smoothVideo(example,o,job);});task.join();
            if(!job.error.empty())fail(job.error);
            note(job.result);
            logLine(L"Sample shots "+to_wstring(saved.edits.shots.size())+L"   cues "+to_wstring(saved.cues.size()));
            logLine(L"PASS");
        } catch (...) {logLine(L"ERROR  "+describe());status=1;}
        MFShutdown();winrt::uninit_apartment();return status;
    }
    if (wstring(args)==L"pointer") {
        int code=0;
        try{pointerTests(instance);logLine(L"PASS");}
        catch(...){logLine(L"ERROR  "+describe());code=1;}
        MFShutdown();winrt::uninit_apartment();return code;
    }
    if (wstring(args)==L"layout") {
        int code=0;
        try{backdropTests(instance);logLine(L"PASS");}
        catch(...){logLine(L"ERROR  "+describe());code=1;}
        MFShutdown();winrt::uninit_apartment();return code;
    }
    if (wstring(args)==L"studio") {
        int code=0;
        try {testStudio(instance);logLine(L"PASS");}
        catch(...) {logLine(L"ERROR  "+describe());code=1;}
        MFShutdown();winrt::uninit_apartment();return code;
    }
    if (wstring(args)==L"icon") {
        int code=0;
        try {buildAppIcon();logLine(L"PASS");}
        catch (...) {logLine(L"ERROR  "+describe());code=1;}
        MFShutdown();winrt::uninit_apartment();return code;
    }
    if (wstring(args)==L"ui") {
        int code=0;
        try {
            if(fs::exists(dir/L"tone-device.mp4"))exampleArt();
            App app(instance);
            app.snapshots(fs::current_path()/L"ui");
            logLine(L"PASS");
        } catch (...) {logLine(L"ERROR  "+describe()); code=1;}
        MFShutdown(); winrt::uninit_apartment();return code;
    }
    if(wstring(args)==L"rates"){
        int code=0;
        std::thread test([&]{
            try {
                winrt::init_apartment(winrt::apartment_type::multi_threaded);
                Finally clean([]{winrt::uninit_apartment();});
                testRates();logLine(L"PASS");
            } catch (...) {logLine(L"ERROR  "+describe());code=1;}
        });
        test.join();
        MFShutdown();winrt::uninit_apartment();return code;
    }
    if (wstring(args)==L"flow" || wstring(args)==L"offline" || wstring(args)==L"local" || wstring(args)==L"scaled" || wstring(args)==L"half" || wstring(args)==L"software" || wstring(args)==L"guarded") {
        int code=0;
        std::thread test([&]{
            try {
                winrt::init_apartment(winrt::apartment_type::multi_threaded);
                Finally clean([]{winrt::uninit_apartment();});
                knownMotion();
                if (wstring(args)==L"flow") conversion(dir/L"tone-device.mp4",true);
                else {
                    fs::create_directories(dir/L"inputs");
                    int inputs=0;
                    for (auto& f:fs::directory_iterator(dir/L"inputs")) {
                        if (f.path().extension()!=L".mp4") continue;
                        ++inputs;
                        Clip c;
                        auto thumb=readVideo(f.path(),0,200,&c);
                        logLine(L"Input "+c.file.filename().wstring());
                        Options o;o.folder=dir/L"converted"/c.file.stem();
                        const bool fallback=wstring(args)==L"software";
                        wchar_t target[12]{};
                        auto length=GetEnvironmentVariableW(L"QF_TEST_TARGET_FPS",target,DWORD(std::size(target)));
                        if(length && length<std::size(target))o.smoothFps=_wtoi(target);
                        if(GetEnvironmentVariableW(L"QF_TEST_HIGH_QUALITY",nullptr,0))o.quality=2;
                        o.engine=fallback || wstring(args)==L"guarded" || wstring(args)==L"local" || wstring(args)==L"scaled" || wstring(args)==L"half";
                        if(GetEnvironmentVariableW(L"QF_TEST_FORCE_WARP",nullptr,0))o.gpu=false;
                        if(wstring(args)==L"scaled")o.flowScale=75;
                        if(wstring(args)==L"half"){o.flowScale=50;o.turnGuard=false;}
                        if(wstring(args)==L"local")o.turnGuard=false;
                        Export job;
                        Tick start=clockNow();
                        smoothVideo(c,o,job);
                        if (!job.error.empty()) fail(job.error);
                        note(job.result);
                        logLine(L"  Engine "+to_wstring(job.activeEngine.load())+L", camera pairs "+to_wstring(job.turns.load())+
                            L", local frames "+to_wstring(job.localFrames.load()));
                        if(wstring(args)==L"local" || wstring(args)==L"half")expect(job.localFrames==job.inserted.load(),L"all intermediate frames use selected engine");
                        if(fallback)expect(job.activeEngine==3 && !job.localFrames && !job.fallback.empty() && !job.result.hardware,
                            L"software-only render with fallback");
                        else if(o.engine && job.activeEngine!=2)fail(L"Installed LSFG unavailable. "+job.fallback);
                        expect(job.result.file!=c.file && fs::exists(c.file) && job.result.original==c.file,L"original path");
                        expect(job.result.hasAudio==c.hasAudio && abs(job.result.fps-o.smoothFps)<.1,L"output metadata");
                        logLine(L"  convert "+to_wstring((clockNow()-start)/ms)+L" ms / "+to_wstring(job.inserted.load())+L" estimated frames / "+to_wstring(job.cuts.load())+L" cuts");
                    }
                    if (!inputs) fail(L"Place test MP4 files in test-clips/inputs before running offline mode.");
                }
                logLine(L"PASS");
            } catch (...) {logLine(L"ERROR  "+describe()); code=1;}
        });
        test.join();
        MFShutdown(); winrt::uninit_apartment();
        return code;
    }
    WNDCLASSW c{};
    bool prepared=wstring(args)==L"standalone";
    bool lesson=prepared || wstring(args)==L"board";
    c.lpfnWndProc=lesson?lessonProc:fixtureProc; c.hInstance=instance; c.lpszClassName=L"QingFrame.Colors";
    RegisterClassW(&c);
    bool workflow=wstring(args)==L"workflow";
    bool extended=wstring(args)==L"endurance";
    HWND h=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,c.lpszClassName,L"WinkNya  ·  动态测试图",WS_POPUP,
        54,100,workflow?1920:(extended||lesson)?1280:768,workflow?1080:(extended||lesson)?720:432,nullptr,nullptr,instance,nullptr);
    DWORD corner=1;
    DwmSetWindowAttribute(h,DWMWA_WINDOW_CORNER_PREFERENCE,&corner,sizeof corner);
    SetWindowPos(h,HWND_BOTTOM,0,0,0,0,SWP_NOACTIVATE|SWP_SHOWWINDOW|SWP_NOMOVE|SWP_NOSIZE);
    if(lesson) {
        int code=0;
        UpdateWindow(h);
        try {testInkRecording(instance,h,prepared);logLine(L"PASS");}
        catch (...) {logLine(L"ERROR  "+describe()); code=1;}
        DestroyWindow(h); MFShutdown();winrt::uninit_apartment();return code;
    }
    SetTimer(h,1,16,nullptr);
    if (workflow) {
        int code=0;
        try {testWorkflow(instance,h);logLine(L"PASS");}
        catch (...) {logLine(L"ERROR  "+describe()); code=1;}
        DestroyWindow(h); MFShutdown(); winrt::uninit_apartment();return code;
    }
    DWORD ui=GetCurrentThreadId();
    int status=0;
    auto worker=std::thread([&] {
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            Finally clean([] {winrt::uninit_apartment();});
            Sleep(420);
            Target t; t.mode=Mode::Window; t.window=h; t.pid=GetCurrentProcessId();
            expect(validate(t),L"fixture visible");
            if(extended)endurance(t);
            else if(wstring(args)==L"record-codecs")recordedCodecs(t);
            else testWindow(t);
            logLine(L"PASS");
        } catch (...) { logLine(L"ERROR  "+describe()); status=1; }
        PostThreadMessageW(ui,WM_QUIT,0,0);
    });
    MSG msg{};
    while (GetMessageW(&msg,nullptr,0,0)>0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    worker.join();
    DestroyWindow(h);
    MFShutdown(); winrt::uninit_apartment();
    return status;
}
#endif
