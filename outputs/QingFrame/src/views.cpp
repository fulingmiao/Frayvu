#include "ui.hpp"
namespace qf {
namespace {
constexpr float pad=22, panel=W-pad*2, rowH=48;
constexpr Box modes{22,63,410,45}, scene{22,120,410,116};
constexpr auto center=Align::Center;
constexpr auto right=Align::Right;
const wchar_t* qualityNames[]={L"节省空间",L"均衡",L"精细"};
const wchar_t* corners[]={L"左上",L"右上",L"左下",L"右下"};
const wchar_t* sizes[]={L"小",L"中",L"大"};
const wchar_t* borders[]={L"原画面",L"青山",L"暮光"};
wstring preset(int v) {
    switch(v) {case 1280:return L"720p";case 1920:return L"1080p";case 2560:return L"1440p";case 3840:return L"4K";default:return L"原分辨率";}
}
wstring seconds(int s) {return s ? to_wstring(s)+L" 秒" : L"无倒计时";}
wstring deviceName(const vector<Device>& devices,const wstring& id,bool video=false) {
    if (id.empty()) return devices.empty()?L"未检测到设备":(video?devices[0].name:L"跟随系统默认");
    for (auto& d:devices) if (d.id==id) return d.name;
    return L"设备已断开";
}
wstring shortPath(const fs::path& dir) {
    auto parent=dir.parent_path().filename().wstring();
    if (parent==L"Videos") parent=L"视频";
    if (parent==L"Desktop") parent=L"桌面";
    if (parent==L"Documents") parent=L"文档";
    if (parent.empty()) return dir.wstring();
    return parent+L"  /  "+dir.filename().wstring();
}
wstring mediaInfo(const Clip& c) {
    wstring s=dimsText(c.size);
    if (!c.png && c.fps>0) s+=L"   ·   "+to_wstring(int(std::lround(c.fps)))+L" 帧/秒";
    s+=L"   ·   "+fileSizeText(c.file);
    if (c.hardware) s+=L"   ·   硬件编码";
    return s;
}
}
void App::paint(HDC dc,int w,int h,float forced) {
    hits.clear();
    canvas.begin(dc,w,h,forced?forced:dpi);
    switch(page) {
    case Page::Home: home();break;
    case Page::Settings:settings();break;
    case Page::More:advanced();break;
    case Page::Keys:shortcuts();break;
    case Page::Effects:effects();break;
    case Page::Sound:sound();break;
    case Page::Webcam:webcam();break;
    case Page::Windows:sources();break;
    case Page::Library:videos();break;
    case Page::Result:result();break;
    case Page::Trim:trim();break;
    case Page::Convert:convert();break;
    case Page::Exporting:progress();break;
    case Page::Countdown:countdown();break;
    case Page::Recording:bar();break;
    case Page::Error:error();break;
    }
    if (!pop.items.empty()) menu();
    if (keyboardNav && focus>=0 && focus<int(hits.size()))
        canvas.stroke(hits[focus].bounds.inset(2),7,ink::green,1.6f);
    tip();
    canvas.end();
}
bool App::over(Box b) const {return !keyboardNav && b.contains(cursor) && pop.items.empty();}
bool App::link(Box b,wstring hint,Action action) {
    bool hot=over(b);
    hits.push_back({b,std::move(hint),std::move(action)});
    return hot;
}
void App::iconButton(Box b,Mark icon,wstring label,Action fn,float size,bool alert) {
    bool hot=link(b,std::move(label),std::move(fn));
    if (hot) canvas.box(b,8,alert?0xffe4e2:0xe7eeec);
    canvas.symbol(icon,b.cx()-size*.5f,b.cy()-size*.5f,size,hot?(alert?0xe43932:ink::accent):ink::muted);
}
void App::button(Box b,const wstring& label,Action fn,bool primary,Mark icon,bool disabled) {
    bool hot=!disabled && link(b,label,std::move(fn));
    if (primary) canvas.box(b,11,disabled?0xc3cfce:(hot?0x006d60:ink::accent));
    else canvas.card(b,11,hot?0xedf6f3:ink::paper);
    Color tint=primary?0xffffff:disabled?ink::faint:hot?ink::accent:ink::text;
    bool hasIcon=icon!=Mark::More;
    float fs=b.h>43?15.f:13.5f;
    float content=canvas.measure(label,fs,primary?600:500);
    Box word=b;
    if (hasIcon) {
        float l=b.cx()-(content+24)*.5f;
        canvas.symbol(icon,l,b.cy()-8.8f,17.6f,tint);
        word.x+=12;
    }
    canvas.text(label,word,fs,tint,primary?600:500,center);
}
void App::header(const wstring& title) {
    auto& c=canvas;
    bool isHome=page==Page::Home;
    if (isHome) {
        c.symbol(Mark::Logo,22,17,27,ink::accent);
        c.text(L"轻帧录屏",{58,11,115,38},17,ink::title,700);
        Box flow{185,13,80,34};
        bool hot=link(flow,L"选择本地 MP4，补到 60 帧",[this]{auto p=pickVideo(hwnd); if (!p.empty()) {file(p); if (page==Page::Result) smooth();}});
        c.box(flow,9,hot?0xd3eee6:ink::hint);
        c.stroke({198,24,12,9},2.1f,ink::green,1.35f);
        c.box({201.5f,27.5f,13,9.5f},2,hot?0xd3eee6:ink::hint);
        c.stroke({201.5f,27.5f,13,9.5f},2,ink::accent,1.35f);
        c.poly({{206,29.8f},{206,34.7f},{210.2f,32.3f}},ink::accent,true);
        c.text(L"补帧",{222,13,39,34},13.5f,ink::accent,600);
        iconButton({272,13,34,34},Mark::Library,L"最近文件",[this]{library();});
        iconButton({311,13,34,34},Mark::Settings,L"录制设置",[this]{enter(Page::Settings);});
    } else {
        if (page!=Page::Exporting)
            iconButton({14,13,34,34},Mark::Back,L"返回  Esc",[this]{back();},20);
        else c.symbol(Mark::Logo,22,17,27,ink::accent);
        c.text(title,{56,10,238,40},17,ink::title,650);
        if (page==Page::Library || page==Page::Windows)
            iconButton({311,13,34,34},Mark::Refresh,L"刷新列表",[this]{if(page==Page::Library)library();else listWindows();});
        if (page==Page::Result && onResult)
            iconButton({311,13,34,34},Mark::Library,L"最近文件",[this]{library();});
    }
    c.box({356,22,1,16},0,0xd7e1df);
    iconButton({364,13,36,34},Mark::Minus,L"最小化",[this]{ShowWindow(hwnd,SW_MINIMIZE);},18);
    iconButton({403,13,36,34},Mark::Close,L"关闭",[this]{SendMessageW(hwnd,WM_CLOSE,0,0);},18,true);
}
void App::home() {
    auto& c=canvas;
    header(L"");
    c.box(modes,12,0xe9eeee);
    constexpr Mark icons[]={Mark::Display,Mark::Window,Mark::Region};
    constexpr const wchar_t* modesText[]={L"全屏",L"窗口",L"区域"};
    for (int i=0;i<3;i++) {
        Box tab{modes.x+4+i*134.f,modes.y+4,134,37};
        bool chosen=target.mode==Mode(i);
        bool hot=link(tab,i==0?L"录制一块显示器":i==1?L"选择单个窗口":L"拖动鼠标框选区域",[this,i]{
            if (i==1) listWindows();
            else if (i==2) launchPicker();
            else {
                auto ds=displays();
                if (ds.empty()) fail(L"没有可用显示器。");
                for(auto& d:ds) if (target.device==d.device) {target=d;return;}
                target=ds.front();
            }
        });
        if (chosen) {
            c.box(tab.offset(0,1.5f),9,0x36584e,.07f);
            c.box(tab,9,ink::paper);
            c.stroke(tab.inset(.45f),9,0x8cb9ac,.7f,.38f);
        } else if (hot) c.box(tab,9,0xf1f6f4);
        Color tint=chosen||hot?ink::accent:ink::muted;
        c.symbol(icons[i],tab.cx()-29,tab.cy()-9.5f,19,tint);
        c.text(modesText[i],{tab.cx()-1,tab.y,49,tab.h},14.5f,tint,chosen?650:500);
    }
    c.landscape(scene);
    const bool full=target.mode==Mode::Display,win=target.mode==Mode::Window;
    wstring name=full||win?target.title:L"自定义区域";
    wstring description=full?(target.primary?L"主屏幕":L"扩展屏幕"):win?L"单个窗口":L"已框选";
    bool hot=link(scene,win?name:full?L"选择显示器":L"重新框选录制区域",[this]{
        if (target.mode==Mode::Display) monitors(scene);
        else if(target.mode==Mode::Window) listWindows(); else launchPicker();
    });
    if (hot) c.stroke(scene.inset(.8f),14,0x32a590,1.3f,.76f);
    float size=win?17.5f:20;
    float nameW=std::min(185.f,c.measure(name,size,650)+3);
    c.text(name,{44,144,nameW,36},size,0x113f3b,650);
    c.symbol(win?Mark::Next:full?Mark::Drop:Mark::Refresh,51+nameW,155,15,ink::accent);
    c.text(description+L"   ·   "+dimsText(target.size()),{44,181,210,27},13,0x43736c,450);
    constexpr Mark inputIcons[]={Mark::Speaker,Mark::Microphone,Mark::Camera};
    constexpr const wchar_t* inputNames[]={L"系统声音",L"麦克风",L"摄像头"};
    bool* flags[]={&opt.loopback,&opt.mic,&opt.camera};
    c.card({22,250,410,90});
    for(int i=0;i<3;i++) {
        if (i) c.box({22+136.66f*i,267,.9f,56},0,ink::border);
        const float l=22+136.66f*i;
        bool active=*flags[i];
        Box top{l+6,254,124,44}, bottom{l+6,299,124,36};
        bool toggleHot=link(top,(active?wstring(L"关闭"):wstring(L"打开"))+inputNames[i],[this,ptr=flags[i]]{
            *ptr=!*ptr;store();
        });
        c.symbol(inputIcons[i],l+18,266,21,active?ink::accent:ink::muted);
        c.toggle({l+81,266,37,21},active,toggleHot);
        auto options=link(bottom,wstring(inputNames[i])+L"设置",[this,i]{lastSelection=i;openDevices(i==2);});
        if (options) c.box(bottom.inset(1),8,0xf0f6f4);
        c.text(inputNames[i],{l+18,297,88,33},14,options?ink::accent:ink::text,500);
        c.symbol(Mark::Drop,l+103,307,14,options?ink::accent:ink::muted);
    }
    auto option=[&](Box r,Mark m,wstring label,Action fn,bool marked=false) {
        bool h=link(r,label,std::move(fn));
        auto tint=h||marked?ink::accent:ink::text;
        if (h) c.box(r,8,ink::hover);
        float len=c.measure(label,13,500), px=r.cx()-(len+43)*.5f;
        c.symbol(m,px,r.cy()-8.5f,17,tint);
        c.text(label,{px+23,r.y,len+3,r.h},13,tint,500);
        c.symbol(Mark::Drop,px+len+29,r.cy()-6.5f,13,tint);
    };
    const auto sizeOut=fit(target.size(),opt.maxSide);
    wstring resolution=to_wstring(sizeOut.w)+L"×"+to_wstring(sizeOut.h);
    if (sizeOut.w==opt.maxSide && sizeOut.h*16==sizeOut.w*9) resolution=preset(opt.maxSide);
    const auto quality=opt.autoSmooth && opt.fps<60 ? to_wstring(opt.fps)+L" → 60 帧":resolution+L" · "+to_wstring(opt.fps)+L" 帧";
    option({18,351,165,36},Mark::Quality,quality,[this]{enter(Page::Settings);},opt.autoSmooth && opt.fps<60);
    c.box({186,362,1,14},0,0xd6e0df);
    option({191,351,124,36},Mark::Cursor,L"演示效果",[this]{enter(Page::Effects);},opt.follow||opt.frameStyle);
    c.box({319,362,1,14},0,0xd6e0df);
    Box timer{323,351,113,36};
    option(timer,Mark::Timer,opt.countdown?seconds(opt.countdown):L"无延时",[this,timer]{
        menuValue(timer,opt.countdown,{0,3,5,10},{L"无倒计时",L"3 秒",L"5 秒",L"10 秒"});
    });
    Box startBox{22,400,341,58};
    bool recordHot=link(startBox,L"开始录制",[this]{request(false);});
    bool down=recordHot && pressed>=0;
    if (!down) c.box(startBox.offset(0,3),14,0xf44335,.10f);
    c.gradient(startBox,14,recordHot?0xf2443a:0xfc6051,recordHot?0xd83935:0xef4840);
    wstring shortcut=keys[0]?keytext(0):L"";
    float labelX=startBox.cx()-(shortcut.empty()?52.f:109.f);
    c.symbol(Mark::Record,labelX,417,24,ink::paper);
    c.text(L"开始录制",{labelX+34,400,91,58},17.5f,ink::paper,650);
    if (!shortcut.empty()) {
        Box cap{labelX+123,417,94,24};
        c.box(cap,6,0x641919,.14f);
        c.text(shortcut,cap,11.5f,0xfff5f1,500,center);
    }
    Box shot{374,400,58,58};
    bool shotHot=link(shot,L"保存 PNG 截图"+(keys[3]?L"  "+keytext(3):L""),[this]{request(true);});
    c.card(shot,14,shotHot?ink::hint:ink::paper);
    c.symbol(Mark::Screenshot,391,417,24,shotHot?ink::accent:ink::text);
    Box dir{20,471,334,32};
    bool dirHot=link(dir,opt.folder.wstring(),[this]{openFolder();});
    c.symbol(Mark::Folder,24,478,17,dirHot?ink::accent:ink::muted);
    c.text(shortPath(opt.folder),{49,470,299,33},12.5f,dirHot?ink::accent:ink::muted);
    Box change{365,471,68,32};
    if (link(change,L"选择保存文件夹",[this]{changeFolder();})) c.box(change,8,ink::hint);
    c.text(L"更改位置",change,12.5f,ink::accent,500,center);
}

void App::group(float y,int n) {
    canvas.card({pad,y,panel,n*rowH});
    for(int i=1;i<n;i++) canvas.box({pad+16,y+i*rowH,panel-32,.85f},0,0xe8eeed);
}
void App::row(float y,const wstring& label,const wstring& value,Action act,bool* toggle,bool arrow) {
    Box r{pad+4,y+3,panel-8,rowH-6};
    bool hot=link(r,value.empty()?label:value,std::move(act));
    if (hot) canvas.box(r,10,0xf2f7f6);
    canvas.text(label,{40,y,182,rowH},14,ink::text,500);
    if (toggle) canvas.toggle({374,y+13,39,22},*toggle,hot);
    else {
        canvas.text(value,{194,y,arrow?192.f:218.f,rowH},13.5f,hot?ink::accent:ink::muted,450,right);
        if (arrow) canvas.symbol(Mark::Next,397,y+16,16,ink::faint);
    }
}
void App::settings() {
    header(L"录制设置");
    group(65,4);
    row(65,L"输出分辨率",preset(opt.maxSide),[this]{menuValue({200,65,212,44},opt.maxSide,{0,1280,1920,2560,3840},
        {L"跟随原画面（最大 4K）",L"720p  ·  长边 1280",L"1080p  ·  长边 1920",L"1440p  ·  长边 2560",L"4K  ·  长边 3840"});});
    row(113,L"录制帧率",to_wstring(opt.fps)+L" 帧/秒",[this]{menuValue({220,113,190,44},opt.fps,{15,24,30,60},
        {L"15 帧/秒",L"24 帧/秒",L"30 帧/秒  ·  推荐",L"60 帧/秒"});});
    row(161,L"视频画质",qualityNames[opt.quality],[this]{menuValue({220,161,190,44},opt.quality,{0,1,2},
        {L"节省空间",L"均衡",L"精细"});});
    row(209,L"优先硬件编码",L"",[this]{opt.gpu=!opt.gpu;store();},&opt.gpu);
    group(271,4);
    row(271,L"开始倒计时",seconds(opt.countdown),[this]{menuValue({220,271,190,44},opt.countdown,{0,3,5,10},
        {L"无倒计时",L"3 秒",L"5 秒",L"10 秒"});});
    row(319,L"自动停止",opt.limitMinutes?to_wstring(opt.limitMinutes)+L" 分钟":L"不限时",
        [this]{menuValue({220,319,190,44},opt.limitMinutes,{0,1,3,5,10,15,30,45,60,90,120,180},
            {L"不限时",L"1 分钟",L"3 分钟",L"5 分钟",L"10 分钟",L"15 分钟",L"30 分钟",L"45 分钟",L"60 分钟",L"90 分钟",L"120 分钟",L"180 分钟"});});
    row(367,L"录完自动补到 60 帧",L"",[this]{opt.autoSmooth=!opt.autoSmooth;store();},&opt.autoSmooth);
    row(415,L"更多设置",L"悬浮条、快捷键等",[this]{enter(Page::More);});
    auto out=fit(target.size(),opt.maxSide);
    wstring note=opt.fps==60?L"已选 60 帧，无需补帧。":opt.autoSmooth?L"补帧将另存副本。":L"可在录制结束后手动补帧。";
    canvas.text(L"输出 "+dimsText(out)+L"。"+note,{25,465,404,45},12.5f,ink::muted,400,Align::Left,true);
}
void App::advanced() {
    header(L"更多设置");
    group(65,4);
    row(65,L"显示录制悬浮条",L"",[this]{opt.toolbar=!opt.toolbar;store();},&opt.toolbar);
    row(113,L"锁屏时停止并保存",L"",[this]{opt.stopOnLock=!opt.stopOnLock;store();},&opt.stopOnLock);
    row(161,L"全局快捷键",opt.shortcuts?L"已开启":L"已关闭",[this]{enter(Page::Keys);});
    row(209,L"保存位置",shortPath(opt.folder),[this]{changeFolder();});
    canvas.text(L"录制中可从任务栏通知区域找回悬浮条。",{28,266,396,30},12.5f,ink::muted);
    canvas.card({22,315,410,172});
    canvas.symbol(Mark::Logo,41,334,32,ink::accent);
    canvas.text(L"轻帧录屏",{85,332,155,34},16,ink::title,650);
    canvas.text(L"v1.0.0",{322,333,88,33},12.5f,ink::muted,450,right);
    canvas.text(L"视频和截图只保存在你选择的文件夹。\n录制采用 Windows 图形捕获，视频使用 H.264 编码，声音保存为 AAC。补帧在本机完成。",
        {41,374,368,94},13,ink::muted,400,Align::Left,true);
}
void App::shortcuts() {
    header(L"全局快捷键");
    group(65,1);
    row(65,L"启用快捷键",L"",[this]{opt.shortcuts=!opt.shortcuts;requestKey=-1;keymap();store();},&opt.shortcuts);
    const wchar_t* labels[]={L"开始 / 停止录制",L"暂停 / 继续",L"放大鼠标位置",L"保存截图"};
    group(129,4);
    for (int i=0;i<4;i++) {
        wstring label=keytext(i);
        if (requestKey==i) label=L"按一个字母键…";
        else if (opt.shortcuts && !keys[i]) label+=L"   已占用";
        row(129+i*rowH,labels[i],label,[this,i]{shortcut(i);});
    }
    canvas.text(L"点击一项，再按 A 到 Z 中的字母。组合键固定为 Ctrl + Alt。按 Esc 取消修改。录制期间，放大快捷键会短暂聚焦鼠标所在位置。",
        {28,333,398,85},13,ink::muted,400,Align::Left,true);
    button({22,443,410,46},L"恢复默认快捷键",[this]{opt.keys=Options{}.keys;requestKey=-1;keymap();store();tell(L"快捷键已重置");});
}
void App::effects() {
    header(L"演示效果");
    group(65,4);
    row(65,L"显示鼠标指针",L"",[this]{opt.cursor=!opt.cursor;store();},&opt.cursor);
    row(113,L"点击涟漪",L"",[this]{opt.ripple=!opt.ripple;store();},&opt.ripple);
    row(161,L"点击时自动放大",L"",[this]{opt.follow=!opt.follow;store();},&opt.follow);
    row(209,L"放大倍数",to_wstring(opt.zoomPercent)+L"%",[this]{menuValue({222,209,190,44},opt.zoomPercent,
        {125,150,175,200},{L"125%",L"150%",L"175%",L"200%"});});
    canvas.text(L"画面背景",{25,265,400,39},14,ink::text,600);
    for (int i=0;i<3;i++) {
        Box card{22+i*140.f,310,130,118};
        bool hot=link(card,borders[i],[this,i]{opt.frameStyle=i;store();});
        canvas.card(card,12);
        if (opt.frameStyle==i||hot) canvas.stroke(card.inset(.8f),12,ink::green,opt.frameStyle==i?1.8f:1.f);
        Box thumb=card.inset(9); thumb.h=67;
        if (i) canvas.gradient(thumb,6,i==1?0x164a52:0x424784,i==1?0xbde8c4:0xefbaa8);
        Box mini=i?thumb.inset(7):thumb;
        canvas.landscape(mini);
        canvas.text(borders[i],{card.x,388,130,33},13,i==opt.frameStyle?ink::accent:ink::muted,500,center);
    }
    canvas.text(L"效果直接录入视频。"+(keys[2]?keytext(2)+L" 可手动放大一次。":L""),
        {26,440,402,48},12.5f,ink::muted,400,Align::Left,true);
}
void App::sound() {
    header(L"声音设置");
    group(65,3);
    auto gain=[this](Box r,int& value) {
        menuValue(r,value,{25,50,65,75,85,100,125,150},{L"25%",L"50%",L"65%",L"75%",L"85%",L"100%",L"125%",L"150%"});
    };
    row(65,L"录制系统声音",L"",[this]{opt.loopback=!opt.loopback;store();},&opt.loopback);
    row(113,L"播放设备",deviceName(outputs,opt.outputId),[this]{chooseDevice(0,{34,113,381,44});});
    row(161,L"录制音量",to_wstring(opt.systemLevel)+L"%",[this,gain]{gain({222,161,190,44},opt.systemLevel);});
    group(225,3);
    row(225,L"录制麦克风",L"",[this]{opt.mic=!opt.mic;store();},&opt.mic);
    row(273,L"输入设备",deviceName(inputs,opt.micId),[this]{chooseDevice(1,{34,273,381,44});});
    row(321,L"麦克风增益",to_wstring(opt.micLevel)+L"%",[this,gain]{gain({222,321,190,44},opt.micLevel);});
    canvas.text(L"音量只影响成片。系统声音包含所选播放设备上的所有应用，和麦克风混合为一条立体声音轨。",
        {26,382,402,65},13,ink::muted,400,Align::Left,true);
    button({22,451,410,44},L"刷新音频设备",[this]{openDevices(false);tell(L"已刷新设备列表");},false,Mark::Refresh);
}
void App::webcam() {
    header(L"摄像头画中画");
    group(65,2);
    row(65,L"开启摄像头",L"",[this]{opt.camera=!opt.camera;store();},&opt.camera);
    row(113,L"摄像头设备",deviceName(cams,opt.cameraId,true),[this]{chooseDevice(2,{34,113,381,44});});
    group(175,3);
    row(175,L"画中画位置",corners[opt.corner],[this]{menuValue({220,175,190,44},opt.corner,{0,1,2,3},
        {L"左上",L"右上",L"左下",L"右下"});});
    row(223,L"画面大小",sizes[opt.cameraSize],[this]{menuValue({220,223,190,44},opt.cameraSize,{0,1,2},{L"小",L"中",L"大"});});
    row(271,L"水平镜像",L"",[this]{opt.mirror=!opt.mirror;store();},&opt.mirror);
    Box art{24,342,182,118};
    canvas.landscape(art);
    float radius=10.f+opt.cameraSize*3.f;
    float x=(opt.corner&1)?art.right()-radius-8:art.x+radius+8;
    float y=(opt.corner&2)?art.bottom()-radius-8:art.y+radius+8;
    canvas.dot(x,y,radius+1.5f,0xffffff); canvas.dot(x,y,radius,ink::accent);
    canvas.symbol(Mark::Camera,x-radius*.55f,y-radius*.55f,radius*1.1f,0xffffff);
    canvas.text(L"位置示意",{226,342,183,36},14,ink::title,600);
    canvas.text(L"只有开始录制才会启用相机。圆形画面将直接叠加到成片中。",
        {226,374,183,88},13,ink::muted,400,Align::Left,true);
}

void App::sources() {
    header(L"选择录制窗口");
    canvas.text(L"仅捕获选中的窗口。最小化时自动暂停。",{25,60,404,34},13,ink::muted);
    maximum=std::max(0,int(choices.size())-6);
    scroll=std::clamp(scroll,0,maximum);
    int count=std::min(6,int(choices.size())-scroll);
    if (!count) {
        canvas.symbol(Mark::Window,205,189,44,ink::green);
        canvas.text(L"暂时没有可选择的窗口",{24,242,406,44},16,ink::title,600,center);
        button({123,302,208,44},L"重新查找",[this]{listWindows();},false,Mark::Refresh);
        return;
    }
    for (int i=0;i<count;i++) {
        auto t=choices[scroll+i];
        Box b{22,103+i*57.f,410,52};
        bool mini=IsIconic(t.window);
        bool h=link(b,t.title,[this,t]{chooseWindow(t);});
        canvas.card(b,10,h?0xecf7f3:ink::paper);
        canvas.symbol(Mark::Window,39,b.y+16,20,h?ink::accent:ink::muted);
        canvas.text(t.title,{72,b.y,315,b.h},13.5f,mini?ink::muted:ink::title,500);
        canvas.symbol(Mark::Next,398,b.y+19,15,ink::faint);
    }
    canvas.text(to_wstring(scroll+1)+L" – "+to_wstring(scroll+count)+L"  /  "+to_wstring(choices.size())+L" 个窗口",
        {26,449,220,40},12.5f,ink::muted);
    if (scroll) iconButton({348,450,36,36},Mark::Up,L"上一页",[this]{wheel(6);});
    if (scroll<maximum) iconButton({395,450,36,36},Mark::Down,L"下一页",[this]{wheel(-6);});
}
void App::videos() {
    auto& c=canvas;
    header(L"最近文件");
    bool h=link({22,60,410,35},opt.folder.wstring(),[this]{openFolder();});
    c.symbol(Mark::Folder,25,68,18,h?ink::accent:ink::muted);
    c.text(shortPath(opt.folder),{52,59,354,35},13,h?ink::accent:ink::muted);
    c.symbol(Mark::Arrow,411,70,14,ink::muted);
    maximum=std::max(0,int(history.size())-5);
    scroll=std::clamp(scroll,0,maximum);
    int count=std::min(5,int(history.size())-scroll);
    if (!count) {
        c.landscape({91,151,272,90});
        c.text(L"还没有录制内容",{26,258,402,39},16,ink::title,650,center);
        c.text(L"这个文件夹里由轻帧保存的视频和截图会显示在这里。",{22,298,410,38},12.5f,ink::muted,400,center);
    }
    for (int i=0;i<count;i++) {
        auto path=history[scroll+i];
        bool shot=path.extension()==L".png";
        Box b{22,100+i*66.f,410,60};
        bool hot=link(b,path.filename().wstring(),[this,path]{file(path,true);});
        c.card(b,11,hot?0xebf7f3:ink::paper);
        c.box({36,b.y+11,38,38},9,shot?0xffefe1:ink::hint);
        c.symbol(shot?Mark::Image:Mark::Video,45,b.y+20,20,shot?0xb16e38:ink::accent);
        c.text(path.stem().wstring(),{87,b.y+5,296,27},13.5f,ink::text,550);
        c.text((shot?wstring(L"PNG"):wstring(L"MP4"))+L"   ·   "+fileSizeText(path),
            {87,b.y+29,270,25},11.5f,ink::muted);
        c.symbol(Mark::Next,399,b.y+23,15,ink::faint);
    }
    button({22,449,151,43},L"打开视频",[this]{auto p=pickVideo(hwnd); if (!p.empty()) file(p,true);},false,Mark::Folder);
    if (history.size()>5)
        c.text(to_wstring(scroll+1)+L" – "+to_wstring(scroll+count)+L" / "+to_wstring(history.size()),
            {178,450,153,40},12.5f,ink::muted,400,right);
    if (scroll) iconButton({348,452,36,36},Mark::Up,L"上一页",[this]{wheel(5);});
    if (scroll<maximum) iconButton({395,452,36,36},Mark::Down,L"下一页",[this]{wheel(-5);});
}
void App::result() {
    auto& c=canvas;
    header(onResult?(clip.png?L"截图已保存":!clip.original.empty()?L"60 帧副本已保存":L"视频已保存"):L"文件预览");
    Box b{22,65,410,223};
    bool h=link(b,clip.png?L"查看截图":L"播放视频",[this]{reveal(clip.file,false);});
    c.box(b,13,0x142425);
    if (preview) c.image(preview,b,13);
    if (!clip.png) {
        c.dot(b.cx(),b.cy(),25,0x102423,h?.86f:.64f);
        c.ring(b.cx(),b.cy(),24.5f,0xffffff,1.0f,.72f);
        c.symbol(Mark::Play,b.cx()-11,b.cy()-12,24,ink::paper);
        c.box({342,250,79,28},6,0x061313,.73f);
        c.text(timeText(clip.duration,true),{342,250,79,28},12,ink::paper,500,center);
    }
    if (h) c.stroke(b.inset(.5f),13,ink::green,1);
    c.text(clip.file.filename().wstring(),{24,296,360,30},14,ink::title,600);
    iconButton({395,298,36,33},Mark::Folder,L"打开所在位置",[this]{reveal(clip.file,true);},18);
    c.text(mediaInfo(clip),{24,325,400,23},12.5f,ink::muted);
    if (!clip.warning.empty()) {
        c.text(clip.warning,{24,348,408,25},12.5f,0xb75529);
        link({23,347,408,26},clip.warning,[this]{MessageBoxW(hwnd,clip.warning.c_str(),L"录制提示",MB_OK|MB_ICONINFORMATION);});
    } else {
        wstring text=shortPath(clip.file.parent_path());
        c.text(text,{24,348,408,25},12.5f,ink::muted);
        link({24,348,408,25},clip.file.parent_path().wstring(),[this]{reveal(clip.file,true);});
    }
    auto copy=[this]{tell(copyFile(hwnd,clip.file)?L"文件已复制，可直接粘贴":L"剪贴板正忙，请重试");};
    if (!clip.png) {
        button({22,385,128,43},L"复制文件",copy,false,Mark::Copy);
        button({160,385,110,43},L"剪辑",[this]{edit();},false,Mark::Edit);
        if (!clip.original.empty())
            button({280,385,152,43},L"播放原片",[this]{reveal(clip.original,false);},false,Mark::Play);
        else if (clip.fps>=59.9)
            button({280,385,152,43},L"打开位置",[this]{reveal(clip.file,true);},false,Mark::Folder);
        else button({280,385,152,43},L"补到 60 帧",[this]{smooth();},true,Mark::Video);
    } else {
        button({22,385,200,43},L"复制文件",copy,false,Mark::Copy);
        button({232,385,200,43},L"打开位置",[this]{reveal(clip.file,true);},false,Mark::Folder);
    }
    button({22,442,410,49},L"返回录屏",[this]{enter(Page::Home);},true);
}
void App::trim() {
    auto& c=canvas;
    header(L"裁剪时长");
    Box box{22,65,410,184};
    canvas.box(box,13,0x152623);
    if (preview) canvas.image(preview,box,13);
    c.box({332,211,87,27},6,0x0b1615,.75f);
    c.text(timeText(previewTime,true),{332,211,87,27},12.5f,ink::paper,500,center);
    c.text(L"拖动两端保留片段",{25,256,185,35},13,ink::muted);
    c.text(L"已选  "+timeText(end-begin,true),{225,256,204,35},13,ink::accent,600,right);
    Box track{34,299,386,29};
    c.box(track,5,0xdce6e3);
    float left=track.x+track.w*float(begin)/clip.duration;
    float finish=track.x+track.w*float(end)/clip.duration;
    c.box({left,track.y,finish-left,track.h},3,0x8bd9c4);
    for(int i=1;i<40;i++) {
        float x=track.x+i*track.w/40;
        c.box({x,track.cy()-4,1,8},0,0x415d57,.30f);
    }
    for (float x:{left,finish}) {
        c.box({x-9,track.y-5,18,track.h+10},6,ink::accent);
        c.box({x-2.3f,track.y+7,1.25f,15},0,0xffffff);
        c.box({x+1.2f,track.y+7,1.25f,15},0,0xffffff);
    }
    link({22,289,410,51},L"拖动裁剪范围",[]{});
    auto adjust=[&](float x,bool isEnd) {
        Box bounds{x,345,198,38};
        c.card(bounds,9);
        auto shift=[this,isEnd](Tick delta) {
            if (isEnd) end=std::clamp(end+delta,begin+200*ms,clip.duration);
            else begin=std::clamp<Tick>(begin+delta,0,end-200*ms);
            loadFrame(isEnd?end:begin);
        };
        iconButton({x+3,348,32,32},Mark::Minus,L"减少 0.1 秒",[shift]{shift(-100*ms);},16);
        c.text((isEnd?wstring(L"终点 "):wstring(L"起点 "))+timeText(isEnd?end:begin,true),
            {x+32,345,134,38},12.5f,ink::text,500,center);
        iconButton({x+163,348,32,32},Mark::Plus,L"增加 0.1 秒",[shift]{shift(100*ms);},16);
    };
    adjust(22,false);adjust(234,true);
    if (clip.hasAudio) {
        c.text(L"移除声音",{25,394,188,38},13,ink::text);
        bool h=link({22,390,410,44},L"静音导出",[this]{muting=!muting;});
        c.toggle({390,402,39,22},muting,h);
    } else c.text(L"原片没有音轨",{26,394,396,38},12.5f,ink::muted);
    button({22,444,410,48},L"另存剪辑副本",[this]{process(false);},true);
}
void App::convert() {
    auto& c=canvas;
    header(L"视频补帧");
    Box b{22,65,410,184};
    c.box(b,12,0x132826);
    if (preview) c.image(preview,b,12);
    c.text(clip.file.filename().wstring(),{25,251,403,33},13,ink::muted);
    c.card({22,289,410,70});
    auto source=clip.fps>0?to_wstring(int(std::lround(clip.fps)))+L" 帧/秒":L"原视频";
    c.text(source,{23,283,172,55},18,ink::text,650,center);
    c.text(L"原始帧率",{23,326,172,25},11.5f,ink::muted,450,center);
    c.line({212,324},{241,324},ink::green,1.7f);
    c.poly({{234,317},{241,324},{234,331}},ink::green,false,1.7f);
    c.text(L"60 帧/秒",{259,283,172,55},18,ink::accent,650,center);
    c.text(L"输出帧率",{259,326,172,25},11.5f,ink::muted,450,center);
    c.text(L"根据前后画面估算中间帧，保持原时长。快速运动或遮挡可能产生局部失真。输出为新 MP4，原片不变。",
        {26,365,402,53},12.5f,ink::muted,400,Align::Left,true);
    Box folder{24,415,406,26};
    c.symbol(Mark::Folder,25,420,16,ink::accent);
    c.text(shortPath(opt.folder),{49,414,309,28},12.5f,ink::accent);
    c.text(L"更改",{365,414,59,28},12.5f,ink::accent,500,right);
    link(folder,opt.folder.wstring(),[this]{changeFolder();});
    button({22,449,410,46},L"补到 60 帧并另存",[this]{process(true);},true);
}
void App::progress() {
    bool canceling=job && job->cancel;
    bool paused=exportSmooth && job && job->paused && !canceling;
    header(canceling?L"正在取消":paused?L"补帧已暂停":exportSmooth?L"正在补帧":L"正在导出剪辑");
    auto& c=canvas;
    int percent=job?job->progress.load():0;
    c.card({22,79,410,305});
    c.text(to_wstring(percent)+L"%",{40,110,374,73},39,ink::title,650,center);
    c.text(clip.file.filename().wstring(),{42,182,370,38},13,ink::muted,450,center);
    c.box({49,239,356,9},4.5f,ink::hover);
    if (percent) c.box({49,239,356*percent*.01f,9},4.5f,paused?0xd58a29:ink::green);
    Tick runtime=(pauseStarted?pauseStarted:clockNow())-startExport;
    wstring elapsed=L"已用 "+timeText(runtime);
    Tick at=job?job->rendered.load():0;
    if (exportSmooth && runtime>=2*sec && at>0 && at<clip.duration && percent<99) {
        double remaining=double(runtime)*(clip.duration-at)/at;
        if (remaining<72.*3600.*sec)
            elapsed+=L"     ·     预计还需 "+timeText(Tick(remaining)+sec-1);
    }
    c.text(elapsed,{40,256,374,49},13,ink::accent,550,center);
    wstring note=canceling?L"正在清理临时文件…":paused?L"进度已保留，点击继续即可恢复。":
        percent>=99?L"正在完成导出…":exportSmooth&&job?L"已生成 "+to_wstring(job->inserted.load())+L" 个中间帧":L"剪辑将另存为新文件。";
    c.text(note,{32,305,390,42},13.5f,ink::muted,450,center);
    c.text(L"可最小化窗口，原片会保留。",{22,388,410,43},12.5f,ink::muted,400,center);
    button({22,440,exportSmooth?198.f:410.f,48},canceling?L"正在取消…":L"取消导出",[this]{job->cancel=true;},false,Mark::More,canceling);
    if (exportSmooth)
        button({234,440,198,48},paused?L"继续补帧":L"暂停补帧",[this]{pauseExport();},true,paused?Mark::Play:Mark::Pause,
               canceling || (!paused && percent>=99));
}
void App::error() {
    header(L"操作未完成");
    canvas.card({22,79,410,296});
    canvas.symbol(Mark::Info,205,115,44,0xd47a4b);
    canvas.text(failure,{44,169,366,175},14,ink::text,450,center,true);
    button({22,401,410,43},L"更改保存位置",[this]{changeFolder();});
    button({22,455,410,43},L"返回",[this]{back();},true);
}

void App::countdown() {
    canvas.box(frame,0,ink::paper);
    canvas.dot(40,frame.cy(),21,0xffe8e5);
    canvas.text(to_wstring(counter),{19,0,42,frame.h},24,ink::red,700,center);
    canvas.text(L"即将开始录制",{75,12,158,30},15,ink::title,650);
    canvas.text(L"按 Esc 取消",{75,39,148,25},12,ink::muted);
    iconButton({frame.w-47,frame.cy()-16,33,33},Mark::Close,L"取消",[this]{stop();},17,true);
}
void App::bar() {
    auto& c=canvas;
    c.box(frame,0,ink::paper);
    c.symbol(Mark::Grip,6,17,20,0x9ba9aa);
    bool paused=control.pause || control.hiddenTarget;
    bool ready=control.ready && !control.saving && !control.finish;
    c.dot(38,27,5.2f,paused?0xd58a29:ready?ink::red:ink::faint);
    wstring label=control.finish||control.saving?L"正在保存":!control.ready?(shooting?L"截图中":L"准备中"):
        control.hiddenTarget?L"窗口最小化":control.pause?L"已暂停":timeText(control.elapsed);
    c.text(label,{52,7,94,40},control.hiddenTarget||!ready?13.5f:16,ink::title,650);
    if (paused) link({28,6,112,42},L"已录制 "+timeText(control.elapsed),[]{});
    if (opt.loopback || opt.mic) {
        float peak=control.level.load();
        for (int i=0;i<5;i++) {
            float ht=5.f+i*3.f;
            c.box({146+i*4.5f,27-ht*.5f,2.6f,ht},1.3f,peak>.011f+i*.145f?ink::green:0xcbd7d6);
        }
    }
    if (opt.mic) iconButton({173,10,31,34},control.micMuted?Mark::MicOff:Mark::Microphone,
        control.micMuted?L"恢复麦克风":L"麦克风静音",[this]{control.micMuted=!control.micMuted;},18);
    if (ready) iconButton({209,10,33,34},control.pause?Mark::Play:Mark::Pause,control.pause?L"继续录制":L"暂停录制",[this]{hotkey(1);},19);
    Box halt{249,9,77,36};
    bool h=link(halt,L"停止并保存",[this]{stop();});
    c.box(halt,9,h?0xd73a32:ink::red);
    c.symbol(Mark::Stop,258,18,18,ink::paper);
    c.text(L"结束",{280,9,43,36},13.5f,ink::paper,600);
    iconButton({333,10,31,34},Mark::Minus,L"隐藏到托盘",[this]{hideBar();},17);
}
void App::menu() {
    auto& c=canvas;
    hits.clear();
    int n=int(pop.items.size()), visible=std::min(n,9);
    float width=std::max(196.f,pop.anchor.w);
    for(auto& i:pop.items) width=std::max(width,c.measure(i.label,13.5f,450)+61);
    width=std::min(width,W-32);
    const float height=visible*40.f+12;
    float startY=pop.anchor.bottom()+2;
    if (startY+height>H-12) startY=pop.anchor.y-height-2;
    startY=std::clamp(startY,12.f,H-12-height);
    Box area{std::clamp(pop.anchor.right()-width,16.f,W-width-16),startY,width,height};
    c.box({0,0,W,H},0,0x152424,.10f);
    for (int i=4;i>0;i--) c.box(area.offset(0,2).inset(float(-i*2)),14,0x002827,.028f);
    c.card(area,13);
    for (int k=0;k<visible;k++) {
        int index=pop.first+k;
        auto& ch=pop.items[index];
        Box b{area.x+6,area.y+6+40.f*k,area.w-12,40};
        link(b,ch.label,[this,index]{select(index);});
        if (b.contains(cursor) || (keyboardNav&&index==pop.active)) c.box(b,8,ink::hint);
        if (ch.selected) c.symbol(Mark::Check,b.x+9,b.y+11,18,ink::accent);
        c.text(ch.label,{b.x+35,b.y,b.w-44,b.h},13.5f,ch.selected?ink::accent:ink::text,ch.selected?600:450);
    }
    if (visible<n) {
        float rail=area.h-23;
        c.box({area.right()-5,area.y+11+rail*pop.first/n,2,rail*visible/n},1,0xa2b9b5);
    }
}
void App::tip() {
    if (toastEnd>clockNow() && !toast.empty() && page!=Page::Countdown && page!=Page::Recording) {
        float w=std::min(W-36,canvas.measure(toast,13,500)+36);
        Box r{(W-w)*.5f,H-92,w,39};
        canvas.box(r,10,0x12342f,.96f);
        canvas.text(toast,r.inset(2),13,ink::paper,500,center);
    } else if (bubble && hover>=0 && hover<int(hits.size()) && !keyboardNav && page!=Page::Recording && page!=Page::Countdown) {
        auto& i=hits[hover];
        if (i.hint.empty()) return;
        float w=std::min(W-20,canvas.measure(i.hint,12,450)+23);
        float x=std::clamp(cursor.x-w*.5f,10.f,W-w-10);
        float y=cursor.y>65?cursor.y-43:cursor.y+25;
        canvas.box({x,y,w,30},6,0x153632,.96f);
        canvas.text(i.hint,{x+4,y,w-8,30},12,ink::paper,450,center);
    }
}
} // namespace qf
