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
    if(ds.empty())fail(tr(L"没有可用的显示器。"));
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
        tell(tr(L"白板显示器已变化，请重新确认"));return false;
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
        boardInterrupted(tr(L"白板显示器已变化，录制已结束。"));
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
        tell(tr(L"显示器有变化，已设为仅录白板"));
    } else tell(tr(L"显示器有变化，请重新确认白板"));
}
void App::boardChoice(Box box) {
    beginMenu(box,{{tr(L"仅录白板"),!allowScreen},{tr(L"白板与屏幕切换"),allowScreen}},
        [this](int i){allowScreen=i==1;redraw();});
}
void App::importBoard(vector<fs::path> files) {
    if((page!=Page::Home && page!=Page::BoardDesk) || !boardSelected || reading || chooseActive || blocked)return;
    if(page==Page::Home && !checkBoard())return;
    if(files.empty()) {
        chooseActive=true;
        Finally done([&]{chooseActive=false;});
        files=pickHandouts(hwnd);
    }
    if(!files.empty())readBoard(std::move(files),-1);
}
void App::cancelRead() {
    if(!reading)return;
    KillTimer(hwnd,8);
    reading->cancel.request_stop();
    retired=std::move(reading);
    resetHits();redraw();
}
void App::readBoard(vector<fs::path> files,int turn) {
    if(reading || (retired && !retired->done)){tell(tr(L"正在处理上一页"));return;}
    if(pageReader.joinable())pageReader.join();
    retired.reset();
    auto load=std::make_shared<BoardLoad>();
    Dims size=boardTarget.size();
    load->turn=turn;
    if(turn>=0)load->pages.push_back(materials.at(turn));
    if(!SetTimer(hwnd,8,20,nullptr))fail(tr(L"无法开始读取，请重试"));
    // No window or mutable application state is captured by this thread.
    // The previous page stays visible to the recorder right up to the swap.
    pageReader=std::thread([load,files=std::move(files),size] {
        try {
            winrt::init_apartment();
            Finally uninit([]{winrt::uninit_apartment();});
            auto stop=load->cancel.get_token();
            if(load->turn<0)load->pages=readHandouts(files,size,stop);
            if(!stop.stop_requested())load->picture=load->pages.at(0).render(size);
        } catch (...) {load->error=describe();}
        load->done=true;
    });
    reading=std::move(load);
    toast.clear();resetHits();redraw();
}
void App::pollBoard() {
    if(!reading || !reading->done)return;
    KillTimer(hwnd,8);
    if(pageReader.joinable())pageReader.join();
    auto next=std::move(reading);
    resetHits();redraw();
    if(!next->error.empty()) {
        if(page==Page::Home)showError(next->error);
        else if(page==Page::BoardDesk){
            blocked=true;
            MessageBoxW(hwnd,next->error.c_str(),tr(L"未能导入，当前板书已保留"),MB_ICONINFORMATION);
            blocked=false;
        } else tell(tr(L"无法读取该页，已保留当前页"));
        return;
    }
    if(page==Page::Home && boardSelected)prepareBoard();
    if(!sketch.white || (page!=Page::BoardDesk && page!=Page::Recording) || control.finish || control.saving)return;
    if(next->turn>=0) {
        sketch.displayPage(next->turn,std::move(next->picture));
        return;
    }
    if(materials.size()+next->pages.size()>4096){tell(tr(L"白板最多容纳 4096 页"));return;}
    // Append on import. Retain even an empty-looking draft if it can be undone.
    vector<BoardPage> pages=materials;
    if(pages.empty() && (sketch.hasInk() || sketch.canUndo() || sketch.canRedo()))pages.push_back({});
    int first=int(pages.size());
    pages.insert(pages.end(),next->pages.begin(),next->pages.end());
    sketch.displayPage(first,std::move(next->picture));
    materials=std::move(pages);
    sketch.folded=false;
    sizeBar();
    if(materials[first].source->simplified)tell(tr(L"已使用简易排版，请先核对页面"));
}
void App::movePage(int change) {
    if(!sheetVisible() || reading || !control.ready || control.saving || control.finish ||
        (page!=Page::BoardDesk && page!=Page::Recording))return;
    int to=sketch.page+change;
    if(to<0 || to>=int(materials.size()) || !change)return;
    readBoard({},to);
}
void App::loadingSheet() {
    auto& c=canvas;
    hits.clear();
    c.box(frame,0,0x15213a,.24f);
    c.card({46,197,362,162},20);
    c.symbol(Mark::Layers,70,220,25,ink::accent);
    c.text(tr(L"正在准备白板"),{107,211,260,40},17,ink::title,650);
    c.text(tr(L"导入后可以先翻页、批注，再开始录制。"),{70,248,322,34},13,ink::muted);
    button({276,298,108,40},tr(L"取消导入"),[this]{cancelRead();});
}
void App::materialStrip() {
    auto& c=canvas;
    c.box({0,150,frame.w,32},0,ink::inset);
    if(reading) {
        c.text(reading->turn<0?tr(L"正在导入文件…"):tr(L"正在翻页…"),{20,150,325,32},12.5f,ink::muted);
        Box cancel{398,151,100,30};
        if(link(cancel,tr(L"取消读取  Esc"),[this]{cancelRead();}))c.box(cancel,10,ink::hover);
        c.text(tr(L"取消"),cancel,12.5f,ink::accent,600,Align::Center);
        return;
    }
    if(page==Page::BoardDesk) {
        Box add{9,151,96,30};
        if(link(add,tr(L"导入图片或课件  Ctrl + O"),[this]{importBoard();}))c.box(add,10,ink::hover);
        c.symbol(Mark::Plus,17,158,16,ink::accent);
        c.text(materials.empty()?tr(L"导入文件"):tr(L"追加文件"),{36,151,67,30},12,ink::accent,600);
    }
    if(materials.empty()) {
        if(hover>=0 && hover<int(hits.size()) && !keyboardNav){
            c.text(hits[hover].hint,{110,150,386,32},12,ink::muted,450,Align::Left,true);
            return;
        }
        c.text(tr(L"图片   /   PPT   /   Word   /   PDF"),{110,150,260,32},12,ink::muted);
        c.text(L"Ctrl + O",{403,150,93,32},12,ink::muted,500,Align::Right);
        return;
    }
    const auto& item=materials.at(sketch.page);
    const float start=page==Page::BoardDesk?109.f:19.f;
    wstring title=item.source?(item.source->simplified?tr(L"简易排版  ·  "):L"")+item.source->name:tr(L"空白页");
    if(hover>=0 && hover<int(hits.size()) && !keyboardNav)title=hits[hover].hint;
    c.text(title,{start,150,333-start,32},12,ink::muted);
    auto nav=[&](float x,int delta,Mark icon,const wchar_t* caption) {
        if(sketch.page+delta>=0 && sketch.page+delta<int(materials.size()))
            iconButton({x,151,38,30},icon,caption,[this,delta]{movePage(delta);},17);
        else c.symbol(icon,x+10.5f,157.5f,17,ink::faint);
    };
    nav(344,-1,Mark::Back,tr(L"上一页  ←  /  Page Up"));
    c.text(to_wstring(sketch.page+1)+L" / "+to_wstring(materials.size()),{382,150,84,32},12.5f,ink::text,600,Align::Center);
    nav(466,1,Mark::Next,tr(L"下一页  →  /  Page Down"));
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
wstring App::boardSubject() const {
    if(sketch.page>=0 && sketch.page<int(materials.size())){
        const auto& source=materials[sketch.page].source;
        if(source)return fs::path(source->name).stem().wstring();
    }
    return {};
}
void App::boardFile() {
    if(page!=Page::BoardDesk || !sketch.white)return;
    try {
        auto im=sketch.snapshot();
        fs::create_directories(opt.folder);
        auto source=boardTarget;source.handout=boardSubject();
        auto name=recordingName(opt,source,BoardSession::WhiteOnly,true);
        auto part=pendingName(name);
        HANDLE f=CreateFileW(part.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(f==INVALID_HANDLE_VALUE)fail(tr(L"无法写入保存位置，请检查文件夹。"));
        CloseHandle(f);
        Finally cleanup([&]{if(!part.empty())DeleteFileW(part.c_str());});
        savePng(part,im);
        if(!MoveFileExW(part.c_str(),name.c_str(),MOVEFILE_WRITE_THROUGH))
            fail(tr(L"无法保存白板图片，请检查文件夹。"));
        part.clear();sketch.modified=false;
        tell(tr(L"已保存白板图片"));
    } catch (...) {tell(describe());}
}
void App::leaveBoard() {
    if(page!=Page::BoardDesk)return;
    if(reading){cancelRead();return;}
    if(int n=sketch.otherChanges()) {
        blocked=true;
        wstring warning=tr(L"另有 ")+to_wstring(n)+tr(L" 页批注未保存。要返回逐页保存吗？选“否”会丢弃其他页的批注。");
        int choice=MessageBoxW(hwnd,warning.c_str(),tr(L"WinkNya 白板"),MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON1);
        blocked=false;
        if(choice!=IDNO)return;
    }
    if(sketch.modified && sketch.hasInk()) {
        blocked=true;
        int k=MessageBoxW(hwnd,tr(L"关闭白板前，是否将当前板书保存为 PNG 图片？"),tr(L"WinkNya 白板"),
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
    RegisterHotKey(hwnd,100+ShortcutCount,MOD_NOREPEAT,VK_ESCAPE);
    layout(true);
    SetTimer(hwnd,1,50,nullptr);
}

// The illustration belongs to the selector, never the whiteboard surface.
void App::boardCard() {
    constexpr Box area{22,126,410,136};
    auto& c=canvas;
    bool hot=link(area,tr(L"选择白板所在的显示器"),[this]{
        auto ds=displays();
        if(ds.empty())fail(tr(L"没有可用的显示器。"));
        vector<Choice> items;
        for(auto& d:ds)items.push_back({d.title+(d.primary?tr(L"  ·  主屏幕  "):L"  ·  ")+dimsText(d.size()),d.monitor==boardTarget.monitor});
        beginMenu({40,169,219,31},std::move(items),[this,ds](int i){boardTarget=ds.at(i);});
    });
    c.illustration(area,Mark::Board);
    if(hot)c.stroke(area.inset(.8f),17.2f,ink::active,1.5f);
    c.text(tr(L"白板讲解"),{41,141,192,36},22,ink::title,675);
    wstring title=boardTarget.title+L"  ·  "+dimsText(boardTarget.size());
    auto widthName=std::min(c.measure(title,13,500)+3,192.f);
    c.text(title,{42,174,widthName,27},13,ink::text,500);
    c.symbol(Mark::Drop,46+widthName,180,15,ink::accent);
    Box scope{40,210,190,32};
    bool overScope=link(scope,tr(L"选择范围  ·  仅录白板或手动切换到屏幕"),[this,scope]{boardChoice(scope);});
    c.box(scope.offset(0,1.2f),10,ink::shadow,.08f);
    c.box(scope,10,ink::raised,.98f);
    c.stroke(scope.inset(.5f),9.5f,overScope?ink::active:ink::border);
    c.dot(54,226,3.3f,allowScreen?ink::warn:ink::accent);
    c.text(allowScreen?tr(L"白板起录  ·  按 W 切屏"):tr(L"仅录白板  ·  不采集桌面"),{65,210,143,32},12,allowScreen?ink::warn:ink::text,500);
    c.symbol(Mark::Drop,207,219,14,ink::accent);
}
void App::boardDesk() {
    auto& c=canvas;
    c.box(frame,0,ink::paper);
    c.symbol(Mark::Grip,6,17,20,ink::faint);
    c.symbol(Mark::Board,34,17,21,ink::accent);
    if(toastEnd>clockNow() && !toast.empty())
        c.text(toast,{62,4,119,46},12,ink::text,550,Align::Left,true);
    else {
        auto pageLabel=tr(L"第 ")+to_wstring(sketch.page+1);
        if(i18n::current()<=2 || i18n::current()==4)pageLabel+=tr(L" 页");
        c.text(reading?tr(L"正在导入"):materials.empty()?tr(L"自由书写"):pageLabel,{62,5,117,24},14,ink::title,650);
        c.text(tr(L"未开始录制"),{62,26,116,22},11.5f,ink::muted,500);
    }
    Box start{185,9,108,36},save{301,9,100,36},back{409,9,67,36};
    bool hot=!reading && link(start,tr(L"从当前板书开始录制"),[this]{request(false);});
    if(reading)c.box(start,11,ink::faint);else c.action(start,11,hot,hot&&pressed==int(hits.size())-1,true);
    c.symbol(Mark::Record,195,18,18,0xffffff);
    auto startText=tr(L"开始录制");
    if(c.measure(startText,13.5f,610)>67)startText=tr(L"录制");
    c.text(startText,{218,9,71,36},13.5f,0xffffff,610,Align::Center);
    bool saveHot=link(save,tr(L"只保存板书为 PNG  ·  Ctrl + S"),[this]{boardFile();});
    c.box(save,9,saveHot?ink::selection:ink::hint);
    c.symbol(Mark::Save,310,18,18,ink::accent);
    c.text(tr(L"保存图片"),{334,9,65,36},13,ink::accent,600);
    bool leaveHot=link(back,tr(L"返回首页  Esc"),[this]{leaveBoard();});
    c.box(back,9,leaveHot?ink::hover:ink::inset);
    c.text(tr(L"返回"),back,13,ink::text,550,Align::Center);
    iconButton({477,10,31,34},sketch.folded?Mark::Down:Mark::Up,tr(L"收起或展开工具  H"),[this]{hideBar();},17);
    if(sketch.open())sketchBar();
}
} // namespace qf
