#include "session.hpp"
#include "gpu.hpp"
#include <cstdio>
#include <fstream>
#include <filesystem>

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
    bool framed=GetEnvironmentVariableW(L"LIVE_FRAMED",nullptr,0)>0;
    vector<uint32_t> pixels;
    std::ifstream input;
    bool streaming{};
    double fetchSeconds{},paintSeconds{};
    vector<uint64_t> signatures;
    void load(const wchar_t* name){
        if(!name)return;
        expect(size.w>=256 && size.h>=112,L"验证取样区太小");
        input.open(std::filesystem::path(name),std::ios::binary|std::ios::ate);
        std::streamoff len=input.tellg(),stride=4*size.pixels();
        if(std::filesystem::path(name).extension()==L".sig"){
            streaming=true;
            expect(input.good() && len>=64 && len%8==0 && len<=48000,L"校验文件错误");
            signatures.resize(size_t(len/8));
            input.seekg(0);input.read(reinterpret_cast<char*>(signatures.data()),len);
            expect(input.good(),L"无法读取输入校验值");
            printf("stream %zu BGRA frames\n",signatures.size());
            draw();return;
        }
        expect(input.good() && len>=stride*8 && len%stride==0 && len/stride<=6000,L"测试素材尺寸或长度错误");
        input.seekg(0);
        for(std::streamoff i=0;i<len;i+=stride){
            input.seekg(i);
            input.read(reinterpret_cast<char*>(pixels.data()),size.w*112*4);
            expect(input.good(),L"读取校验区失败");
            signatures.push_back(Playback::testSignature(reinterpret_cast<const BYTE*>(pixels.data()),size.w*4));
        }
        printf("replay %zu BGRA frames\n",signatures.size());
        draw();
    }
    void prepare(Size s){
        size=s;pixels.resize((s.w+660)*s.h);
        for(int y=0;y<s.h;y++)for(int x=0;x<s.w+660;x++){
            unsigned i=unsigned(x/43)+unsigned(y/37)*157u;
            unsigned color=(i*31338043u)&0x6f6f6fu;
            auto value=0xff19345bu+color;
            // A real frame can only place the five-pixel marker at x=0
            // mod 12. Intermediate positions remain identifiable even when
            // some of the presentations are dropped by the compositor.
            if(y>=84 && y<108)value=x%108<5?0xfffafafau:0xff0c0c0cu;
            pixels[size_t(y)*(s.w+660)+x]=value;
        }
        RECT bounds{0,0,s.w,s.h};
        if(framed)AdjustWindowRectExForDpi(&bounds,WS_OVERLAPPEDWINDOW,FALSE,0,GetDpiForWindow(h));
        SetWindowPos(h,HWND_BOTTOM,16,24,width(bounds),height(bounds),SWP_NOACTIVATE|SWP_SHOWWINDOW);
        draw();
    }
    void draw(){
        HDC dc=GetDC(h);
        BITMAPINFO bi{};
        auto& b=bi.bmiHeader;b.biSize=sizeof b;
        b.biWidth=size.w+660;b.biHeight=-size.h;b.biPlanes=1;b.biBitCount=32;
        if(!signatures.empty()){
            const auto length=size.pixels()*4;
            auto start=now();
            if(streaming){
                DWORD offset=0;
                while(offset<length){
                    DWORD got=0;
                    if(!ReadFile(GetStdHandle(STD_INPUT_HANDLE),reinterpret_cast<BYTE*>(pixels.data())+offset,
                                 DWORD(length-offset),&got,nullptr) || !got)break;
                    offset+=got;
                }
                if(offset!=length || Playback::testSignature(reinterpret_cast<const BYTE*>(pixels.data()),size.w*4)!=
                   signatures[index%signatures.size()]){
                    ReleaseDC(h,dc);
                    fail(L"流式输入数据不完整或与校验值不一致");
                }
            }else{
                input.seekg((index%signatures.size())*length);
                input.read(reinterpret_cast<char*>(pixels.data()),length);
            }
            auto ready=now();fetchSeconds+=ready-start;
            b.biWidth=size.w;
            int n=StretchDIBits(dc,0,0,size.w,size.h,0,0,size.w,size.h,
                pixels.data(),&bi,DIB_RGB_COLORS,SRCCOPY);
            GdiFlush();ReleaseDC(h,dc);
            paintSeconds+=now()-ready;
            expect(input.good() && n>0,L"播放测试素材失败");
            return;
        }
        StretchDIBits(dc,0,0,size.w,size.h,(index*12)%648,0,size.w,size.h,
            pixels.data(),&bi,DIB_RGB_COLORS,SRCCOPY);
        RECT box{24,24,156,54};FillRect(dc,&box,HBRUSH(GetStockObject(WHITE_BRUSH)));
        RECT line{int(50+index%99),size.h-50,int(78+index%99),size.h-25};
        FillRect(dc,&line,HBRUSH(GetStockObject(BLACK_BRUSH)));
        GdiFlush();ReleaseDC(h,dc);
    }
    Pattern(Size s){
        auto app=GetModuleHandleW(nullptr);
        WNDCLASSW wc{};wc.lpszClassName=L"WinkNyaLive.Test.Pattern";wc.hInstance=app;
        wc.lpfnWndProc=DefWindowProcW;
        RegisterClassW(&wc);
        h=CreateWindowExW(0,wc.lpszClassName,L"WinkNya Live · 本地捕获自测",framed?WS_OVERLAPPEDWINDOW:WS_POPUP,
            16,24,s.w,s.h,nullptr,nullptr,app,nullptr);
        expect(h!=nullptr,L"创建测试源失败");
        prepare(s);pump();
    }
    ~Pattern(){if(h)DestroyWindow(h);}
};
void run(int w,int h,int fps,int times,int multiplier,int adaptive,int quality,bool resize,const wchar_t* file,bool smooth){
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    winrt::init_apartment(winrt::apartment_type::single_threaded);
    AtExit finish{[]{winrt::uninit_apartment();}};
    expect(Size{w,h}.valid() && w<8000 && h<8000 && fps>0 && fps<=500 && times>=4 &&
           times<=300 && (!file || !resize),L"测试参数不正确");
    Pattern pattern({w,h});pattern.load(file);
    Options opt;opt.smooth=smooth;opt.multiplier=multiplier;opt.quality=Quality(quality);opt.target=adaptive;
    int choice=0;
    if(wchar_t index[40]{};GetEnvironmentVariableW(L"LIVE_ADAPTER",index,40)){
        choice=_wtoi(index);
        auto cards=adaptersFor(MonitorFromWindow(pattern.h,MONITOR_DEFAULTTONEAREST));
        if(choice==-1)opt.adapter=UINT64_MAX;
        else if(choice>0 && choice<=int(cards.size()))opt.adapter=cards[choice-1].id;
        else expect(choice==0,L"选择的测试显卡不存在");
    }
    expect(!isTarget(WindowRef::from(pattern.h)),L"未过滤当前进程");
    auto player=std::make_unique<Playback>(nullptr,WindowRef::from(pattern.h),opt);
    auto sink=player->testSink();
    bool seen=false,changed=false,aligned=false,hit=false;
    bool verify=GetEnvironmentVariableW(L"LIVE_OBSERVE",nullptr,0)>0;
    bool rest=!file && GetEnvironmentVariableW(L"LIVE_IDLE",nullptr,0)>0;
    bool testFocus=GetEnvironmentVariableW(L"LIVE_FOCUS",nullptr,0)>0;
    bool staleCleared=false,resumed=false;
    int frames=0;
    std::thread inspect;
    AtExit cleanup{[&]{if(inspect.joinable())inspect.join();}};
    int ticks=0;
    double start=now(),next=start,report=start+1,firstVisible=0;
    Handle timer(CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,TIMER_ALL_ACCESS));
    while(!player->finished() && now()-start<times){
        pump();
        auto t=now();
        if(t>=next){
            if(!rest || t-start<times*.63 || t-start>times*.63+1.15){
                pattern.index++;pattern.draw();
                if(!file && pattern.index%5==0)pattern.draw();
            }
            next+=1./fps;
            if(t-next>.05)next=t+1./fps;
        }
        if(resize && t-start>times*.6 && !changed){
            pattern.prepare({w+112,h+48});changed=true;
        }
        player->position();
        if(rest && t-start>times*.63+.75 && t-start<times*.63+1.15 && !IsWindowVisible(sink))
            staleCleared=true;
        if(IsWindowVisible(sink)){
            if(staleCleared && t-start>times*.63+1.3)resumed=true;
            seen=true;
            if(!firstVisible)firstVisible=t;
            if(verify && !inspect.joinable() && t-firstVisible>1.1){
                inspect=std::thread([&]{
                    try{
                        winrt::init_apartment();
                        AtExit exit{[]{winrt::uninit_apartment();}};
                        frames=Playback::testVisual(sink,file?3700:1750,pattern.signatures);
                    }catch(...){printf("Observation: %s\n",winrt::to_string(currentError()).c_str());}
                });
            }
            RECT r{};GetWindowRect(sink,&r);
            POINT p{};ClientToScreen(pattern.h,&p);
            if(!resize || changed)aligned=width(r)==pattern.size.w && height(r)==pattern.size.h && r.left==p.x && r.top==p.y;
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
    if(testFocus){
        expect(!foreground(WindowRef::from(pattern.h)),L"自测需要在后台进行");
        player->testRequireFocus();player->position();
        expect(!IsWindowVisible(sink),L"焦点离开后显示层未立即清除");
    }
    else if(resize)ShowWindow(pattern.h,SW_HIDE);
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
    if(file && pattern.index){
        printf("source read %.2f ms, paint %.2f ms\n",
            pattern.fetchSeconds*1000/(pattern.index+1),pattern.paintSeconds*1000/(pattern.index+1));
        expect(pattern.index>=fps*times*.92,L"测试源供帧不足");
    }
    printf("GPU choice %d fallback %d match %d\n",choice,r.adapterFallback,r.adapter==opt.adapter);
    expect(!r.error,L"捕获出错");
    if(choice>0)expect(r.adapter==opt.adapter && !r.adapterFallback,L"未使用指定显卡");
    if(choice<0)expect(r.adapterFallback && r.adapter!=opt.adapter,L"已断开的显卡未回退");
    expect(!verify || frames>=25,L"未看到可靠的输出图像");
    expect(stopped && !IsWindow(sink),L"退出未完成");
    expect(seen && aligned && hit,L"显示层位置或输入穿透异常");
    printf("geometry frame %d, focus %d, idle clear %d resume %d\n",pattern.framed,testFocus,staleCleared,resumed);
    expect(!rest || (staleCleared && resumed),L"未能从静止画面恢复");
    expect(!resize || r.resizes>0,L"没有收到尺寸变化");
    expect(r.totalFrames>fps && r.generated>fps/2 && ticks>0,L"实时插帧不足");
}
}
int wmain(int argc,wchar_t** argv){
    try{
        auto arg=[&](int i,int def){return argc>i?_wtoi(argv[i]):def;};
        run(arg(1,960),arg(2,540),arg(3,30),arg(4,5),arg(5,2),arg(6,0),arg(7,0),arg(8,1)!=0,argc>9 && *argv[9] && wcscmp(argv[9],L"-")?argv[9]:nullptr,arg(10,0)!=0);
        puts("PASS");return 0;
    }catch(...){printf("FAIL: %s\n",winrt::to_string(currentError()).c_str());return 1;}
}
