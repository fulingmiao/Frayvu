#include "ui.hpp"

namespace qf {
void App::beginMenu(Box anchor,vector<Choice> items,std::function<void(int)> pick) {
    if (items.empty()) return;
    pop.items=std::move(items); pop.anchor=anchor; pop.pick=std::move(pick);
    pop.active=0;
    for(int i=0;i<int(pop.items.size());i++) if(pop.items[i].selected) pop.active=i;
    pop.first=std::clamp(pop.active-4,0,std::max(0,int(pop.items.size())-9));
    keyboardNav=false; hover=pressed=focus=-1; bubble=false;
    redraw();
}
void App::hideMenu() {
    pop={};
    keyboardNav=false; focus=hover=pressed=-1; bubble=false;
    redraw();
}
void App::select(int n) {
    if(n>=0 && n<int(pop.items.size()) && pop.pick) {
        auto picked=pop.pick;
        hideMenu();
        picked(n);
    }
}
void App::menuValue(Box b,int& dest,vector<int> v,vector<wstring> labels) {
    vector<Choice> menuItems;
    for (size_t k=0;k<v.size();k++) menuItems.push_back({labels[k],v[k]==dest});
    beginMenu(b,std::move(menuItems),[this,ptr=&dest,v](int i){*ptr=v.at(i);store();});
}
void App::monitors(Box box) {
    auto ds=displays();
    if (ds.empty()) fail(L"没有可用的显示器。");
    vector<Choice> items;
    for (auto& d:ds) items.push_back({d.title+(d.primary?L"  ·  主屏幕  ":L"  ·  ")+dimsText(d.size()),d.monitor==target.monitor});
    beginMenu(box,std::move(items),[this,ds](int i){target=ds.at(i);});
}
void App::listWindows() {
    choices=windows();
    enter(Page::Windows);
}
void App::chooseWindow(Target t) {
    if (IsIconic(t.window)) {
        ShowWindowAsync(t.window,SW_RESTORE);
        for(int i=0;i<15 && IsIconic(t.window);i++) Sleep(12);
    }
    if (!validate(t)) {listWindows();tell(L"请先还原窗口，或重新选择");return;}
    target=t;
    enter(Page::Home);
    SetForegroundWindow(hwnd);
}
void App::launchPicker() {
    chooseActive=true;
    ShowWindow(hwnd,SW_HIDE);
    Finally restore([this]{
        chooseActive=false;
        ShowWindow(hwnd,SW_SHOW);
        SetForegroundWindow(hwnd);
        redraw();
    });
    auto selected=pickArea(hwnd,instance);
    if (selected) target=*selected;
}
void App::openDevices(bool webcam) {
    inputs.clear();outputs.clear();cams.clear();
    if (webcam) { cams=cameras();enter(Page::Webcam); }
    else {inputs=microphones(false);outputs=microphones(true);enter(Page::Sound);}
}
void App::chooseDevice(int which,Box anchor) {
    const auto& ds=which==0?outputs:which==1?inputs:cams;
    vector<Choice> list;
    wstring* selected=which==0?&opt.outputId:which==1?&opt.micId:&opt.cameraId;
    list.push_back({which==2?L"默认摄像头":L"跟随系统默认",selected->empty()});
    for (auto& d:ds) list.push_back({d.name,d.id==*selected});
    beginMenu(anchor,std::move(list),[this,selected,ds](int i){
        *selected=i==0?L"":ds.at(i-1).id;
        store();
    });
}
void App::changeFolder() {
    blocked=true;
    Finally reset([this]{blocked=false;});
    auto p=pickFolder(hwnd,opt.folder);
    if (!p.empty()) {
        opt.folder=p;
        store();
        tell(L"保存位置已更新");
    }
}
void App::openFolder() {
    fs::create_directories(opt.folder);
    reveal(opt.folder,false);
}
void App::library() {
    history=recent(opt.folder);
    enter(Page::Library);
}
void App::file(const fs::path& p,bool fromLibrary) {
    if (p.empty()) return;
    if (!fs::is_regular_file(p)) fail(L"未找到这个文件，可能已被移动或删除。");
    returnTo=fromLibrary?Page::Library:Page::Home;
    Clip c; c.file=p;
    auto extension=p.extension();
    bool project=!_wcsicmp(extension.c_str(),L".qfz");
    if(project) {
        c.file.replace_extension();
        if(_wcsicmp(c.file.extension().c_str(),L".mp4") || !fs::is_regular_file(c.file))
            fail(L"未找到配套原片 "+c.file.filename().wstring()+L"。请将 MP4 和同名 .mp4.qfz 文件放在一起。");
    }
    c.png=!_wcsicmp(extension.c_str(),L".png");c.gif=!_wcsicmp(extension.c_str(),L".gif");
    present(c,false);
    if(project)setupStudio();
}
void App::present(Clip c,bool saved) {
    Image frameImage;
    if (c.still()) {
        frameImage=readPng(c.file,900,&c.size);
    } else {
        std::error_code error;
        if(fs::exists(focusPath(c.file),error))c.hasProject=true;
        try {frameImage=readVideo(c.file,0,900,&c);}
        catch (...) {
            if (!saved) throw;
            c.warning=L"已写入视频，预览不可用。"+describe();
        }
    }
    onResult=saved;
    if (saved) returnTo=Page::Home;
    token++;previewTime=0;
    preview=std::move(frameImage);
    clip=std::move(c);
    enter(Page::Result);
}
void App::loadFrame(Tick pos) {
    stopPlay();
    previewTime=pos;
    token++;pendingPreview=true;tryPreview();
}
void App::tryPreview() {
    if ((page!=Page::Trim && page!=Page::Studio && page!=Page::Gif) || !pendingPreview || decoding) return;
    if (decode.joinable()) decode.join();
    auto file=clip.file;
    auto id=token;
    Tick when=previewTime;
    pendingPreview=false;decoding=true;stopPreview=false;
    const bool running=desk.playing && page==Page::Studio;
    decode=std::thread([this,id,file,when,running,window=hwnd]{
        auto show=[&](Image&& frame,Tick t) {
            {std::lock_guard lock(previewGuard);decoded=std::move(frame);gotToken=id;decodedTime=t;previewIssue.clear();}
            if(running)PostMessageW(window,wmFrame,0,0);
        };
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            Finally release([]{winrt::uninit_apartment();});
            if(running)playPreview(file,when,stopPreview,show);
            else show(readVideo(file,when,1120),when);
        } catch (...) {
            std::lock_guard lock(previewGuard);gotToken=id;decoded={};previewIssue=L"此处预览不可用";
        }
        {std::lock_guard lock(previewGuard);
            if(running && gotToken!=id) {gotToken=id;decoded={};}
        }
        decoding=false;
        PostMessageW(window,wmFrame,0,0);
    });
}
void App::edit() {
    if (clip.duration<200*ms) {tell(L"片段太短，无法裁剪");return;}
    begin=0;end=clip.duration;muting=false;
    enter(Page::Trim);
    loadFrame(0);
}
void App::openEngine() {
    engineBack=page;
    enter(Page::Engine);
    if(opt.engine)checkEngine();
}
void App::checkEngine(bool choose) {
    detected=findLocalEngine(opt.lsFolder);lookedUp=true;
    if(choose && detected.compatible) {
        opt.engine=1;store();
    }
    if(choose && !detected.compatible)tell(detected.reason+L"，可手动选择安装目录");
    redraw();
}
void App::chooseEngineFolder() {
    blocked=true;
    Finally reset([this]{blocked=false;});
    auto initial=detected.file.empty()?fs::path(opt.lsFolder):detected.file.parent_path();
    auto p=pickFolder(hwnd,initial,L"选择包含 LosslessScaling.exe 和 Lossless.dll 的安装目录");
    if(p.empty())return;
    auto info=findLocalEngine(p.wstring());
    if(!info.compatible) {tell(info.reason+L"，请确认安装文件夹");return;}
    detected=info;lookedUp=true;opt.lsFolder=p.wstring();opt.engine=1;store();
}
void App::smooth() {
    if (clip.still()) return;
    if (clip.fps>=59.9) {tell(L"视频已经达到 60 帧/秒");return;}
    // Projects may contain a privacy mask. Route direct conversions through
    // the editor so the user can see every effect before exporting.
    if(clip.hasProject) {setupStudio();return;}
    enter(Page::Convert);
}
void App::pauseExport() {
    if (!exportSmooth || !job || job->cancel || (job->progress>=99 && !job->paused)) return;
    const auto time=clockNow();
    if (job->paused) {
        startExport+=time-pauseStarted;
        pauseStarted=0;
        job->paused=false;
    } else {
        pauseStarted=time;
        job->paused=true;
    }
    redraw();
}
void App::process(bool interpolate) {newExport(interpolate,false);}
void App::newExport(bool interpolate,bool studioJob) {
    if (worker.joinable()) return;
    if(studioJob && !mediaAvailable(desk.data.edits.backdrop)){
        tell(L"背景素材缺失，请打开「背景」重新选择后再导出");return;
    }
    exportGif=page==Page::Gif;
    exportStudio=studioJob;
    output60=interpolate;
    exportSmooth=interpolate||studioJob||exportGif;
    job=std::make_unique<Export>();
    job->begin=begin;job->end=end;job->mute=muting;
    job->interpolate=interpolate;
    if(exportGif)job->gif=gifSettings;
    if(studioJob) job->project=std::make_unique<Project>(desk.data);
    startExport=clockNow();pauseStarted=0;
    enter(Page::Exporting);
    SetTimer(hwnd,1,140,nullptr);
    worker=std::thread([window=hwnd,input=clip,o=opt,exportJob=job.get(),useVideo=exportSmooth]{
        if(useVideo) smoothVideo(input,o,*exportJob); else trimVideo(input,*exportJob,o.folder);
        PostMessageW(window,wmFinished,0,0);
    });
}
void App::onFinish() {
    if (worker.joinable()) worker.join();
    KillTimer(hwnd,1);
    if (page==Page::Exporting) {
        auto done=std::move(job);
        if (exiting) {DestroyWindow(hwnd);return;}
        if (!done->error.empty()) {enter(exportGif?Page::Gif:exportStudio?Page::Studio:Page::Result);showError(done->error);return;}
        if (done->result.file.empty()) {enter(exportGif?Page::Gif:exportStudio?Page::Studio:exportSmooth?Page::Convert:Page::Trim);tell(L"已取消，原片未改动");return;}
        present(done->result,true);
        tell(exportGif?L"GIF 动图已保存":output60?L"60 帧副本已保存":exportStudio?L"镜头副本已保存":L"剪辑副本已保存");
        if (IsIconic(hwnd)) FlashWindow(hwnd,TRUE);
        return;
    }
    restoreHome();
    if (!control.error.empty()) {showError(control.error);return;}
    if (control.result.file.empty()) return;
    present(control.result,true);
    if(!clip.png && clip.warning.empty() && clip.duration>=minShot) {
        if(opt.studio) setupStudio(true);
        else if(opt.autoSmooth && opt.fps<60)process(true);
    }
}
void App::enter(Page next) {
    bool layoutChanged=wide(page)!=wide(next);
    if(page==Page::TipImage && next!=page){movingAnchor=false;draftPointer={};artName.clear();}
    if(page==Page::Decor && next!=page) {
        KillTimer(hwnd,5);
        decor.reader.request_stop();decor.loading.reset();
        decor.walls.clear();decor.thumbs={};decor.drag=-1;
        decor.playing=decor.gallery=false;
    }
    if(!wide(next) && next!=Page::Gif)decor.clearFrame();
    if ((page==Page::Trim || page==Page::Studio || page==Page::Gif) && next!=page) {
        stopPlay();token++;pendingPreview=false;desk.drag=Drag::None;
    }
    if (next==Page::Home) {
        preview={};clip={};choices.clear();history.clear();inputs.clear();outputs.clear();cams.clear();
    }
    page=next;
    hits.clear();pop={};
    scroll=maximum=0;focus=hover=pressed=requestKey=-1;
    keyboardNav=bubble=dragStart=dragEnd=false;
    toast.clear();
    if(layoutChanged)expandStudio(wide(next));
    if(next==Page::Home)desk={};
    redraw();
}
void App::back() {
    if (!pop.items.empty()) {hideMenu();return;}
    if (requestKey>=0) {requestKey=-1;redraw();return;}
    switch(page) {
    case Page::Countdown:stop();return;
    case Page::Recording:case Page::Exporting:return;
    case Page::TipImage:enter(pointerGlobal?Page::Effects:Page::Studio);return;
    case Page::Decor:
        if(decor.sizing){decor.sizing=false;focus=hover=pressed=-1;keyboardNav=false;redraw();return;}
        if(decor.gallery){decor.gallery=false;decor.reader.request_stop();decor.loading.reset();KillTimer(hwnd,5);redraw();}
        else finishDecor(false);
        return;
    case Page::Studio:
        if(desk.mark){desk.mark=false;redraw();return;}
        if(desk.cursorPanel){desk.cursorPanel=false;redraw();return;}
        if(desk.reviewPanel){desk.reviewPanel=false;redraw();return;}
        if(confirmLeave())enter(Page::Result);
        return;
    case Page::Gif:enter(gifBack);return;
    case Page::Trim:case Page::Convert:enter(Page::Result);return;
    case Page::Engine:enter(engineBack);return;
    case Page::Keys:enter(Page::More);return;
    case Page::More:enter(Page::Settings);return;
    case Page::Error:enter(goBack);return;
    case Page::Result:if(returnTo==Page::Library) {library();return;}break;
    case Page::Home:ShowWindow(hwnd,SW_MINIMIZE);return;
    default:break;
    }
    enter(Page::Home);
}
void App::showError(const wstring& text) {
    if (page==Page::Recording || page==Page::Exporting || page==Page::Countdown) {
        MessageBoxW(hwnd,text.c_str(),L"轻帧录屏",MB_OK|MB_ICONWARNING);
        return;
    }
    failure=text;
    if (page!=Page::Error) goBack=page;
    enter(Page::Error);
}
void App::tell(wstring s) {
    toast=std::move(s);
    toastEnd=clockNow()+2200*ms;
    SetTimer(hwnd,2,2250,nullptr);redraw();
}
void App::store() {
    savePending=true;
    SetTimer(hwnd,4,250,nullptr);
    redraw();
}
int App::hit(Pt p) const {
    for(int i=int(hits.size())-1;i>=0;i--) if(hits[i].bounds.contains(p)) return i;
    return -1;
}
void App::move(Pt pt) {
    if(page==Page::TipImage && movingAnchor){placeAnchor(pt);return;}
    if(page==Page::Decor && decor.drag>=0){decorDrag(pt);return;}
    if (desk.drag!=Drag::None) {studioDrag(pt);return;}
    if (dragStart||dragEnd) {drag(pt);return;}
    if (!tracking) {
        TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,hwnd,0};
        TrackMouseEvent(&track);tracking=true;
    }
    int index=hit(pt);
    bool change=keyboardNav || index!=hover;
    cursor=pt;keyboardNav=false;
    if (change) {
        hover=index;bubble=false;
        KillTimer(hwnd,3);
        if(index>=0) SetTimer(hwnd,3,720,nullptr);
        redraw();
    }
}
void App::press(Pt pt) {
    cursor=pt; keyboardNav=bubble=false;
    KillTimer(hwnd,3);
    pressed=hit(pt);
    if (pressed<0 && !pop.items.empty()) {hideMenu();return;}
    if(page==Page::TipImage && draftPointer.art && pointerBounds.contains(pt)) {
        pressed=-1;movingAnchor=true;SetCapture(hwnd);placeAnchor(pt);return;
    }
    if(pop.items.empty() && page==Page::Decor && decorPress(pt))return;
    if(pop.items.empty() && page==Page::Studio && studioPress(pt))return;
    if (pop.items.empty() && ((page==Page::Trim && Box{22,289,410,51}.contains(pt))
         || (page==Page::Gif && Box{22,212,410,50}.contains(pt)))) {
        auto t=Tick((pt.x-34)*clip.duration/386);
        dragStart=abs(t-begin)<=abs(t-end);dragEnd=!dragStart;
        SetCapture(hwnd);drag(pt);return;
    }
    if (pressed>=0) {SetCapture(hwnd);redraw();return;}
    if(pt.y<57 || page==Page::Countdown || page==Page::Recording) {
        ReleaseCapture();
        SendMessageW(hwnd,WM_NCLBUTTONDOWN,HTCAPTION,GetMessagePos());
    }
}
void App::drag(Pt pt) {
    Tick at=std::clamp<Tick>(Tick((pt.x-34)*clip.duration/386),0,clip.duration);
    if (dragStart) {begin=std::min(at,end-200*ms);loadFrame(begin);}
    if (dragEnd) {end=std::max(at,begin+200*ms);loadFrame(end);}
    redraw();
}
void App::release(Pt pt) {
    int index=pressed;
    bool dragging=dragStart||dragEnd||desk.drag!=Drag::None||decor.drag>=0||movingAnchor;
    if(movingAnchor){placeAnchor(pt);movingAnchor=false;}
    if(page==Page::Decor && decor.drag>=0){decorDrag(pt);decor.drag=-1;}
    if(desk.drag!=Drag::None)studioDrag(pt,true);
    pressed=-1; dragStart=dragEnd=false;
    if (GetCapture()==hwnd) ReleaseCapture();
    if (!dragging && index>=0 && index==hit(pt)) {
        auto call=hits.at(index).call;
        if (call) call();
    }
    redraw();
}
void App::wheel(int d) {
    if(desk.drag!=Drag::None || movingAnchor || decor.drag>=0)return;
    if (!pop.items.empty()) pop.first=std::clamp(pop.first-d,0,std::max(0,int(pop.items.size())-9));
    else if(page==Page::Decor){
        if(decor.sizing)return;
        if(decor.gallery)loadThumbs(decor.first-d*6);
        else {
            for(int i=0;i<7;++i)if(decor.rails[i].contains(cursor)){decorNudge(i,d);return;}
            if(decor.surface.contains(cursor))decorNudge((GetKeyState(VK_CONTROL)&0x8000)?4:0,d*2);
        }
        return;
    }
    else if(page==Page::Studio){adjustRange(d);return;}
    else if (page==Page::Library || page==Page::Windows) scroll=std::clamp(scroll-d,0,maximum);
    else return;
    pressed=hover=focus=-1;bubble=false;redraw();
}

void App::onKey(int k) {
    if(k==VK_ESCAPE && (desk.drag!=Drag::None || movingAnchor || decor.drag>=0)) {
        desk.drag=Drag::None;movingAnchor=false;decor.drag=-1;pressed=-1;
        if(GetCapture()==hwnd)ReleaseCapture();
        redraw();return;
    }
    if (k==VK_ESCAPE) {back();return;}
    if(page==Page::Decor && decor.sizing &&
       (k==VK_TAB || k==VK_RETURN || k==VK_BACK || k==VK_DELETE || (k>='0' && k<='9') || (k>=VK_NUMPAD0&&k<=VK_NUMPAD9))) {
        canvasSizeKey(k);return;
    }
    if (requestKey>=0 && page==Page::Keys) {
        if (k>='A' && k<='Z') {
            for(int i=0;i<4;i++) if (i!=requestKey && opt.keys[i]==UINT(k)) {tell(L"这个字母已用于其他操作");return;}
            opt.keys[requestKey]=k;requestKey=-1;keymap();store();
        }
        return;
    }
    if (!pop.items.empty()) {
        if(k==VK_UP||k==VK_DOWN||k==VK_TAB) {
            int n=int(pop.items.size());
            pop.active=(pop.active+(k==VK_UP?-1:1)+n)%n;
            pop.first=std::clamp(pop.first,std::max(0,pop.active-8),pop.active);
            keyboardNav=true;redraw();
        } else if (k==VK_RETURN || k==VK_SPACE) select(pop.active);
        return;
    }
    if (k==VK_TAB && !hits.empty()) {
        int n=int(hits.size()),dir=(GetKeyState(VK_SHIFT)&0x8000)?-1:1;
        focus=focus<0?(dir>0?0:n-1):(focus+dir+n)%n;
        keyboardNav=true; bubble=false; redraw();
    } else if ((k==VK_RETURN || k==VK_SPACE) && keyboardNav && focus>=0 && focus<int(hits.size())) {
        auto callback=hits[focus].call;if(callback)callback();redraw();
    } else if (k==VK_RETURN && page==Page::Home) request(false);
    else if ((k==VK_UP || k==VK_DOWN) && (page==Page::Windows || page==Page::Library)) wheel(k==VK_UP?1:-1);
    else if (k==VK_SPACE && page==Page::Recording) hotkey(1);
    else if (k==VK_SPACE && page==Page::Exporting) pauseExport();
    else if(page==Page::TipImage) {
        if(k==VK_RETURN && draftPointer.art)commitPointer();
        else if(k=='O')pickArt();
        else if(draftPointer.art && (k==VK_LEFT || k==VK_RIGHT || k==VK_UP || k==VK_DOWN)){
            auto& s=draftPointer;
            s.hotX=std::clamp(s.hotX+((k==VK_RIGHT)-(k==VK_LEFT))/float(s.art->w),0.f,1.f);
            s.hotY=std::clamp(s.hotY+((k==VK_DOWN)-(k==VK_UP))/float(s.art->h),0.f,1.f);
            redraw();
        }
    }
    else if(page==Page::Decor)decorKey(k);
    else if(page==Page::Studio) studioKey(k);
}
void App::shortcut(int i) {
    requestKey=i;redraw();
}
void App::unbind() {
    for(int k=0;k<4;k++) {
        if (keys[k]) UnregisterHotKey(hwnd,100+k);
        keys[k]=false;
    }
    UnregisterHotKey(hwnd,104);
}
void App::keymap() {
    unbind();
    if (!opt.shortcuts) return;
    for(int k=0;k<4;k++) keys[k]=RegisterHotKey(hwnd,100+k,MOD_CONTROL|MOD_ALT|MOD_NOREPEAT,opt.keys[k])!=FALSE;
}
wstring App::keytext(int i) const {return L"Ctrl + Alt + "+wstring(1,wchar_t(opt.keys[i]));}
void App::hotkey(int n) {
    if (chooseActive || blocked || !IsWindowEnabled(hwnd)) return;
    if (page==Page::Countdown) {if(n==0||n==4) stop();return;}
    if (page==Page::Recording) {
        if(n==0) stop();
        else if (n==1 && control.ready && !control.finish) control.pause=!control.pause;
        else if (n==2 && control.ready && !control.pause && !control.hiddenTarget) control.manual=true;
        redraw();return;
    }
    if (page==Page::Home && pop.items.empty() && (n==0 || n==3)) request(n==3);
}
void App::request(bool png) {
    if (worker.joinable() || chooseActive || page!=Page::Home) return;
    if(!png && !mediaAvailable(opt.backdrop)){
        enter(Page::Effects);openDecor();tell(L"背景文件已移动，请重新选择或关闭背景");return;
    }
    if (!validate(target)) {
        if (target.mode==Mode::Window) {listWindows();tell(L"窗口已关闭或最小化，请重新选择");}
        else {
            auto ds=displays(); if (!ds.empty()) target=ds.front();
            tell(L"显示器有变化，请确认范围后再开始");
        }
        return;
    }
    if (IsIconic(hwnd)) ShowWindow(hwnd,SW_RESTORE);
    GetWindowRect(hwnd,&placement);
    shooting=png;control.reset();minimizedByUser=false;
    if (!png && opt.countdown>0) {
        counter=opt.countdown;
        deadline=clockNow()+counter*sec;
        enter(Page::Countdown);
        RegisterHotKey(hwnd,104,MOD_NOREPEAT,VK_ESCAPE);
        layout(true);
        SetTimer(hwnd,1,50,nullptr);
    } else start();
}
void App::start() {
    UnregisterHotKey(hwnd,104);
    enter(Page::Recording);
    screenGuard=SetWindowDisplayAffinity(hwnd,WDA_EXCLUDEFROMCAPTURE)!=FALSE;
    if (!shooting) tray(true);
    bool canHide=trayVisible || keys[0];
    if (shooting || ((!opt.toolbar || !screenGuard) && canHide)) {
        ShowWindow(hwnd,SW_HIDE);
        minimizedByUser=!shooting;
    } else layout(true);
    if (!shooting && !screenGuard && !canHide && target.mode!=Mode::Window) {
        restoreHome();
        fail(L"无法隐藏悬浮条且没有停止快捷键。请启用快捷键后再试。");
    }
    DwmFlush();
    SetTimer(hwnd,1,100,nullptr);
    worker=std::thread([t=target,o=opt,still=shooting,window=hwnd,state=&control]{
        capture(t,o,*state,still);
        PostMessageW(window,wmFinished,0,0);
    });
}
void App::stop() {
    if(page==Page::Countdown) {restoreHome();return;}
    if(page==Page::Recording) {control.finish=true;redraw();}
}
void App::restoreHome() {
    KillTimer(hwnd,1);
    UnregisterHotKey(hwnd,104);
    if (screenGuard) SetWindowDisplayAffinity(hwnd,WDA_NONE);
    screenGuard=false;
    tray(false);
    enter(Page::Home);
    layout(false);
    minimizedByUser=false; shooting=false;
    SetForegroundWindow(hwnd);
}
void App::tray(bool show) {
    NOTIFYICONDATAW ni{};
    ni.cbSize=sizeof(ni);ni.hWnd=hwnd;ni.uID=1;
    if (!show) {
        if(trayVisible) Shell_NotifyIconW(NIM_DELETE,&ni);
        trayVisible=false;return;
    }
    ni.uFlags=NIF_MESSAGE|NIF_TIP|NIF_ICON;
    ni.uCallbackMessage=wmTray;
    ni.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(101));
    wstring text=L"轻帧录屏   ";
    if (control.saving||control.finish) text+=L"正在保存";
    else if (!control.ready) text+=L"准备中";
    else text+=(control.pause||control.hiddenTarget ? L"已暂停  " : L"录制中  ")+timeText(control.elapsed);
    wcscpy_s(ni.szTip,text.c_str());
    if (!Shell_NotifyIconW(trayVisible?NIM_MODIFY:NIM_ADD,&ni)) {
        trayVisible=false;
        if (page==Page::Recording && minimizedByUser) showBar();
    } else trayVisible=true;
}
void App::hideBar() {
    if (!trayVisible && !keys[0]) return;
    minimizedByUser=true;
    ShowWindow(hwnd,SW_HIDE);
}
void App::showBar() {
    if (page!=Page::Recording || shooting) return;
    if (!screenGuard && target.mode!=Mode::Window) {trayMenu();return;}
    minimizedByUser=false;
    layout(true);
}
void App::trayMenu() {
    auto menu=CreatePopupMenu();
    if (!menu) return;
    Finally remove([menu]{DestroyMenu(menu);});
    if (screenGuard || target.mode==Mode::Window)
        AppendMenuW(menu,MF_STRING,1,IsWindowVisible(hwnd)?L"隐藏悬浮条":L"显示悬浮条");
    AppendMenuW(menu,MF_STRING,2,control.pause?L"继续录制":L"暂停录制");
    if(opt.mic) AppendMenuW(menu,MF_STRING,3,control.micMuted?L"恢复麦克风":L"麦克风静音");
    if(opt.loopback) AppendMenuW(menu,MF_STRING,4,control.systemMuted?L"恢复系统声音":L"关闭系统声音");
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    AppendMenuW(menu,MF_STRING,5,L"停止并保存");
    POINT p{};GetCursorPos(&p);
    SetForegroundWindow(hwnd);
    int k=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,hwnd,nullptr);
    if (k==1) {if(IsWindowVisible(hwnd))hideBar();else showBar();}
    if (k==2) hotkey(1);
    if (k==3) control.micMuted=!control.micMuted;
    if (k==4) control.systemMuted=!control.systemMuted;
    if (k==5) stop();
    PostMessageW(hwnd,WM_NULL,0,0);
}
void App::tick() {
    Tick now=clockNow();
    if (page==Page::Countdown) {
        if(now>=deadline) {start();return;}
        auto next=int((deadline-now+sec-1)/sec);
        if (counter!=next) {counter=next;redraw();}
    } else if (page==Page::Recording) {
        if (trayVisible && now-lastUpdate>sec) {tray(true);lastUpdate=now;}
        if (IsWindowVisible(hwnd)) redraw();
    } else if (page==Page::Exporting) redraw();
}
} // namespace qf
