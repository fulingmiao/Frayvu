#include "panel.hpp"
#include <d2d1helper.h>

namespace live {
namespace {
using namespace D2D1;
constexpr UINT black=0x111827,secondary=0x485466,dim=0x596679,line=0xdde3ee,blue=0x185ddc;
constexpr UINT blueSoft=0xe8f0ff,background=0xf5f7fb,white=0xffffff,navy=0x17386a;
using Box=D2D1_RECT_F;
Box box(float x,float y,float w,float h){return {x,y,x+w,y+h};}
Box inset(Box b,float m){return {b.left+m,b.top+m,b.right-m,b.bottom-m};}
struct Tools{
    Painter& p;
    const Page& state;
    ID2D1DCRenderTarget* c;
    ID2D1SolidColorBrush* color(UINT rgb,float a=1.f){
        p.ink->SetColor(ColorF(rgb,a));return p.ink.get();
    }
    void rect(Box b,float radius,UINT colorValue,UINT border=0,float thickness=1.f){
        auto shape=RoundedRect(b,radius,radius);
        c->FillRoundedRectangle(shape,color(colorValue));
        if(border)c->DrawRoundedRectangle(shape,color(border),thickness);
    }
    void outline(Box b,float radius,UINT rgb,float thickness=1.f){
        c->DrawRoundedRectangle(RoundedRect(b,radius,radius),color(rgb),thickness);
    }
    void text(Box bounds,const wstring& str,float size,UINT rgb=black,int weight=400,int align=0,
              const wchar_t* face=L"Microsoft YaHei UI",bool wrap=false){
        if(str.empty())return;
        com_ptr<IDWriteTextFormat> style;
        check_hresult(p.fonts->CreateTextFormat(face,nullptr,DWRITE_FONT_WEIGHT(weight),
           DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,size,L"zh-CN",style.put()));
        style->SetTextAlignment(align==1?DWRITE_TEXT_ALIGNMENT_CENTER:align==2?DWRITE_TEXT_ALIGNMENT_TRAILING:DWRITE_TEXT_ALIGNMENT_LEADING);
        style->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        if(!wrap){
            style->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER,0,0};
            com_ptr<IDWriteInlineObject> mark;
            if(SUCCEEDED(p.fonts->CreateEllipsisTrimmingSign(style.get(),mark.put())))style->SetTrimming(&trim,mark.get());
        }
        c->DrawTextW(str.c_str(),UINT32(str.length()),style.get(),bounds,color(rgb),D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    void stroke(float x,float y,float x1,float y1,UINT rgb,float sz=1.5f){
        c->DrawLine({x,y},{x1,y1},color(rgb),sz);
    }
    void chevron(float x,float y,UINT rgb){
        stroke(x-4,y-2,x,y+2,rgb,1.6f);stroke(x,y+2,x+4,y-2,rgb,1.6f);
    }
    void circle(float x,float y,float r,UINT rgb){c->FillEllipse(Ellipse({x,y},r,r),color(rgb));}
    void logo(float x,float y,float sz){
        rect(box(x,y,sz,sz),sz*.29f,blue);
        for(int i=0;i<3;i++){
            float m=x+sz*(.23f+.21f*i);
            float n=y+sz*.5f;
            float h=sz*(i==1?.30f:.16f);
            float w=sz*.12f;
            rect(box(m,n-h,w,2*h),w*.5f,i==0?0xaccbff:white);
        }
    }
    bool hover(Act a)const{return state.hover==a;}
    void bind(Act id,Box b,const wstring& name,float rad=9){
        p.controls.push_back({id,b,name});
        if(state.focus==id)outline(inset(b,-2),rad+2,0x598ee8,1.5f);
    }
    void link(Act id,Box b,const wstring& caption,bool strong=false){
        if(hover(id))rect(b,8,blueSoft);
        text(b,caption,13.5f,strong?blue:secondary,550,1);bind(id,b,caption);
    }
    void segment(Act id,Box b,const wstring& caption,bool selected,bool disable=false){
        if(selected){
            rect(inset(b,2),7,white,0xc7d8fa);
        }else if(hover(id) && !disable)rect(inset(b,2),7,0xe3eaf7);
        text(b,caption,14,selected?blue:secondary,selected?650:450,1);
        if(!disable)bind(id,inset(b,2),caption,7);
    }
    void toggle(Act id,float right,float center,bool on,const wstring& name,bool disabled=false){
        auto b=box(right-38,center-11,38,22);
        rect(b,11,on?(hover(id)?0x124bbf:blue):(hover(id)?0xa3afc4:0xb6c1d3));
        circle(right-(on?11.f:27.f),center,8,white);
        if(!disabled)bind(id,inset(b,-4),name,13);
    }
    void select(Act id,Box b,const wstring& label,bool down=true){
        rect(b,8,hover(id)?0xf3f8ff:white,hover(id)?0x98b5ed:line);
        text(box(b.left+12,b.top,b.right-b.left-(down?39.f:24.f),b.bottom-b.top),label,14,black,500,down?0:1);
        if(down)chevron(b.right-17,(b.top+b.bottom)/2,dim);
        bind(id,b,label);
    }
    void settingsIcon(Box b){
        if(hover(Act::Options))rect(b,9,blueSoft);
        for(int i=0;i<3;i++){
            float x=b.left+10,y=b.top+11+6.f*i;
            stroke(x,y,x+18,y,black);
            circle(x+(i==1?6.f:12.f),y,2.8f,black);
            circle(x+(i==1?6.f:12.f),y,1.2f,white);
        }
        bind(Act::Options,b,L"设置");
    }
    void card(Box bounds,float rad=15){
        Box b=bounds;b.top+=2;b.bottom+=2;
        rect(b,rad,0xeceff6);
        rect(bounds,rad,white,0xe2e7ef);
    }
    void head(){
        logo(26,18,34);
        text(box(71,13,148,41),L"Frayvu Live",22,black,650,0,L"Segoe UI");
        if(state.section==0 && !state.active && !state.left){
            if(state.lastValid)link(Act::Report,box(360,17,90,36),L"上次表现",true);
            link(Act::Help,box(455,17,75,36),L"使用说明");
            settingsIcon(box(540,17,38,36));
        }else if(state.section!=0){
            text(box(415,16,158,36),state.section==1?L"设置":state.section==3?L"上次表现":L"使用说明",15,black,550,2);
        }
    }
    void message(float y){
        auto txt=state.message;
        if(txt.empty() && !state.keyOk)txt=L"快捷键已被占用，请在设置里更换组合键。";
        if(txt.empty())return;
        text(box(21,y,562,36),txt,12.5f,state.alert || !state.keyOk?0x9f381e:secondary,500,1,L"Microsoft YaHei UI",true);
    }
    void primary(Act id,Box b,const wstring& label,bool stop=false){
        auto fill=stop?(hover(id)?0xb43033u:0xcc3c41u):(hover(id)?0x154cc2u:blue);
        if(state.pressed==id)fill=stop?0xa91e2e:0x103fa8;
        rect(b,11,fill);
        text(b,label,16,white,620,1);
        bind(id,b,label,11);
    }
    void main(){
        const auto& o=state.o;
        const bool busy=state.left || state.active;
        card(box(26,69,552,111));
        const auto label=state.active?L"当前窗口":state.specific?L"已选窗口":L"目标窗口";
        text(box(46,81,125,25),label,13,secondary,500);
        auto hint=state.hasProfile?L"已载入此应用配置":to_wstring(state.refresh)+L" Hz";
        text(box(344,81,212,25),hint,13,state.hasProfile?blue:secondary,500,2);
        Box target=box(46,112,512,48);
        rect(target,10,!busy && hover(Act::Choose)?0xf2f6ff:0xf7f9fc,hover(Act::Choose)?0x9ebcee:0xe5e9f2);
        outline(box(61,128,21,14),2,secondary,1.5f);
        stroke(71.5f,142,71.5f,146,secondary);
        stroke(65,146,78,146,secondary);
        text(box(96,112,423,48),state.title.empty()?L"自动选择前台窗口":state.title,15,black,550);
        if(!busy){
            chevron(536,136,secondary);bind(Act::Choose,target,L"选择游戏或视频窗口");
        }
        card(box(26,196,552,232));
        text(box(46,213,107,37),L"补帧方式",15,black,550);
        rect(box(230,213,328,37),9,0xeff3f9);
        segment(Act::Fixed,box(230,213,164,37),L"固定倍数",!o.target,busy);
        segment(Act::Target,box(394,213,164,37),L"目标帧率",o.target!=0,busy);
        text(box(46,263,117,38),o.target?L"目标帧率":L"生成倍数",15,black,550);
        if(!o.target){
            rect(box(230,263,328,37),9,0xeff3f9);
            for(int i=0;i<3;i++)segment(Act(int(Act::X2)+i),box(230+109.33f*i,263,109.33f,37),
                to_wstring(2+i)+L"×",o.multiplier==2+i,busy);
        }else{
            text(box(169,263,210,37),L"自动调整，最高 4 倍",12.5f,dim,400,2);
            if(!busy)select(Act::Fps,box(394,263,164,37),to_wstring(o.target)+L" FPS");
            else text(box(390,263,165,37),to_wstring(o.target)+L" FPS",15,blue,600,2);
        }
        text(box(46,313,137,38),L"画质偏好",15,black,550);
        rect(box(230,313,328,37),9,0xeff3f9);
        const wchar_t* names[]{L"自动",L"性能",L"精细"};
        for(int i=0;i<3;i++)segment(Act(int(Act::Adaptive)+i),box(230+109.33f*i,313,109.33f,37),
            names[i],int(o.quality)==i,busy);
        stroke(46,366,558,366,0xe8ecf2,1);
        text(box(46,373,112,42),L"帧率显示",15,black,550);
        text(box(150,373,310,42),L"左上角显示捕获帧率与提交帧率",12.5f,dim);
        toggle(Act::ToggleHud,558,394,o.hud,L"显示帧率",busy);
        if(state.active){
            auto& r=state.r;
            text(box(22,431,560,43),r.output>0?
             L"实时补帧中      "+to_wstring(int(r.source+.5))+L"  →  "+to_wstring(int(r.output+.5))+L" FPS":
             L"正在连接窗口…",14,navy,600,1);
        }else if(state.left){
            text(box(24,431,556,42),L"请在 "+to_wstring(state.left)+L" 秒内切换到要补帧的窗口",14,navy,550,1);
        }else if(!state.message.empty() || !state.keyOk)message(433);
        else {
            auto txt=state.specific?L"将切换到已选窗口。按 "+hotkey(o)+L" 可停止":L"切换到游戏后，按 "+hotkey(o)+L" 即可开始或停止";
            text(box(23,431,558,42),txt,13,secondary,450,1);
        }
        primary(Act::Go,box(26,478,552,48),state.active?L"停止补帧":state.left?L"取消倒计时":
             state.specific?L"开始补帧":L"开始补帧   ·   "+to_wstring(o.delay)+L" 秒后",state.active);
    }

    void settings(){
        auto& o=state.o;
        card(box(26,68,552,386));
        auto row=[&](int i,const wchar_t* caption,const wchar_t* description){
            float y=76+46.f*i;
            text(box(46,y,146,25),caption,14,black,550);
            text(box(46,y+21,316,19),description,12,dim);
            if(i<7)stroke(46,y+43,558,y+43,0xeff2f6,1);
        };
        row(0,L"开始和停止",state.captureKey?L"按下组合键，Esc 取消":L"在游戏中按一次开始，再按一次停止");
        select(Act::Key,box(324,78,234,34),state.captureKey?L"等待按键…":hotkey(o),false);
        row(1,L"启动倒计时",L"仅在自动选择前台窗口时使用");
        select(Act::Delay,box(418,124,140,34),to_wstring(o.delay)+L" 秒");
        row(2,L"补帧显卡",L"不改变游戏使用的显卡");
        auto cardName=!o.adapter?L"自动 · 跟随目标屏幕":
            state.adapterName.empty()?wstring(L"已选显卡不可用 · 自动回退"):state.adapterName;
        select(Act::Gpu,box(207,170,351,34),cardName);
        row(3,L"运动分析精度",L"降低可减少显卡负载，保持原画面尺寸");
        select(Act::Analysis,box(418,216,140,34),o.analysis?to_wstring(o.analysis)+L"%":L"跟随画质");
        row(4,L"快速转向保护",L"识别视角旋转，减少背景错位");
        toggle(Act::Camera,558,279,o.camera,L"快速转向保护");
        row(5,L"显示队列",L"优先流畅可缓解帧间抖动，延迟略高");
        select(Act::Queue,box(418,308,140,34),o.smooth?L"优先流畅":L"低延迟");
        row(6,L"记住应用配置",L"按程序保存显卡、倍数、画质与显示选项");
        toggle(Act::Profiles,558,371,o.perApp,L"记住应用配置");
        row(7,L"最小化到托盘",L"点击托盘图标恢复，右键可以退出");
        toggle(Act::ToTray,558,417,o.tray,L"最小化到托盘");
        if(state.message.empty() && state.keyOk){
            text(box(34,457,536,36),L"紧急停止  Ctrl + Shift + End     ·     设置自动保存到此电脑",12.5f,dim,400,1);
        }else message(455);
        if(state.hasProfile)link(Act::Forget,box(25,492,136,37),L"清除应用配置");
        link(Act::Reset,box(state.hasProfile?165.f:25.f,492,108,37),L"恢复默认");
        primary(Act::Back,box(426,488,152,42),L"完成");
    }
    void report(){
        const auto& r=state.r;
        auto decimal=[](double value){
            wchar_t buf[40]{};
            swprintf_s(buf,L"%.1f",value);
            return wstring(buf);
        };
        card(box(26,68,552,142));
        text(box(46,83,292,24),L"平均捕获 → 平均提交",13,secondary,500);
        text(box(315,83,242,24),decimal(r.seconds)+L" 秒",13,secondary,500,2);
        auto rate=r.seconds>=.5 ? decimal(r.totalFrames/r.seconds)+L"  →  "+decimal(r.presents/r.seconds)+L"  FPS" :
                                   L"会话时间不足";
        text(box(46,107,510,53),rate,31,navy,650);
        text(box(46,162,510,31),L"按画面变化计数，包含静止时间。实际显示还受系统合成与刷新率影响。",12.5f,dim);
        card(box(26,225,552,228));
        wstring mode=r.goal?L"目标 "+to_wstring(r.goal)+L" FPS":L"固定 "+to_wstring(r.factor)+L" 倍";
        auto row=[&](int n,const wchar_t* label,const wstring& value){
            float y=232.f+n*35.5f;
            text(box(46,y,166,34),label,13.5f,secondary);
            text(box(205,y,352,34),value,14,black,550,2);
            if(n<5)stroke(46,y+34,558,y+34,0xeff2f6,1);
        };
        row(0,L"补帧方式",mode+L"     ·     "+(r.quality==Quality::Fast?L"性能":r.quality==Quality::Fine?L"精细":r.everReduced?L"自动，曾降低负载":L"自动"));
        row(1,L"生成 / 提交总数",to_wstring(r.generated)+L" / "+to_wstring(r.presents)+L" 帧");
        row(2,L"错过时机 / 队列忙",to_wstring(r.late)+L" / "+to_wstring(r.skipped)+L" 次");
        row(3,L"转向补偿 / 切镜保护",to_wstring(r.cameras)+L" / "+to_wstring(r.cuts)+L" 次");
        row(4,L"最后的窗口尺寸",to_wstring(r.size.w)+L" × "+to_wstring(r.size.h)+L"     ·     "+to_wstring(int(r.refresh+.5))+L" Hz");
        row(5,r.adapterFallback?L"实际显卡 · 已自动回退":L"实际补帧显卡",r.gpu);
        auto suggestion=r.generated==0?L"画面静止或已接近屏幕刷新率时，补帧会暂停。":
            (r.late+r.skipped)*12>r.presents?L"漏帧偏多。试试降低倍数或切换到性能模式。":
            L"统计只保留到下次补帧或关闭程序。";
        text(box(27,476,371,52),suggestion,12.5f,secondary,400,0,L"Microsoft YaHei UI",true);
        primary(Act::Back,box(426,482,152,44),L"返回");
    }
    void help(){
        card(box(26,68,552,393));
        text(box(47,85,420,35),L"第一次使用实时补帧",20,black,650);
        auto step=[&](int n,const wchar_t* cap,const wstring& desc){
            float y=136.f+float(n-1)*72.f;
            circle(61,y+14,13,blueSoft);
            text(box(47,y,28,27),to_wstring(n),14,blue,650,1);
            text(box(88,y-1,460,26),cap,15,black,550);
            text(box(88,y+25,465,36),desc,13,secondary,400,0,L"Microsoft YaHei UI",true);
        };
        step(1,L"选择游戏或播放器",L"使用窗口化或无边框模式。先尝试固定 2 倍，画质选自动。");
        step(2,L"切回游戏，一键启用",L"按 "+hotkey(state.o)+L"。也可以在主页选择窗口后点击开始。");
        step(3,L"查看左上角帧率",L"例如 30 → 60 代表捕获 30 帧并提交 60 帧。显示刷新率和显卡余量会限制补帧效果。");
        step(4,L"停止并恢复原画面",L"再按一次快捷键，或切出游戏。紧急停止用 Ctrl + Shift + End。");
        stroke(47,423,557,423,line,1);
        text(box(47,427,510,25),L"适用 SDR 窗口。补帧会增加延迟，不改变游戏的输入响应速度。",12.2f,dim);
        text(box(28,480,355,48),L"Frayvu Live   1.1.0     ·     Windows x64",13,dim,500,0,L"Segoe UI");
        primary(Act::Back,box(426,482,152,44),L"知道了");
    }
};
}
void Painter::init(){
    if(!factory)check_hresult(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,factory.put()));
    if(!fonts)check_hresult(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),reinterpret_cast<IUnknown**>(fonts.put())));
    if(!canvas){
        auto cfg=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE),96,96);
        check_hresult(factory->CreateDCRenderTarget(&cfg,canvas.put()));
        canvas->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
        check_hresult(canvas->CreateSolidColorBrush(D2D1::ColorF(0u),ink.put()));
    }
}
void Painter::draw(HDC dc,RECT client,const Page& state){
    if(width(client)<=0 || height(client)<=0)return;
    init();controls.clear();
    check_hresult(canvas->BindDC(dc,&client));
    canvas->BeginDraw();
    canvas->SetTransform(D2D1::Matrix3x2F::Scale(float(width(client))/panelW,float(height(client))/panelH));
    canvas->Clear(D2D1::ColorF(background));
    Tools g{*this,state,canvas.get()};
    g.head();
    if(state.section==1)g.settings();
    else if(state.section==2)g.help();
    else if(state.section==3)g.report();
    else g.main();
    HRESULT status=canvas->EndDraw();
    if(status==D2DERR_RECREATE_TARGET){ink=nullptr;canvas=nullptr;}
    else check_hresult(status);
}
Act Painter::locate(float x,float y)const{
    for(auto& h:controls)if(x>=h.box.left && y>=h.box.top && x<h.box.right && y<h.box.bottom)return h.id;
    return Act::None;
}
const Hit* Painter::item(Act a)const{
    for(auto& hit:controls)if(hit.id==a)return &hit;
    return nullptr;
}
}
