#include "ui.hpp"

namespace qf {
void App::beginMenu(Box anchor,vector<Choice> items,std::function<void(int)> pick) {
    if (items.empty()) return;
    // Side panels are drawn in local coordinates when the editor grows.
    if(page==Page::Studio||page==Page::TipImage)anchor=anchor.offset(frame.w-studioSize.w,0);
    pop.items=std::move(items);pop.anchor=anchor;pop.pick=std::move(pick);
    pop.active=0;
    for(int i=0;i<int(pop.items.size());i++) if(pop.items[i].selected) pop.active=i;
    pop.first=std::clamp(pop.active-4,0,std::max(0,int(pop.items.size())-pop.capacity));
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
    if (ds.empty()) fail(tr(L"没有可用的显示器。"));
    vector<Choice> items;
    for (auto& d:ds) items.push_back({d.title+(d.primary?tr(L"  ·  主屏幕  "):L"  ·  ")+dimsText(d.size()),d.monitor==target.monitor});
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
    if (!validate(t)) {listWindows();tell(tr(L"请先还原窗口，或重新选择"));return;}
    target=t;boardSelected=false;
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
    if (selected) {target=*selected;boardSelected=false;}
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
    list.push_back({which==2?tr(L"默认摄像头"):tr(L"跟随系统默认"),selected->empty()});
    for (auto& d:ds) list.push_back({d.name,d.id==*selected});
    beginMenu(anchor,std::move(list),[this,selected,ds](int i){
        *selected=i==0?L"":ds.at(i-1).id;
        store();
    });
}
namespace {
INT_PTR CALLBACK topicDialog(HWND dialog,UINT msg,WPARAM wp,LPARAM lp) {
    if(msg==WM_INITDIALOG){
        SetWindowTextW(dialog,tr(L"录制主题"));
        SetDlgItemTextW(dialog,204,tr(L"用于之后的录制。留空可恢复自动识别。"));
        SetDlgItemTextW(dialog,203,tr(L"恢复自动"));
        SetDlgItemTextW(dialog,IDOK,tr(L"确定"));
        SetDlgItemTextW(dialog,IDCANCEL,tr(L"取消"));
        auto text=reinterpret_cast<wchar_t*>(lp);
        SetWindowLongPtrW(dialog,DWLP_USER,lp);
        SendDlgItemMessageW(dialog,202,EM_SETLIMITTEXT,42,0);
        SetDlgItemTextW(dialog,202,text);
        return TRUE;
    }
    if(msg!=WM_COMMAND)return FALSE;
    switch(LOWORD(wp)){
    case 203:
        SetDlgItemTextW(dialog,202,L"");
        SetFocus(GetDlgItem(dialog,202));
        return TRUE;
    case IDOK:
        GetDlgItemTextW(dialog,202,reinterpret_cast<wchar_t*>(GetWindowLongPtrW(dialog,DWLP_USER)),43);
        [[fallthrough]];
    case IDCANCEL:
        EndDialog(dialog,LOWORD(wp));return TRUE;
    }
    return FALSE;
}
}
void App::editTopic() {
    wchar_t text[43]{};
    wcsncpy_s(text,opt.topic.c_str(),_TRUNCATE);
    blocked=true;
    Finally reset([this]{blocked=false;});
    auto result=DialogBoxParamW(instance,MAKEINTRESOURCEW(201),hwnd,topicDialog,reinterpret_cast<LPARAM>(text));
    if(result==-1)fail(tr(L"无法打开录制主题设置。"));
    if(result!=IDOK)return;
    opt.topic=safeSubject(text);
    store();
    tell(opt.topic.empty()?tr(L"已恢复自动识别内容"):tr(L"已保存录制主题"));
}
void App::changeFolder() {
    blocked=true;
    Finally reset([this]{blocked=false;});
    auto p=pickFolder(hwnd,opt.folder);
    if (!p.empty()) {
        opt.folder=p;
        store();
        tell(tr(L"保存位置已更新"));
    }
}
void App::openFolder() {
    fs::create_directories(opt.folder);
    reveal(opt.folder,false);
}
void App::filterLibrary(int kind) {
    filter=kind;
    visibleFiles.clear();
    for(size_t i=0;i<fileKinds.size();i++){
        if(!filter || filter==fileKinds[i] || (filter==1 && fileKinds[i]==2))visibleFiles.push_back(i);
    }
    resetHits();scroll=libraryScroll=0;redraw();
}
void App::library() {
    const int saved=page==Page::Library?scroll:libraryScroll;
    history=recent(opt.folder);
    fileKinds.clear();
    for(auto& path:history){
        std::error_code ec;
        int kind=path.extension()==L".png"?3:path.extension()==L".gif"?4:fs::is_regular_file(focusPath(path),ec)?2:1;
        fileKinds.push_back(kind);
    }
    enter(Page::Library);filterLibrary(filter);scroll=saved;
}
void App::file(const fs::path& p,bool fromLibrary) {
    if (p.empty()) return;
    if (!fs::is_regular_file(p)) fail(tr(L"未找到这个文件，可能已被移动或删除。"));
    if(page==Page::Library)libraryScroll=scroll;
    returnTo=fromLibrary?Page::Library:Page::Home;
    Clip c; c.file=p;
    auto extension=p.extension();
    bool project=!_wcsicmp(extension.c_str(),L".qfz");
    if(project) {
        c.file.replace_extension();
        if(_wcsicmp(c.file.extension().c_str(),L".mp4") || !fs::is_regular_file(c.file))
            fail(tr(L"未找到配套原片 ")+c.file.filename().wstring()+tr(L"。请将 MP4 和同名 .mp4.qfz 文件放在一起。"));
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
            c.warning=tr(L"已写入视频，预览不可用。")+describe();
        }
    }
    onResult=saved;
    if (saved) returnTo=Page::Home;
    token++;previewTime=0;
    preview=std::move(frameImage);
    clip=std::move(c);clipFps=0;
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
    const int cap=previewLimit();
    decode=std::thread([this,id,file,when,running,cap,window=hwnd]{
        auto show=[&](Image&& frame,Tick t) {
            {std::lock_guard lock(previewGuard);decoded=std::move(frame);gotToken=id;decodedTime=t;previewIssue.clear();}
            if(running)PostMessageW(window,wmFrame,0,0);
        };
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            Finally release([]{winrt::uninit_apartment();});
            if(running)playPreview(file,when,stopPreview,show);
            else show(readVideo(file,when,cap),when);
        } catch (...) {
            std::lock_guard lock(previewGuard);gotToken=id;decoded={};previewIssue=tr(L"此处预览不可用");
        }
        {std::lock_guard lock(previewGuard);
            if(running && gotToken!=id) {gotToken=id;decoded={};}
        }
        decoding=false;
        PostMessageW(window,wmFrame,0,0);
    });
}
void App::edit() {
    if (clip.duration<200*ms) {tell(tr(L"片段太短，无法裁剪"));return;}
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
    if(choose && !detected.compatible)tell(detected.reason+tr(L"，可手动选择安装目录"));
    redraw();
}
void App::chooseEngineFolder() {
    blocked=true;
    Finally reset([this]{blocked=false;});
    auto initial=detected.file.empty()?fs::path(opt.lsFolder):detected.file.parent_path();
    auto p=pickFolder(hwnd,initial,tr(L"选择包含 LosslessScaling.exe 和 Lossless.dll 的安装目录"));
    if(p.empty())return;
    auto info=findLocalEngine(p.wstring());
    if(!info.compatible) {tell(info.reason+tr(L"，请确认安装文件夹"));return;}
    detected=info;lookedUp=true;opt.lsFolder=p.wstring();opt.engine=1;store();
}
int App::targetFrames() const {
    return higherRate(clip.fps,clipFps)?clipFps:suggestRate(clip.fps,opt.smoothFps);
}
void App::showRates(){
    if(page!=Page::Settings && page!=Page::Studio && page!=Page::Convert)return;
    if(page==Page::Studio){
        if(desk.drag!=Drag::None || desk.mark){tell(tr(L"请先完成当前编辑，或按 Esc 取消"));return;}
        stopPlay();
    }
    resetHits();toast.clear();
    rates={};rates.open=true;rates.defaults=page==Page::Settings;
    rates.value=to_wstring(rates.defaults?opt.smoothFps:targetFrames());
    redraw();
}
void App::closeRates(bool accept) {
    if(!rates.open)return;
    if(accept){
        auto fps=rates.number();
        if(!higherRate(rates.defaults?0:clip.fps,fps))return;
        if(!rates.defaults)clipFps=fps;
        if(rates.defaults || rates.remember){opt.smoothFps=fps;store();}
    }
    rates={};resetHits();redraw();
}
void App::shiftRate(int delta){
    int floor=minOutputFps;
    if(!rates.defaults)while(floor<maxOutputFps && !higherRate(clip.fps,floor))++floor;
    rates.value=to_wstring(std::clamp(rates.number()+delta,floor,maxOutputFps));
    rates.overwrite=true;redraw();
}
void App::typeRate(int key) {
    if(key==VK_ESCAPE){closeRates(false);return;}
    if(key==VK_TAB && !hits.empty()){
        const auto size=int(hits.size());
        int dir=(GetKeyState(VK_SHIFT)&0x8000)?-1:1;
        focus=focus<0?(dir>0?0:size-1):(focus+dir+size)%size;
        keyboardNav=true;bubble=false;redraw();return;
    }
    if(key==VK_RETURN || key==VK_SPACE){
        if(keyboardNav && focus>=0 && focus<int(hits.size())){
            auto action=hits[focus].call;if(action)action();
        } else if(key==VK_RETURN)closeRates(true);
        redraw();return;
    }
    focus=-1;keyboardNav=bubble=false;
    if(key==VK_UP || key==VK_RIGHT){shiftRate(1);return;}
    if(key==VK_DOWN || key==VK_LEFT){shiftRate(-1);return;}
    auto& value=rates.value;
    if(key==VK_DELETE || key==VK_BACK){
        if(rates.overwrite || key==VK_DELETE)value.clear();
        else if(!value.empty())value.pop_back();
    } else {
        if(key>=VK_NUMPAD0 && key<=VK_NUMPAD9)key='0'+key-VK_NUMPAD0;
        if(key<'0' || key>'9')return;
        if(rates.overwrite || value==L"0")value.clear();
        if(value.size()<3)value+=wchar_t(key);
    }
    rates.overwrite=false;redraw();
}

void App::reportProgress() {
    if(!hwnd || !IsWindow(hwnd))return;
    if(page!=Page::Exporting||!job){
        if(taskbar)taskbar->SetProgressState(hwnd,TBPF_NOPROGRESS);
        if(lastProgress!=-1)SetWindowTextW(hwnd,L"WinkNya");
        taskbar=nullptr;lastProgress=-1;return;
    }
    const int done=std::clamp(job->progress.load(),0,100);
    const bool paused=job->paused,canceled=job->cancel;
    const int current=done+(canceled?300:paused?150:0);
    if(lastProgress==current)return;
    if(lastProgress<0 && !taskbar) {
        if(SUCCEEDED(CoCreateInstance(CLSID_TaskbarList,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(taskbar.put()))) &&
            FAILED(taskbar->HrInit()))taskbar=nullptr;
    }
    lastProgress=current;
    wstring title=canceled?tr(L"正在取消"):paused?tr(L"已暂停"):interpolating?tr(L"正在补帧"):tr(L"正在导出");
    title+=L"  "+to_wstring(done)+L"%  ·  WinkNya";
    SetWindowTextW(hwnd,title.c_str());
    if(taskbar) {
        if(canceled)taskbar->SetProgressState(hwnd,TBPF_NOPROGRESS);
        else {
            if(done || paused)taskbar->SetProgressValue(hwnd,done,100);
            taskbar->SetProgressState(hwnd,paused?TBPF_PAUSED:done?TBPF_NORMAL:TBPF_INDETERMINATE);
        }
    }
}

void App::smooth() {
    if (clip.still()) return;
    if (!targetFrames()) {tell(tr(L"视频已达到 240 帧/秒，暂不需要补帧"));return;}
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
    reportProgress();redraw();
}
void App::process(bool interpolate) {newExport(interpolate,false);}
void App::newExport(bool interpolate,bool studioJob) {
    if (worker.joinable()) return;
    if(interpolate && !targetFrames()){tell(tr(L"请选择高于原片的目标帧率"));return;}
    if(studioJob && !mediaAvailable(desk.data.edits.backdrop)){
        tell(tr(L"背景素材缺失，请打开「背景」重新选择后再导出"));return;
    }
    exportGif=page==Page::Gif;
    exportStudio=studioJob;
    interpolating=interpolate;
    exportFps=interpolate?targetFrames():0;
    exportSmooth=interpolate||studioJob||exportGif;
    job=std::make_unique<Export>();
    job->begin=begin;job->end=end;job->mute=muting;
    job->interpolate=interpolate;
    job->trim=!exportSmooth && (clip.codec>0 || opt.exportCodec>0 || opt.bitrateMbps>0);
    if(exportGif)job->gif=gifSettings;
    if(studioJob) job->project=std::make_unique<Project>(desk.data);
    startExport=clockNow();pauseStarted=0;
    enter(Page::Exporting);
    SetTimer(hwnd,1,140,nullptr);
    reportProgress();
    auto output=opt;
    if(interpolate)output.smoothFps=exportFps;
    worker=std::thread([window=hwnd,input=clip,o=std::move(output),exportJob=job.get(),useVideo=exportSmooth]{
        if(useVideo || exportJob->trim) smoothVideo(input,o,*exportJob); else trimVideo(input,*exportJob,o.folder,o.storage);
        PostMessageW(window,wmFinished,0,0);
    });
}
void App::onFinish() {
    if (worker.joinable()) worker.join();
    KillTimer(hwnd,1);
    if (page==Page::Exporting) {
        auto done=std::move(job);reportProgress();
        if (exiting) {DestroyWindow(hwnd);return;}
        if (!done->error.empty()) {enter(exportGif?Page::Gif:exportStudio?Page::Studio:Page::Result);showError(done->error);return;}
        if (done->result.file.empty()) {enter(exportGif?Page::Gif:exportStudio?Page::Studio:exportSmooth?Page::Convert:Page::Trim);tell(tr(L"已取消，原片未改动"));return;}
        present(done->result,true);
        tell(exportGif?tr(L"GIF 动图已保存"):interpolating?to_wstring(exportFps)+tr(L" 帧副本已保存"):exportStudio?tr(L"镜头副本已保存"):tr(L"剪辑副本已保存"));
        if (IsIconic(hwnd)) FlashWindow(hwnd,TRUE);
        return;
    }
    bool board=inBoard();
    if(board && !boardWarning.empty() && control.result.warning.empty())
        control.result.warning=boardWarning;
    if(fromDesk && control.result.file.empty() && sketch.white) {
        auto message=control.error.empty()?boardWarning:control.error;
        resumeDesk();
        boardDisplayChanged();
        if(!message.empty())tell(message);
        return;
    }
    restoreHome();
    if (!control.error.empty()) {showError(control.error);return;}
    if (control.result.file.empty()) return;
    present(control.result,true);
    if(!clip.png && clip.warning.empty() && clip.duration>=minShot) {
        if(!board && opt.studio) setupStudio(true);
        else if(opt.autoSmooth && higherRate(clip.fps,opt.smoothFps))process(true);
    }
}
void App::enter(Page next) {
    endMotion();
    if(next==Page::Settings && page==Page::Home)settingsTab=0;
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
        preview={};clip={};choices.clear();history.clear();visibleFiles.clear();fileKinds.clear();filter=libraryScroll=0;
        inputs.clear();outputs.clear();cams.clear();
    }
    if(next!=Page::Studio)desk.cinema=false;
    page=next;rates={};
    resetHits();
    scroll=maximum=0;requestKey=-1;
    dragStart=dragEnd=false;
    toast.clear();
    if(layoutChanged)expandStudio(wide(next));
    if(next==Page::Home)desk={};
    redraw();
}
void App::back() {
    if(reading){cancelRead();return;}
    if (!pop.items.empty()) {hideMenu();return;}
    if (requestKey>=0) {requestKey=-1;redraw();return;}
    switch(page) {
    case Page::Countdown:stop();return;
    case Page::BoardDesk:leaveBoard();return;
    case Page::Recording:case Page::Exporting:return;
    case Page::TipImage:enter(pointerGlobal?Page::Effects:Page::Studio);return;
    case Page::Decor:
        if(decor.sizing){decor.sizing=false;focus=hover=pressed=-1;keyboardNav=false;redraw();return;}
        if(decor.gallery){decor.gallery=false;decor.reader.request_stop();decor.loading.reset();KillTimer(hwnd,5);redraw();}
        else finishDecor(false);
        return;
    case Page::Studio:
        if(desk.cinema){toggleCinema();return;}
        if(desk.mark){desk.mark=false;redraw();return;}
        if(desk.cursorPanel){desk.cursorPanel=false;redraw();return;}
        if(desk.reviewPanel){desk.reviewPanel=false;redraw();return;}
        if(confirmLeave())enter(Page::Result);
        return;
    case Page::Gif:enter(gifBack);return;
    case Page::Trim:case Page::Convert:enter(Page::Result);return;
    case Page::Encoding:case Page::Engine:enter(engineBack);return;
    case Page::Storage:case Page::Keys:settingsTab=2;enter(Page::Settings);return;
    case Page::Error:enter(goBack);return;
    case Page::Result:if(returnTo==Page::Library) {library();return;}break;
    case Page::Home:
        if(boardSelected){boardSelected=false;resetHits();redraw();return;}
        ShowWindow(hwnd,SW_MINIMIZE);return;
    default:break;
    }
    enter(Page::Home);
}
void App::showError(const wstring& text) {
    if (page==Page::Recording || page==Page::BoardDesk || page==Page::Exporting || page==Page::Countdown) {
        MessageBoxW(hwnd,text.c_str(),L"WinkNya",MB_OK|MB_ICONWARNING);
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
    // A guide follows the pointer without seeking or waking the video decoder.
    if(!change && pt.x!=cursor.x && !guidePending && onRuler(pt))
        guidePending=SetTimer(hwnd,6,32,nullptr)!=0;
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
    if(rates.open){
        if(pressed>=0)SetCapture(hwnd);
        else if(pt.y<57 && !wide(page))SendMessageW(hwnd,WM_NCLBUTTONDOWN,HTCAPTION,GetMessagePos());
        redraw();return;
    }
    if (pressed<0 && !pop.items.empty()) {hideMenu();return;}
    if(page==Page::TipImage && draftPointer.art && pointerBounds.contains(pt)) {
        pressed=-1;movingAnchor=true;SetCapture(hwnd);placeAnchor(pt);return;
    }
    if(pop.items.empty() && page==Page::Decor && decorPress(pt))return;
    if(pop.items.empty() && page==Page::Studio && studioPress(pt))return;
    if (pop.items.empty() && ((page==Page::Trim && trimRange.contains(pt))
         || (page==Page::Gif && gifRange.contains(pt)))) {
        auto t=Tick((pt.x-34)*clip.duration/386);
        dragStart=abs(t-begin)<=abs(t-end);dragEnd=!dragStart;
        SetCapture(hwnd);drag(pt);return;
    }
    if (pressed>=0) {SetCapture(hwnd);redraw();return;}
    if(pt.y<57 || page==Page::Countdown || page==Page::Recording || page==Page::BoardDesk) {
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
    if(rates.open || !d)return;
    if(desk.drag!=Drag::None || movingAnchor || decor.drag>=0)return;
    if(sheetVisible()){movePage(d>0?-1:1);return;}
    if (!pop.items.empty()) pop.first=std::clamp(pop.first-d,0,std::max(0,int(pop.items.size())-pop.capacity));
    else if(page==Page::Decor){
        if(decor.sizing)return;
        if(decor.gallery)loadThumbs(decor.first-d*6);
        else {
            for(int i=0;i<7;++i)if(decor.rails[i].contains(cursor)){decorNudge(i,d);return;}
            if(decor.surface.contains(cursor))decorNudge((GetKeyState(VK_CONTROL)&0x8000)?4:0,d*2);
        }
        return;
    }
    else if(page==Page::Studio){if(!desk.cinema)adjustRange(d);return;}
    else if (page==Page::Library || page==Page::Windows) scroll=std::clamp(scroll-d,0,maximum);
    else return;
    pressed=hover=focus=-1;bubble=false;redraw();
}

void App::onKey(int k) {
    if(sketchKey(k))return;
    if(rates.open){typeRate(k);return;}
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
    if(requestKey>=0 && page==Page::Keys) {
        if(k==VK_CONTROL || k==VK_MENU || k==VK_SHIFT || k==VK_LWIN || k==VK_RWIN)return;
        auto down=[](int vk){return (GetKeyState(vk)&0x8000)!=0;};
        if(down(VK_LWIN) || down(VK_RWIN))return;
        UINT mods=(down(VK_CONTROL)?MOD_CONTROL:0)|(down(VK_SHIFT)?MOD_SHIFT:0)|(down(VK_MENU)?MOD_ALT:0);
        assignKey({UINT(k),mods});return;
    }
    if (!pop.items.empty()) {
        if(k==VK_UP||k==VK_DOWN||k==VK_TAB) {
            int n=int(pop.items.size());
            pop.active=(pop.active+(k==VK_UP?-1:1)+n)%n;
            pop.first=std::clamp(pop.first,std::max(0,pop.active+1-pop.capacity),pop.active);
            keyboardNav=true;redraw();
        } else if (k==VK_RETURN || k==VK_SPACE) select(pop.active);
        return;
    }
    if(k==VK_F11 && wide(page) && !movingAnchor && desk.drag==Drag::None && decor.drag<0){maximize();return;}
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
    requestKey=requestKey==i?-1:i;
    toast.clear();redraw();
}
void App::assignKey(Binding b) {
    if(page!=Page::Keys || requestKey<0 || requestKey>=ShortcutCount)return;
    if(!b.valid()){
        tell(tr(L"请按功能键或组合键，F12 和 Alt + F4 不可用"));return;
    }
    int id=requestKey;
    for(int i=0;i<ShortcutCount;i++)if(i!=id && opt.keys[i]==b) {
        if((i==RecordStart && id==RecordStop) || (i==RecordStop && id==RecordStart))continue;
        tell(tr(L"这个组合已用于其他操作，请换一个"));return;
    }
    auto before=opt.keys[id];
    opt.keys[id]=b;
    keymap();
    if(opt.shortcuts && !keys[id]) {
        opt.keys[id]=before;
        keymap();
        tell(tr(L"快捷键被占用，已保留原设置"));return;
    }
    requestKey=-1;store();toast.clear();redraw();
}
void App::unbind() {
    for(int k=0;k<ShortcutCount;k++) {
        if(keys[k] && (k!=RecordStop || !registeredTogether))UnregisterHotKey(hwnd,100+k);
        keys[k]=false;
    }
    registeredTogether=false;
    UnregisterHotKey(hwnd,100+ShortcutCount);
}
void App::keymap() {
    unbind();
    if(!opt.shortcuts)return;
    registeredTogether=opt.sharedRecordKey();
    for(int k=0;k<ShortcutCount;k++) {
        const auto b=opt.keys[k];
        if(k==RecordStop && registeredTogether)keys[k]=keys[RecordStart];
        else keys[k]=b.valid() && RegisterHotKey(hwnd,100+k,b.mods|MOD_NOREPEAT,b.key)!=FALSE;
    }
}
wstring App::keytext(int i) const {return opt.keys.at(i).label();}
wstring App::shortcutConflict() const {
    if(!opt.shortcuts)return {};
    const wchar_t* const labels[]={tr(L"开始录制"),tr(L"暂停"),tr(L"放大"),tr(L"截图"),tr(L"停止录制")};
    wstring label;
    int count=0;
    for(int id:{RecordStop,RecordStart,RecordPause,ManualZoom,SaveShot}) {
        if(keys[id] || (id==RecordStart && opt.sharedRecordKey()))continue;
        if(!count++)label=id==RecordStop && opt.sharedRecordKey()?tr(L"开始和停止"):labels[id];
    }
    if(!count)return {};
    if(count>1)label+=tr(L"等 ")+to_wstring(count)+tr(L" 项");
    return label+tr(L"快捷键已占用");
}
void App::globalKey(int id,LPARAM lp) {
    if(id==ShortcutCount) {
        if(page==Page::Countdown && HIWORD(lp)==VK_ESCAPE)stop();
        return;
    }
    // Reject queued messages from a previous assignment. A previously registered
    // key pressed while rebinding must be captured rather than acted upon.
    if(id<0 || id>=ShortcutCount || !keys[id] || !opt.shortcuts)return;
    const auto b=opt.keys[id];
    if(HIWORD(lp)!=b.key || (UINT(LOWORD(lp))&~UINT(MOD_NOREPEAT))!=b.mods)return;
    if(page==Page::Keys && requestKey>=0){assignKey(b);return;}
    hotkey(id);
}
void App::hotkey(int n) {
    if (chooseActive || blocked || !IsWindowEnabled(hwnd)) return;
    bool finish=n==RecordStop || (n==RecordStart && opt.sharedRecordKey());
    if (page==Page::Countdown) {if(finish)stop();return;}
    if (page==Page::BoardDesk) {
        if(n==RecordStart || n==SaveShot)request(n==SaveShot);
        return;
    }
    if (page==Page::Recording) {
        if(finish)stop();
        else if (n==RecordPause && control.ready && !control.finish) control.pause=!control.pause;
        else if (n==ManualZoom && !inBoard() && !sketch.editing && control.ready && !control.pause && !control.hiddenTarget) control.manual=true;
        redraw();return;
    }
    if (page==Page::Home && pop.items.empty() && (n==RecordStart || n==SaveShot))request(n==SaveShot);
}
void App::request(bool png) {
    if(reading){tell(tr(L"请等页面准备好再录制"));return;}
    if(worker.joinable() || chooseActive || (page!=Page::Home && page!=Page::BoardDesk))return;
    if(page==Page::BoardDesk) {
        if(png){boardFile();return;}
        if(!validate(boardTarget)){tell(tr(L"显示器已变化，请先保存板书"));return;}
        if(!sketch.white || !sketch.editing)return;
        fromDesk=true;control.reset(true);sketch.folded=false;
        if(opt.countdown>0)setCountdown();else start();
        return;
    }
    if(boardSelected && png){tell(tr(L"点「先写」进入白板后可保存图片"));return;}
    if(!boardSelected && !png && !mediaAvailable(opt.backdrop)){
        enter(Page::Effects);openDecor();tell(tr(L"背景文件已移动，请重新选择或关闭背景"));return;
    }
    if(boardSelected) {
        if(!checkBoard())return;
    } else if (!validate(target)) {
        if (target.mode==Mode::Window) {listWindows();tell(tr(L"窗口已关闭或最小化，请重新选择"));}
        else {
            auto ds=displays(); if (!ds.empty()) target=ds.front();
            tell(tr(L"显示器有变化，请确认范围后再开始"));
        }
        return;
    }
    if (IsIconic(hwnd)) ShowWindow(hwnd,SW_RESTORE);
    GetWindowRect(hwnd,&placement);
    fromDesk=false;shooting=png;control.reset();minimizedByUser=false;
    if(boardSelected)control.board=allowScreen?BoardSession::WithScreen:BoardSession::WhiteOnly;
    if (!png && opt.countdown>0)setCountdown();else start();
}
void App::resumeDesk() {
    KillTimer(hwnd,1);UnregisterHotKey(hwnd,100+ShortcutCount);
    tray(false);fromDesk=false;
    control.reset(true);control.ready=true;
    enter(Page::BoardDesk);layout(true);
    SetTimer(hwnd,1,100,nullptr);
    SetForegroundWindow(hwnd);
}
void App::start() {
    boardWarning.clear();
    UnregisterHotKey(hwnd,100+ShortcutCount);
    enter(Page::Recording);
    try {
        if(!screenGuard && control.board!=BoardSession::WhiteOnly)
            screenGuard=SetWindowDisplayAffinity(hwnd,WDA_EXCLUDEFROMCAPTURE)!=FALSE;
        if(inBoard()) {
            if(!validate(boardTarget))fail(tr(L"白板显示器已变化，请确认后重试。"));
            if(!fromDesk)sketch.begin(*this,true);
            if(!sketch.white || !sketch.editing)fail(tr(L"白板未准备好，已取消录制。"));
            // The ordinary "hide recording controls" preference must never
            // strand someone behind an opaque whiteboard with no way out.
            layout(true);SetForegroundWindow(hwnd);
        } else {
            if (!shooting) tray(true);
            bool canHide=trayVisible || keys[RecordStop];
            if (shooting || ((!opt.toolbar || !screenGuard) && canHide)) {
                ShowWindow(hwnd,SW_HIDE);
                minimizedByUser=!shooting;
            } else layout(true);
            if (!shooting && !screenGuard && !canHide && target.mode!=Mode::Window)
                fail(tr(L"无法隐藏悬浮条且没有停止快捷键。请启用快捷键后再试。"));
        }
        if(inBoard())tray(true);
        DwmFlush();
        SetTimer(hwnd,1,100,nullptr);
        auto source=recordingTarget();
        if(inBoard())source.handout=boardSubject();
        worker=std::thread([t=std::move(source),o=opt,still=shooting,window=hwnd,state=&control]{
            capture(t,o,*state,still);
            PostMessageW(window,wmFinished,0,0);
        });
    } catch (...) {
        auto why=describe();
        if(fromDesk)resumeDesk();else restoreHome();
        tell(why);
    }
}
void App::stop() {
    if(page==Page::Countdown) {if(fromDesk)resumeDesk();else restoreHome();return;}
    if(page==Page::Recording) {control.finish=true;sketch.sync();redraw();}
}
void App::restoreHome() {
    cancelRead();materials.clear();
    sketch.reset();
    control.ink.reset();control.board=BoardSession::Off;fromDesk=false;
    KillTimer(hwnd,1);
    UnregisterHotKey(hwnd,100+ShortcutCount);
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
    ni.hIcon=reinterpret_cast<HICON>(GetClassLongPtrW(hwnd,GCLP_HICONSM));
    if(!ni.hIcon)ni.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(101));
    wstring text=inBoard()?tr(L"WinkNya 白板   "):L"WinkNya   ";
    if (control.saving||control.finish) text+=tr(L"正在保存");
    else if (!control.ready) text+=tr(L"准备中");
    else text+=(control.pause||control.hiddenTarget ? tr(L"已暂停  ") : tr(L"录制中  "))+timeText(control.elapsed);
    wcscpy_s(ni.szTip,text.c_str());
    if (!Shell_NotifyIconW(trayVisible?NIM_MODIFY:NIM_ADD,&ni)) {
        trayVisible=false;
        if (page==Page::Recording && minimizedByUser) showBar();
    } else trayVisible=true;
}
void App::hideBar() {
    if(sketch.editing) {
        sketch.folded=!sketch.folded;sizeBar();return;
    }
    if (!trayVisible && !keys[RecordStop]) return;
    minimizedByUser=true;
    ShowWindow(hwnd,SW_HIDE);
}
void App::showBar() {
    if (page!=Page::Recording || shooting) return;
    if (!inBoard() && !screenGuard && target.mode!=Mode::Window) {trayMenu();return;}
    minimizedByUser=false;
    if(sketch.editing){sketch.folded=false;sizeBar();return;}
    layout(true);
}
void App::recordingMenu(HMENU menu) const {
    if (inBoard() || screenGuard || target.mode==Mode::Window)
        AppendMenuW(menu,MF_STRING,1,sketch.editing?(sketch.folded?tr(L"展开绘画工具"):tr(L"收起绘画工具")):
                    IsWindowVisible(hwnd)?tr(L"隐藏悬浮条"):tr(L"显示悬浮条"));
    if(!shooting && control.ready && !control.finish && (screenGuard || recordingTarget().mode==Mode::Window)) {
        if(!sketch.white && control.board!=BoardSession::WhiteOnly)
            AppendMenuW(menu,MF_STRING,6,sketch.editing?tr(L"退出画笔，恢复鼠标"):tr(L"屏幕画笔"));
        if(canSwitch())AppendMenuW(menu,MF_STRING,7,sketch.white?tr(L"切到屏幕"):tr(L"返回白板"));
    }
    AppendMenuW(menu,MF_STRING,2,control.pause?tr(L"继续录制"):tr(L"暂停录制"));
    if(opt.mic) AppendMenuW(menu,MF_STRING,3,control.micMuted?tr(L"恢复麦克风"):tr(L"麦克风静音"));
    if(opt.loopback) AppendMenuW(menu,MF_STRING,4,control.systemMuted?tr(L"恢复系统声音"):tr(L"关闭系统声音"));
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    AppendMenuW(menu,MF_STRING,5,tr(L"停止并保存"));
}
void App::trayMenu() {
    auto menu=CreatePopupMenu();
    if (!menu) return;
    Finally remove([menu]{DestroyMenu(menu);});
    recordingMenu(menu);
    POINT p{};GetCursorPos(&p);
    SetForegroundWindow(hwnd);
    int k=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,hwnd,nullptr);
    if (k==1) {if(IsWindowVisible(hwnd))hideBar();else showBar();}
    if (k==2) hotkey(1);
    if (k==3) control.micMuted=!control.micMuted;
    if (k==4) control.systemMuted=!control.systemMuted;
    if (k==5) stop();
    if (k==6) sketchMode(!sketch.editing);
    if (k==7 && canSwitch()) sketchMode(true,!sketch.white);
    PostMessageW(hwnd,WM_NULL,0,0);
}
void App::tick() {
    Tick now=clockNow();
    if (page==Page::Countdown) {
        if(now>=deadline) {start();return;}
        auto next=int((deadline-now+sec-1)/sec);
        if (counter!=next) {counter=next;redraw();}
    } else if (page==Page::Recording || page==Page::BoardDesk) {
        if(sketch.surface) {
            try {sketch.sync();}
            catch (...) {
                if(page==Page::BoardDesk)tell(tr(L"画布不可用，请先保存板书"));
                else if(inBoard())boardInterrupted(tr(L"画布不可用，录制已结束。"));
                else {control.pause=true;sketch.reset();control.ink.dismiss();sizeBar();tell(tr(L"画布不可用，录制已暂停"));}
            }
        }
        if (page==Page::BoardDesk)return;
        if (trayVisible && now-lastUpdate>sec) {tray(true);lastUpdate=now;}
        if (IsWindowVisible(hwnd)) redraw();
    } else if (page==Page::Exporting){reportProgress();redraw();}
}
} // namespace qf
