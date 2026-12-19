#include "ui.hpp"

namespace qf {
Box App::recordingBar() const {
    if(sketch.open())return paletteSize;
    if(inBoard() || sketch.editing)return boardBarSize;
    auto b=barSize;
    if(opt.mic)b.w+=36;
    else if(!opt.loopback)b.w-=26;
    return b;
}
void App::selectBoard() {
    if(boardSelected)return;
    auto ds=displays();
    if(ds.empty())fail(L"没有可用的显示器。");
    HMONITOR nearest=MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST);
    auto preferred=boardTarget.monitor?boardTarget.monitor:nearest;
    boardTarget=ds.front();
    for(auto& d:ds)if(d.monitor==preferred){boardTarget=d;break;}
    boardSelected=true;
    allowScreen=false;
    resetHits();redraw();
}
bool App::checkBoard() {
    if(!validate(boardTarget)){
        auto ds=displays();
        if(!ds.empty())boardTarget=ds.front();
        allowScreen=false;
        tell(L"白板显示器已变化，请重新确认");return false;
    }
    return true;
}
void App::boardInterrupted(const wchar_t* reason) {
    // Do not remove a white layer from a live mixed recording. Leave the
    // last good frame available until the worker has closed the movie.
    if(page==Page::Recording && !control.finish && !control.saving) {
        boardWarning=reason;
        control.finish=true;
        redraw();
    }
}
void App::boardDisplayChanged() {
    if(!inBoard() || validate(boardTarget))return;
    allowScreen=false;
    if(page==Page::Recording) {
        boardInterrupted(L"白板显示器已变化，录制已结束。");
        return;
    }
    const auto ds=displays();
    if(!ds.empty()) {
        auto same=std::find_if(ds.begin(),ds.end(),[&](const auto& d){return d.device==boardTarget.device;});
        boardTarget=same==ds.end()?ds.front():*same;
    }
    // A draft can move but permission to capture a monitor must not follow
    // it. Cancel a pending countdown, then replay the stored strokes.
    control.board=BoardSession::WhiteOnly;
    if(page==Page::Countdown)stop();
    if(page==Page::BoardDesk) {
        layout(true);
        sketch.sync();
        tell(L"显示器有变化，已设为仅录白板");
    } else tell(L"显示器有变化，请重新确认白板");
}
void App::boardChoice(Box box) {
    beginMenu(box,{{L"仅录白板",!allowScreen},{L"白板与屏幕切换",allowScreen}},
        [this](int i){allowScreen=i==1;redraw();});
}
void App::prepareBoard() {
    if(worker.joinable() || page!=Page::Home || !boardSelected || !checkBoard())return;
    if(IsIconic(hwnd))ShowWindow(hwnd,SW_RESTORE);
    GetWindowRect(hwnd,&placement);
    control.reset();shooting=false;minimizedByUser=false;
    control.board=allowScreen?BoardSession::WithScreen:BoardSession::WhiteOnly;
    control.ready=true;
    enter(Page::BoardDesk);
    try {
        if(allowScreen)screenGuard=SetWindowDisplayAffinity(hwnd,WDA_EXCLUDEFROMCAPTURE)!=FALSE;
        sketch.begin(*this,true);
        layout(true);SetForegroundWindow(hwnd);
        SetTimer(hwnd,1,100,nullptr);
    } catch (...) {
        auto why=describe();restoreHome();tell(why);
    }
}
void App::boardFile() {
    if(page!=Page::BoardDesk || !sketch.white)return;
    try {
        auto im=sketch.snapshot();
        fs::create_directories(opt.folder);
        auto name=newName(opt.folder,true);
        fs::path part=name.parent_path()/(L"."+name.stem().wstring()+L".partial.png");
        HANDLE f=CreateFileW(part.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(f==INVALID_HANDLE_VALUE)fail(L"无法写入保存位置，请检查文件夹。");
        CloseHandle(f);
        Finally cleanup([&]{if(!part.empty())DeleteFileW(part.c_str());});
        savePng(part,im);
        if(!MoveFileExW(part.c_str(),name.c_str(),MOVEFILE_WRITE_THROUGH))
            fail(L"无法保存白板图片，请检查文件夹。");
        part.clear();sketch.modified=false;
        tell(L"已保存白板图片");
    } catch (...) {tell(describe());}
}
void App::leaveBoard() {
    if(page!=Page::BoardDesk)return;
    if(sketch.modified && sketch.hasInk()) {
        blocked=true;
        int k=MessageBoxW(hwnd,L"关闭白板前，是否将当前板书保存为 PNG 图片？",L"轻帧白板",
            MB_YESNOCANCEL|MB_ICONQUESTION|MB_DEFBUTTON1);
        blocked=false;
        if(k==IDYES){boardFile();if(sketch.modified)return;}
        else if(k!=IDNO)return;
    }
    restoreHome();
}
void App::setCountdown() {
    counter=opt.countdown;
    deadline=clockNow()+counter*sec;
    enter(Page::Countdown);
    RegisterHotKey(hwnd,104,MOD_NOREPEAT,VK_ESCAPE);
    layout(true);
    SetTimer(hwnd,1,50,nullptr);
}

// Native artwork scales with the rest of the panel, with no image assets.
void App::boardCard() {
    constexpr Box area{22,123,410,132};
    auto& c=canvas;
    bool hot=link(area,L"选择白板所在的显示器",[this]{
        auto ds=displays();
        if(ds.empty())fail(L"没有可用的显示器。");
        vector<Choice> items;
        for(auto& d:ds)items.push_back({d.title+(d.primary?L"  ·  主屏幕  ":L"  ·  ")+dimsText(d.size()),d.monitor==boardTarget.monitor});
        beginMenu({40,169,219,31},std::move(items),[this,ds](int i){boardTarget=ds.at(i);});
    });
    c.gradient(area,16,{0xebebeb,0x222222},{0xfafafa,0x2d2d2d});
    for(float y=137;y<250;y+=13)for(float x=250;x<424;x+=13)c.dot(x,y,1,{0xaaaaaa,0x767676},.45f);
    c.stroke(area.inset(.5f),16,hot?ink::active:Color{0xd4d4d4,0x424242},hot?1.5f:1.f);
    c.text(L"白板讲解",{41,135,192,36},21,ink::title,675);
    wstring title=boardTarget.title+L"  ·  "+dimsText(boardTarget.size());
    auto widthName=std::min(c.measure(title,13,500)+3,192.f);
    c.text(title,{42,170,widthName,27},13,ink::text,500);
    c.symbol(Mark::Drop,46+widthName,176,15,ink::accent);
    c.box({40,207,172,30},9,ink::raised,.9f);
    c.dot(54,222,3.3f,allowScreen?ink::warn:ink::accent);
    c.text(allowScreen?L"白板起录  ·  按 W 切屏":L"只录板书  ·  不采集桌面",{65,207,145,30},12,allowScreen?ink::warn:ink::accent,570);
    // Geometry sketch with emphasized base and a pencil.
    c.poly({{277,218},{317,154},{377,218}},Color{0xa8a8a8,0x898989},true,1,.2f);
    c.line({317,155},{317,218},ink::muted,1.4f,.6f);
    c.poly({{317,209},{326,209},{326,218}},ink::muted,false,1.3f);
    c.line({276,220},{377,219},{0xacacac,0x797979},10,.75f);
    c.poly({{277,218},{317,154},{377,218},{277,218}},ink::accent,false,2.6f);
    c.dot(317,154,3.3f,ink::accent);
    c.dot(277,218,3.3f,ink::accent);c.dot(377,218,3.3f,ink::accent);
    c.line({370,182},{397,148},ink::title,10);
    c.line({370,182},{397,148},{0x888888,0x808080},7);
    c.line({393,153},{397,148},ink::title,9);
    c.poly({{365,179},{374,186},{362,192}},ink::title,true);
    c.poly({{367,182},{371,185},{365,189}},0xdfdfdf,true);
    c.line({257,232},{306,232},ink::accent,2.6f);
    c.line({314,232},{325,232},ink::accent,2.6f);
}
void App::boardDesk() {
    auto& c=canvas;
    c.box(frame,0,ink::paper);
    c.symbol(Mark::Grip,6,17,20,ink::faint);
    c.symbol(Mark::Board,34,17,21,ink::accent);
    if(toastEnd>clockNow() && !toast.empty())
        c.text(toast,{62,4,119,46},12,ink::text,550,Align::Left,true);
    else {
        c.text(L"自由书写",{62,5,117,24},14,ink::title,650);
        c.text(L"未开始录制",{62,26,116,22},11.5f,ink::muted,500);
    }
    Box start{185,9,108,36},save{301,9,100,36},back{409,9,67,36};
    bool hot=link(start,L"从当前板书开始录制",[this]{request(false);});
    c.box(start,9,hot?0xbd2c38:0xd8353b);
    c.symbol(Mark::Record,195,18,18,0xffffff);
    c.text(L"开始录制",{222,9,67,36},13.5f,0xffffff,610);
    bool saveHot=link(save,L"只保存板书为 PNG  ·  Ctrl + S",[this]{boardFile();});
    c.box(save,9,saveHot?ink::selection:ink::hint);
    c.symbol(Mark::Save,310,18,18,ink::accent);
    c.text(L"保存图片",{334,9,65,36},13,ink::accent,600);
    bool leaveHot=link(back,L"返回首页  Esc",[this]{leaveBoard();});
    c.box(back,9,leaveHot?ink::hover:ink::inset);
    c.text(L"返回",back,13,ink::text,550,Align::Center);
    iconButton({477,10,31,34},sketch.folded?Mark::Down:Mark::Up,L"收起或展开工具  H",[this]{hideBar();},17);
    if(sketch.open())sketchBar();
}
} // namespace qf
