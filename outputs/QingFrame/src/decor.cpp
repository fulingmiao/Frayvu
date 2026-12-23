#include "ui.hpp"
namespace qf {
namespace {
constexpr auto center=Align::Center;
constexpr auto right=Align::Right;
constexpr int lows[]={20,0,0,0,20,0,0},highs[]={100,100,100,100,300,100,100};
int& setting(Backdrop& b,int id){
    switch(id) {
        case 0:return b.video;case 1:return b.x;case 2:return b.y;case 3:return b.radius;
        case 4:return b.zoom;case 5:return b.bx;default:return b.by;
    }
}
Box project(Box area,Layer layer) {
    return {area.x+area.w*layer.x,area.y+area.h*layer.y,area.w*layer.w,area.h*layer.h};
}
Box insetImage(Box box,Dims dims) {
    if(dims.w<1 || dims.h<1)return box;
    auto ratio=std::min(box.w/dims.w,box.h/dims.h);
    auto w=ratio*dims.w,h=ratio*dims.h;
    return {box.cx()-.5f*w,box.cy()-.5f*h,w,h};
}
int alignment(float start,float change,float free) {
    if(abs(free)<.3f)return int(start);
    return std::clamp(int(std::lround(start+100.f*change/free)),0,100);
}
}
Dims App::layoutSource() const {
    Dims dims=decor.from==Page::Studio?clip.size:fit(target.size(),opt.maxSide);
    return dims.w>=8 && dims.h>=8?dims:Dims{1920,1080};
}
void App::chooseCanvas(Dims size) {
    auto& d=decor;
    if((size.w||size.h) && !Backdrop::canvasValid(size.w,size.h)){
        tell(tr(L"请填写范围内的偶数宽高"));return;
    }
    if(size.w && !d.choice.style){
        d.choice.style=5;d.choice.video=100;d.choice.radius=0;
    }
    d.choice.width=size.w;d.choice.height=size.h;
    d.sizing=false;pressed=hover=focus=-1;keyboardNav=false;hits.clear();redraw();
}
void App::canvasSizeKey(int key) {
    auto& d=decor;
    auto& value=d.input[d.field];
    if(key==VK_RETURN) {
        auto size=d.dimensions();
        if(Backdrop::canvasValid(size.w,size.h))chooseCanvas(size);
        else tell(tr(L"请输入有效的画布宽高"));
        return;
    }
    if(key==VK_TAB){d.field=1-d.field;d.overwrite=true;}
    else if(key==VK_BACK || key==VK_DELETE){
        if(d.overwrite||key==VK_DELETE)value.clear();
        else if(!value.empty())value.pop_back();
        d.overwrite=false;
    } else {
        if(key>=VK_NUMPAD0 && key<=VK_NUMPAD9)key='0'+(key-VK_NUMPAD0);
        if(key<'0'||key>'9')return;
        if(d.overwrite || value==L"0")value.clear();
        d.overwrite=false;
        if(value.size()<4)value.push_back(wchar_t(key));
    }
    redraw();
}
void App::canvasSizePage() {
    auto& d=decor;
    auto& c=canvas;
    iconButton({15,14,32,32},Mark::Back,tr(L"返回背景与布局"),[this]{back();},21);
    c.text(tr(L"输出画布"),{55,10,175,41},19,ink::title,650);
    systemButtons([this]{back();});
    c.translate((frame.w-studioSize.w)*.5f,(frame.h-studioSize.h)*.5f);
    auto original=layoutSource();
    c.card({22,66,548,512},15);
    c.text(tr(L"常用尺寸"),{44,82,290,38},16,ink::title,650);
    c.text(tr(L"选择后返回布局，视频将保持原始比例。"),{44,121,480,26},13,ink::muted,450);
    constexpr Dims sizes[]={{},{1920,1080},{1280,720},{2560,1440},{3840,2160},{1080,1920},{720,1280},{1080,1080},{1080,1350}};
    const auto labels=std::array{tr(L"跟随原片"),tr(L"横屏  ·  1080p"),tr(L"横屏  ·  720p"),tr(L"横屏  ·  2K"),tr(L"横屏  ·  4K"),tr(L"竖屏  ·  9∶16"),tr(L"竖屏  ·  9∶16"),tr(L"方形  ·  1∶1"),tr(L"竖屏  ·  4∶5")};
    for(int i=0;i<int(std::size(sizes));i++){
        auto item=sizes[i];
        Box card{43+171.f*(i%3),166+130.f*(i/3),161,120};
        auto dims=i?item:original;
        bool on=item.w==d.choice.width && item.h==d.choice.height;
        bool hot=link(card,labels[i],[this,item]{chooseCanvas(item);});
        c.box(card,10,on?ink::hint:hot?ink::hover:ink::inset);
        c.stroke(card.inset(.7f),10,on?ink::active:ink::border,on?1.5f:1.f);
        Box tiny=insetImage({card.cx()-36,card.y+13,72,42},dims);
        c.gradient(tiny,4,0x2c2c2c,0xb3b3b3);
        auto crop=letterbox(original,dims);
        c.box(project(tiny,crop).inset(2.8f),1,0xffffff,.74f);
        c.text(labels[i],{card.x,card.y+59,card.w,27},13.5f,on?ink::accent:ink::title,600,center);
        c.text(dimsText(dims),{card.x,card.y+83,card.w,26},12.5f,ink::muted,450,center);
    }
    c.card({584,66,314,512},15);
    c.text(tr(L"自定义尺寸"),{606,82,264,38},16,ink::title,650);
    c.text(tr(L"输入像素值，按 Tab 切换宽高。"),{606,121,265,26},13,ink::muted,450);
    for(int i=0;i<2;i++){
        Box input{605.f+144*i,187,127,46};
        bool hot=link(input,i?tr(L"输入高度"):tr(L"输入宽度"),[this,i]{decor.field=i;decor.overwrite=true;redraw();});
        c.text(i?tr(L"高度"):tr(L"宽度"),{input.x,156,input.w,26},13,ink::text,500);
        c.box(input,8,ink::inset);
        bool focusHere=d.field==i;
        c.stroke(input,8,focusHere?ink::accent:hot?ink::active:ink::border,focusHere?1.6f:1.f);
        if(focusHere&&d.overwrite)c.box({input.x+9,input.y+9,63,28},4,ink::selection);
        c.text(d.input[i]+(focusHere&&!d.overwrite?L"|":L""),{input.x+12,input.y,79,input.h},17,ink::title,550);
        c.text(L"px",{input.right()-31,input.y,26,input.h},13,ink::muted,450);
    }
    Dims typed=d.dimensions();
    bool ok=Backdrop::canvasValid(typed.w,typed.h);
    c.text(tr(L"宽高为 64–4096 的偶数，像素总数不超过 4096 × 2160。"),{606,245,267,55},13,
        ok?ink::muted:ink::red,450,Align::Left,true);
    c.box({605,318,271,157},10,ink::inset);
    if(ok){
        Box custom=insetImage({618,331,245,131},typed);
        c.box(custom,0,0x1c1c1c);
        Box inside=project(custom,letterbox(original,typed));
        c.box(inside,0,0x525252);
        if(inside.h>25 && inside.w>84)c.text(tr(L"原片比例"),inside,12.5f,0xffffff,550,center);
    } else c.text(tr(L"请检查尺寸"),{605,318,271,157},14,ink::muted,500,center);
    button({605,501,271,49},tr(L"使用自定义尺寸"),[this]{canvasSizeKey(VK_RETURN);},true,Mark::Check,!ok);
    c.text(tr(L"画布决定导出文件的分辨率。录后编辑会保留原片尺寸，GIF 还会按所选长边缩小。"),{24,593,860,38},
        13,ink::muted,450);
}
Box App::drawBackdrop(Box box,const Backdrop& b,const Image* picture,Effects view,Tick time) {
    auto& d=decor;
    if(!b.external())d.clearFrame();
    else if(!d.broken || d.failed!=b.file) {
        try {
            if(auto im=d.display.frame(b,time,1080))d.background=im;
            d.broken=false;
        } catch (...) {
            d.background=nullptr;d.broken=true;d.failed=b.file;
        }
    }
    Dims input=picture?clip.size:fit(target.size(),opt.maxSide);
    if(input.w<8||input.h<8)input={1920,1080};
    Dims actual=b.output(input);
    box=insetImage(box,actual);
    auto fit=letterbox(input,actual);
    Dims media=d.background?Dims{d.background->w,d.background->h}:Dims{};
    auto layout=place(b,actual,media,fit.w,fit.h);
    Box fore=project(box,layout.front),paper=project(box,layout.back);
    if(page==Page::Decor){d.surface=box;d.paper=paper;d.subject=fore;}
    auto& c=canvas;
    auto radius=layout.radius*std::min(box.w,box.h);
    c.clip(box);
    if(b.style) {
        c.box(box,0,0x0e0e0e);
        if(b.style<3)c.gradient(paper,0,b.style==1?0x0f404f:0x3b387d,b.style==1?0xc7e8ba:0xffc2b0);
        else if(d.background)c.image(*d.background,paper,0,true);
        else if(d.broken)c.box(paper,0,0x493434);
        for(int i=4;i>=1;i--) {
            float gap=box.h*i*.005f;
            c.box(fore.inset(-gap).offset(0,box.h*.013f),radius+gap,0,.085f);
        }
        c.stroke(fore,radius,0xffffff,1.6f,.54f);
    }
    if(picture)c.image(*picture,fore,radius,true,view);
    else c.landscape(fore,radius);
    c.unclip();
    return fore;
}

void App::openDecor() {
    if(page!=Page::Studio && page!=Page::Effects)return;
    if(page==Page::Studio && desk.mark){tell(tr(L"请先完成遮挡框选或按 Esc 取消"));return;}
    stopPlay();
    auto& d=decor;
    d.from=page;
    d.choice=page==Page::Studio?desk.data.edits.backdrop:opt.backdrop;
    d.label.clear();
    d.at=page==Page::Studio?previewTime:0;
    d.clearFrame();
    d.playing=d.gallery=d.sizing=false;d.drag=-1;
    enter(Page::Decor);
}
void App::finishDecor(bool apply) {
    auto& d=decor;
    if(apply) {
        if(!mediaAvailable(d.choice) || (d.choice.external() && d.broken)){
            tell(tr(L"无法使用此背景，请重新选择或切换到原画面"));return;
        }
        if(d.from==Page::Studio) {
            if(d.choice!=desk.data.edits.backdrop){
                changed();desk.data.edits.backdrop=d.choice;desk.raw=false;
            }
        } else {
            opt.backdrop=d.choice;store();
        }
    }
    d.clearFrame();
    enter(d.from);
    if(apply)tell(d.from==Page::Studio?tr(L"已应用到工程，可撤销"):tr(L"已保存录制布局"));
}
void App::importBackdrop(const fs::path& file,const wstring& title) {
    if(file.empty())return;
    auto& d=decor;
    auto b=d.choice;
    if(!stillFormat(file) && !movieFormat(file))fail(tr(L"请选择本地图片或 MP4 视频"));
    b.file=file;b.style=movieFormat(file)?4:3;b.offset=0;
    if(!d.choice.style)b.video=86;
    b.zoom=100;b.bx=b.by=50;
    d.clearFrame();
    if(!mediaAvailable(b))fail(tr(L"这个文件不可用，请选择本地文件"));
    d.at=d.from==Page::Studio?previewTime:0;
    d.background=d.display.frame(b,d.at,1080);
    if(!d.background)fail(tr(L"无法预览所选背景，请换一个文件"));
    d.choice=std::move(b);
    d.playing=d.gallery=false;d.label=title;
    KillTimer(hwnd,5);
    d.reader.request_stop();d.loading.reset();
    hits.clear();pressed=hover=focus=-1;keyboardNav=false;
    toast.clear();redraw();
}
void App::chooseBackdrop(int source) {
    if(blocked)return;
    blocked=true;
    Finally done([this]{blocked=false;});
    try {
        if(source==0)importBackdrop(pickBackdrop(hwnd));
        else importBackdrop(desktopWallpaper(),tr(L"系统桌面壁纸"));
    } catch (...) {tell(describe());}
}
void App::decorPreset(int style) {
    auto& d=decor;
    d.clearFrame();
    d.playing=false;d.label.clear();KillTimer(hwnd,5);
    if(!style)d.choice={};
    else {
        if(!d.choice.style)d.choice=Backdrop{};
        d.choice.style=style;
        d.choice.offset=0;d.choice.file.clear();
    }
    redraw();
}
void App::decorNudge(int id,int dir) {
    auto& b=decor.choice;
    if(!b.style)b.style=1;
    auto& value=setting(b,id);
    value=std::clamp(value+dir,lows[id],highs[id]);redraw();
}
bool App::decorPress(Pt p) {
    auto& d=decor;
    if(d.gallery || d.sizing)return false;
    for(int i=0;i<7;i++)if(d.rails[i].contains(p)){
        d.drag=i;pressed=-1;
        SetCapture(hwnd);decorDrag(p);return true;
    }
    if(!d.surface.contains(p) || !d.choice.style)return false;
    bool front=d.subject.contains(p) && !(GetKeyState(VK_CONTROL)&0x8000);
    d.anchor=p;
    d.posX=front?d.choice.x:d.choice.bx;d.posY=front?d.choice.y:d.choice.by;
    d.drag=front?7:8;
    pressed=-1;SetCapture(hwnd);
    return true;
}
void App::decorDrag(Pt p) {
    auto& d=decor;
    auto& b=d.choice;
    int id=d.drag;
    if(id<0)return;
    if(id<7) {
        if(!b.style)b.style=1;
        auto r=d.rails[id];
        float ratio=std::clamp((p.x-r.x)/r.w,0.f,1.f);
        setting(b,id)=int(std::lround(lows[id]+ratio*(highs[id]-lows[id])));
    } else {
        auto layer=id==7?d.subject:d.paper;
        int x=alignment(float(d.posX),p.x-d.anchor.x,d.surface.w-layer.w);
        int y=alignment(float(d.posY),p.y-d.anchor.y,d.surface.h-layer.h);
        if(id==7){b.x=x;b.y=y;}else{b.bx=x;b.by=y;}
    }
    redraw();
}
void App::decorKey(int key) {
    auto& d=decor;
    if(d.sizing)return;
    if(d.gallery) {
        if(key==VK_LEFT || key==VK_PRIOR)loadThumbs(d.first-6);
        if(key==VK_RIGHT || key==VK_NEXT)loadThumbs(d.first+6);
        return;
    }
    if(key==VK_RETURN){finishDecor(true);return;}
    if(key==VK_SPACE && d.choice.style==4) {
        d.playing=!d.playing;
        if(d.playing){d.began=clockNow()-d.at;SetTimer(hwnd,5,50,nullptr);}
        else KillTimer(hwnd,5);
        redraw();return;
    }
    for(int i=0;i<7;i++)if(d.rails[i].contains(cursor) ||
       (keyboardNav && focus>=0 && focus<int(hits.size()) && hits[focus].bounds.y==d.rails[i].y)){
        if(key==VK_LEFT || key==VK_DOWN)decorNudge(i,-1);
        if(key==VK_RIGHT || key==VK_UP)decorNudge(i,1);
        return;
    }
}
void App::scanWalls(bool manual) {
    auto& d=decor;
    if(blocked)return;
    if(manual){
        blocked=true;
        Finally done([this]{blocked=false;});
        auto path=pickFolder(hwnd,opt.wallFolder,tr(L"选择 431960、wallpaper_engine 或单个壁纸文件夹"));
        if(path.empty())return;
        opt.wallFolder=path;store();
    }
    d.gallery=d.scanning=true;d.playing=false;d.first=0;
    d.walls.clear();d.thumbs={};d.drag=-1;pressed=hover=focus=-1;keyboardNav=false;
    auto task=std::make_shared<GalleryLoad>();
    d.loading=task;
    d.reader=std::jthread([task,path=opt.wallFolder](std::stop_token stop){
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            Finally leave([]{winrt::uninit_apartment();});
            if(!stop.stop_requested())task->entries=wallpapers(path);
        } catch (...) {}
        task->ready=true;
    });
    SetTimer(hwnd,5,45,nullptr);redraw();
}
void App::loadThumbs(int start) {
    auto& d=decor;
    if(!d.gallery || d.scanning || start<0 || start>=int(d.walls.size()))return;
    std::array<fs::path,6> files;
    d.first=start;
    for(int i=0;i<6 && i+start<int(d.walls.size());++i)files[i]=d.walls[i+start].thumb;
    d.thumbs={};pressed=hover=focus=-1;keyboardNav=false;
    auto task=std::make_shared<GalleryLoad>();
    d.loading=task;
    d.reader=std::jthread([task,files=std::move(files)](std::stop_token stop) {
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            Finally leave([]{winrt::uninit_apartment();});
            for(int i=0;i<6 && !stop.stop_requested();++i) {
                if(files[i].empty())continue;
                try {
                    task->thumbnails[i]=movieFormat(files[i])?readVideo(files[i],0,480):readPng(files[i],480);
                } catch (...) {}
            }
        } catch (...) {}
        task->ready=true;
    });
    SetTimer(hwnd,5,45,nullptr);redraw();
}
void App::pollWalls() {
    auto& d=decor;
    if(!d.gallery && d.playing) {
        if(!IsIconic(hwnd) && !blocked){
            d.at=clockNow()-d.began;redraw();
        }
        return;
    }
    if(!d.loading || !d.loading->ready.load())return;
    auto result=std::move(d.loading);KillTimer(hwnd,5);
    if(d.scanning) {
        d.walls=std::move(result->entries);
        d.scanning=false;loadThumbs(0);
    } else d.thumbs=std::move(result->thumbnails);
    redraw();
}
void App::galleryPage() {
    auto& d=decor;
    auto& c=canvas;
    iconButton({15,14,32,32},Mark::Back,tr(L"返回布局"),[this]{back();},21);
    c.text(L"Wallpaper Engine",{55,10,222,41},19,ink::title,650);
    wstring status=d.scanning?tr(L"正在读取本地壁纸…"):to_wstring(d.walls.size())+tr(L" 张本地壁纸");
    c.text(status,{255,12,220,39},13,ink::muted,450);
    const float dx=frame.w-studioSize.w,dy=frame.h-studioSize.h;
    button({509+dx,13,132,34},tr(L"自动查找"),[this]{opt.wallFolder.clear();store();scanWalls();},false,Mark::Refresh);
    button({653+dx,13,134,34},tr(L"选择目录"),[this]{scanWalls(true);},false,Mark::Folder);
    systemButtons([this]{back();});
    c.text(opt.wallFolder.empty()?tr(L"Steam 库  /  创意工坊与本地项目"):opt.wallFolder.wstring(),
           {23,52,865+dx,30},13,ink::muted,450);
    if(d.walls.empty()){
        c.card({22,94,876+dx,451+dy},16);
        c.translate(dx*.5f,dy*.5f);
        c.symbol(Mark::Library,438,198,44,ink::active);
        c.text(d.scanning?tr(L"正在浏览壁纸库"):tr(L"未找到可用的壁纸"),{50,260,820,40},19,ink::title,600,center);
        if(!d.scanning) {
            c.text(tr(L"可选择创意工坊的 431960 目录、wallpaper_engine 安装目录或单个项目。"),{55,306,810,36},14,ink::muted,400,center);
            button({300,372,153,42},tr(L"选择目录"),[this]{scanWalls(true);},true,Mark::Folder);
            button({468,372,153,42},tr(L"导入文件"),[this]{chooseBackdrop(0);},false,Mark::Image);
        }
    }
    for(int i=0;i<6 && d.first+i<int(d.walls.size());i++) {
        int id=d.first+i;
        auto& wall=d.walls[id];
        Box box{22+(296.f+dx/3)*(i%3),94+(237.f+dy*.5f)*(i/3),284+dx/3,222+dy*.5f};
        bool hot=link(box,wall.name,[this,id]{
            if(id>=int(decor.walls.size()))return;
            auto& item=decor.walls[id];
            try {importBackdrop(item.media,item.name);if(item.previewOnly)tell(tr(L"已使用静态预览图"));}
            catch(...) {tell(describe());}
        });
        bool on=wall.media==d.choice.file;
        c.card(box,13);
        if(hot || on)c.stroke(box.inset(.75f),13,ink::active,on?2.f:1.2f);
        Box thumb{box.x+8,box.y+8,box.w-16,box.h-71};
        c.box(thumb,8,ink::inset);
        if(d.thumbs[i])c.image(d.thumbs[i],thumb,8,true);
        else c.symbol(wall.movie?Mark::Video:Mark::Image,thumb.cx()-13,thumb.cy()-13,26,ink::faint);
        c.text(wall.name,{box.x+13,box.bottom()-59,box.w-29,30},14,ink::title,600);
        c.text(wall.kind+(wall.movie?tr(L"  ·  静音循环"):L""),{box.x+13,box.bottom()-32,box.w-34,24},12.5f,wall.movie?ink::accent:ink::muted,450);
        if(on){c.dot(box.right()-26,box.y+26,12,ink::primary);c.symbol(Mark::Check,box.right()-34,box.y+18,16,ink::onPrimary);}
    }
    c.translate(0,dy);
    c.text(tr(L"视频可动态播放。场景和网页仅使用项目自带的静态预览图。"),{24,576,548,42},13,ink::muted,400);
    c.translate(dx,dy);
    int pages=std::max(1,(int(d.walls.size())+5)/6);
    button({622,578,88,39},tr(L"上一页"),[this]{loadThumbs(decor.first-6);},false,Mark::More,d.first==0);
    c.text(to_wstring(d.first/6+1)+L" / "+to_wstring(pages),{710,578,100,39},14,ink::text,500,center);
    button({810,578,88,39},tr(L"下一页"),[this]{loadThumbs(decor.first+6);},false,Mark::More,d.first/6+1>=pages);
}
void App::decorPage() {
    auto& d=decor;
    auto& b=d.choice;
    auto& c=canvas;
    bool editing=d.from==Page::Studio;
    Dims dims=b.output(layoutSource());
    iconButton({15,14,32,32},Mark::Back,tr(L"取消并返回"),[this]{back();},21);
    const float headingWidth=std::clamp(c.measure(tr(L"背景与布局"),19,650)+4.f,120.f,265.f);
    c.text(tr(L"背景与布局"),{55,10,headingWidth,41},19,ink::title,650);
    c.text(editing?tr(L"当前工程"):tr(L"录制设置"),{67+headingWidth,12,160,39},13,ink::muted,450);
    const float dx=frame.w-studioSize.w,dy=frame.h-studioSize.h;
    c.translate(dx-26,0);
    Box setSize{568,11,246,39};
    bool hotSize=link(setSize,tr(L"调整输出尺寸或画布比例"),[this,dims]{
        decor.playing=false;KillTimer(hwnd,5);decor.sizing=true;decor.field=0;
        decor.input={to_wstring(dims.w),to_wstring(dims.h)};decor.overwrite=true;
        hover=pressed=focus=-1;keyboardNav=false;hits.clear();redraw();
    });
    c.box(setSize,9,hotSize?ink::selection:ink::hint);
    c.symbol(Mark::Crop,583,22,17,ink::accent);
    c.text(tr(L"画布  ")+dimsText(dims),{606,12,172,37},13,ink::accent,550,center);
    c.symbol(Mark::Next,785,22,17,ink::accent);
    c.translate();systemButtons([this]{back();});
    c.card({22,63,546+dx,363+dy},15);
    Box well{34,75,522+dx,296+dy};
    c.box(well,9,0x1a1a1a);
    auto bounds=well;
    auto fx=editing?viewAt(desk.data,previewTime):FocusFrame{};
    auto img=drawBackdrop(bounds,b,editing?&preview:nullptr,fx.view,d.at);
    if(editing) {
        c.clip(img);
        c.cursorArt(img,fx);
        for(unsigned i=0;i<fx.count;i++){
            auto [l,t,r,bt]=fx.areas[i];
            float w=img.w/fx.view.span,h=img.h/fx.view.span;
            c.box({img.x+(l-fx.view.originX)*w,img.y+(t-fx.view.originY)*h,(r-l)*w,(bt-t)*h},0,0x091318);
        }
        c.unclip();
    }
    c.translate(0,dy);
    if(!b.style)c.text(editing?tr(L"原画面 · 选择背景后可拖动视频"):tr(L"示意画面 · 不会读取当前桌面"),{40,376,503,43},13,ink::muted,450);
    else {
        wstring name=b.external()?(d.broken?tr(L"无法读取素材，请重新选择"):d.label.empty()?b.file.filename().wstring():d.label):
            b.style==1?tr(L"青山渐变"):b.style==2?tr(L"暮光渐变"):tr(L"墨色");
        c.text(name,{40,376,333+dx,43},13,d.broken?ink::red:ink::text,500);
        if(b.style==4){
            button({407+dx,381,145,33},d.playing?tr(L"暂停背景"):tr(L"播放背景"),[this]{decorKey(VK_SPACE);},false,d.playing?Mark::Pause:Mark::Play,d.broken);
        } else c.text(editing?tr(L"编辑预览"):tr(L"示意画面"),{376+dx,376,175,43},12.5f,ink::muted,450,right);
    }
    c.card({22,439,546+dx,138},14);
    c.text(tr(L"背景来源"),{40,448,90,32},14.5f,ink::title,650);
    c.text(tr(L"可拖入图片或 MP4 视频"),{167,448,382+dx,32},12.5f,ink::muted,400,right);
    button({36,485,136+dx/3,38},tr(L"导入文件"),[this]{chooseBackdrop(0);},false,Mark::Image);
    button({182+dx/3,485,214+dx/3,38},L"Wallpaper Engine",[this]{scanWalls();},false,Mark::Library);
    button({406+dx*2/3,485,148+dx/3,38},tr(L"系统壁纸"),[this]{chooseBackdrop(1);},false,Mark::Display);
    auto choice=[&](int index,int style,const wchar_t* name){
        Box box{36+(132+dx/4)*index,532,122+dx/4,34};
        float x=box.x+dx/8;
        bool chosen=style==b.style;
        bool hot=link(box,name,[this,style]{decorPreset(style);});
        c.box(box,8,chosen?ink::hint:hot?ink::hover:ink::bg);
        if(chosen)c.stroke(box.inset(.5f),8,ink::selection,1);
        Box swatch{x+17,541,20,15};
        if(style==1||style==2)c.gradient(swatch,4,style==1?0x164a52:0x424784,style==1?0xbde8c4:0xefbaa8);
        else if(!style)c.symbol(Mark::Crop,x+19,541,16,ink::muted);
        else c.box(swatch,4,0x131313);
        c.text(name,{x+45,box.y,72,box.h},13,chosen?ink::accent:ink::text,550);
    };
    choice(0,0,tr(L"原画面"));choice(1,1,tr(L"青山"));choice(2,2,tr(L"暮光"));choice(3,5,tr(L"墨色"));
    c.translate(dx,0);
    const float spacing=std::min(14.f,dy/8);
    c.card({582,63,316,514+spacing*8},15);
    auto heading=[&](float y,bool subject) {
        float w=subject?d.subject.w:d.paper.w,h=subject?d.subject.h:d.paper.h;
        Dims pix{int(std::lround(w/d.surface.w*dims.w)),int(std::lround(h/d.surface.h*dims.h))};
        auto title=subject?tr(L"视频"):tr(L"背景");
        const float span=std::clamp(c.measure(title,16,650)+4.f,49.f,105.f);
        c.text(title,{601,y,span,34},16,ink::title,650);
        c.text(!b.style&&!subject?tr(L"未启用"):dimsText(pix),{609+span,y,210-span,34},12,ink::muted,450);
        Box reset{819,y,63,34};
        bool hot=link(reset,subject?tr(L"重置视频位置、大小和圆角"):tr(L"重置背景位置和大小"),[this,subject]{
            auto& v=decor.choice;
            if(subject){v.video=90;v.x=v.y=50;v.radius=19;}
            else {v.zoom=100;v.bx=v.by=50;}
            redraw();
        });
        c.text(tr(L"重置"),reset,12.5f,hot?ink::active:ink::accent,550,right);
    };
    auto slider=[&](int id,float y,const wchar_t* name){
        auto& val=setting(b,id);
        int n=b.style?val:id==0?100:id==3?0:val;
        Box rail{613,y+22,254,25};
        d.rails[id]=c.absolute(rail);
        bool hot=link(rail,wstring(name)+tr(L" · 拖动或用方向键微调"),[this,id]{decorNudge(id,1);});
        c.text(name,{602,y,117,24},13,ink::text,500);
        wstring value=to_wstring(n)+L"%";
        if(id==3)value=to_wstring(n/10)+L"."+to_wstring(n%10)+L"%";
        c.text(value,{768,y,74,24},13,ink::accent,600,center);
        iconButton({737,y-1,26,26},Mark::Minus,tr(L"减小")+wstring(name),[this,id]{decorNudge(id,-1);},14);
        iconButton({851,y-1,26,26},Mark::Plus,tr(L"增大")+wstring(name),[this,id]{decorNudge(id,1);},14);
        float x=rail.x+rail.w*(n-lows[id])/(highs[id]-lows[id]),cy=rail.cy();
        c.line({rail.x,cy},{rail.right(),cy},ink::track,4);
        if(x>rail.x)c.line({rail.x,cy},{x,cy},ink::active,4);
        if(hot||d.drag==id)c.dot(x,cy,11,ink::active,.1f);
        c.dot(x,cy,6.5f,ink::accent);c.dot(x,cy,4.2f,ink::paper);
    };
    heading(76,true);
    slider(0,116+spacing*.5f,tr(L"视频大小"));slider(1,168+spacing*1.5f,tr(L"水平位置"));
    slider(2,220+spacing*2.5f,tr(L"垂直位置"));slider(3,272+spacing*3.5f,tr(L"圆角"));
    c.box({601,330+spacing*4,278,1},0,ink::border);
    heading(340+spacing*4,false);
    slider(4,381+spacing*5,tr(L"背景缩放"));slider(5,437+spacing*6,tr(L"水平位置"));slider(6,493+spacing*7,tr(L"垂直位置"));
    c.translate(0,dy);
    c.text(tr(L"拖动视频调整位置，按住 Ctrl 拖动背景。滚轮可缩放。"),{24,588,560,24},12.8f,ink::text,500);
    wstring help=editing||opt.studio?tr(L"保存工程时会复制所选文件到原片旁的「WinkNya Assets」。"):tr(L"布局将直接录入视频。开启「录后选择」可在之后修改。");
    if(b.style==4)help=tr(L"背景静音循环。")+wstring(editing||opt.studio?tr(L"工程会保留背景原文件，可能包含音轨。"):tr(L"低配置电脑建议开启「录后选择」。"));
    c.text(help,{24,611,560,24},12.3f,ink::muted,400);
    c.translate(dx,dy);
    button({628,592,105,43},tr(L"取消"),[this]{finishDecor(false);});
    button({744,592,154,43},editing?tr(L"应用到工程"):tr(L"保存布局"),[this]{finishDecor(true);},true,Mark::Check,d.broken);
}
} // namespace qf
