#include "session.hpp"
#include <cstdio>

using namespace live;
namespace {
void expect(bool ok,const wchar_t* message){if(!ok)fail(message);}
void pump(){
    MSG m;
    while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageW(&m);}
}
struct Pattern{
    HWND h{};
    int index{};
    Size size;
    vector<uint32_t> pixels;
    void prepare(Size s){
        size=s;pixels.resize((s.w+660)*s.h);
        for(int y=0;y<s.h;y++)for(int x=0;x<s.w+660;x++){
            unsigned i=unsigned(x/43)+unsigned(y/37)*157u;
            unsigned color=(i*31338043u)&0x6f6f6fu;
            pixels[size_t(y)*(s.w+660)+x]=0xff19345bu+color;
        }
        SetWindowPos(h,HWND_BOTTOM,16,24,s.w,s.h,SWP_NOACTIVATE|SWP_SHOWWINDOW);
        draw();
    }
    void draw(){
        HDC dc=GetDC(h);
        BITMAPINFO bi{};
        auto& b=bi.bmiHeader;b.biSize=sizeof b;
        b.biWidth=size.w+660;b.biHeight=-size.h;b.biPlanes=1;b.biBitCount=32;
        StretchDIBits(dc,0,0,size.w,size.h,(index*12)%648,0,size.w,size.h,
            pixels.data(),&bi,DIB_RGB_COLORS,SRCCOPY);
        RECT box{24,24,156,54};FillRect(dc,&box,HBRUSH(GetStockObject(WHITE_BRUSH)));
        RECT line{int(50+index%99),size.h-50,int(78+index%99),size.h-25};
        FillRect(dc,&line,HBRUSH(GetStockObject(BLACK_BRUSH)));
        GdiFlush();ReleaseDC(h,dc);
    }
    Pattern(Size s){
        auto app=GetModuleHandleW(nullptr);
        WNDCLASSW wc{};wc.lpszClassName=L"FrayvuLive.Test.Pattern";wc.hInstance=app;
        wc.lpfnWndProc=DefWindowProcW;
        RegisterClassW(&wc);
        h=CreateWindowExW(0,wc.lpszClassName,L"Frayvu Live · 本地捕获自测",WS_POPUP,
            16,24,s.w,s.h,nullptr,nullptr,app,nullptr);
        expect(h!=nullptr,L"创建测试源失败");
        prepare(s);pump();
    }
    ~Pattern(){if(h)DestroyWindow(h);}
};
void run(int w,int h,int fps,int times,int multiplier,int adaptive,int quality,bool resize){
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    winrt::init_apartment(winrt::apartment_type::single_threaded);
    AtExit finish{[]{winrt::uninit_apartment();}};
    Pattern pattern({w,h});
    Options opt;opt.multiplier=multiplier;opt.quality=Quality(quality);opt.target=adaptive;
    expect(!isTarget(WindowRef::from(pattern.h)),L"未过滤当前进程");
    auto player=std::make_unique<Playback>(nullptr,WindowRef::from(pattern.h),opt);
    auto sink=player->testSink();
    bool seen=false,changed=false,aligned=false,hit=false;
    bool verify=GetEnvironmentVariableW(L"LIVE_OBSERVE",nullptr,0)>0;
    int frames=0;
    std::thread inspect;
    AtExit cleanup{[&]{if(inspect.joinable())inspect.join();}};
    int ticks=0;
    double start=now(),next=start,report=start+1;
    Handle timer(CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,TIMER_ALL_ACCESS));
    while(!player->finished() && now()-start<times){
        pump();
        auto t=now();
        if(t>=next){
            pattern.index++;pattern.draw();
            if(pattern.index%5==0)pattern.draw();
            next+=1./fps;
            if(t-next>.05)next=t+1./fps;
        }
        if(resize && t-start>times*.5 && !changed){
            pattern.prepare({w+112,h+48});changed=true;
        }
        player->position();
        if(IsWindowVisible(sink)){
            seen=true;
            if(verify && !inspect.joinable() && t-start>1){
                inspect=std::thread([&]{
                    try{
                        winrt::init_apartment();
                        AtExit exit{[]{winrt::uninit_apartment();}};
                        frames=Playback::testVisual(sink,1750);
                    }catch(...){printf("Observation: %s\n",winrt::to_string(currentError()).c_str());}
                });
            }
            RECT r{};GetWindowRect(sink,&r);
            if(!resize || changed)aligned=width(r)==pattern.size.w && height(r)==pattern.size.h && r.left==16 && r.top==24;
            auto ex=GetWindowLongPtrW(sink,GWL_EXSTYLE);
            hit=(ex&WS_EX_TRANSPARENT) && (ex&WS_EX_LAYERED) && (ex&WS_EX_NOACTIVATE)
                 && SendMessageW(sink,WM_NCHITTEST,0,MAKELPARAM(90,90))==HTTRANSPARENT;
        }
        if(t>=report){
            auto s=player->stats();
            printf("%.1fs %.2f -> %.2f gen %.2f cpu %.2fms late %d skip %d dup %d frames %d/%d/%d\n",
                t-start,s.source,s.output,s.inserted,s.workMs,s.late,s.skipped,s.duplicates,s.totalFrames,s.generated,s.presents);
            if(s.source>0 && s.output>s.source*1.3)ticks++;
            fflush(stdout);
            report+=1;
        }
        LARGE_INTEGER due;due.QuadPart=-std::clamp<int64_t>(llround((next-now())*1.e7),100,50000);
        if(timer && SetWaitableTimer(timer.get(),&due,0,nullptr,nullptr,FALSE))WaitForSingleObject(timer.get(),10);
        else Sleep(1);
    }
    if(inspect.joinable())inspect.join();
    double stop=now();
    if(resize)ShowWindow(pattern.h,SW_HIDE);
    else player->cancel();
    while(now()-stop<2 && !player->finished()){
        pump();player->position();Sleep(1);
    }
    bool stopped=player->finished();
    auto r=player->stats();
    player.reset();pump();
    printf("sent %d, input %d, generated %d, present %d, turns %d, cuts %d, missed %d, late %d, resize %d, Hz %.1f, stop %.1f ms, visible=%d aligned=%d passThrough=%d\n",
         pattern.index,r.totalFrames,r.generated,r.presents,r.cameras,r.cuts,r.skipped,r.late,r.resizes,r.refresh,1000*(now()-stop),seen,aligned,hit);
    printf("%s / %s\n",winrt::to_string(r.gpu).c_str(),winrt::to_string(r.reason).c_str());
    expect(!r.error,L"捕获出错");
    expect(!verify || frames>=25,L"未看到可靠的输出图像");
    expect(stopped && !IsWindow(sink),L"退出未完成");
    expect(seen && aligned && hit,L"显示层位置或输入穿透异常");
    expect(!resize || r.resizes>0,L"没有收到尺寸变化");
    expect(r.totalFrames>fps && r.generated>fps/2 && ticks>0,L"实时插帧不足");
}
}
int wmain(int argc,wchar_t** argv){
    try{
        auto arg=[&](int i,int def){return argc>i?_wtoi(argv[i]):def;};
        run(arg(1,960),arg(2,540),arg(3,30),arg(4,5),arg(5,2),arg(6,0),arg(7,0),arg(8,1)!=0);
        puts("PASS");return 0;
    }catch(...){printf("FAIL: %s\n",winrt::to_string(currentError()).c_str());return 1;}
}
