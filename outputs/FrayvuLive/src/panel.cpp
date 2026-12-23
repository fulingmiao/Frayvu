#include "panel.hpp"
#include "typography.hpp"
#include "brand.hpp"
#include "feedback.hpp"
#include <d2d1helper.h>

namespace live {
namespace {
using namespace D2D1;
struct Palette {
    UINT black,secondary,dim,line,blue,blueSoft,background,paper,navy,base;
    UINT raised,rail,hoverFill,shadow,outlineBlue,accent,switchHot,mutedSwitch,alert,focus;
};
constexpr Palette day{
    0x000000,0x3c506e,0x526781,0xdce6f3,0x1458c9,0xe7f1ff,0xf9fbff,0xffffff,0x103873,0xf1f5fb,
    0xffffff,0xedf2f9,0xd4e6ff,0x25477b,0xbcd7ff,0x1b64e6,0x1756ca,0xb8c8df,0x9d341c,0x3873d5};
constexpr Palette night{
    0xf6f9ff,0xc7d7ec,0xaec2de,0x344964,0x99caff,0x213f63,0x142134,0x1c2a40,0xb0d6ff,0x0e1725,
    0x304868,0x132137,0x304b70,0x010819,0x456895,0x8ac2ff,0x9fceff,0x4c6484,0xffb68e,0x80beff};
constexpr UINT white=0xffffff;
using Dot=D2D1_POINT_2F;

using Box=D2D1_RECT_F;
Box box(float x,float y,float w,float h){return {x,y,x+w,y+h};}
Box inset(Box b,float m){return {b.left+m,b.top+m,b.right-m,b.bottom-m};}
struct Tools:Palette {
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
    void gradient(Box b,float rad,UINT a,UINT z,bool vertical=false){
        D2D1_GRADIENT_STOP stops[]={{0,ColorF(a)},{1,ColorF(z)}};
        com_ptr<ID2D1GradientStopCollection> colors;
        check_hresult(c->CreateGradientStopCollection(stops,2,colors.put()));
        com_ptr<ID2D1LinearGradientBrush> brush;
        check_hresult(c->CreateLinearGradientBrush(LinearGradientBrushProperties(
            {b.left,b.top},vertical?Dot{b.left,b.bottom}:Dot{b.right,b.top}),colors.get(),brush.put()));
        c->FillRoundedRectangle(RoundedRect(b,rad,rad),brush.get());
    }
    void tint(Box b,float r,UINT rgb,float alpha) {
        c->FillRoundedRectangle(RoundedRect(b,r,r),color(rgb,alpha));
    }
    void poly(std::initializer_list<Dot> vertices,UINT rgb,float alpha=1){
        com_ptr<ID2D1PathGeometry> path;
        check_hresult(p.factory->CreatePathGeometry(path.put()));
        com_ptr<ID2D1GeometrySink> pen;
        check_hresult(path->Open(pen.put()));
        pen->BeginFigure(*vertices.begin(),D2D1_FIGURE_BEGIN_FILLED);
        pen->AddLines(vertices.begin()+1,UINT32(vertices.size()-1));
        pen->EndFigure(D2D1_FIGURE_END_CLOSED);
        check_hresult(pen->Close());
        c->FillGeometry(path.get(),color(rgb,alpha));
    }
    IDWriteTextFormat* font(float size,int weight,int align,const wchar_t* face,bool wrap){
        if(!wcscmp(face,L"Microsoft YaHei UI"))face=i18n::language().face;
        auto& style=p.styles[{i18n::current(),int(size*10+.5f),weight,align,wrap,face}];
        if(style)return style.get();
        check_hresult(p.fonts->CreateTextFormat(face,nullptr,DWRITE_FONT_WEIGHT(weight),
            DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,size,i18n::language().tag,style.put()));
        style->SetTextAlignment(align==1?DWRITE_TEXT_ALIGNMENT_CENTER:align==2?DWRITE_TEXT_ALIGNMENT_TRAILING:DWRITE_TEXT_ALIGNMENT_LEADING);
        style->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        if(!wrap){
            style->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER,0,0};
            com_ptr<IDWriteInlineObject> mark;
            if(SUCCEEDED(p.fonts->CreateEllipsisTrimmingSign(style.get(),mark.put())))style->SetTrimming(&trim,mark.get());
        }
        return style.get();
    }
    float measure(const wstring& str,float size,int weight){
        com_ptr<IDWriteTextLayout> layout;
        check_hresult(p.fonts->CreateTextLayout(str.c_str(),UINT32(str.size()),
            font(size,weight,0,L"Microsoft YaHei UI",false),2400,90,layout.put()));
        DWRITE_TEXT_METRICS metrics{};
        check_hresult(layout->GetMetrics(&metrics));
        return metrics.width;
    }
    void text(Box bounds,const wstring& str,float size,UINT rgb,int weight=400,int align=0,
              const wchar_t* face=L"Microsoft YaHei UI",bool wrap=false){
        if(str.empty())return;
        auto format=font(size,weight,align,face,wrap);
        if(i18n::current()==1){
            c->DrawTextW(str.c_str(),UINT32(str.length()),format,bounds,color(rgb),D2D1_DRAW_TEXT_OPTIONS_CLIP);
            return;
        }
        com_ptr<IDWriteTextLayout> layout;
        check_hresult(p.fonts->CreateTextLayout(str.c_str(),UINT32(str.size()),format,
            bounds.right-bounds.left,bounds.bottom-bounds.top,layout.put()));
        i18n::fit(layout.get(),str,size,wrap);
        c->DrawTextLayout({bounds.left,bounds.top},layout.get(),color(rgb),D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    void stroke(float x,float y,float x1,float y1,UINT rgb,float sz=1.5f){
        c->DrawLine({x,y},{x1,y1},color(rgb),sz);
    }
    void chevron(float x,float y,UINT rgb){
        stroke(x-4,y-2,x,y+2,rgb,1.6f);stroke(x,y+2,x+4,y-2,rgb,1.6f);
    }
    void circle(float x,float y,float r,UINT rgb){c->FillEllipse(Ellipse({x,y},r,r),color(rgb));}
    void logo(float x,float y,float sz){
        winknya::art::Pen{c,p.factory.get(),p.ink.get()}.icon(x,y,sz,true,state.dark);
    }
    bool hover(Act a)const{return state.hover==a;}
    void bind(Act id,Box b,const wstring& name,float rad=9){
        p.controls.push_back({id,b,name});
        if(state.focus==id)outline(inset(b,-2),rad+2,focus,1.5f);
    }
    void link(Act id,Box b,const wstring& caption,bool strong=false){
        if(hover(id)||strong)rect(b,10,hover(id)?hoverFill:blueSoft);
        text(b,caption,13.5f,strong?blue:secondary,550,1);bind(id,b,caption);
    }
    void segment(Act id,Box b,const wstring& caption,bool selected,bool disable=false){
        if(selected){
            auto cap=inset(b,3);
            tint({cap.left,cap.top+1.5f,cap.right,cap.bottom+1.5f},9,shadow,.13f);
            rect(cap,9,raised,outlineBlue);
        }else if(hover(id) && !disable)rect(inset(b,3),9,hoverFill);
        text(b,caption,14,selected?blue:secondary,selected?650:450,1);
        if(!disable)bind(id,inset(b,2),caption,9);
    }
    void toggle(Act id,float right,float center,bool on,const wstring& name,bool disabled=false){
        auto b=box(right-38,center-11,38,22);
        rect(b,11,on?(hover(id)?switchHot:accent):(hover(id)?dim:mutedSwitch));
        circle(right-(on?11.f:27.f),center,8,white);
        if(!disabled)bind(id,inset(b,-4),name,13);
    }
    void select(Act id,Box b,const wstring& label,bool down=true){
        rect(b,9,hover(id)?blueSoft:paper,hover(id)?focus:line);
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
            circle(x+(i==1?6.f:12.f),y,1.2f,paper);
        }
        bind(Act::Options,b,tr(L"设置"));
    }
    void card(Box bounds,float rad=15){
        Box b=bounds;b.top+=2;b.bottom+=2;
        tint(b,rad,shadow,.064f);
        rect(bounds,rad,paper,line);
    }
    void head(){
        logo(26,18,34);
        text(box(71,13,181,41),L"WinkNya Live",22,black,650,0,L"Segoe UI");
        if(!state.active && !state.left){
            if(state.section==0 && state.lastValid)link(Act::Report,box(236,17,101,36),tr(L"上次表现"),true);
            if(state.section==1){
                Box locale=box(226,17,112,36);
                rect(locale,10,hover(Act::Language)?hoverFill:blueSoft);
                c->DrawEllipse(Ellipse({241,35},8,8),color(blue),1.5f);
                c->DrawEllipse(Ellipse({241,35},3.4f,8),color(blue),1.25f);
                stroke(233,35,249,35,blue,1.3f);
                text(box(253,17,64,36),i18n::shortName(),13,blue,550,1);
                chevron(325,35,blue);
                bind(Act::Language,locale,wstring(tr(L"语言"))+L"  ·  Language");
            }
            auto b=box(342,17,111,36);
            auto tone=hover(Act::Feedback)?blue:secondary;
            if(hover(Act::Feedback))rect(b,10,blueSoft);
            const float w=std::min(66.f,measure(tr(L"反馈"),13.5f,550)+2);
            const float x=397.5f-(w+35)*.5f;
            outline(box(x,28,16,12),3,tone,1.45f);
            stroke(x+4,40,x+4,43,tone);stroke(x+4,43,x+8,40,tone);
            for(int i=0;i<3;i++)circle(x+5+i*3.f,34,1,tone);
            text(box(x+22,17,w,36),tr(L"反馈"),13.5f,tone,550,1);
            stroke(x+w+27,39,x+w+34,32,tone,1.4f);
            stroke(x+w+28,32,x+w+34.5f,32,tone,1.4f);stroke(x+w+34,32,x+w+34,38,tone,1.4f);
            bind(Act::Feedback,b,tr(L"打开 GitHub 反馈表单，提交后公开可见"));
        }
        if(state.section==0 && !state.active && !state.left){
            link(Act::Help,box(455,17,75,36),tr(L"使用说明"));
            settingsIcon(box(540,17,38,36));
        }else if(state.section!=0){
            text(box(454,16,119,36),state.section==1?tr(L"设置"):state.section==3?tr(L"上次表现"):tr(L"使用说明"),15,black,550,2);
        }
    }
    void message(float y){
        auto txt=state.message;
        if(txt.empty() && !state.keyOk)txt=tr(L"快捷键已被占用，请在设置里更换组合键。");
        if(txt.empty())return;
        text(box(21,y,562,36),txt,12.5f,state.alert || !state.keyOk?alert:secondary,500,1,L"Microsoft YaHei UI",true);
    }
    void primary(Act id,Box b,const wstring& label,bool stop=false){
        bool pressed=state.pressed==id;
        bool hot=hover(id);
        auto start=stop?(hot?0xdc253d:0xe53140):state.dark?(hot?0xc7e3ff:0xa5d1ff):(hot?0x195ed6:0x1d68e7);
        auto end=stop?(hot?0xc2183c:0xd21d40):state.dark?(hot?0x99c9ff:0x7bb4ff):(hot?0x1044b0:0x1050c8);
        if(!pressed)tint({b.left,b.top+3,b.right,b.bottom+3},14,stop?0xca213c:0x0e4cab,.12f);
        gradient(b,14,start,end);
        if(pressed)tint(b,14,0x0c2240,.14f);
        const UINT ink=stop||!state.dark?white:0x0b2447;
        Box caption=b;
        if(id==Act::Go){
            const float x=(b.left+b.right-measure(label,16,650))*.5f-14,y=(b.top+b.bottom)*.5f;
            if(stop)rect(box(x-6,y-6,12,12),3,ink);
            else if(state.left){stroke(x-5,y-5,x+5,y+5,ink,2);stroke(x+5,y-5,x-5,y+5,ink,2);}
            else poly({{x-5,y-8},{x+8,y},{x-5,y+8}},ink);
            caption.left+=26;
        }
        text(caption,label,16,ink,650,1);
        bind(id,b,label,14);
    }
    void illustrated(Box b,float radius,float span) {
        if(!p.portrait.draw(c,b,radius,span,state.dark?0x1b3556:0xe7f2ff,
                            state.dark?0x303752:0xfce9ed,state.dark))
            gradient(b,radius,blueSoft,state.dark?0x1c3252:0xd8eaff);
    }
    void windowCard(bool busy){
        const bool lit=!busy && (hover(Act::Choose)||state.focus==Act::Choose);
        const bool wide=!state.title.empty() && measure(state.title,15,600)>248;
        const auto holder=box(26,69,552,111);
        illustrated(holder,18,161);
        outline(inset(holder,.5f),17.5f,lit?accent:outlineBlue,lit?1.5f:1);
        const auto label=state.active?tr(L"当前窗口"):state.specific?tr(L"已选窗口"):tr(L"目标窗口");
        const float badge=std::clamp(58.f+measure(label,14,600),116.f,203.f);
        text(box(46,81,badge-54,26),label,14,navy,600);
        const wstring rate=to_wstring(state.refresh)+L" Hz";
        rect(box(badge,83,68,22),8,state.dark?0x254a74:0xd1e6ff);
        text(box(badge,83,68,22),rate,12.5f,navy,600,1,L"Segoe UI");
        if(state.hasProfile)text(box(badge+78,81,330-badge,26),tr(L"已载入此应用配置"),13,navy,500);
        // Two lines keep long window names readable without covering the face.
        const auto target=wide?box(46,110,367,56):box(46,114,338,46);
        tint({target.left,target.top+2,target.right,target.bottom+2},12,shadow,.10f);
        rect(target,12,lit?raised:paper,lit?focus:outlineBlue);
        outline(box(62,129,21,14),2,blue,1.6f);
        stroke(72.5f,143,72.5f,147,blue);stroke(66,147,79,147,blue);
        const float end=target.right-(busy?12:38);
        if(wide){
            com_ptr<IDWriteTextLayout> title;
            check_hresult(p.fonts->CreateTextLayout(state.title.c_str(),UINT32(state.title.size()),
                font(14,600,0,L"Microsoft YaHei UI",false),end-96,40,title.put()));
            check_hresult(title->SetWordWrapping(DWRITE_WORD_WRAPPING_EMERGENCY_BREAK));
            check_hresult(title->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM,20,15));
            c->DrawTextLayout({96,118},title.get(),color(black),D2D1_DRAW_TEXT_OPTIONS_CLIP);
        }else{
            text({96,target.top,end,target.bottom},
                 state.title.empty()?tr(L"自动选择前台窗口"):state.title,15,black,600);
        }
        if(!busy){
            chevron(target.right-20,137,secondary);
            bind(Act::Choose,holder,tr(L"选择游戏或视频窗口"),18);
        }
    }
    enum class Icon { Layers, Gauge, Diamond, Bars, Keys, Timer, Chip, Focus, Turn, Queue, Save, Tray };
    void rowIcon(Icon id,float x,float y){
        auto col=blue;
        auto dash=[&](float u,float v,float a,float b){stroke(x+u,y+v,x+a,y+b,col,1.55f);};
        auto ring=[&](float r,float off=0){c->DrawEllipse(Ellipse({x,y+off},r,r),color(col),1.5f);};
        switch(id){
        case Icon::Layers:
            dash(-8,-3,0,-7);dash(0,-7,8,-3);dash(8,-3,0,1);dash(0,1,-8,-3);
            dash(-8,2,0,6);dash(0,6,8,2);break;
        case Icon::Gauge:
            ring(7.4f);dash(0,1,4,-3);circle(x,y+1,1.8f,col);dash(-3,4,3,4);break;
        case Icon::Diamond:
            dash(-8,-2,-4,-6);dash(-4,-6,4,-6);dash(4,-6,8,-2);dash(-8,-2,8,-2);
            dash(-8,-2,0,7);dash(0,7,8,-2);dash(-3,-2,0,6);dash(0,6,3,-2);break;
        case Icon::Bars:
            for(int i=0;i<4;i++)rect(box(x-7+i*4.f,y+2-i*3.f,2.5f,5+i*3.f),1,col);
            break;
        case Icon::Keys:
            outline(box(x-8,y-5.5f,16,11),2,col,1.45f);
            for(float d:{-4.f,0.f,4.f})circle(x+d,y-1.5f,1,col);
            dash(-3,2,3,2);break;
        case Icon::Timer:
            ring(6.3f,1.3f);dash(-2.8f,-8,2.8f,-8);dash(0,1.5f,3,-1.5f);dash(4,-4,6,-6);break;
        case Icon::Chip:
            outline(box(x-5.6f,y-5.6f,11.2f,11.2f),2,col,1.5f);
            rect(box(x-2.4f,y-2.4f,4.8f,4.8f),.8f,col);
            for(float d:{-2.5f,2.5f}){dash(d,-8,d,-5);dash(d,5,d,8);dash(-8,d,-5,d);dash(5,d,8,d);}
            break;
        case Icon::Focus:
            ring(6);circle(x,y,2,col);dash(-9,0,-5,0);dash(5,0,9,0);dash(0,-9,0,-5);dash(0,5,0,9);break;
        case Icon::Turn:
            c->DrawEllipse(Ellipse({x,y},8,4.3f),color(col),1.5f);
            dash(-3,-8,0,-4.4f);dash(0,-4.4f,-3,-1);break;
        case Icon::Queue:
            for(int i=0;i<3;i++){circle(x-6,y-5+i*5.f,1.2f,col);dash(-3,-5+i*5.f,7,-5+i*5.f);}
            break;
        case Icon::Save:
            outline(box(x-6,y-7,12,14),2,col,1.6f);dash(-3,-4,3,-4);dash(-3,1,0,4);dash(0,4,4,0);break;
        case Icon::Tray:
            dash(0,-8,0,2);dash(-4,-2,0,2);dash(0,2,4,-2);
            dash(-7,1,-7,6);dash(-7,6,7,6);dash(7,6,7,1);break;
        }
    }
    void main(){
        const auto& o=state.o;
        const bool busy=state.left || state.active;
        windowCard(busy);
        card(box(26,196,552,232));
        rowIcon(Icon::Layers,55,231);
        text(box(79,213,131,37),tr(L"补帧方式"),15,black,550);
        rect(box(230,213,328,37),12,rail);
        segment(Act::Fixed,box(230,213,164,37),tr(L"固定倍数"),!o.target,busy);
        segment(Act::Target,box(394,213,164,37),tr(L"目标帧率"),o.target!=0,busy);
        rowIcon(Icon::Gauge,55,281);
        text(box(79,263,98,38),o.target?tr(L"目标帧率"):tr(L"生成倍数"),15,black,550);
        if(!o.target){
            rect(box(230,263,328,37),12,rail);
            for(int i=0;i<3;i++)segment(Act(int(Act::X2)+i),box(230+109.33f*i,263,109.33f,37),
                to_wstring(2+i)+L"×",o.multiplier==2+i,busy);
        }else{
            text(box(180,263,199,37),tr(L"自动调整，最高 4 倍"),12.5f,dim,400,2);
            if(!busy)select(Act::Fps,box(394,263,164,37),to_wstring(o.target)+L" FPS");
            else text(box(390,263,165,37),to_wstring(o.target)+L" FPS",15,blue,600,2);
        }
        rowIcon(Icon::Diamond,55,331);
        text(box(79,313,137,38),tr(L"画质偏好"),15,black,550);
        rect(box(230,313,328,37),12,rail);
        const wchar_t* names[]{tr(L"自动"),tr(L"性能"),tr(L"精细")};
        for(int i=0;i<3;i++)segment(Act(int(Act::Adaptive)+i),box(230+109.33f*i,313,109.33f,37),
            names[i],int(o.quality)==i,busy);
        stroke(46,366,558,366,line,1);
        rowIcon(Icon::Bars,55,394);
        text(box(79,373,112,42),tr(L"帧率显示"),15,black,550);
        text(box(200,373,305,42),tr(L"左上角显示捕获帧率与提交帧率"),12.5f,dim);
        toggle(Act::ToggleHud,558,394,o.hud,tr(L"显示帧率"),busy);
        if(state.active){
            auto& r=state.r;
            text(box(22,431,560,43),r.output>0?
             tr(L"实时补帧中      ")+to_wstring(int(r.source+.5))+L"  →  "+to_wstring(int(r.output+.5))+L" FPS":
             tr(L"正在连接窗口…"),14,navy,600,1);
        }else if(state.left){
            text(box(24,431,556,42),tr(L"请在 ")+to_wstring(state.left)+tr(L" 秒内切换到要补帧的窗口"),14,navy,550,1);
        }else if(!state.message.empty() || !state.keyOk)message(433);
        else {
            auto key=hotkey(o);
            const float w=measure(key,12.5f,600)+22;
            const float middle=state.specific?347.5f:308.5f;
            rect(box(middle-w*.5f,439,w,27),8,raised,line);
            text(box(middle-w*.5f,439,w,27),key,12.5f,blue,600,1);
            text(box(26,431,middle-w*.5f-36,42),state.specific?tr(L"将切换到已选窗口，按"):tr(L"切换到游戏后，按"),13,secondary,450,2);
            text(box(middle+w*.5f+10,431,568-middle-w*.5f,42),state.specific?tr(L"可停止"):tr(L"即可开始或停止"),13,secondary,450);
        }
        primary(Act::Go,box(26,478,552,48),state.active?tr(L"停止补帧"):state.left?tr(L"取消倒计时"):
             state.specific?tr(L"开始补帧"):tr(L"开始补帧   ·   ")+to_wstring(o.delay)+tr(L" 秒后"),state.active);
    }

    void settings(){
        auto& o=state.o;
        card(box(26,68,552,386));
        auto row=[&](int i,const wchar_t* caption,const wchar_t* description){
            float y=76+46.f*i;
            constexpr Icon marks[]={Icon::Keys,Icon::Timer,Icon::Chip,Icon::Focus,Icon::Turn,Icon::Queue,Icon::Save,Icon::Tray};
            rowIcon(marks[i],54,y+18.5f);
            text(box(77,y,i==2?126.f:i==0?238.f:320.f,24),caption,14,black,600);
            text(box(77,y+21,i==2?128.f:i==0?238.f:320.f,19),description,12,dim);
            if(i<7)stroke(77,y+43,558,y+43,line,1);
        };
        row(0,tr(L"开始和停止"),state.captureKey?tr(L"按下组合键，Esc 取消"):tr(L"在游戏中按一次开始，再按一次停止"));
        select(Act::Key,box(324,78,234,34),state.captureKey?tr(L"等待按键…"):hotkey(o),false);
        row(1,tr(L"启动倒计时"),tr(L"仅在自动选择前台窗口时使用"));
        select(Act::Delay,box(418,124,140,34),to_wstring(o.delay)+tr(L" 秒"));
        row(2,tr(L"补帧显卡"),tr(L"只用于生成中间帧"));
        auto cardName=!o.adapter?tr(L"自动 · 跟随目标屏幕"):
            state.adapterName.empty()?wstring(tr(L"已选显卡不可用 · 自动回退")):state.adapterName;
        select(Act::Gpu,box(207,170,351,34),cardName);
        row(3,tr(L"运动分析精度"),tr(L"降低可减少显卡负载，保持原画面尺寸"));
        select(Act::Analysis,box(418,216,140,34),o.analysis?to_wstring(o.analysis)+L"%":tr(L"跟随画质"));
        row(4,tr(L"快速转向保护"),tr(L"识别视角旋转，减少背景错位"));
        toggle(Act::Camera,558,279,o.camera,tr(L"快速转向保护"));
        row(5,tr(L"显示队列"),tr(L"优先流畅可缓解帧间抖动，延迟略高"));
        select(Act::Queue,box(418,308,140,34),o.smooth?tr(L"优先流畅"):tr(L"低延迟"));
        row(6,tr(L"记住应用配置"),tr(L"按程序保存显卡、倍数、画质与显示选项"));
        toggle(Act::Profiles,558,371,o.perApp,tr(L"记住应用配置"));
        row(7,tr(L"最小化到托盘"),tr(L"点击托盘图标恢复，右键可以退出"));
        toggle(Act::ToTray,558,417,o.tray,tr(L"最小化到托盘"));
        if(state.message.empty() && state.keyOk){
            text(box(34,457,536,36),tr(L"紧急停止  Ctrl + Shift + End     ·     设置自动保存到此电脑"),12.5f,dim,400,1);
        }else message(455);
        if(state.hasProfile)link(Act::Forget,box(25,492,136,37),tr(L"清除应用配置"));
        link(Act::Reset,box(state.hasProfile?165.f:25.f,492,108,37),tr(L"恢复默认"));
        primary(Act::Back,box(426,488,152,42),tr(L"完成"));
    }
    void report(){
        const auto& r=state.r;
        auto decimal=[](double value){
            wchar_t buf[40]{};
            swprintf_s(buf,L"%.1f",value);
            return wstring(buf);
        };
        illustrated(box(26,68,552,142),17,185);
        outline(box(26.5f,68.5f,551,141),16.5f,outlineBlue);
        text(box(46,83,227,24),tr(L"平均捕获 → 平均提交"),13,secondary,500);
        text(box(275,83,103,24),decimal(r.seconds)+tr(L" 秒"),13,secondary,500,2);
        auto rate=r.seconds>=.5 ? decimal(r.totalFrames/r.seconds)+L"  →  "+decimal(r.presents/r.seconds)+L"  FPS" :
                                   tr(L"会话时间不足");
        text(box(46,107,365,53),rate,29,navy,650);
        text(box(46,154,340,45),tr(L"统计包含静止画面，实际显示受系统合成和刷新率影响。"),12.5f,secondary,400,0,L"Microsoft YaHei UI",true);
        card(box(26,225,552,228));
        wstring mode=r.goal?tr(L"目标 ")+to_wstring(r.goal)+L" FPS":tr(L"固定 ")+to_wstring(r.factor)+tr(L" 倍");
        auto row=[&](int n,const wchar_t* label,const wstring& value){
            float y=232.f+n*35.5f;
            text(box(46,y,167,34),label,13.5f,secondary);
            text(box(224,y,333,34),value,14,black,550,2);
            if(n<5)stroke(46,y+34,558,y+34,line,1);
        };
        row(0,tr(L"补帧方式"),mode+L"     ·     "+(r.quality==Quality::Fast?tr(L"性能"):r.quality==Quality::Fine?tr(L"精细"):r.everReduced?tr(L"自动，曾降低负载"):tr(L"自动")));
        row(1,tr(L"生成 / 提交总数"),to_wstring(r.generated)+L" / "+to_wstring(r.presents)+tr(L" 帧"));
        row(2,tr(L"错过时机 / 队列忙"),to_wstring(r.late)+L" / "+to_wstring(r.skipped)+tr(L" 次"));
        row(3,tr(L"转向补偿 / 切镜保护"),to_wstring(r.cameras)+L" / "+to_wstring(r.cuts)+tr(L" 次"));
        row(4,tr(L"最后的窗口尺寸"),to_wstring(r.size.w)+L" × "+to_wstring(r.size.h)+L"     ·     "+to_wstring(int(r.refresh+.5))+L" Hz");
        row(5,r.adapterFallback?tr(L"实际显卡 · 已自动回退"):tr(L"实际补帧显卡"),r.gpu);
        auto suggestion=r.generated==0?tr(L"画面静止或已接近屏幕刷新率时，补帧会暂停。"):
            (r.late+r.skipped)*12>r.presents?tr(L"漏帧偏多。试试降低倍数或切换到性能模式。"):
            tr(L"统计只保留到下次补帧或关闭程序。");
        text(box(27,476,371,52),suggestion,12.5f,secondary,400,0,L"Microsoft YaHei UI",true);
        primary(Act::Back,box(426,482,152,44),tr(L"返回"));
    }
    void help(){
        card(box(26,68,552,393));
        illustrated(box(27,69,550,62),14,96);
        text(box(47,83,394,35),tr(L"第一次使用实时补帧"),20,black,650);
        auto step=[&](int n,const wchar_t* cap,const wstring& desc){
            float y=136.f+float(n-1)*72.f;
            circle(61,y+14,13,blueSoft);
            text(box(47,y,28,27),to_wstring(n),14,blue,650,1);
            text(box(88,y-1,460,26),cap,15,black,550);
            text(box(88,y+25,465,36),desc,13,secondary,400,0,L"Microsoft YaHei UI",true);
        };
        step(1,tr(L"选择游戏或播放器"),tr(L"使用窗口化或无边框模式。先尝试固定 2 倍，画质选自动。"));
        step(2,tr(L"切回游戏，一键启用"),tr(L"按 ")+hotkey(state.o)+tr(L"。也可以在主页选择窗口后点击开始。"));
        step(3,tr(L"查看左上角帧率"),tr(L"30 → 60 表示每秒捕获 30 帧、提交 60 帧。实际显示受屏幕刷新率限制。"));
        step(4,tr(L"停止并恢复原画面"),tr(L"再按一次快捷键，或切出游戏。紧急停止用 Ctrl + Shift + End。"));
        stroke(47,423,557,423,line,1);
        text(box(47,427,510,25),tr(L"适用 SDR 窗口。补帧会增加延迟，不改变游戏的输入响应速度。"),12.2f,dim);
        text(box(28,480,355,48),wstring(L"WinkNya Live   ")+winknya::feedback::liveVersion+
             L"     ·     Windows x64",13,dim,500,0,L"Segoe UI");
        primary(Act::Back,box(426,482,152,44),tr(L"知道了"));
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
        canvas->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        check_hresult(canvas->CreateSolidColorBrush(D2D1::ColorF(0u),ink.put()));
    }
}
void Painter::draw(HDC dc,RECT client,const Page& state){
    if(width(client)<=0 || height(client)<=0)return;
    init();controls.clear();
    check_hresult(canvas->BindDC(dc,&client));
    canvas->BeginDraw();
    canvas->SetTransform(D2D1::Matrix3x2F::Scale(float(width(client))/panelW,float(height(client))/panelH));
    Tools g{state.dark?night:day,*this,state,canvas.get()};
    canvas->Clear(D2D1::ColorF(g.background));
    g.gradient(box(0,0,panelW,panelH),0,g.background,g.base,true);
    g.head();
    if(state.section==1)g.settings();
    else if(state.section==2)g.help();
    else if(state.section==3)g.report();
    else g.main();
    HRESULT status=canvas->EndDraw();
    if(status==D2DERR_RECREATE_TARGET){portrait={};ink=nullptr;canvas=nullptr;}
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
