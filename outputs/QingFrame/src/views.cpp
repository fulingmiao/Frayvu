#include "ui.hpp"
#include "media.hpp"
#include "../../FrayvuLive/src/feedback.hpp"
namespace qf {
namespace {
constexpr float pad=22, panel=W-pad*2, rowH=48;
constexpr Box scene{22,126,410,136};
constexpr auto center=Align::Center;
constexpr auto right=Align::Right;
const wchar_t* qualityNames[]={L"节省空间",L"均衡",L"精细"};
const wchar_t* corners[]={L"左上",L"右上",L"左下",L"右下"};
const wchar_t* sizes[]={L"小",L"中",L"大"};
const wchar_t* borders[]={L"原画面",L"青山",L"暮光",L"图片背景",L"视频背景",L"墨色"};
wstring preset(int v) {
    switch(v) {case 1280:return L"720p";case 1920:return L"1080p";case 2560:return L"1440p";case 3840:return L"4K";default:return tr(L"原分辨率");}
}
wstring seconds(int s) {return s ? to_wstring(s)+tr(L" 秒") : tr(L"无倒计时");}
wstring deviceName(const vector<Device>& devices,const wstring& id,bool video=false) {
    if (id.empty()) return devices.empty()?tr(L"未检测到设备"):(video?devices[0].name:tr(L"跟随系统默认"));
    for (auto& d:devices) if (d.id==id) return d.name;
    return tr(L"设备已断开");
}
wstring shortPath(const fs::path& dir) {
    auto parent=dir.parent_path().filename().wstring();
    if (parent==L"Videos") parent=tr(L"视频");
    if (parent==L"Desktop") parent=tr(L"桌面");
    if (parent==L"Documents") parent=tr(L"文档");
    if (parent.empty()) return dir.wstring();
    return parent+L"  /  "+dir.filename().wstring();
}
wstring engineStatus(int mode,int frames,int turns) {
    if(mode==0)return tr(L"正在准备引擎…");
    wstring name=mode==2?tr(L"本机 LSFG  ")+to_wstring(frames)+tr(L" 帧"):mode==3?tr(L"已回退到内置引擎"):tr(L"内置 Live 1.1");
    if(turns>0)name+=tr(L"    ·    转向保护  ")+to_wstring(turns)+tr(L" 组");
    return name;
}
wstring mediaInfo(const Clip& c) {
    wstring s=dimsText(c.size);
    if(c.gif)s+=L"   ·   GIF";
    if (!c.png && c.fps>0) s+=L"   ·   "+sourceFpsLabel(c.fps);
    s+=L"   ·   "+fileSizeText(c.file);
    if (!c.still() && c.codec>=0) {
        s+=wstring(L"   ·   ")+codecName(c.codec);
        if(!c.encoder.empty())s+=c.hardware?tr(L" 硬编"):tr(L" 软编");
    }
    return s;
}
}
void App::paint(HDC dc,int w,int h,float forced) {
    hits.clear();moving=false;
    paintTime=forced?0:clockNow();
    canvas.begin(dc,w,h,forced?forced:dpi);
    if(!rates.open || wide(page))switch(page) {
    case Page::Home: home();break;
    case Page::Settings:settings();break;
    case Page::Storage:storagePage();break;
    case Page::Keys:shortcuts();break;
    case Page::Effects:effects();break;
    case Page::Sound:sound();break;
    case Page::Webcam:webcam();break;
    case Page::Windows:sources();break;
    case Page::Library:videos();break;
    case Page::Result:result();break;
    case Page::Trim:trim();break;
    case Page::Convert:convert();break;
    case Page::Engine:engine();break;
    case Page::Encoding:encoding();break;
    case Page::Studio:studio();break;
    case Page::TipImage:pointerPage();break;
    case Page::Decor:if(decor.sizing)canvasSizePage();else if(decor.gallery)galleryPage();else decorPage();break;
    case Page::Gif:gifPage();break;
    case Page::Exporting:progress();break;
    case Page::Countdown:countdown();break;
    case Page::Recording:bar();break;
    case Page::BoardDesk:boardDesk();break;
    case Page::Error:error();break;
    }
    canvas.translate();
    if(reading && page==Page::Home)loadingSheet();
    else if(rates.open)ratePage();else if (!pop.items.empty()) menu();
    if (keyboardNav && focus>=0 && focus<int(hits.size())) {
        const auto ring=hits[focus].bounds.inset(2);
        canvas.stroke(ring,7,ink::onPrimary,3.f);
        canvas.stroke(ring,7,ink::active,1.5f);
    }
    tip();
    canvas.end();
    if(!forced && moving!=motionTimer) {
        if(moving)motionTimer=SetTimer(hwnd,7,16,nullptr)!=0;
        else {KillTimer(hwnd,7);motionTimer=false;}
    }
}
bool App::over(Box b) const {return !keyboardNav && canvas.absolute(b).contains(cursor) && pop.items.empty();}
bool App::link(Box b,wstring hint,Action action) {
    bool hot=over(b);
    hits.push_back({canvas.absolute(b),std::move(hint),std::move(action)});
    return hot;
}
void App::iconButton(Box b,Mark icon,wstring label,Action fn,float size,bool alert) {
    bool hot=link(b,std::move(label),std::move(fn));
    auto& c=canvas;
    if(hot)c.box(b,8,alert?ink::alert:pressed==int(hits.size())-1?ink::selection:ink::hover);
    c.symbol(icon,b.cx()-size*.5f,b.cy()-size*.5f,size,hot?(alert?ink::red:ink::accent):ink::muted);
}
void App::button(Box b,const wstring& label,Action fn,bool primary,Mark icon,bool disabled) {
    bool hot=!disabled && link(b,label,std::move(fn));
    bool down=hot && pressed==int(hits.size())-1;
    if (primary) {
        const float radius=b.h>=44?14.f:11.f;
        if(disabled)canvas.box(b,radius,ink::track);
        else canvas.action(b,radius,hot,down);
    } else {
        const float radius=b.h>=44?14.f:11.f;
        canvas.card(b,radius,disabled?ink::inset:down?ink::hint:hot?ink::hoverSoft:ink::paper);
        if(hot)canvas.stroke(b.inset(.5f),radius-.5f,ink::selection);
    }
    auto tint=disabled?ink::faint:primary?ink::onPrimary:hot?ink::accent:ink::text;
    bool hasIcon=icon!=Mark::More;
    float fs=b.h>=44?15.f:13.5f;
    int weight=primary?650:500;
    float content=std::min(canvas.measure(label,fs,weight),b.w-(hasIcon?36.f:12.f));
    Box word=b.inset(2);
    if (hasIcon) {
        float l=b.cx()-(content+24)*.5f;
        canvas.symbol(icon,l,b.cy()-9,18,tint);
        word={l+24,b.y,content+2,b.h};
    }
    canvas.text(label,word,fs,tint,weight,center);
}
void App::systemButtons(Action close) {
    const float r=frame.w-12;
    bool edit=wide(page);
    float left=r-(edit?105:70);
    canvas.box({left-7,23,1,17},0,ink::border);
    iconButton({left,14,34,35},Mark::Minus,tr(L"最小化"),[this]{ShowWindow(hwnd,SW_MINIMIZE);},18);
    if(edit) {
        bool large=IsZoomed(hwnd)!=FALSE;
        iconButton({r-70,14,34,35},large?Mark::Restore:Mark::Expand,large?tr(L"还原  F11"):tr(L"最大化  F11"),[this]{maximize();},16);
    }
    if(close)iconButton({r-35,14,34,35},Mark::Close,tr(L"取消并返回"),std::move(close),18,true);
    else iconButton({r-35,14,34,35},Mark::Close,tr(L"关闭"),[this]{SendMessageW(hwnd,WM_CLOSE,0,0);},18,true);
}
void App::feedbackLink(Box b) {
    bool hot=link(b,tr(L"打开 GitHub 反馈表单，提交后公开可见"),[this]{
        winknya::feedback::open(hwnd,winknya::feedback::Product::Recorder);
    });
    if(hot)canvas.box(b,10,ink::hover);
    const auto tint=hot?ink::accent:ink::muted;
    const float w=std::min(canvas.measure(tr(L"反馈"),13,550)+2,b.w-46);
    const float x=b.cx()-(w+39)*.5f;
    canvas.symbol(Mark::Feedback,x,b.cy()-9,18,tint);
    canvas.text(tr(L"反馈"),{x+22,b.y,w,b.h},13,tint,550,center);
    canvas.symbol(Mark::Arrow,x+w+25,b.cy()-7,13,tint);
}
void App::header(const wstring& title) {
    auto& c=canvas;
    if (page==Page::Home) {
        c.symbol(Mark::Logo,22,16,31,ink::accent);
        c.text(L"WinkNya",{63,9,98,43},20.5f,ink::title,700);
        Box flow{167,15,100,34};
        bool hot=link(flow,tr(L"选择本地 MP4 和补帧目标"),[this]{auto p=pickVideo(hwnd); if (!p.empty()) {file(p); if (page==Page::Result) smooth();}});
        c.box(flow,11,hot?ink::selection:ink::hint);
        const float tw=std::min(72.f,c.measure(tr(L"补帧"),13.5f,600)+2);
        c.symbol(Mark::Build,flow.cx()-(tw+23)*.5f,23,18,ink::accent);
        c.text(tr(L"补帧"),{flow.cx()+(23-tw)*.5f,15,tw,34},13.5f,ink::accent,600,center);
        iconButton({272,14,36,36},Mark::Library,tr(L"最近文件"),[this]{library();},20);
        iconButton({316,14,36,36},Mark::Settings,tr(L"录制设置和外观"),[this]{enter(Page::Settings);},20);
    } else {
        if (page!=Page::Exporting)
            iconButton({14,14,34,35},Mark::Back,tr(L"返回  Esc"),[this]{back();},21);
        else c.symbol(Mark::Logo,22,17,29,ink::accent);
        c.text(title,{57,11,page==Page::Settings?119.f:245.f,41},17.5f,ink::title,650);
        if(page==Page::Settings) {
            Box locale{181,14,132,35};
            bool hot=link(locale,wstring(tr(L"语言"))+L"  ·  Language",[this,locale]{languageMenu(locale);});
            c.box(locale,10,hot?ink::hover:ink::hint);
            c.symbol(Mark::Globe,189,22,19,ink::accent);
            c.text(i18n::shortName(),{213,14,81,35},13,ink::accent,550,center);
            c.symbol(Mark::Drop,295,24,15,ink::accent);
            Box style{316,14,35,35};
            iconButton(style,opt.appearance==0?Mark::Theme:opt.appearance==1?Mark::Sun:Mark::Moon,
                tr(L"切换浅色、深色或跟随系统"),[this,style]{appearanceMenu(style);});
        }
        if (page==Page::Library || page==Page::Windows)
            iconButton({316,14,35,35},Mark::Refresh,tr(L"刷新列表"),[this]{if(page==Page::Library)library();else listWindows();});
        if (page==Page::Result && onResult)
            iconButton({316,14,35,35},Mark::Library,tr(L"最近文件"),[this]{library();});
    }
    systemButtons();
}
void App::homeScene() {
    auto& c=canvas;
    const bool full=target.mode==Mode::Display,win=target.mode==Mode::Window;
    c.illustration(scene,full?Mark::Display:win?Mark::Window:Mark::Region);
    wstring name=full||win?target.title:tr(L"自定义区域");
    wstring description=full?(target.primary?tr(L"主屏幕"):tr(L"扩展屏幕")):win?tr(L"单个窗口"):tr(L"已框选");
    bool hot=link(scene,win?name:full?tr(L"选择显示器"):tr(L"重新框选录制区域"),[this]{
        if (target.mode==Mode::Display) monitors(scene);
        else if(target.mode==Mode::Window) listWindows(); else launchPicker();
    });
    if (hot) c.stroke(scene.inset(.8f),17.2f,ink::active,1.5f,.85f);
    float size=win?18.f:22.f;
    float nameW=std::min(185.f,c.measure(name,size,650)+3);
    c.text(name,{42,141,nameW,36},size,ink::title,675);
    c.symbol(win?Mark::Next:full?Mark::Drop:Mark::Refresh,48+nameW,150,16,ink::accent);
    c.text(description+L"   ·   "+dimsText(target.size()),{42,174,210,26},13,{0x3c536e,0xcdddf5},500);
    auto hint=opt.reviewFirst()?tr(L"录后选择  ·  保留指针轨迹"):opt.studio?tr(L"精简生成  ·  保留指针轨迹"):
        opt.follow?tr(L"实时放大  ·  直接写入视频"):tr(L"直接录制  ·  不存指针轨迹");
    Box state{40,210,std::min(222.f,c.measure(hint,12.5f,500)+36),32};
    bool overMode=link(state,tr(L"选择录制方式，录后可改放大时间和鼠标图案"),[this,state]{recordingModes(state);});
    c.box(state.offset(0,1.2f),10,ink::shadow,.08f);
    c.box(state,10,{0xffffff,0x25496d},overMode?1.f:.94f);
    c.stroke(state.inset(.5f),9.5f,overMode?ink::active:Color{0xc5defa,0x51749b},1,overMode?.95f:.6f);
    c.text(hint,{50,210,state.w-28,32},12.5f,ink::text,500);
    c.symbol(Mark::Drop,state.right()-22,219,14,ink::accent);
}
void App::home() {
    auto& c=canvas;
    c.gradient(frame,0,{0xffffff,0x182538},{0xf5f9ff,0x101a2b},true);
    header(L"");
    constexpr Mark icons[]={Mark::Display,Mark::Window,Mark::Region,Mark::Board};
    const wchar_t* const modesText[]={tr(L"全屏"),tr(L"窗口"),tr(L"区域"),tr(L"白板")};
    const wchar_t* const help[]={tr(L"录制一块显示器"),tr(L"选择单个窗口"),tr(L"拖动鼠标框选区域"),tr(L"独立白板  ·  导入课件或自由书写")};
    int mode=boardSelected?3:int(target.mode);
    constexpr float step=panel/4;
    c.tabs({pad,64,panel,46},4,slide(0,float(mode)));
    for (int i=0;i<4;i++) {
        Box tab{pad+i*step,65,step,43};
        const bool chosen=mode==i;
        bool hot=link(tab,help[i],[this,i]{
            if(i==3){selectBoard();return;}
            if(boardSelected && target.mode==Mode(i) && validate(target)){
                boardSelected=false;resetHits();redraw();return;
            }
            if (i==1) listWindows();
            else if (i==2) launchPicker();
            else {
                boardSelected=false;
                auto ds=displays();
                if (ds.empty()) fail(tr(L"没有可用显示器。"));
                for(auto& d:ds) if (target.device==d.device) {target=d;return;}
                target=ds.front();
            }
        });
        if(hot && !chosen)c.box(tab.inset(3.5f),11,ink::hoverSoft);
        const Color tint=chosen||hot?ink::accent:ink::muted;
        const float tw=std::min(step-33,c.measure(modesText[i],15,chosen?700:500)+2);
        c.symbol(icons[i],tab.cx()-(tw+24)*.5f,tab.cy()-10,20,tint);
        c.text(modesText[i],{tab.cx()+(24-tw)*.5f,tab.y,tw,tab.h},15,chosen?ink::title:ink::muted,chosen?700:500,center);
    }
    if(boardSelected)boardCard();
    else homeScene();
    const auto& selectedTarget=boardSelected?boardTarget:target;
    constexpr Mark inputIcons[]={Mark::Speaker,Mark::Microphone,Mark::Camera};
    const wchar_t* const inputNames[]={tr(L"系统声音"),tr(L"麦克风"),tr(L"摄像头")};
    bool* flags[]={&opt.loopback,&opt.mic,&opt.camera};
    for(int i=0;i<3;i++) {
        const float x=pad+140.f*i;
        const bool active=*flags[i];
        Box device{x,277,130,82};
        Box top{x,277,130,45},bottom{x,322,130,37};
        bool toggleHot=link(top,wstring(inputNames[i])+L"  ·  "+(active?tr(L"已开启"):tr(L"已关闭"))+L" → "+(active?tr(L"已关闭"):tr(L"已开启")),[this,ptr=flags[i]]{
            *ptr=!*ptr;store();
        });
        bool options=link(bottom,wstring(inputNames[i])+L"  ·  "+tr(L"设置"),[this,i]{lastSelection=i;openDevices(i==2);});
        c.card(device,15,active?Color{0xf0f6ff,0x1d3555}:ink::paper);
        if(active||toggleHot||options)c.stroke(device.inset(.5f),14.5f,toggleHot||options?ink::active:ink::selection,1.1f);
        if(toggleHot)c.box(top.inset(4),11,ink::hover);
        if(options)c.box(bottom.inset(4),9,ink::hover);
        c.symbol(inputIcons[i],x+15,290,22,active?ink::icon:ink::muted);
        c.toggle({x+76,290,39,22},active,toggleHot,slide(1+i,active?1.f:0.f));
        c.text(inputNames[i],{x+16,318,83,36},14,ink::text,active?600:500);
        c.symbol(Mark::Drop,x+99,328,16,options?ink::accent:ink::muted);
    }
    for(float at:{189.f,332.f})c.box({at,388,1,18},.5f,ink::border);
    auto option=[&](Box r,Mark m,const wstring& value,const wstring& hint,Action fn,bool marked=false) {
        bool h=link(r,hint,std::move(fn));
        if(h||marked)c.box(r,12,h?ink::hover:ink::hint);
        float size=13.5f;
        if(c.measure(value,size,500)>r.w-40)size=12.25f;
        auto length=std::min(c.measure(value,size,500),r.w-38);
        float x=std::floor(r.cx()-(length+25)*.5f);
        c.symbol(m,x,r.cy()-9.5f,19,h||marked?ink::accent:ink::muted);
        c.text(value,{x+25,r.y,length+3,r.h},size,ink::text,500);
    };
    const auto rawSize=fit(selectedTarget.size(),opt.maxSide);
    const auto sizeOut=boardSelected || opt.studio?rawSize:opt.backdrop.output(rawSize);
    wstring resolution=to_wstring(sizeOut.w)+L"×"+to_wstring(sizeOut.h);
    if(sizeOut.w==opt.maxSide && sizeOut.h*16==sizeOut.w*9)resolution=preset(opt.maxSide);
    bool smoothNow=(boardSelected || !opt.reviewFirst()) && opt.autoSmooth && higherRate(opt.fps,opt.smoothFps);
    wstring quality=smoothNow?to_wstring(opt.fps)+L" → "+fpsLabel(opt.smoothFps):resolution+L" · "+fpsLabel(opt.fps);
    option({19,379,164,38},Mark::Quality,quality,dimsText(sizeOut)+L"  ·  "+tr(qualityNames[opt.quality])+tr(L"  ·  设置帧率和画质"),[this]{enter(Page::Settings);},smoothNow);
    if(boardSelected) {
        option({194,379,130,38},Mark::Image,tr(L"导入文件"),tr(L"图片、PPT、Word 或 PDF  ·  先看再录"),[this]{importBoard();},true);
    } else option({196,379,126,38},Mark::Layers,tr(L"画面效果"),tr(L"放大、鼠标图案、点击特效和背景"),[this]{enter(Page::Effects);});
    Box timer{341,379,91,38};
    option(timer,Mark::Timer,opt.countdown?seconds(opt.countdown):tr(L"无延时"),tr(L"设置开始倒计时"),[this,timer]{
        menuValue(timer,opt.countdown,{0,3,5,10},{tr(L"无倒计时"),tr(L"3 秒"),tr(L"5 秒"),tr(L"10 秒")});
    });
    Box startBox{22,433,boardSelected?286.f:340.f,58};
    wstring startText=boardSelected?tr(L"录制白板"):tr(L"开始录制");
    bool recordHot=link(startBox,startText+(keys[0]?L"  "+keytext(0):L""),[this]{request(false);});
    bool down=recordHot && pressed==int(hits.size())-1;
    float lift=slide(4,down?-1.f:recordHot?2.f:0.f);
    auto front=startBox.offset(0,-lift);
    c.action(front,18,recordHot,down,true);
    const float startWidth=std::min(front.w-54,c.measure(startText,18,650)+2);
    c.symbol(Mark::Record,front.cx()-(startWidth+34)*.5f,front.cy()-12,24,0xffffff);
    c.text(startText,{front.cx()+(34-startWidth)*.5f,front.y,startWidth,front.h},18,0xffffff,650,center);
    if(boardSelected) {
        Box draft{320,433,112,58};
        bool hot=link(draft,tr(L"打开空白白板先写，可保存图片"),[this]{prepareBoard();});
        c.box(draft,18,hot?ink::selection:ink::hint);
        c.stroke(draft.inset(.5f),17.5f,ink::selection);
        c.symbol(Mark::Pen,331,451,22,ink::accent);
        c.text(tr(L"先写"),{356,433,68,58},16,ink::accent,600,center);
    } else {
        Box shot{374,433,58,58};
        bool shotHot=link(shot,tr(L"保存 PNG 截图")+(keys[3]?L"  "+keytext(3):L""),[this]{request(true);});
        c.box(shot,18,shotHot?ink::selection:ink::hint);
        c.stroke(shot.inset(.5f),17.5f,ink::selection);
        c.symbol(Mark::Screenshot,390,449,26,ink::accent);
    }
    // Reserve the footer for transient feedback, away from the recording
    // button. A registration conflict takes the user directly to its settings.
    if(!toast.empty()) {
        if(toast==shortcutConflict()) {
            float w=std::min(W-48,canvas.measure(toast,13,500)+104);
            Box notice{(W-w)/2,506,w,37};
            bool hot=link(notice,tr(L"修改全局快捷键"),[this]{enter(Page::Keys);});
            c.box(notice,16,hot?ink::selection:ink::hint);
            c.text(toast,{notice.x+16,506,w-87,37},13,ink::text,500);
            c.text(tr(L"修改"),{notice.right()-64,506,36,37},13,ink::accent,600);
            c.symbol(Mark::Next,notice.right()-30,517,15,ink::accent);
        } else c.text(toast,{22,501,W-44,50},13,ink::text,500,center,true);
        return;
    }
    auto path=shortPath(opt.folder);
    float length=std::min(218.f,c.measure(path,13,450)+3.f);
    Box dir{25,507,length+31,35};
    bool dirHot=link(dir,tr(L"打开  ")+opt.folder.wstring(),[this]{openFolder();});
    Color folderTint=dirHot?ink::accent:ink::muted;
    c.symbol(Mark::Folder,dir.x+3,516,17,folderTint);
    c.text(path,{dir.x+26,dir.y,length,dir.h},13,folderTint,450);
    iconButton({dir.right(),507,31,35},Mark::Drop,tr(L"更改保存位置"),[this]{changeFolder();},15);
    feedbackLink({316,507,116,35});
}

void App::group(float y,int n) {
    const float step=page==Page::Settings?58.f:rowH;
    canvas.card({pad,y,panel,n*step});
    const float indent=page==Page::Settings?56.f:16.f;
    for(int i=1;i<n;i++) canvas.box({pad+indent,y+i*step,panel-indent-16,.85f},0,ink::line);
}
void App::row(float y,const wstring& label,const wstring& value,Action act,bool* toggle,bool arrow) {
    row(Mark::More,y,label,value,std::move(act),toggle,arrow);
}
void App::row(Mark icon,float y,const wstring& label,const wstring& value,Action act,bool* toggle,bool arrow) {
    const float step=page==Page::Settings?58.f:rowH;
    Box r{pad+4,y+3,panel-8,step-6};
    bool hot=link(r,value.empty()?label:value,std::move(act));
    if (hot) canvas.box(r,10,ink::hoverSoft);
    const bool marked=icon!=Mark::More;
    if(marked) {
        canvas.box({36,r.cy()-15,30,30},9,hot?ink::hover:ink::hint);
        canvas.symbol(icon,41.5f,r.cy()-9.5f,19,ink::icon);
    }
    const float left=marked?78.f:40.f;
    const float edge=arrow?386.f:412.f;
    float split=std::clamp(left+canvas.measure(label,14,500)+14,190.f,edge-100);
    canvas.text(label,{left,y,(toggle?355.f:split-10)-left,step},14,ink::text,500);
    if (toggle) canvas.toggle({374,r.cy()-11,39,22},*toggle,hot);
    else {
        canvas.text(value,{split,y,edge-split,step},13.5f,hot?ink::accent:ink::muted,450,right);
        if(arrow)canvas.symbol(Mark::Next,397,r.cy()-8,16,ink::faint);
    }
}
void App::settings() {
    header(tr(L"设置"));
    auto& c=canvas;
    const wchar_t* const names[]={tr(L"录制"),tr(L"补帧"),tr(L"通用")};
    constexpr Mark marks[]={Mark::Video,Mark::Build,Mark::Settings};
    float x=slide(5,float(settingsTab));
    c.tabs({pad,64,panel,46},3,x);
    for(int i=0;i<3;i++) {
        Box tab{pad+i*panel/3,65,panel/3,44};
        bool hot=link(tab,wstring(names[i])+L"  ·  "+tr(L"设置"),[this,i]{
            settingsTab=i;resetHits();redraw();
        });
        if(i!=settingsTab && hot)c.box(tab.inset(4),11,ink::hoverSoft);
        const float tw=std::min(tab.w-38,c.measure(names[i],15,i==settingsTab?650:450)+2);
        c.symbol(marks[i],tab.cx()-(tw+25)*.5f,tab.cy()-10,20,i==settingsTab?ink::accent:ink::muted);
        c.text(names[i],{tab.cx()+(25-tw)*.5f,tab.y,tw,tab.h},15,i==settingsTab?ink::title:ink::muted,i==settingsTab?650:450,center);
    }
    if(settingsTab==2){advanced();return;}
    if(settingsTab==1) {
        c.gradient({22,129,410,89},18,ink::hint,Color{0xdcecff,0x18345a});
        c.stroke({22.5f,129.5f,409,88},17.5f,ink::accent,1,.10f);
        for(int i=0;i<3;i++) {
            Box tile{328+i*11.f,149+i*6.f,53,36};
            c.box(tile.offset(0,2),7,ink::shadow,.10f);
            c.box(tile,7,i==2?ink::active:i==1?Color{0x86b9fa,0x407bc4}:Color{0xb9d9ff,0x275286});
            c.stroke(tile.inset(.5f),6.5f,0xffffff,1,.42f);
        }
        c.symbol(Mark::Play,367,169,20,ink::onPrimary);
        c.text(fpsLabel(opt.fps),{40,139,98,42},22,ink::title,650);
        c.symbol(Mark::Next,139,150,20,ink::accent);
        c.text(fpsLabel(opt.smoothFps),{179,139,145,42},23,ink::accent,650);
        c.text(tr(L"录制帧率"),{41,179,96,27},12.5f,ink::muted);
        c.text(tr(L"默认补帧目标"),{180,179,216,27},12.5f,ink::muted);
        group(238,3);
        if(!boardSelected && opt.reviewFirst()) {
            row(Mark::Build,238,tr(L"录完补帧"),tr(L"先选效果再导出"),[this]{
                beginMenu({120,238,294,44},{{tr(L"先选效果，导出时选择帧率"),true},
                    {tr(L"精简生成镜头，按目标自动补帧"),false},{tr(L"直接录制，按目标自动补帧"),false}},[this](int i){
                    if(i){opt.studio=i==1;opt.editCursor=opt.studio;opt.follow=opt.review=false;opt.autoSmooth=true;store();}
                });
            });
        } else row(Mark::Build,238,tr(L"录完自动补帧"),L"",[this]{opt.autoSmooth=!opt.autoSmooth;store();},&opt.autoSmooth);
        wstring targetLabel=fpsLabel(opt.smoothFps);
        if((boardSelected || !opt.reviewFirst()) && opt.autoSmooth && !higherRate(opt.fps,opt.smoothFps))targetLabel+=tr(L"  ·  自动跳过");
        row(Mark::Speed,296,tr(L"补帧目标"),targetLabel,[this]{showRates();});
        row(Mark::Chip,354,tr(L"补帧引擎"),opt.engine?L"LSFG":tr(L"内置 Live 1.1"),[this]{openEngine();});
        c.text(boardSelected?tr(L"白板单独录制，补帧只处理录好的视频。"):
            opt.reviewFirst()?tr(L"录后选择模式下，在编辑器里决定是否补帧。"):tr(L"目标帧率需要高于录制帧率，原视频会保留。"),
            {34,426,386,48},13,ink::muted,450,Align::Left,true);
        return;
    }
    group(129,4);
    row(Mark::Display,129,tr(L"输出分辨率"),preset(opt.maxSide),[this]{menuValue({200,129,212,44},opt.maxSide,{0,1280,1920,2560,3840},
        {tr(L"跟随原画面（最大 4K）"),tr(L"720p  ·  长边 1280"),tr(L"1080p  ·  长边 1920"),tr(L"1440p  ·  长边 2560"),tr(L"4K  ·  长边 3840")});});
    row(Mark::Speed,187,tr(L"录制帧率"),fpsLabel(opt.fps),[this]{menuValue({220,187,190,44},opt.fps,{15,24,30,60},
        {tr(L"15 帧/秒"),tr(L"24 帧/秒"),tr(L"30 帧/秒  ·  推荐"),tr(L"60 帧/秒")});});
    row(Mark::Aperture,245,tr(L"视频画质"),tr(qualityNames[opt.quality]),[this]{menuValue({220,245,190,44},opt.quality,{0,1,2},
        {tr(L"节省空间"),tr(L"均衡"),tr(L"精细")});});
    wstring formats=codecName(opt.recordCodec);
    if(opt.recordCodec!=opt.exportCodec)formats+=wstring(L"  /  ")+codecName(opt.exportCodec);
    row(Mark::Chip,303,tr(L"视频编码"),formats,[this]{openEncoding();});
    group(383,2);
    row(Mark::Timer,383,tr(L"开始倒计时"),seconds(opt.countdown),[this]{menuValue({220,383,190,44},opt.countdown,{0,3,5,10},
        {tr(L"无倒计时"),tr(L"3 秒"),tr(L"5 秒"),tr(L"10 秒")});});
    row(Mark::Clock,441,tr(L"自动停止"),opt.limitMinutes?to_wstring(opt.limitMinutes)+tr(L" 分钟"):tr(L"不限时"),
        [this]{menuValue({220,441,190,44},opt.limitMinutes,{0,1,3,5,10,15,30,45,60,90,120,180},
            {tr(L"不限时"),tr(L"1 分钟"),tr(L"3 分钟"),tr(L"5 分钟"),tr(L"10 分钟"),tr(L"15 分钟"),tr(L"30 分钟"),tr(L"45 分钟"),tr(L"60 分钟"),tr(L"90 分钟"),tr(L"120 分钟"),tr(L"180 分钟")});});
}
void App::openEncoding() {
    engineBack=page;
    for(int i=0;i<3;++i)encoderAvailable[i]=systemEncoder(i);
    enter(Page::Encoding);
}
void App::encoding() {
    auto& c=canvas;
    header(tr(L"视频编码"));
    auto format=[&](float y,bool exporting){
        int selected=exporting?opt.exportCodec:opt.recordCodec;
        const wchar_t* heading=exporting?tr(L"导出副本"):tr(L"录制原片");
        c.card({22,y,410,116},15);
        c.symbol(exporting?Mark::Send:Mark::Video,39,y+12,18,ink::accent);
        c.text(heading,{66,y+7,113,28},14.5f,ink::title,650);
        c.text(exporting?tr(L"补帧与编辑导出"):tr(L"屏幕与白板录制"),{179,y+7,234,28},12,ink::muted,450,right);
        for(int i=0;i<3;i++) {
            const bool on=i==selected;
            Box b{37+129.f*i,y+39,122,36};
            auto name=i==1?L"H.265 / HEVC":codecName(i);
            bool hot=link(b,wstring(heading)+L" · "+name,[this,exporting,i]{
                (exporting?opt.exportCodec:opt.recordCodec)=i;
                store();redraw();
            });
            c.box(b,10,on?ink::active:hot?ink::hover:ink::hoverSoft);
            c.text(name,b,13,on?ink::onPrimary:ink::title,on?650:500,center);
        }
        auto help=selected==0?tr(L"兼容常见播放器，适合分享"):
                  selected==1?tr(L"压缩效率高，播放设备需支持 HEVC"):
                  tr(L"适合压缩存档，软件编码耗时较长");
        c.text(help,{39,y+79,378,29},12.5f,ink::muted);
    };
    format(64,false);format(192,true);
    group(320,2);
    row(320,tr(L"优先硬件编码"),L"",[this]{opt.gpu=!opt.gpu;store();redraw();},&opt.gpu);
    row(368,tr(L"目标码率"),opt.bitrateMbps?to_wstring(opt.bitrateMbps)+L" Mbps":tr(L"自动 · 随画质调整"),[this]{
        vector<int> list{0,2,4,6,8,12,16,24,32,48,64,80,100,120};
        vector<wstring> labels;
        for(int v:list)labels.push_back(v?to_wstring(v)+L" Mbps":tr(L"自动 · 随画质调整"));
        menuValue({170,366,244,46},opt.bitrateMbps,list,labels);
    });
    wstring note;
    bool warn=false;
    if(!opt.gpu) {
        note=tr(L"当前使用软件编码。录制掉帧时可尝试启用硬件编码。");
    }else if(!encoderAvailable[opt.recordCodec] || !encoderAvailable[opt.exportCodec]) {
        int missing=!encoderAvailable[opt.recordCodec]?opt.recordCodec:opt.exportCodec;
        note=wstring(tr(L"将尝试 "))+codecName(missing)+tr(L" 显卡编码。若不支持，改用同格式软件编码。");
        warn=missing==opt.recordCodec;
    }else {
        note=tr(L"已检测到硬件编码器。若启动失败，自动切换到软件编码。");
    }
    c.text(note,{30,421,394,52},12.5f,warn?ink::warn:ink::muted,450,Align::Left,true);
    button({22,483,410,50},tr(L"完成"),[this]{back();},true);
}
void App::engine() {
    header(tr(L"补帧引擎"));
    auto& c=canvas;
    auto choice=[&](float y,bool local,const wstring& label,const wstring& note){
        Box r{22,y,410,76};
        const bool chosen=opt.engine==int(local);
        bool hot=link(r,local?tr(L"检测并使用已安装的 Lossless Scaling"):tr(L"使用内置补帧"),[this,local]{
            if(local) checkEngine(true);
            else {opt.engine=0;store();}
        });
        c.card(r,13,chosen?ink::hint:hot?ink::hoverSoft:ink::paper);
        if(chosen)c.stroke(r.inset(.8f),12,ink::active,1.5f);
        c.ring(50,r.cy(),9,chosen?ink::accent:ink::faint,1.5f);
        if(chosen)c.dot(50,r.cy(),5,ink::accent);
        c.text(label,{74,y+8,341,30},15,ink::title,600);
        Color hint=local&&lookedUp&&!detected.compatible?ink::warn:chosen?ink::accent:ink::muted;
        c.text(note,{74,y+37,342,29},12.5f,hint);
    };
    choice(63,false,tr(L"内置引擎  ·  Live 1.1"),tr(L"保留运动细节和固定界面，支持录后转向预判"));
    wstring status=!lookedUp?tr(L"点击检测已安装的版本"):detected.compatible?
        tr(L"已找到兼容版本  ·  ")+shortPath(detected.file.parent_path()):detected.reason+tr(L"  ·  将使用内置补帧");
    choice(149,true,L"Lossless Scaling  ·  LSFG",status);
    button({22,235,198,39},tr(L"选择安装目录"),[this]{chooseEngineFolder();},false,Mark::Folder);
    button({232,235,200,39},tr(L"自动查找"),[this]{
        auto info=findLocalEngine({});
        if(info.compatible){opt.lsFolder.clear();detected=info;lookedUp=true;store();tell(tr(L"已找到兼容版本，点击 LSFG 即可使用"));}
        else if(opt.lsFolder.empty()){detected=info;lookedUp=true;tell(info.reason);}
        else tell(tr(L"自动查找未成功，已保留原目录"));
    },false,Mark::Refresh);
    group(288,2);
    row(288,tr(L"快速转向保护"),L"",[this]{opt.turnGuard=!opt.turnGuard;store();},&opt.turnGuard);
    row(336,tr(L"LSFG 计算分辨率"),to_wstring(opt.flowScale)+L"%",[this]{
        menuValue({183,336,228,43},opt.flowScale,{50,75,100},
            {tr(L"50%  ·  节省显存"),tr(L"75%  ·  均衡"),tr(L"100%  ·  保留细节")});
    });
    c.text(opt.turnGuard?tr(L"会单独处理识别出的快速转向画面，减少重影和变形。其余画面使用所选引擎。"):
        tr(L"已关闭转向保护。所选引擎处理运动画面，遇到切镜时保留原始帧。"),
        {25,402,404,58},12.5f,ink::muted,400,Align::Left,true);
    button({22,483,410,50},tr(L"完成"),[this]{back();},true);
}
void App::storagePage() {
    auto& c=canvas;
    header(tr(L"保存与分类"));
    group(65,1);
    row(65,tr(L"保存位置"),shortPath(opt.folder),[this]{changeFolder();});
    c.card({22,128,410,146},15);
    c.text(tr(L"目录结构"),{39,137,226,27},14.5f,ink::title,650);
    const wchar_t* const titles[]={tr(L"按内容分类"),tr(L"隐藏内容名"),tr(L"不分目录")};
    for(int i=0;i<3;++i){
        Box b{37+i*129.f,174,122,36};
        bool on=opt.storage==i;
        bool hot=link(b,titles[i],[this,i]{opt.storage=i;resetHits();store();});
        c.box(b,10,on?ink::active:hot?ink::hover:ink::hoverSoft);
        c.text(titles[i],b,13,on?ink::onPrimary:ink::title,on?650:500,center);
    }
    const wchar_t* hint=opt.storage==2?tr(L"直接保存到所选文件夹。\n沿用旧版命名规则，只记录日期和时间。"):
        opt.storage==1?tr(L"按录制方式和日期归档。\n路径中隐藏应用名、窗口标题、课件名和录制主题。"):
        opt.topic.empty()?tr(L"按录制方式、内容和日期归档。\n内容取自应用名、窗口标题或白板课件名。"):
        tr(L"固定主题用于之后的所有录制。\n清空主题即可恢复自动识别。");
    c.text(hint,{39,217,376,49},12.5f,ink::muted,400,Align::Left,true);
    if(!opt.storage) {
        group(288,1);
        row(288,tr(L"录制主题"),opt.topic.empty()?tr(L"自动识别"):opt.topic,[this]{editTopic();});
    } else {
        c.text(tr(L"仅影响新文件。原有录屏仍可在最近文件中打开。"),{31,286,400,51},12.5f,ink::muted);
    }
    auto example=recordingExample(opt);
    c.card({22,350,410,114},15);
    c.text(tr(L"保存示例"),{39,359,213,26},14,ink::title,600);
    c.symbol(Mark::Folder,40,396,16,ink::accent);
    c.text(opt.storage==2?shortPath(opt.folder):example.parent_path().wstring(),{63,389,351,29},13,ink::accent,500);
    c.text(example.filename().wstring(),{39,421,375,28},12.5f,ink::muted);
    button({22,484,162,48},tr(L"打开文件夹"),[this]{openFolder();},false,Mark::Folder);
    button({196,484,236,48},tr(L"完成"),[this]{back();},true);
}
void App::advanced() {
    group(129,3);
    row(Mark::Theme,129,tr(L"界面外观"),opt.appearance==0?tr(L"跟随系统"):opt.appearance==1?tr(L"浅色"):tr(L"深色"),[this]{appearanceMenu({206,132,207,44});});
    row(Mark::Folder,187,tr(L"保存与分类"),opt.storage==2?tr(L"不分目录"):opt.storage==1?tr(L"方式 / 日期"):tr(L"方式 / 内容 / 日期"),
        [this]{enter(Page::Storage);});
    row(Mark::Keyboard,245,tr(L"全局快捷键"),opt.shortcuts?tr(L"已开启"):tr(L"已关闭"),[this]{enter(Page::Keys);});
    group(323,2);
    row(Mark::Device,323,tr(L"普通录制悬浮条"),L"",[this]{opt.toolbar=!opt.toolbar;store();},&opt.toolbar);
    row(Mark::Lock,381,tr(L"锁屏时停止并保存"),L"",[this]{opt.stopOnLock=!opt.stopOnLock;store();},&opt.stopOnLock);
    canvas.symbol(Mark::Logo,37,478,29,ink::accent);
    canvas.text(L"WinkNya",{78,475,82,34},15,ink::title,650);
    canvas.text(wstring(L"v")+winknya::feedback::recorderVersion,{162,475,110,34},13,ink::muted,450);
    feedbackLink({307,475,116,35});
}
void App::shortcuts() {
    header(tr(L"全局快捷键"));
    group(65,1);
    row(65,tr(L"启用全局快捷键"),L"",[this]{opt.shortcuts=!opt.shortcuts;requestKey=-1;keymap();store();},&opt.shortcuts);
    const wchar_t* const labels[]={tr(L"开始录制"),tr(L"暂停 / 继续"),tr(L"放大鼠标位置"),tr(L"保存截图"),tr(L"停止并保存")};
    constexpr ShortcutId order[]={RecordStart,RecordStop,RecordPause,ManualZoom,SaveShot};
    group(130,2);group(242,3);
    int slot=0;
    for(int id:order) {
        const float y=(slot<2?130.f:146.f)+slot*rowH;
        ++slot;
        const auto label=keytext(id);
        bool capturing=requestKey==id,occupied=opt.shortcuts && !keys[id];
        Box area{26,y+3,402,42};
        bool hot=link(area,labels[id]+wstring(L"  ·  ")+label,[this,id]{shortcut(id);});
        if(hot || capturing)canvas.box(area,12,capturing?ink::hint:ink::hoverSoft);
        canvas.text(labels[id],{40,y,126,48},14,ink::text,500);
        wstring title=capturing?tr(L"请按下新快捷键"):label;
        Box cap{173,y+7,240,34};
        float w=std::min(cap.w,canvas.measure(title,13.5f,550)+25.f);
        Box pill{cap.right()-w,cap.y,w,cap.h};
        canvas.box(pill,11,capturing?ink::raised:occupied?ink::peach:ink::hint);
        canvas.text(title,pill,13.5f,ink::text,550,center);
        if(occupied && !capturing)canvas.text(tr(L"已占用"),{153,y,pill.x-163,48},12,ink::warn,500,right);
    }
    wstring note=opt.sharedRecordKey()?tr(L"开始和停止共用一个键，再按一次就能停止。"):tr(L"开始和停止已分开设置。用同一个组合键即可合并。");
    if(requestKey>=0)note=tr(L"按 F1 到 F11，或按住 Ctrl 或 Alt 再按字母、数字。可加 Shift，按 Esc 取消。");
    else note+=tr(L"\n点击上方任意一项，按下新的快捷键。");
    canvas.text(note,{30,398,394,71},13,ink::muted,400,Align::Left,true);
    button({22,484,410,48},tr(L"恢复默认快捷键"),[this]{
        opt.keys=Options{}.keys;requestKey=-1;keymap();store();tell(tr(L"快捷键已重置"));
    });
}
void App::recordingModes(Box b) {
    beginMenu(b,{{tr(L"录后选择  ·  自己决定时间"),opt.reviewFirst()},
        {tr(L"精简生成  ·  录后可改"),opt.studio&&!opt.review},
        {tr(L"直接录制  ·  不存指针轨迹"),!opt.studio&&!opt.follow},
        {tr(L"实时放大  ·  直接录入视频"),opt.follow}},[this](int i){
        opt.studio=i<2;opt.review=i==0;opt.editCursor=opt.studio;opt.follow=i==3;store();
        if(page==Page::Home && opt.studio)tell(i?tr(L"将保存指针轨迹，录后精简生成镜头"):tr(L"将保存指针轨迹，普通点击不会自动放大"));
    });
}
void App::effects() {
    header(tr(L"放大与背景"));
    group(65,4);
    wstring workflow=opt.studio?(opt.review?tr(L"录后选择"):tr(L"精简生成")):opt.follow?tr(L"实时放大"):tr(L"直接录制");
    row(65,tr(L"缩放方式"),workflow,[this]{recordingModes({136,65,277,44});});
    if(opt.separateCursor()){
        auto flip=[this]{opt.cursor=!opt.cursor;store();};
        bool hovering=link({26,116,184,42},tr(L"录后仍可单独开关鼠标图案"),flip);
        hovering=link({362,116,66,42},tr(L"显示鼠标图案"),flip) || hovering;
        canvas.text(tr(L"鼠标图案 · 录后可改"),{40,113,175,48},14,ink::text,500);
        canvas.toggle({374,126,39,22},opt.cursor,hovering);
        Box edit{213,121,142,32};
        bool hot=link(edit,tr(L"为今后的录制设置鼠标图片"),[this]{openPointer();});
        canvas.box(edit,8,hot?ink::hint:ink::inset);
        if(defaultPointer.art){
            auto& im=*defaultPointer.art;
            float ratio=21.f/std::max(im.w,im.h);
            canvas.alphaImage(im,{228,137-im.h*ratio*.5f,im.w*ratio,im.h*ratio});
        } else canvas.symbol(Mark::Image,226,128,18,ink::accent);
        auto actionLabel=defaultPointer.art?tr(L"默认图案"):tr(L"导入图片");
        if(canvas.measure(actionLabel,13,550)>81)actionLabel=defaultPointer.art?tr(L"修改"):tr(L"导入文件");
        canvas.text(actionLabel,{249,121,80,32},13,ink::accent,550,center);
        canvas.symbol(Mark::Next,331,130,14,ink::accent);
    } else row(113,tr(L"显示鼠标指针"),L"",[this]{opt.cursor=!opt.cursor;store();},&opt.cursor);
    row(161,opt.separateCursor()?tr(L"点击特效 · 录后可改"):tr(L"点击涟漪"),L"",[this]{opt.ripple=!opt.ripple;store();},&opt.ripple);
    row(209,tr(L"放大倍数"),to_wstring(opt.zoomPercent)+L"%",[this]{menuValue({222,209,190,44},opt.zoomPercent,
        {125,150,175,200,250,300,400,450},{L"125%",L"150%",L"175%",L"200%",L"250%",L"300%",L"400%",L"450%"});});
    auto& b=opt.backdrop;
    Box bg{22,275,410,97};
    bool hot=link(bg,tr(L"更换壁纸，独立调整视频和背景大小"),[this]{openDecor();});
    canvas.card(bg,14,hot?ink::hoverSoft:ink::paper);
    Box miniature{35,291,111,65};
    canvas.box(miniature,8,0x1a1a1a);
    drawBackdrop(miniature,b,nullptr,{},0);
    canvas.text(tr(L"背景与布局"),{161,287,220,31},15,ink::title,600);
    wstring summary=!b.style?tr(L"原画面 · 可选图片或视频壁纸"):
        decor.broken?tr(L"背景素材缺失 · 重新选择"):
        wstring(tr(borders[b.style]))+tr(L"  ·  视频 ")+to_wstring(b.video)+L"%";
    canvas.text(summary,{161,319,229,33},13,decor.broken?ink::red:ink::muted,450);
    canvas.symbol(Mark::Next,399,313,19,hot?ink::accent:ink::muted);
    button({22,388,167,39},tr(L"导入本地背景"),[this]{openDecor();chooseBackdrop(0);},false,Mark::Image);
    button({199,388,233,39},L"Wallpaper Engine",[this]{openDecor();scanWalls();},false,Mark::Library);
    canvas.text(opt.reviewFirst()?tr(L"原片不带指针、点击和放大。鼠标轨迹保存在工程中，录完可挑选点击、导入图案，再导出视频。"):
        opt.studio?tr(L"普通点击至少间隔 6 秒才自动放大。轨迹保存在工程中，录完可改或关闭效果。"):
        tr(L"点击和指针效果会直接写入视频。")+(keys[2]?L" "+keytext(2)+tr(L" 可手动放大。"):L""),
        {26,434,402,76},12.5f,ink::muted,400,Align::Left,true);
}
void App::sound() {
    header(tr(L"声音设置"));
    group(65,3);
    auto gain=[this](Box r,int& value) {
        menuValue(r,value,{25,50,65,75,85,100,125,150},{L"25%",L"50%",L"65%",L"75%",L"85%",L"100%",L"125%",L"150%"});
    };
    row(65,tr(L"录制系统声音"),L"",[this]{opt.loopback=!opt.loopback;store();},&opt.loopback);
    row(113,tr(L"播放设备"),deviceName(outputs,opt.outputId),[this]{chooseDevice(0,{34,113,381,44});});
    row(161,tr(L"录制音量"),to_wstring(opt.systemLevel)+L"%",[this,gain]{gain({222,161,190,44},opt.systemLevel);});
    group(225,3);
    row(225,tr(L"录制麦克风"),L"",[this]{opt.mic=!opt.mic;store();},&opt.mic);
    row(273,tr(L"输入设备"),deviceName(inputs,opt.micId),[this]{chooseDevice(1,{34,273,381,44});});
    row(321,tr(L"麦克风增益"),to_wstring(opt.micLevel)+L"%",[this,gain]{gain({222,321,190,44},opt.micLevel);});
    canvas.text(tr(L"音量只影响成片。系统声音包含所选播放设备上的所有应用，和麦克风混合为一条立体声音轨。"),
        {26,390,402,71},13,ink::muted,400,Align::Left,true);
    button({22,484,410,48},tr(L"刷新音频设备"),[this]{openDevices(false);tell(tr(L"已刷新设备列表"));},false,Mark::Refresh);
}
void App::webcam() {
    header(tr(L"摄像头画中画"));
    group(65,2);
    row(65,tr(L"开启摄像头"),L"",[this]{opt.camera=!opt.camera;store();},&opt.camera);
    row(113,tr(L"摄像头设备"),deviceName(cams,opt.cameraId,true),[this]{chooseDevice(2,{34,113,381,44});});
    group(175,3);
    row(175,tr(L"画中画位置"),tr(corners[opt.corner]),[this]{menuValue({220,175,190,44},opt.corner,{0,1,2,3},
        {tr(L"左上"),tr(L"右上"),tr(L"左下"),tr(L"右下")});});
    row(223,tr(L"画面大小"),tr(sizes[opt.cameraSize]),[this]{menuValue({220,223,190,44},opt.cameraSize,{0,1,2},{tr(L"小"),tr(L"中"),tr(L"大")});});
    row(271,tr(L"水平镜像"),L"",[this]{opt.mirror=!opt.mirror;store();},&opt.mirror);
    Box art{24,342,182,118};
    canvas.landscape(art);
    float radius=10.f+opt.cameraSize*3.f;
    float x=(opt.corner&1)?art.right()-radius-8:art.x+radius+8;
    float y=(opt.corner&2)?art.bottom()-radius-8:art.y+radius+8;
    canvas.dot(x,y,radius+1.5f,ink::onPrimary); canvas.dot(x,y,radius,ink::primary);
    canvas.symbol(Mark::Camera,x-radius*.55f,y-radius*.55f,radius*1.1f,ink::onPrimary);
    canvas.text(tr(L"位置示意"),{226,342,183,36},14,ink::title,600);
    canvas.text(tr(L"只有开始录制才会启用相机。圆形画面将直接叠加到成片中。"),
        {226,374,183,88},13,ink::muted,400,Align::Left,true);
}

void App::sources() {
    header(tr(L"选择录制窗口"));
    canvas.text(tr(L"仅捕获选中的窗口。最小化时自动暂停。"),{25,60,404,34},13,ink::muted);
    maximum=std::max(0,int(choices.size())-6);
    scroll=std::clamp(scroll,0,maximum);
    int count=std::min(6,int(choices.size())-scroll);
    if (!count) {
        canvas.symbol(Mark::Window,205,189,44,ink::active);
        canvas.text(tr(L"暂时没有可选择的窗口"),{24,242,406,44},16,ink::title,600,center);
        button({123,302,208,44},tr(L"重新查找"),[this]{listWindows();},false,Mark::Refresh);
        return;
    }
    for (int i=0;i<count;i++) {
        auto t=choices[scroll+i];
        Box b{22,103+i*64.f,410,57};
        bool mini=IsIconic(t.window);
        bool h=link(b,t.title,[this,t]{chooseWindow(t);});
        canvas.card(b,10,h?ink::hoverSoft:ink::paper);
        canvas.symbol(Mark::Window,39,b.y+18.5f,20,h?ink::accent:ink::muted);
        canvas.text(t.title,{72,b.y,315,b.h},13.5f,mini?ink::muted:ink::title,500);
        canvas.symbol(Mark::Next,398,b.y+21.5f,15,ink::faint);
    }
    canvas.text(to_wstring(scroll+1)+L" – "+to_wstring(scroll+count)+L"  /  "+to_wstring(choices.size())+tr(L" 个窗口"),
        {26,489,220,40},12.5f,ink::muted);
    if (scroll) iconButton({348,490,36,36},Mark::Up,tr(L"上一页"),[this]{wheel(6);});
    if (scroll<maximum) iconButton({395,490,36,36},Mark::Down,tr(L"下一页"),[this]{wheel(-6);});
}
void App::videos() {
    auto& c=canvas;
    header(tr(L"最近文件"));
    bool h=link({22,59,410,33},opt.folder.wstring(),[this]{openFolder();});
    c.symbol(Mark::Folder,24,67,18,h?ink::accent:ink::muted);
    c.text(shortPath(opt.folder),{50,59,354,33},13,h?ink::accent:ink::muted);
    c.symbol(Mark::Arrow,411,69,14,ink::muted);
    const wchar_t* const tabs[]{tr(L"全部"),tr(L"视频"),tr(L"工程"),tr(L"截图"),L"GIF"};
    c.tabs({22,98,410,40},5,float(filter));
    for(int i=0;i<5;++i){
        Box tab{22+82.f*i,99,82,38};
        bool on=filter==i;
        bool hot=link(tab,i==2?tr(L"有配套工程的原片"):tabs[i],[this,i]{filterLibrary(i);});
        if(!on&&hot)c.box(tab.inset(3),10,ink::hover);
        c.text(tabs[i],tab,13.5f,on||hot?ink::accent:ink::muted,on?600:450,center);
    }
    int rows=int(visibleFiles.size());
    maximum=std::max(0,rows-5);
    scroll=std::clamp(scroll,0,maximum);
    int count=std::min(5,rows-scroll);
    if(!count) {
        c.landscape({91,196,272,90});
        c.text(!filter?tr(L"还没有录制内容"):wstring(tr(L"暂无"))+L"  ·  "+tabs[filter],{26,302,402,39},16,ink::title,650,center);
        c.text(filter==2?tr(L"开启「录后选择」，保存的录屏工程会显示在这里。"):
            tr(L"可以拖入 MP4 或 .mp4.qfz 工程，也可以打开本地文件。"),
            {22,344,410,46},13,ink::muted,400,center,true);
    }
    for(int i=0;i<count;i++) {
        auto index=visibleFiles[scroll+i];
        const auto& path=history[index];
        int kind=fileKinds[index];
        bool project=kind==2,still=kind>=3;
        Box b{22,146+i*66.f,410,60};
        bool hot=link(b,path.filename().wstring(),[this,path,openProject=filter==2]{file(openProject?focusPath(path):path,true);});
        c.card(b,12,hot?ink::hoverSoft:ink::paper);
        c.box({36,b.y+11,38,38},10,still?ink::peach:ink::hint);
        c.symbol(still?Mark::Image:project?Mark::Layers:Mark::Video,45,b.y+20,20,still?ink::warn:ink::accent);
        auto label=recordingLabel(path);
        c.text(label.title,{87,b.y+4,project?237.f:300.f,28},13.5f,ink::text,550);
        wstring type=kind==4?L"GIF":still?L"PNG":project?tr(L"MP4  ·  含工程"):L"MP4";
        wstring details=label.when.empty()?type:label.when+L"  ·  "+(still?type:L"MP4");
        c.text(details+L"  ·  "+fileSizeText(path),{87,b.y+29,project?239.f:306.f,25},12,ink::muted);
        if(project) {
            Box jump{332,b.y+14,86,32};
            bool open=link(jump,tr(L"打开配套的镜头工程"),[this,path]{file(focusPath(path),true);});
            c.box(jump,9,open?ink::selection:ink::hint);
            c.text(tr(L"编辑工程"),jump,13,ink::accent,550,center);
        } else c.symbol(Mark::Next,398,b.y+22,16,ink::faint);
    }
    button({22,490,155,44},tr(L"打开本地文件"),[this]{auto p=pickVideo(hwnd);if(!p.empty())file(p,true);},false,Mark::Folder);
    if(rows>0)c.text(rows>5?to_wstring(scroll+1)+L" – "+to_wstring(scroll+count)+L"  /  "+to_wstring(rows):to_wstring(rows)+tr(L" 个文件"),
        {184,491,rows>5?147.f:243.f,42},13,ink::muted,450,right);
    if(rows>5){
        iconButton({346,494,38,36},Mark::Up,tr(L"上一页"),[this]{wheel(5);});
        iconButton({394,494,38,36},Mark::Down,tr(L"下一页"),[this]{wheel(-5);});
    }
}
void App::result() {
    auto& c=canvas;
    wstring title=clip.gif?tr(L"GIF 动图已保存"):clip.png?tr(L"截图已保存"):clip.interpolation?
        to_wstring(int(std::lround(clip.fps)))+tr(L" 帧副本已保存"):clip.edited?tr(L"镜头副本已保存"):tr(L"视频已保存");
    header(onResult?title:tr(L"文件预览"));
    Box b{22,65,410,231};
    bool h=link(b,clip.gif?tr(L"查看动图"):clip.png?tr(L"查看截图"):tr(L"播放视频"),[this]{reveal(clip.file,false);});
    c.box(b,13,0x191919);
    if (preview) c.image(preview,b,13);
    if (!clip.still()) {
        c.dot(b.cx(),b.cy(),25,0x0e0e0e,h?.86f:.64f);
        c.ring(b.cx(),b.cy(),24.5f,0xffffff,1.0f,.72f);
        c.symbol(Mark::Play,b.cx()-11,b.cy()-12,24,0xffffff);
        c.box({342,258,79,28},6,0x060606,.73f);
        c.text(timeText(clip.duration,true),{342,258,79,28},12,0xffffff,500,center);
    }
    if (h) c.stroke(b.inset(.5f),13,ink::active,1);
    auto label=recordingLabel(clip.file);
    c.text(label.when.empty()?clip.file.filename().wstring():label.title+L"  ·  "+label.when,
        {24,310,360,30},14,ink::title,600);
    iconButton({395,308,36,33},Mark::Folder,tr(L"打开所在位置"),[this]{reveal(clip.file,true);},18);
    c.text(mediaInfo(clip),{24,341,400,23},12.5f,ink::muted);
    if (!clip.warning.empty()) {
        c.text(clip.warning,{24,369,408,25},12.5f,ink::warn);
        link({23,368,408,26},clip.warning,[this]{MessageBoxW(hwnd,clip.warning.c_str(),tr(L"录制提示"),MB_OK|MB_ICONINFORMATION);});
    } else if(clip.hasProject) {
        c.text(tr(L"这是原片，未应用放大和遮挡。请从镜头编辑导出后分享。"),{24,369,408,25},12.5f,ink::warn);
        link({24,369,408,25},tr(L"打开镜头编辑"),[this]{setupStudio();});
    } else {
        wstring text=clip.interpolation?engineStatus(clip.interpolation,clip.localFrames,clip.turnPairs):shortPath(clip.file.parent_path());
        c.text(text,{24,369,408,25},12.5f,ink::muted);
        link({24,369,408,25},clip.file.parent_path().wstring(),[this]{reveal(clip.file,true);});
    }
    auto copy=[this]{
        if(clip.hasProject) {
            bool warn=true;
            try {
                Project saved;
                warn=!loadProject(clip,saved) || !saved.edits.covers.empty();
            } catch(...) {}
            if(warn && MessageBoxW(hwnd,tr(L"原片没有遮挡，可能含有隐私内容。仍要复制原片吗？\n如需遮挡，请先在镜头编辑中导出副本。"),
                    tr(L"复制未遮挡的原片"),MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)!=IDYES)return;
        }
        tell(copyFile(hwnd,clip.file)?tr(L"文件已复制，可直接粘贴"):tr(L"剪贴板正忙，请重试"));
    };
    if (!clip.still()) {
        button({22,418,128,46},clip.hasProject?tr(L"复制原片"):tr(L"复制文件"),copy,false,Mark::Copy);
        button({160,418,110,46},tr(L"剪辑"),[this]{edit();},false,Mark::Edit);
        if (!clip.original.empty())
            button({280,418,152,46},tr(L"播放原片"),[this]{reveal(clip.original,false);},false,Mark::Play);
        else if (!targetFrames())
            button({280,418,152,46},tr(L"打开位置"),[this]{reveal(clip.file,true);},false,Mark::Folder);
        else button({280,418,152,46},tr(L"视频补帧"),[this]{smooth();},true,Mark::Video);
    } else {
        button({22,418,200,46},tr(L"复制文件"),copy,false,Mark::Copy);
        button({232,418,200,46},tr(L"打开位置"),[this]{reveal(clip.file,true);},false,Mark::Folder);
    }
    if(!clip.still()) {
        button({22,482,201,51},clip.edited?tr(L"调整原片镜头"):clip.hasProject?tr(L"打开镜头编辑"):tr(L"放大与遮挡"),[this]{
            if(clip.edited && !clip.original.empty())file(clip.original);
            setupStudio();
        },false,Mark::Focus);
    }
    button(clip.still()?Box{22,482,410,51}:Box{233,482,199,51},tr(L"返回录屏"),[this]{enter(Page::Home);},true);
}
void App::trim() {
    auto& c=canvas;
    header(clip.hasProject?tr(L"裁剪原片与镜头轨道"):tr(L"裁剪时长"));
    Box box{22,65,410,224};
    canvas.box(box,13,0x202020);
    if (preview) canvas.image(preview,box,13);
    c.box({332,251,87,27},6,0x0b0b0b,.75f);
    c.text(timeText(previewTime,true),{332,251,87,27},12.5f,0xffffff,500,center);
    c.text(clip.hasProject?tr(L"原片剪辑未应用遮挡"):tr(L"拖动两端保留片段"),{25,296,200,35},13,clip.hasProject?ink::warn:ink::muted);
    c.text(tr(L"已选  ")+timeText(end-begin,true),{225,296,204,35},13,ink::accent,600,right);
    Box track{34,339,386,29};
    c.box(track,5,ink::track);
    float left=track.x+track.w*float(begin)/clip.duration;
    float finish=track.x+track.w*float(end)/clip.duration;
    c.box({left,track.y,finish-left,track.h},3,Color{0xb2b2b2,0x717171});
    for(int i=1;i<40;i++) {
        float x=track.x+i*track.w/40;
        c.box({x,track.cy()-4,1,8},0,0x262626,.30f);
    }
    for (float x:{left,finish}) {
        c.box({x-9,track.y-5,18,track.h+10},6,ink::accent);
        c.box({x-2.3f,track.y+7,1.25f,15},0,ink::onPrimary);
        c.box({x+1.2f,track.y+7,1.25f,15},0,ink::onPrimary);
    }
    link(trimRange,tr(L"拖动裁剪范围"),[]{});
    auto adjust=[&](float x,bool isEnd) {
        Box bounds{x,385,198,38};
        c.card(bounds,9);
        auto shift=[this,isEnd](Tick delta) {
            if (isEnd) end=std::clamp(end+delta,begin+200*ms,clip.duration);
            else begin=std::clamp<Tick>(begin+delta,0,end-200*ms);
            loadFrame(isEnd?end:begin);
        };
        iconButton({x+3,388,32,32},Mark::Minus,tr(L"减少 0.1 秒"),[shift]{shift(-100*ms);},16);
        c.text((isEnd?wstring(tr(L"终点 ")):wstring(tr(L"起点 ")))+timeText(isEnd?end:begin,true),
            {x+32,385,134,38},12.5f,ink::text,500,center);
        iconButton({x+163,388,32,32},Mark::Plus,tr(L"增加 0.1 秒"),[shift]{shift(100*ms);},16);
    };
    adjust(22,false);adjust(234,true);
    Box format{22,430,181,44};
    if(link(format,tr(L"更改剪辑编码"),[this]{openEncoding();}))c.box(format,10,ink::hint);
    c.text(wstring(tr(L"编码    "))+codecName(opt.exportCodec),{31,434,140,38},13,ink::accent,550);
    c.symbol(Mark::Next,167,445,16,ink::accent);
    if (clip.hasAudio) {
        c.text(tr(L"移除声音"),{256,434,115,38},13,ink::text,450,right);
        bool h=link({233,430,199,44},tr(L"静音导出"),[this]{muting=!muting;});
        c.toggle({390,442,39,22},muting,h);
    } else c.text(tr(L"原片没有音轨"),{211,434,212,38},12.5f,ink::muted,450,right);
    button({22,484,229,48},clip.hasProject?tr(L"原片和工程另存"):tr(L"另存剪辑副本"),[this]{process(false);},true);
    button({262,484,170,48},tr(L"导出 GIF"),[this]{gifStart();},false,Mark::Image);
}
void App::gifStart() {
    gifBack=page;
    if(gifBack==Page::Trim && clip.hasProject && !prepareProject())
        fail(tr(L"未找到可用的镜头文件。请重新打开原片，检查遮挡设置后再导出。"));
    if(gifBack==Page::Studio) {
        stopPlay();
        if(desk.mark){tell(tr(L"请先完成框选或按 Esc 取消"));return;}
        begin=0;end=clip.duration;
    }
    enter(Page::Gif);
    loadFrame(begin);
}
void App::gifPage() {
    header(tr(L"导出 GIF 动图"));
    auto& c=canvas;
    Box surface{22,62,410,160};
    c.box(surface,11,0x171717);
    bool withEdits=gifBack==Page::Studio || clip.hasProject;
    auto fx=withEdits?viewAt(desk.data,previewTime):FocusFrame{};
    if(preview){
        Box img=drawBackdrop(surface,fx.backdrop,&preview,fx.view,previewTime);
        c.clip(img);
        c.cursorArt(img,fx);
        for(unsigned i=0;i<fx.count;i++){
            auto [l,t,r,b]=fx.areas[i];float w=img.w/fx.view.span,h=img.h/fx.view.span;
            c.box({img.x+w*(l-fx.view.originX),img.y+h*(t-fx.view.originY),(r-l)*w,(b-t)*h},0,0x091318);
        }
        c.unclip();
    }
    c.text(tr(L"拖动两端选择范围"),{24,222,200,35},13,ink::text,500);
    c.text(timeText(begin,true)+L"  –  "+timeText(end,true),{206,222,224,35},12.5f,ink::accent,550,right);
    Box track{34,263,386,26};
    float from=track.x+track.w*float(begin)/clip.duration;
    float to=track.x+track.w*float(end)/clip.duration;
    c.box(track,5,ink::border);c.box({from,263,to-from,26},4,Color{0xb2b2b2,0x717171});
    for(float x:{from,to}) {
        c.box({x-8,259,16,34},5,ink::accent);c.box({x-1,270,2,12},1,ink::onPrimary);
    }
    link(gifRange,tr(L"拖动两端调整导出范围"),[]{});
    group(306,3);
    row(306,tr(L"画面尺寸"),dimsText(fit(fx.backdrop.output(clip.size),gifSettings.maxSide,false)),[this]{
        menuValue({200,306,216,44},gifSettings.maxSide,{480,720,960,1280,1920},
            {tr(L"长边 480 像素"),tr(L"长边 720 像素"),tr(L"长边 960 像素"),tr(L"长边 1280 像素"),tr(L"长边 1920 像素")});
    });
    row(354,tr(L"动图帧率"),to_wstring(gifSettings.fps)+tr(L" 帧/秒"),[this]{
        menuValue({200,354,216,44},gifSettings.fps,{10,12,15,20,25,30},{tr(L"10 帧/秒"),tr(L"12 帧/秒"),tr(L"15 帧/秒"),tr(L"20 帧/秒"),tr(L"25 帧/秒"),tr(L"30 帧/秒")});
    });
    row(402,tr(L"循环播放"),L"",[this]{gifSettings.loop=!gifSettings.loop;},&gifSettings.loop);
    c.text(tr(L"所选 ")+timeText(end-begin,true)+(withEdits?tr(L"  ·  应用镜头与遮挡，GIF 无声音。"):tr(L"  ·  GIF 无声音，建议截取短片段。")),{24,451,408,36},12.5f,ink::muted);
    button({22,488,410,46},tr(L"另存为 GIF"),[this]{
        if(gifBack==Page::Studio || clip.hasProject)renderStudio(false);
        else newExport(false,false);
    },true,Mark::Image);
}
void App::ratePage() {
    hits.clear();
    auto& c=canvas;
    float x=(frame.w-414)*.5f,y=(frame.h-494)*.5f;
    auto title=rates.defaults?tr(L"默认补帧目标"):tr(L"补帧目标");
    auto cancel=[this]{closeRates(false);};
    if(wide(page)) {
        Box sheet{x,y,414,494};
        c.box(frame,0,0x000000,c.dark?.64f:.32f);
        for(int i=1;i<=4;++i)c.box(sheet.inset(float(-i*2)).offset(0,4),18,0x000000,.034f);
        c.card(sheet,17);
        c.translate(x,y);
        c.symbol(Mark::Build,20,21,23,ink::accent);
        c.text(title,{52,12,263,40},17.5f,ink::title,650);
        iconButton({362,14,34,34},Mark::Close,tr(L"取消  Esc"),cancel,19,true);
    } else {
        iconButton({14,14,34,35},Mark::Back,tr(L"取消  Esc"),cancel,21);
        c.text(title,{57,11,252,41},17.5f,ink::title,650);
        systemButtons(cancel);
        c.card({pad,65,panel,468},15);
        c.translate(x,y);
    }
    auto fps=rates.number();
    const auto source=rates.defaults?double(opt.fps):clip.fps;
    bool valid=higherRate(rates.defaults?0:source,fps);
    c.text(rates.defaults?tr(L"录制帧率"):tr(L"原始帧率"),{21,60,130,24},13,ink::muted,450);
    c.text(source>0?sourceFpsLabel(source):tr(L"跟随原片"),{21,85,150,42},17,ink::title,600);
    c.line({148,106},{177,106},ink::active,1.8f);
    c.poly({{170,99},{177,106},{170,113}},ink::active,false,1.8f);
    c.text(tr(L"目标帧率"),{196,60,130,24},13,ink::muted,450);
    if(valid && source>0 && fps>source) {
        double multiplier=fps/source;
        wchar_t ratio[32]{};
        if(abs(multiplier-std::round(multiplier))<.005)swprintf_s(ratio,L"× %.0f",multiplier);
        else swprintf_s(ratio,L"× %.2f",multiplier);
        c.text(ratio,{306,60,87,24},13,ink::accent,600,right);
    }
    Box input{196,85,198,42};
    c.box(input,10,ink::inset);
    c.stroke(input,10,valid?ink::active:ink::red,1.4f);
    iconButton({198,88,34,36},Mark::Minus,tr(L"降低一帧"),[this]{shiftRate(-1);},17);
    Box field{233,88,125,36};
    link(field,tr(L"直接输入数字，方向键微调"),[this]{rates.overwrite=true;focus=-1;});
    c.text(rates.value+(rates.overwrite?L"":L"|"),{233,88,62,36},18,valid?ink::accent:ink::red,650,center);
    c.text(tr(L"帧/秒"),{301,88,51,36},13,ink::text,500);
    iconButton({358,88,34,36},Mark::Plus,tr(L"增加一帧"),[this]{shiftRate(1);},17);
    c.text(tr(L"常用帧率"),{21,142,123,25},13,ink::text,550);
    c.text(tr(L"也可输入 24 至 240 的整数"),{154,142,239,25},12.5f,ink::muted,450,right);
    for(int i=0;i<int(framePresets.size());++i){
        int n=framePresets[i];
        Box cell{20+95.5f*(i%4),173.f+42*(i/4),87.5f,35};
        bool enabled=rates.defaults||higherRate(source,n),selected=enabled&&n==fps;
        bool hot=enabled&&link(cell,fpsLabel(n),[this,n]{rates.value=to_wstring(n);rates.overwrite=true;keyboardNav=false;focus=-1;});
        c.box(cell,9,selected?ink::hint:hot?ink::hover:ink::inset);
        if(selected||hot)c.stroke(cell.inset(.6f),8,selected?ink::active:ink::selection,1.3f);
        c.text(to_wstring(n),cell,14.5f,!enabled?ink::faint:selected||hot?ink::accent:ink::text,selected?650:500,center);
        if(selected)c.symbol(Mark::Check,cell.right()-18,cell.y+11,13,ink::accent);
    }
    wstring hint;
    if(fps<minOutputFps || fps>maxOutputFps)hint=tr(L"请输入 24 到 240 之间的整数。");
    else if(!valid)hint=tr(L"请选择高于原片的帧率。灰色选项不可用。");
    else if(rates.defaults&&!higherRate(source,fps))hint=tr(L"录制帧率已达到目标，自动补帧会跳过这次录制。");
    else if(!rates.defaults&&clip.duration>0) {
        hint=tr(L"播放速度不变，时长约 ")+timeText(clip.duration,true)+L"  ";
        if(fps>=120)hint+=tr(L"请确认设备支持高帧率。");
    }
    else if(fps>=120)hint=tr(L"高帧率导出更慢，请确认编码器和播放器支持该帧率。");
    else hint=tr(L"只在录完后补帧，录制帧率保持不变。");
    c.text(hint,{21,343,372,39},12.5f,valid?ink::muted:ink::red,450,Align::Left,true);
    if(rates.defaults) {
        c.text(tr(L"此设置用于以后录制及导入的视频。"),{21,384,371,33},13,ink::text,500);
    } else {
        bool hot=link({20,383,374,36},tr(L"同时设为以后录制和导入视频的默认值"),[this]{rates.remember=!rates.remember;});
        c.text(tr(L"同时设为默认帧率"),{21,383,310,36},13.5f,ink::text,500);
        c.toggle({354,390,39,22},rates.remember,hot);
    }
    button({20,432,135,43},tr(L"取消"),[this]{closeRates(false);});
    button({166,432,228,43},valid?tr(L"设为 ")+fpsLabel(fps):tr(L"确认帧率"),[this]{closeRates(true);},true,Mark::Check,!valid);
    c.translate();
}
void App::convert() {
    auto& c=canvas;
    header(tr(L"视频补帧"));
    Box b{22,65,410,157};
    c.box(b,13,0x161616);
    if(preview)c.image(preview,b,13);
    c.text(clip.file.filename().wstring(),{25,225,402,32},13,ink::muted);
    c.card({22,265,410,82});
    auto source=clip.fps>0?sourceFpsLabel(clip.fps):tr(L"原视频");
    c.text(source,{27,275,151,35},18,ink::text,650,center);
    c.text(tr(L"原始帧率"),{27,308,151,28},12.5f,ink::muted,450,center);
    c.line({188,306},{217,306},ink::active,1.8f);
    c.poly({{210,299},{217,306},{210,313}},ink::active,false,1.8f);
    const int targetRate=targetFrames();
    Box selectRate{236,272,188,68};
    bool hot=link(selectRate,tr(L"更改目标帧率（24–240 帧/秒）"),[this]{showRates();});
    c.box(selectRate,11,hot?ink::selection:ink::hint);
    c.text(fpsLabel(targetRate),{241,275,159,35},18,ink::accent,650,center);
    c.text(tr(L"选择目标帧率"),{241,308,159,28},12.5f,ink::accent,500,center);
    c.symbol(Mark::Drop,393,297,18,ink::accent);
    group(354,2);
    row(354,tr(L"补帧引擎"),wstring(opt.engine?tr(L"本机 LSFG"):tr(L"内置 Live 1.1"))+(opt.turnGuard?tr(L"  ·  转向保护"):L""),[this]{openEngine();});
    auto mbps=videoBudget(clip.size,targetRate,std::max(1,opt.quality),opt.exportCodec,opt.bitrateMbps)/100000.;
    row(402,tr(L"导出编码"),wstring(codecName(opt.exportCodec))+L"  ·  "+to_wstring(int(mbps+.5)/10)+L"."+
        to_wstring(int(mbps+.5)%10)+L" Mbps",[this]{openEncoding();});
    Box folder{23,450,407,32};
    if(link(folder,opt.folder.wstring(),[this]{changeFolder();}))c.box(folder,9,ink::hint);
    c.symbol(Mark::Folder,26,457,18,ink::accent);
    c.text(shortPath(opt.folder),{52,450,295,32},13,ink::accent);
    c.text(tr(L"更改位置"),{345,450,80,32},13,ink::accent,500,right);
    button({22,485,410,50},tr(L"补到 ")+to_wstring(targetRate)+tr(L" 帧并另存"),[this]{process(true);},true,Mark::Build);
}
void App::progress() {
    bool canceling=job && job->cancel;
    bool paused=exportSmooth && job && job->paused && !canceling;
    wstring title=canceling?tr(L"正在取消"):paused?tr(L"导出已暂停"):exportGif?tr(L"正在导出 GIF"):interpolating?
        tr(L"正在补帧"):exportStudio?tr(L"正在导出镜头"):tr(L"正在导出剪辑");
    if(interpolating && !canceling)title+=L"  ·  "+fpsLabel(exportFps);
    header(title);
    auto& c=canvas;
    int percent=job?std::clamp(job->progress.load(),0,100):0;
    c.card({22,67,410,362},16);
    c.text(clip.file.filename().wstring(),{42,78,370,36},14,ink::text,500,center);
    const auto tint=canceling?ink::muted:paused?ink::warn:ink::active;
    c.dot(227,194,58,paused?ink::peach:ink::hoverSoft,.5f);
    c.ring(227,194,65,ink::track,9);
    c.arc(227,194,65,percent*.01f,tint,9);
    if(percent>0 && percent<100) {
        const float phi=.062831853f*percent;
        const float x=227+65*std::sin(phi), y=194-65*std::cos(phi);
        c.dot(x,y,6,tint);
        c.dot(x,y,2.7f,ink::paper);
    }
    c.text(to_wstring(percent)+L"%",{154,158,146,52},31,ink::title,650,center);
    c.text(canceling?tr(L"正在取消"):paused?tr(L"已暂停"):percent>=99?tr(L"正在收尾"):tr(L"已完成"),{164,206,126,26},
        12.5f,paused?ink::warn:ink::muted,500,center);
    const Tick runtime=std::max<Tick>(0,(pauseStarted?pauseStarted:clockNow())-startExport);
    const Tick at=job?job->rendered.load():0;
    const Tick length=exportGif?end-begin:clip.duration;
    wstring estimate=tr(L"计算中");
    if(canceling)estimate=L"—";
    else if(percent>=99)estimate=tr(L"即将完成");
    else if(exportSmooth && runtime>=2*sec && at>0 && at<length) {
        double remaining=double(runtime)*(length-at)/at;
        if(remaining<72.*3600.*sec)estimate=timeText(Tick(remaining)+sec-1);
    } else if(!exportSmooth)estimate=L"—";
    auto duration=[&](float x,const wstring& title,const wstring& value) {
        c.text(title,{x,275,182,24},12.5f,ink::muted,450,center);
        c.text(value,{x,299,182,29},16,ink::title,600,center);
    };
    duration(41,tr(L"已用时间"),timeText(runtime));
    duration(231,tr(L"预计剩余"),estimate);
    c.box({227,282,1,40},0,ink::border);
    c.box({42,340,370,1},0,ink::line);
    wstring note=canceling?tr(L"正在清理临时文件…"):paused?tr(L"进度已保留，点击继续即可恢复。"):
        percent>=99?tr(L"正在完成导出…"):exportGif?tr(L"正在写入 GIF 动图…"):interpolating&&job?tr(L"已生成 ")+to_wstring(job->inserted.load())+tr(L" 个中间帧"):exportStudio?tr(L"正在应用镜头与遮挡…"):tr(L"剪辑将另存为新文件。");
    c.text(note,{32,interpolating?349.f:365.f,390,32},13.5f,ink::text,500,center);
    if(interpolating && job)c.text(engineStatus(job->activeEngine,job->localFrames,job->turns),{30,380,394,33},13,ink::accent,550,center);
    c.text(tr(L"可最小化窗口，导出会保留原片。"),{22,432,410,43},13,ink::muted,400,center);
    button({22,481,exportSmooth?198.f:410.f,50},canceling?tr(L"正在取消…"):tr(L"取消导出"),[this]{job->cancel=true;},false,Mark::More,canceling);
    if(exportSmooth)
        button({234,481,198,50},paused?tr(L"继续导出"):tr(L"暂停导出"),[this]{pauseExport();},true,paused?Mark::Play:Mark::Pause,
               canceling || (!paused && percent>=99));
}
void App::error() {
    header(tr(L"操作未完成"));
    feedbackLink({268,14,85,35});
    canvas.card({22,79,410,326});
    canvas.symbol(Mark::Info,205,115,44,0xd47a4b);
    canvas.text(failure,{44,169,366,204},14,ink::text,450,center,true);
    button({22,441,410,43},tr(L"更改保存位置"),[this]{changeFolder();});
    button({22,495,410,43},tr(L"返回"),[this]{back();},true);
}

void App::countdown() {
    canvas.box(frame,0,ink::paper);
    canvas.dot(40,frame.cy(),21,ink::alert);
    canvas.text(to_wstring(counter),{19,0,42,frame.h},24,ink::red,700,center);
    canvas.text(inBoard()?tr(L"即将录制白板"):tr(L"即将开始录制"),{75,12,158,30},15,ink::title,650);
    canvas.text(fromDesk?tr(L"Esc 返回板书"):tr(L"按 Esc 取消"),{75,39,148,25},12,ink::muted);
    iconButton({frame.w-47,frame.cy()-16,33,33},Mark::Close,tr(L"取消"),[this]{stop();},17,true);
}
void App::bar() {
    auto& c=canvas;
    c.box(frame,0,ink::paper);
    c.symbol(Mark::Grip,6,17,20,ink::faint);
    bool paused=control.pause || control.hiddenTarget;
    bool ready=control.ready && !control.saving && !control.finish;
    const Color status=paused?Color{0xc86b13,0xffb771}:ready?ink::red:ink::faint;
    c.dot(38,27,9,status,.12f);
    c.dot(38,27,4.8f,status);
    wstring label=control.finish||control.saving?tr(L"正在保存"):!control.ready?(shooting?tr(L"截图中"):tr(L"准备中")):
        control.hiddenTarget?tr(L"窗口最小化"):control.pause?tr(L"已暂停"):timeText(control.elapsed);
    const bool compact=!inBoard() && !sketch.editing;
    const float pauseX=compact?frame.w-122:209;
    const float meter=compact?138.f:146.f;
    if (opt.loopback || opt.mic) {
        float peak=paused?0.f:control.level.load();
        for (int i=0;i<5;i++) {
            float ht=5.f+i*3.f;
            c.box({meter+i*4.5f,27-ht*.5f,2.6f,ht},1.3f,peak>.011f+i*.145f?ink::active:ink::border);
        }
    }
    if (opt.mic) iconButton({pauseX-36,10,31,34},control.micMuted?Mark::MicOff:Mark::Microphone,
        control.micMuted?tr(L"恢复麦克风"):tr(L"麦克风静音"),[this]{control.micMuted=!control.micMuted;},18);
    if (ready) iconButton({pauseX,10,33,34},control.pause?Mark::Play:Mark::Pause,control.pause?tr(L"继续录制"):tr(L"暂停录制"),[this]{hotkey(1);},19);
    const Box halt{compact?frame.w-82:254,9,36,36};
    bool hotStop=link(halt,tr(L"停止并保存"),[this]{stop();});
    int stopIndex=int(hits.size())-1;
    bool heldStop=hotStop && pressed==stopIndex;
    c.action(halt,11,hotStop,heldStop,true);
    c.symbol(Mark::Stop,halt.cx()-10.5f,halt.cy()-10.5f,21,0xffffff);
    // Keep the stop button icon-only. Use the timer's secondary line for
    // delayed hints without changing the width or opening another window.
    bool hint=ready && !sketch.open() &&
        ((hotStop && bubble && hover==stopIndex) || (keyboardNav && focus==stopIndex));
    if(ready && (paused || hint)) {
        c.text(timeText(control.elapsed),{52,3,86,24},14,ink::title,650);
        c.text(hint?hits[stopIndex].hint:label,{52,26,86,23},12,hint?ink::muted:ink::warn,550);
    } else c.text(label,{52,7,86,40},ready?16:13.5f,ink::title,650);
    if(compact)iconButton({frame.w-39,10,31,34},Mark::Minus,tr(L"隐藏到托盘"),[this]{hideBar();},17);
    else {
        c.box({312,15,1,24},.5f,ink::border);
        boardTools(ready);
    }
    if(toastEnd>clockNow() && !toast.empty()) {
        auto note=Box{8,4,pauseX-14,46};
        c.box(note,7,ink::peach);
        c.text(toast,note.inset(4),11.5f,ink::warn,550,Align::Left,true);
    }
}
void App::boardTools(bool ready) {
    auto& c=canvas;
    auto action=[&](Box b,Mark mark,const wchar_t* title,const wchar_t* hint,bool on,Action fn) {
        bool hoverHere=ready && link(b,hint,std::move(fn));
        c.box(b,9,on?ink::hint:hoverHere?ink::hover:ink::inset);
        auto tint=!ready?ink::faint:on||hoverHere?ink::accent:ink::text;
        float offset=std::max(3.f,(b.w-23.f-c.measure(title,13,600))*.5f);
        c.symbol(mark,b.x+offset,b.y+9,18,tint);
        c.text(title,{b.x+offset+23,b.y,b.w-offset-24,b.h},13,tint,600);
    };
    if(control.board==BoardSession::WhiteOnly) {
        c.symbol(Mark::Board,345,16,22,ink::accent);
        c.text(tr(L"仅录白板"),{377,8,94,38},14,ink::accent,650);
    } else if(!inBoard()) {
        action({335,9,136,36},Mark::Cursor,tr(L"完成标注"),tr(L"恢复鼠标操作  Esc"),true,[this]{sketchMode(false);});
    } else if(sketch.white) {
        action({335,9,136,36},Mark::Display,tr(L"切到屏幕"),tr(L"接下来将录制所选显示器  W"),false,
            [this]{sketchMode(true,false);});
    } else {
        action({334,9,67,36},sketch.editing?Mark::Cursor:Mark::Pen,
            sketch.editing?tr(L"鼠标"):tr(L"画笔"),sketch.editing?tr(L"恢复鼠标操作  Esc"):tr(L"在屏幕上标注"),
            sketch.editing,[this]{sketchMode(!sketch.editing);});
        action({407,9,67,36},Mark::Board,tr(L"白板"),tr(L"返回白板  W"),true,[this]{sketchMode(true,true);});
    }
    if(sketch.editing) {
        iconButton({477,10,31,34},sketch.folded?Mark::Down:Mark::Up,
            sketch.folded?tr(L"展开工具  H"):tr(L"收起工具并保留画布  H"),[this]{hideBar();},17);
    } else iconButton({477,10,31,34},Mark::Minus,tr(L"隐藏到托盘"),[this]{hideBar();},17);
    if(sketch.open())sketchBar();
}
void App::sketchBar() {
    auto& c=canvas;
    c.line({14,54},{500,54},ink::line);
    c.line({322,66},{322,99},ink::line);
    constexpr Mark icons[]{Mark::Pen,Mark::Marker,Mark::Arrow,Mark::RectTool,Mark::OvalTool,Mark::Erase,
                           Mark::Undo,Mark::Redo,Mark::Trash};
    const wchar_t* const labels[]{tr(L"画笔"),tr(L"荧光笔"),tr(L"箭头"),tr(L"矩形"),tr(L"椭圆"),tr(L"橡皮"),tr(L"撤销"),tr(L"重做"),tr(L"清空")};
    const wchar_t* const hints[]{tr(L"画笔  P   ·   按住 Shift 画直线"),tr(L"荧光笔  M   ·   按住 Shift 画直线"),
        tr(L"箭头  A   ·   Shift 对齐方向"),tr(L"矩形  R   ·   按住 Shift 画正方形"),tr(L"椭圆  O   ·   按住 Shift 画圆"),
        tr(L"橡皮  E   ·   拖动擦除经过的位置"),tr(L"撤销上一笔  Ctrl + Z  或右键"),tr(L"重做  Ctrl + Y"),tr(L"清空当前画布  Delete   ·   可撤销")};
    const bool ready=control.ready && !control.saving && !control.finish;
    bool useToolKeys=false,useEditKeys=false;
    for(int i=0;i<9;++i)
        if(c.measure(labels[i],11.5f,650)>46)(i<6?useToolKeys:useEditKeys)=true;
    for(int i=0;i<9;++i) {
        Box b{i<6?11+i*51.f:332+(i-6)*57.f,60,48,46};
        bool enabled=ready && (i<6 || (i==6?sketch.canUndo():i==7?sketch.canRedo():sketch.hasInk()));
        bool selected=i<6 && int(sketch.tool)==i;
        bool hot=enabled && link(b,hints[i],[this,i]{
            if(i<6)sketch.tool=Nib(i);
            else if(i==8)sketch.clear();
            else sketch.undo(i==7);
        });
        if(selected || hot)c.box(b,9,selected?ink::hint:i==8?ink::alert:ink::hover);
        Color color=!enabled?ink::faint:selected?ink::accent:hot && i==8?ink::red:ink::text;
        c.symbol(icons[i],b.cx()-9.5f,b.y+4,19,color);
        constexpr const wchar_t* keysOnBar[]{L"P",L"M",L"A",L"R",L"O",L"E",L"Ctrl+Z",L"Ctrl+Y",L"Del"};
        auto caption=(i<6?useToolKeys:useEditKeys)?keysOnBar[i]:labels[i];
        c.text(caption,{b.x,b.y+23,b.w,21},11.5f,color,selected?650:500,center);
    }
    const wchar_t* const names[]{tr(L"红色"),tr(L"橙色"),tr(L"黄色"),tr(L"绿色"),tr(L"蓝色"),tr(L"紫色"),tr(L"墨色"),tr(L"白色")};
    bool erase=sketch.tool==Nib::Eraser;
    for(int i=0;i<8;++i) {
        Box b{14+i*38.f,111,34,33};
        const bool enabled=ready && (!sketch.white || i!=7);
        bool hot=enabled && link(b,names[i],[this,i]{
            if(sketch.tool==Nib::Eraser)sketch.tool=Nib::Pen;
            sketch.setColor(i);
        });
        bool selected=!erase && i==sketch.color();
        if(selected || hot)c.ring(b.cx(),b.cy(),13,selected?ink::title:ink::faint,selected?1.6f:1.f);
        c.dot(b.cx(),b.cy(),9.7f,swatches[i],enabled?1.f:.4f);
        if(i==6 || i==7)c.ring(b.cx(),b.cy(),9.5f,ink::muted,.85f,.7f);
        if(!enabled && i==7)c.line({b.cx()-7,b.cy()+7},{b.cx()+7,b.cy()-7},ink::faint);
    }
    c.box({332,111,169,33},9,ink::inset);
    const wchar_t* const weights[]{tr(L"细"),tr(L"中"),tr(L"粗")};
    bool compact=std::any_of(std::begin(weights),std::end(weights),[&](auto v){return c.measure(v,12,650)>22;});
    for(int i=0;i<3;++i) {
        Box b{335+i*55.f,114,53,27};
        bool hot=ready && link(b,wstring(erase?tr(L"橡皮尺寸 · "):tr(L"笔触 · "))+weights[i],[this,i]{sketch.weight=i;});
        bool selected=sketch.weight==i;
        if(selected || hot)c.box(b,7,selected?ink::raised:ink::hover);
        if(selected)c.stroke(b,7,ink::selection);
        auto tint=selected?ink::accent:ink::muted;
        c.dot(compact?b.cx():b.x+15,b.cy(),2.f+1.65f*i,tint);
        if(!compact)c.text(weights[i],{b.x+25,b.y,22,b.h},12,tint,selected?650:500,center);
    }
    if(sheetVisible() || page==Page::BoardDesk){materialStrip();return;}
    c.box({0,150,frame.w,32},0,ink::inset);
    c.dot(19,166,3.1f,ink::active);
    auto targetName=sketch.white?tr(L"白板"):tr(L"屏幕");
    const auto titleWidth=std::min(c.measure(targetName,12,600)+2,72.f);
    c.text(targetName,{28,150,titleWidth,32},12,ink::accent,600);
    wstring prompt=hints[int(sketch.tool)];
    if(hover>=0 && hover<int(hits.size()) && !keyboardNav)prompt=hits[hover].hint;
    auto shortcuts=page==Page::BoardDesk?tr(L"Ctrl+S 保存    H 收起"):canSwitch()?
        (sketch.white?tr(L"W 切屏    H 收起"):tr(L"W 白板    Esc 鼠标")):
        sketch.white?tr(L"H 收起工具"):tr(L"Esc 完成标注");
    const auto keysWidth=std::min(c.measure(shortcuts,11.5f,500)+2,168.f);
    c.text(prompt,{40+titleWidth,150,447-titleWidth-keysWidth,32},11.5f,ink::muted,400,Align::Left,true);
    c.text(shortcuts,{497-keysWidth,150,keysWidth,32},11.5f,ink::muted,500,right);
}
void App::menu() {
    auto& c=canvas;
    hits.clear();
    int n=int(pop.items.size()), visible=std::min(n,pop.capacity);
    float pitch=pop.capacity>9?35.f:40.f;
    float width=std::max(196.f,pop.anchor.w);
    for(auto& i:pop.items) width=std::max(width,c.measure(i.label,13.5f,450)+61);
    width=std::min(width,frame.w-32);
    const float height=visible*pitch+12;
    float startY=pop.anchor.bottom()+2;
    if (startY+height>frame.h-12) startY=pop.anchor.y-height-2;
    startY=std::clamp(startY,12.f,frame.h-12-height);
    Box area{std::clamp(pop.anchor.right()-width,16.f,frame.w-width-16),startY,width,height};
    c.box({0,0,frame.w,frame.h},0,0x000000,.10f);
    for (int i=4;i>0;i--) c.box(area.offset(0,2).inset(float(-i*2)),14,0x000000,.028f);
    c.card(area,13);
    for (int k=0;k<visible;k++) {
        int index=pop.first+k;
        auto& ch=pop.items[index];
        Box b{area.x+6,area.y+6+pitch*k,area.w-12,pitch};
        link(b,ch.label,[this,index]{select(index);});
        if (b.contains(cursor) || (keyboardNav&&index==pop.active)) c.box(b,8,ink::hint);
        if (ch.selected) c.symbol(Mark::Check,b.x+9,b.cy()-9,18,ink::accent);
        c.text(ch.label,{b.x+35,b.y,b.w-44,b.h},13.5f,ch.selected?ink::accent:ink::text,ch.selected?600:450);
    }
    if (visible<n) {
        float rail=area.h-23;
        c.box({area.right()-5,area.y+11+rail*pop.first/n,2,rail*visible/n},1,0xa5a5a5);
    }
}
void App::tip() {
    if (toastEnd>clockNow() && !toast.empty() && page!=Page::Home && page!=Page::Countdown && page!=Page::Recording && page!=Page::BoardDesk) {
        float natural=canvas.measure(toast,13,500)+36;
        float w=std::min(frame.w-36,natural);
        float h=w<natural?58.f:39.f;
        float y=page==Page::Result?282.f-h:frame.h-71-h;
        Box r{(frame.w-w)*.5f,y,w,h};
        canvas.box(r,10,0x151515,.96f);
        canvas.text(toast,r.inset(7),13,0xffffff,500,center,true);
    } else if (bubble && !rates.open && hover>=0 && hover<int(hits.size()) && !keyboardNav && page!=Page::Recording && page!=Page::BoardDesk && page!=Page::Countdown) {
        auto& i=hits[hover];
        if (i.hint.empty()) return;
        float w=std::min(frame.w-20,canvas.measure(i.hint,12,450)+23);
        float x=std::clamp(cursor.x-w*.5f,10.f,frame.w-w-10);
        float y=cursor.y>65?cursor.y-43:cursor.y+25;
        canvas.box({x,y,w,30},6,0x171717,.96f);
        canvas.text(i.hint,{x+4,y,w-8,30},12,0xffffff,450,center);
    }
}
} // namespace qf
