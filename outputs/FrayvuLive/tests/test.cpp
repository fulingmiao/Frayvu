#include "panel.hpp"
#include "portrait_check.hpp"
#include "language_check.hpp"
#include "cadence.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <wincodec.h>

using namespace live;
namespace {
void test(bool ok,const wchar_t* reason){if(!ok)fail(reason);}
void panel(Painter& paint,const Page& page,int dpi,const wchar_t* stem){
    int w=MulDiv(panelW,dpi,96),h=MulDiv(panelH,dpi,96);
    HDC dc=CreateCompatibleDC(nullptr);
    AtExit end{[&]{DeleteDC(dc);}};
    BITMAPINFO bmi{};
    auto& header=bmi.bmiHeader;
    header.biSize=sizeof(header);header.biWidth=w;header.biHeight=-h;
    header.biPlanes=1;header.biBitCount=32;header.biCompression=BI_RGB;
    void* data=nullptr;
    auto bmp=CreateDIBSection(dc,&bmi,DIB_RGB_COLORS,&data,nullptr,0);
    test(data && bmp,L"预览位图初始化失败");
    auto old=SelectObject(dc,bmp);
    AtExit release{[&]{SelectObject(dc,old);DeleteObject(bmp);}};
    paint.draw(dc,{0,0,w,h},page);
    GdiFlush();
    const auto pixels=static_cast<const BYTE*>(data);
    test((pixels[2]<100)==page.dark,L"主题背景错误");
    winknya::test::PortraitCheck photo;
    if(page.section==0)photo={417,69,161,111};
    if(page.section==2)photo={481,69,96,62};
    if(page.section==3)photo={393,68,185,142};
    const float sx=float(w)/panelW,sy=float(h)/panelH;
    if(photo.width)test(photo.matches(pixels,w,h,sx,sy),L"面板插画缺失或构图错误");
    for(int i=0;i<w*h;i++) {
        auto pixel=pixels+i*4;
        if(pixel[1]>pixel[2]+10 && pixel[1]>pixel[0]+3 && pixel[1]>50 &&
           !photo.contains((i%w)/sx,(i/w)/sy))
            fail((wstring(stem)+L" 控件颜色偏绿 "+to_wstring(i%w)+L","+to_wstring(i/w)).c_str());
    }
    int n=0;
    for(auto& target:paint.controls){
        auto r=target.box;
        test(r.left>=0 && r.right<=panelW && r.top>=0 && r.bottom<=panelH,L"控件边界");
        test(r.right-r.left>22 && r.bottom-r.top>23,L"点击范围过小");
        test(paint.locate((r.left+r.right)*.5f,(r.top+r.bottom)*.5f)==target.id,L"中心命中");
        for(auto& other:paint.controls)if(&target!=&other){
            auto s=other.box;
            test(std::min(r.right,s.right)-std::max(r.left,s.left)<.1f ||
                 std::min(r.bottom,s.bottom)-std::max(r.top,s.top)<.1f,L"点击范围相交");
        }
        n++;
    }
    test(n>0,L"预览中无控件");
    if(page.left || page.active)
        test(!paint.item(Act::Feedback),L"实时补帧和倒计时期间不显示反馈入口");
    else
        test(paint.locate(404,35)==Act::Feedback,L"反馈入口不可点击");
    com_ptr<IWICImagingFactory> fac;
    check_hresult(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(fac.put())));
    auto dest=std::filesystem::absolute(wstring(stem)+L".png");
    com_ptr<IWICStream> output;
    check_hresult(fac->CreateStream(output.put()));
    check_hresult(output->InitializeFromFilename(dest.c_str(),GENERIC_WRITE));
    com_ptr<IWICBitmapEncoder> enc;
    check_hresult(fac->CreateEncoder(GUID_ContainerFormatPng,nullptr,enc.put()));
    check_hresult(enc->Initialize(output.get(),WICBitmapEncoderNoCache));
    com_ptr<IWICBitmapFrameEncode> frame;
    check_hresult(enc->CreateNewFrame(frame.put(),nullptr));check_hresult(frame->Initialize(nullptr));
    check_hresult(frame->SetSize(w,h));
    WICPixelFormatGUID fmt=GUID_WICPixelFormat32bppBGRA;
    check_hresult(frame->SetPixelFormat(&fmt));
    if(fmt==GUID_WICPixelFormat32bppBGRA){
        for(int i=0;i<w*h;i++)static_cast<DWORD*>(data)[i]|=0xff000000;
    }
    test(fmt==GUID_WICPixelFormat32bppBGR || fmt==GUID_WICPixelFormat32bppBGRA,L"预览导出格式");
    check_hresult(frame->WritePixels(h,4*w,4*w*h,static_cast<BYTE*>(data)));
    check_hresult(frame->Commit());check_hresult(enc->Commit());
    printf("screen %s %d x %d, %d targets\n",winrt::to_string(stem).c_str(),w,h,n);
}
void ui(){
    Painter p;
    Page page;
    page.refresh=240;
    panel(p,page,96,L"home");
    const auto styleCount=p.styles.size();
    panel(p,page,144,L"home150");
    panel(p,page,120,L"home125");
    panel(p,page,192,L"home200");
    panel(p,page,288,L"home300");
    test(styleCount==p.styles.size(),L"缩放时重复创建字体");
    page.dark=true;panel(p,page,96,L"home-dark");panel(p,page,144,L"home-dark150");page.dark=false;
    page.focus=Act::Choose;page.hover=Act::Choose;panel(p,page,96,L"home-hover");
    page.focus=Act::Feedback;page.hover=Act::Feedback;panel(p,page,96,L"feedback-hover");
    page.focus=Act::None;page.hover=Act::None;
    page.section=1;
    panel(p,page,96,L"settings");
    page.dark=true;panel(p,page,96,L"settings-dark");page.dark=false;
    page.o.adapter=1;page.adapterName=L"NVIDIA GeForce RTX 3070 Ti Laptop GPU";
    panel(p,page,96,L"gpu-nvidia");
    page.adapterName=L"AMD Radeon(TM) Graphics";
    panel(p,page,96,L"gpu-amd");
    page.adapterName.clear();
    panel(p,page,96,L"gpu-missing");
    page.o.perApp=true;page.hasProfile=true;page.o.mods=MOD_CONTROL|MOD_ALT|MOD_SHIFT;page.o.key=VK_INSERT;
    panel(p,page,96,L"long-key");
    { auto hotkeyPage=page;
      hotkeyPage.section=0;hotkeyPage.specific=true;hotkeyPage.title=L"窗口预览";
      panel(p,hotkeyPage,96,L"long-key-home"); }
    page.captureKey=true;page.alert=true;page.message=L"正在等待按键，按 Esc 取消";
    panel(p,page,120,L"settings125");
    page={};page.section=2;
    panel(p,page,96,L"help");
    page.dark=true;panel(p,page,144,L"help-dark");
    page={};
    page.o.target=144;page.o.quality=Quality::Fast;page.refresh=144;page.specific=true;
    page.title=L"示例窗口  /  Flight simulator  ·  Borderless  2560 × 1440  |  Very long window title";page.hasProfile=true;
    panel(p,page,96,L"target");
    page.hover=Act::Choose;panel(p,page,96,L"target-hover");page.hover=Act::None;
    page.dark=true;panel(p,page,96,L"target-dark");page.dark=false;
    { auto longTitle=page;
      longTitle.title=wstring(260,L'W');
      panel(p,longTitle,120,L"long-target");
      longTitle.title=L"星空下的取景练习"+wstring(80,L'静')+L" · WinkNya";
      longTitle.dark=true;
      panel(p,longTitle,144,L"long-target-dark"); }
    page.active=true;page.r.source=30;page.r.output=60;page.o.target=0;
    panel(p,page,96,L"running");
    page.dark=true;panel(p,page,96,L"running-dark");page.dark=false;
    page.active=false;page.left=3;page.specific=false;page.title.clear();
    panel(p,page,96,L"countdown");
    page={};page.refresh=240;page.lastValid=true;page.message=L"已停止实时补帧   ·   平均 30 → 60 FPS   ·   生成 217 帧";
    panel(p,page,96,L"summary");
    page.section=3;
    auto& r=page.r;r.seconds=7.3;r.factor=2;r.size={1728,1080};r.refresh=240;
    r.totalFrames=220;r.presents=437;r.generated=217;r.cameras=40;r.cuts=1;
    r.gpu=L"NVIDIA GeForce RTX 3070 Ti Laptop GPU";
    panel(p,page,96,L"report");
    page.dark=true;panel(p,page,96,L"report-dark");page.dark=false;
    r.adapterFallback=true;panel(p,page,96,L"report-fallback");r.adapterFallback=false;
    r.goal=480;r.skipped=65;r.late=100;r.everReduced=true;r.gpu+=L" / another longer GPU identification string";
    panel(p,page,144,L"report150");
    page.r.seconds=.2;panel(p,page,120,L"report-short");
    test(winknya::test::checkLanguages(170),L"Live language resources and preferences");
    for(int id=1;id<=i18n::count;++id){
        i18n::use(id);
        const auto stem=wstring(i18n::language().tag);
        Page localized;localized.o.language=id;localized.r=r;localized.r.seconds=7.3;
        for(int section=0;section<4;++section){
            localized.section=section;localized.dark=section>1;
            panel(p,localized,section==3?144:96,(stem+L"-"+to_wstring(section)).c_str());
            if(section==1)test(p.locate(264,35)==Act::Language,L"Language selector");
        }
    }
    i18n::use(1);
}
void options(){
    wstring path=L"Software\\WinkNyaLive.Tests\\"+to_wstring(GetCurrentProcessId());
    AtExit clean{[&]{RegDeleteTreeW(HKEY_CURRENT_USER,path.c_str());}};
    Options o;o.delay=-1;o.quality=Quality(-2);o.multiplier=12;o.target=-1;o.mods=MOD_WIN;o.analysis=20;
    o=canonical(o);
    test(o.key=='G' && o.mods==toggleMask && o.multiplier==2 && o.target==0 && o.analysis==0 &&
         o.quality==Quality::Adaptive && o.delay==3,L"默认设置");
    test(!validKey(0,'A') && validKey(MOD_CONTROL,'A') && validKey(0,VK_F8)
          && !validKey(MOD_ALT,VK_F4) && !validKey(0,VK_F12) && !validKey(emergencyMask,emergencyKey),L"按键冲突");
    o.adapter=0x9bc0ffeeece59a31ull;o.target=144;o.hud=false;o.delay=8;o.tray=true;o.smooth=true;o.perApp=true;
    o.analysis=75;o.key=VK_F8;o.mods=0;o.language=12;
    test(saveOptions(o),L"保存设置");
    auto r=loadOptions();
    test(r.language==12 && r.adapter==o.adapter && r.key==VK_F8 && r.mods==0 && r.analysis==75 && r.target==144 && r.perApp && r.smooth && r.tray && !r.hud && r.delay==8,L"加载设置");
    o.adapter=0x811c9dc53ull;
    test(storeProfile(L"app",o),L"保存配置");
    Options other;
    test(restoreProfile(L"app",other) && other.language==0 && other.adapter==o.adapter && loadOptions().adapter!=other.adapter && !other.tray && other.delay==3 && other.key=='G' && other.target==144 && other.smooth,L"配置隔离");
    test(forgetProfile(L"app") && !restoreProfile(L"app",other) && !forgetProfile(L""),L"清除配置");
    testAppPanel();
    puts("PASS hidden app panel, shortcut conflict, countdown, emergency stop, settings and profiles");
}
void clocks(){
    for(auto pair:{std::array<int,4>{30,2,240,60},{30,3,240,90},{30,4,240,120},{60,4,144,144},
                   {60,4,60,60},{120,4,240,240},{40,4,60,60},{30,4,75,75},{24,4,60,60}}){
        auto [fps,n,hz,want]=pair;
        Cadence timer;
        int total=0;double lastTime=0,lastPosition=0;
        for(int i=0;i<fps*6;i++){
            double t=10.+double(i)/fps;
            bool can=timer.observe(t);
            int count=timer.schedule(n,hz,t,can,0);
            if(i>=fps)total+=count;
            for(int j=0;j<count;++j){
                double current=timer.deadline(),position=t+timer.fraction()/fps;
                if(i>=fps && lastTime>0){
                    test(std::abs(current-lastTime-1./want)<.0001,L"输出时间不均匀");
                    test(std::abs(position-lastPosition-1./want)<.0001,L"插值相位错误");
                }
                if(i>=fps){lastTime=current;lastPosition=position;}
                timer.submitted();
                test(timer.waiting()==(j+1<count),L"丢失原帧");
            }
        }
        test(std::abs(total-5*want)<=1,L"刷新率限制或倍数错误");
        test(!timer.observe(1000) && !timer.waiting(),L"时间跳变");
    }
    Cadence fractional;
    int endpoints=0,emitted=0;
    for(int i=0;i<245;i++){
        double t=1+i*.025+(i%7==1?.001:0);
        bool ok=fractional.observe(t);
        auto n=fractional.schedule(4,60,t,ok,0);
        if(i>=45)emitted+=n;
        while(fractional.waiting()){
            if(i>=45 && fractional.fraction()>.9999)endpoints++;
            fractional.submitted();
        }
    }
    test(std::abs(emitted-300)<=2 && endpoints>=98 && endpoints<=102,L"40 到 60 的原帧相位漂移");
    test(fractional.schedule(4,120,2,false,0)==1 && fractional.fraction()==1,L"切镜保护");
    test(fractional.schedule(4,240,3,true,.03)==1 && fractional.fraction()==1,L"高负载下超出预算");
    test(fractional.schedule(4,240,4,true,0)==4,L"低负载下未恢复");
    test(fractional.catchUp(4.0205)==3 && fractional.remaining()==1,L"延迟追赶未保留原帧");
    LoadControl governor;
    bool light=false;
    for(int i=0;i<60;i++)light=governor.observe(light,.002,1./60.,i==2?2:0);
    test(!light,L"一次抖动触发性能档");
    for(int i=0;i<60;i++)light=governor.observe(light,.004,1./60.,i%4==1?1:0);
    test(light,L"持续迟交未降档");
    for(int i=0;i<60;i++)light=governor.observe(light,.002,1./60.,0);
    test(light,L"过快切回画质");
    for(int i=0;i<170;i++)light=governor.observe(light,.002,1./60.,0);
    test(!light,L"负载下降后未恢复");
    puts("PASS 9 pacing cases, fractional jitter, catch-up and load adaptation");
}
}
int wmain(){
    try{
        winrt::init_apartment();
        AtExit finish{[]{winrt::uninit_apartment();}};
        clocks();options();ui();puts("PASS");return 0;
    }catch(...){printf("FAIL: %s\n",winrt::to_string(currentError()).c_str());return 1;}
}
