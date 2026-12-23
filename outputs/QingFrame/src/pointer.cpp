#include "ui.hpp"
#include <shobjidl.h>
namespace qf {
namespace {
constexpr auto center=Align::Center;
constexpr auto right=Align::Right;
// Decode classic Windows cursors as well as 32-bit alpha cursors. Drawing on
// black and white separates transparency from opaque black. The result is
// premultiplied, just like a PNG decoded by WIC.
Image readClassicCursor(const fs::path& path,float& x,float& y) {
    auto cursor=HCURSOR(LoadImageW(nullptr,path.c_str(),IMAGE_CURSOR,0,0,LR_LOADFROMFILE));
    if(!cursor)fail(tr(L"无法打开这个 CUR 文件，请改用静态光标或透明 PNG。"));
    Finally destroy([&]{DestroyCursor(cursor);});
    ICONINFO info{};
    if(!GetIconInfo(cursor,&info))fail(tr(L"无法读取鼠标热点。"));
    Finally release([&]{if(info.hbmColor)DeleteObject(info.hbmColor);if(info.hbmMask)DeleteObject(info.hbmMask);});
    BITMAP bitmap{};
    if(!GetObjectW(info.hbmColor?info.hbmColor:info.hbmMask,sizeof bitmap,&bitmap))fail(tr(L"鼠标位图无效。"));
    int w=bitmap.bmWidth,h=info.hbmColor?bitmap.bmHeight:bitmap.bmHeight/2;
    if(w<=0 || w>256 || h<=0 || h>256)fail(tr(L"请使用最大 256 像素的 CUR 光标。"));
    x=std::clamp((info.xHotspot+.5f)/w,0.f,1.f);y=std::clamp((info.yHotspot+.5f)/h,0.f,1.f);
    HDC dc=CreateCompatibleDC(nullptr);
    if(!dc)fail(tr(L"无法创建指针预览。"));
    Finally closeDC([&]{DeleteDC(dc);});
    BITMAPINFO bi{};
    auto& header=bi.bmiHeader;
    header.biSize=sizeof header;header.biWidth=w;header.biHeight=-h;
    header.biBitCount=32;header.biPlanes=1;header.biCompression=BI_RGB;
    void* storage{};
    auto dib=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&storage,nullptr,0);
    if(!dib || !storage)fail(tr(L"无法创建指针位图。"));
    auto old=SelectObject(dc,dib);
    Finally reset([&]{SelectObject(dc,old);DeleteObject(dib);});
    auto bytes=size_t(w)*h*4;
    Image im{w,h,vector<BYTE>(bytes)};
    auto draw=[&](int value){
        memset(storage,value,bytes);
        if(!DrawIconEx(dc,0,0,cursor,w,h,0,nullptr,DI_NORMAL))fail(tr(L"无法渲染这个 CUR 光标。"));
        GdiFlush();
    };
    draw(0);memcpy(im.bgra.data(),storage,bytes);draw(255);
    auto white=static_cast<const BYTE*>(storage);
    for(size_t i=0;i<bytes;i+=4) {
        int inv=0;for(int c=0;c<3;c++)inv+=white[i+c]-im.bgra[i+c];
        auto alpha=BYTE(std::clamp(255-(inv+1)/3,0,255));
        im.bgra[i+3]=alpha;
        for(int c=0;c<3;c++)im.bgra[i+c]=std::min(alpha,im.bgra[i+c]);
    }
    return im;
}
}
CursorStyle importPointer(const fs::path& file) {
    auto ext=file.extension();
    bool cur=!_wcsicmp(ext.c_str(),L".cur");
    if(!cur && _wcsicmp(ext.c_str(),L".ico") && !stillFormat(file))
        fail(tr(L"请选择 PNG、ICO、CUR 或静态图片。"));
    std::error_code ec;
    if(!fs::is_regular_file(file,ec) || fs::file_size(file,ec)>32*1024*1024 || ec)
        fail(tr(L"请选择不超过 32 MB 的本地图片。"));
    CursorStyle result;
    result.separate=true;result.shape=5;result.hotX=result.hotY=.05f;
    auto bitmap=cur?readClassicCursor(file,result.hotX,result.hotY):readPng(file,256);
    bool visible=false;
    int left=bitmap.w,top=bitmap.h;
    for(int y=0;y<bitmap.h;++y)for(int x=0;x<bitmap.w;++x){
        auto i=(size_t(y)*bitmap.w+x)*4;
        BYTE alpha=bitmap.bgra[i+3];
        if(alpha>16 && (!visible || x+y<left+top)){left=x;top=y;visible=true;}
    }
    if(!visible)fail(tr(L"图片是透明的，请选择有可见图案的文件。"));
    if(!cur){
        result.hotX=(left+.5f)/bitmap.w;
        result.hotY=(top+.5f)/bitmap.h;
    }
    result.art=std::make_shared<const Image>(std::move(bitmap));
    return result;
}
fs::path pickPointer(HWND owner) {
    com_ptr<IFileOpenDialog> dialog;
    check_hresult(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_ALL,IID_PPV_ARGS(dialog.put())));
    COMDLG_FILTERSPEC filters[]={
        {tr(L"鼠标图片与光标"),L"*.png;*.cur;*.ico;*.bmp;*.jpg;*.jpeg;*.webp;*.gif;*.tif;*.tiff"},
        {tr(L"透明 PNG"),L"*.png"},{tr(L"Windows 光标和图标"),L"*.cur;*.ico"}};
    dialog->SetFileTypes(UINT(std::size(filters)),filters);
    dialog->SetOptions(FOS_FORCEFILESYSTEM|FOS_FILEMUSTEXIST|FOS_PATHMUSTEXIST|FOS_DONTADDTORECENT);
    dialog->SetTitle(tr(L"选择鼠标图片"));
    if(FAILED(dialog->Show(owner)))return {};
    com_ptr<IShellItem> item;
    check_hresult(dialog->GetResult(item.put()));
    PWSTR path{};
    check_hresult(item->GetDisplayName(SIGDN_FILESYSPATH,&path));
    Finally release([&]{CoTaskMemFree(path);});
    return fs::path(path);
}
void App::openPointer(const fs::path& file) {
    if(page!=Page::Studio && page!=Page::TipImage && page!=Page::Effects)return;
    if(page==Page::Effects && !opt.separateCursor())return;
    bool start=page!=Page::TipImage;
    if(start) {
        pointerGlobal=page==Page::Effects;rememberPointer=false;
        const auto& style=pointerGlobal?defaultPointer:desk.data.edits.cursor;
        if(!pointerGlobal && (!style.separate || desk.data.cues.empty())){tell(tr(L"这段视频没有独立指针轨迹"));return;}
        stopPlay();draftPointer=style;draftPointer.separate=true;artName.clear();pointerBounds={};
    }
    if(!file.empty()){
        try {
            auto imported=importPointer(file);
            draftPointer.art=imported.art;
            draftPointer.hotX=imported.hotX;draftPointer.hotY=imported.hotY;
            artName=file.filename().wstring();
        } catch (...) {tell(describe());return;}
    }
    draftPointer.hidden=false;draftPointer.shape=5;
    if(start)enter(Page::TipImage);
    else {toast.clear();redraw();}
}
void App::pickArt() {
    if(blocked || page!=Page::TipImage)return;
    blocked=true;Finally clear([this]{blocked=false;});
    try {auto path=pickPointer(hwnd);if(!path.empty())openPointer(path);}
    catch(...){tell(describe());}
}
void App::commitPointer() {
    if(!draftPointer.art)return;
    if(pointerGlobal || rememberPointer){
        try {saveDefaultPointer(draftPointer);}
        catch(...){tell(describe());return;}
        defaultPointer=draftPointer;
    }
    if(pointerGlobal) {
        enter(Page::Effects);
        tell(opt.cursor?tr(L"下次录制将使用这个图案"):tr(L"已保存图案，可打开鼠标图案开关"));
        return;
    }
    changed();desk.raw=false;
    desk.data.edits.cursor=draftPointer;
    enter(Page::Studio);
    tell(rememberPointer?tr(L"已应用到当前工程和以后的录制"):tr(L"已应用自定义指针，保存工程后可随原片移动"));
}
void App::clearPointerDefault(){
    if(!pointerGlobal)return;
    try {saveDefaultPointer({});}
    catch(...){tell(describe());return;}
    defaultPointer={};
    enter(Page::Effects);
    tell(tr(L"新录制将使用内置箭头，现有工程不变"));
}
void App::placeAnchor(Pt p) {
    if(!draftPointer.art || pointerBounds.w<=0 || pointerBounds.h<=0)return;
    draftPointer.hotX=std::clamp((p.x-pointerBounds.x)/pointerBounds.w,0.f,1.f);
    draftPointer.hotY=std::clamp((p.y-pointerBounds.y)/pointerBounds.h,0.f,1.f);
    redraw();
}
void App::pointerPage() {
    auto& c=canvas;auto& s=draftPointer;
    auto image=s.art;
    auto heading=[&](float x,float y,const wstring& name){c.text(name,{x,y,255,32},15,ink::title,650);};
    iconButton({15,14,32,32},Mark::Back,tr(L"取消并返回"),[this]{back();},21);
    c.text(tr(L"自定义鼠标"),{55,10,169,41},19,ink::title,650);
    c.text(pointerGlobal?tr(L"设置以后录制的默认图案"):tr(L"设置图案与点击位置"),{186,13,320,35},13,ink::muted);
    systemButtons([this]{back();});
    float dx=frame.w-studioSize.w,dy=frame.h-studioSize.h;
    c.card({22,64,522+dx,501+dy},15);
    heading(43,79,tr(L"点击位置"));
    c.text(tr(L"单击或拖动十字标记到箭头尖端。"),{43,115,480,28},13,ink::muted,450);
    Box grid{44,155,478+dx,350+dy};
    c.box(grid,10,ink::inset);
    pointerBounds={};
    if(image) {
        float scaleDown=std::min((grid.w-84)/image->w,(grid.h-60)/image->h);
        float w=scaleDown*image->w,h=scaleDown*image->h;
        Box b=pointerBounds={grid.cx()-.5f*w,grid.cy()-.5f*h,w,h};
        c.clip(b);
        for(int row=0;row*14<b.h;row++)for(int col=0;col*14<b.w;col++)if(((row+col)&1)==0)
            c.box({b.x+14*col,b.y+14*row,14,14},0,Color{0xdbdbdb,0x3c3c3c});
        c.unclip();
        c.stroke(b,0,ink::faint,.8f);
        c.alphaImage(*image,b);
        float x=b.x+b.w*s.hotX,y=b.y+b.h*s.hotY;
        for(auto color:{0xffffffu,0xe54632u}) {
            float thickness=color==0xffffffu?3.5f:1.6f;
            c.line({x,y-19},{x,y-4},color,thickness);c.line({x,y+4},{x,y+19},color,thickness);
            c.line({x-19,y},{x-4,y},color,thickness);c.line({x+4,y},{x+19,y},color,thickness);
            c.ring(x,y,6,color,thickness);
        }
        c.dot(x,y,1.35f,ink::red);
        link(b,tr(L"设置点击点"),[]{});
        c.text(artName.empty()?(pointerGlobal?tr(L"当前默认图案"):tr(L"工程内图片")):artName,{44,513+dy,304+dx,38},13,ink::text,500);
        c.text(dimsText({image->w,image->h})+L" px",{349+dx,513+dy,174,38},13,ink::muted,450,right);
    } else {
        c.translate(dx*.5f,dy*.5f);
        c.symbol(Mark::Cursor,263,226,44,ink::accent);
        c.text(tr(L"拖入鼠标图片"),{67,290,432,36},18,ink::title,620,center);
        c.text(tr(L"推荐透明 PNG 或静态 CUR，也支持 ICO 和常见图片"),{62,329,442,35},13,ink::muted,450,center);
        button({195,389,176,43},tr(L"从电脑选择"),[this]{pickArt();},true,Mark::Folder);
    }
    c.translate(dx,0);
    c.card({557,64,341,501+dy},15);
    heading(578,79,tr(L"效果预览"));
    auto show=[&](Box b,Color paper,Color line) {
        c.box(b,10,paper);
        float x=b.cx()-10,y=b.cy()-13;
        c.clip(b);
        c.ring(x,y,23,line,1.5f,.5f);c.dot(x,y,3.5f,line);
        if(image) {
            float factor=s.scale*.38f/std::max(image->w,image->h);
            float w=image->w*factor,h=image->h*factor;
            c.alphaImage(*image,{x-s.hotX*w,y-s.hotY*h,w,h});
        }
        c.unclip();
    };
    show({578,124,144,116},0xf1f1f1,0x111111);
    show({733,124,144,116},0x222222,0xffffff);
    button({578,255,299,40},image?tr(L"更换图片"):tr(L"导入图片"),[this]{pickArt();},false,Mark::Image);
    heading(578,316,tr(L"图案大小"));
    Box choose{743,316,135,33};
    button(choose,to_wstring(s.scale)+L"%    ▾",[this,choose]{
        vector<Choice> options;
        for(int n:{75,100,125,150,175,200,250})options.push_back({to_wstring(n)+L"%",n==draftPointer.scale});
        beginMenu(choose,std::move(options),[this](int i){
            constexpr int values[]{75,100,125,150,175,200,250};
            draftPointer.scale=values[i];redraw();
        });
    });
    c.line({578,369},{878,369},ink::border);
    heading(578,387,tr(L"点击点"));
    if(image) {
        auto x=std::clamp(int(std::floor(s.hotX*image->w)),0,image->w-1);
        auto y=std::clamp(int(std::floor(s.hotY*image->h)),0,image->h-1);
        c.text(L"X "+to_wstring(x)+L"    Y "+to_wstring(y),{717,386,160,33},13,ink::accent,550,right);
    }
    button({578,430,145,37},tr(L"左上角"),[this]{draftPointer.hotX=draftPointer.hotY=0;redraw();},false,Mark::More,!image);
    button({733,430,145,37},tr(L"居中"),[this]{draftPointer.hotX=draftPointer.hotY=.5f;redraw();},false,Mark::More,!image);
    c.text(tr(L"圆心是点击位置，可用方向键微调。"),{578,481,297,62},13,ink::muted,450,Align::Left,true);
    c.translate(0,dy);
    if(pointerGlobal) {
        if(defaultPointer.art)
            button({22,586,150,44},tr(L"恢复内置箭头"),[this]{clearPointerDefault();});
        c.text(tr(L"只对以后的可编辑录制生效，现有工程不变。"),{defaultPointer.art?187.f:24.f,587,437,42},13,ink::muted,450);
    } else {
        bool hot=bool(image) && link({22,589,212,38},tr(L"将图案、大小和点击点设为新录制的默认值"),[this]{
            rememberPointer=!rememberPointer;redraw();
        });
        c.toggle({24,597,39,22},rememberPointer,hot);
        c.text(tr(L"也用于以后的录制"),{75,585,154,45},13.5f,image?ink::text:ink::muted,550);
        c.text(tr(L"图案最长边 256 像素，随工程保存。"),{252,586,370,43},13,ink::muted,450);
    }
    c.translate(dx,dy);
    button({629,586,101,44},tr(L"取消"),[this]{back();});
    button({741,586,157,44},pointerGlobal?tr(L"保存默认图案"):tr(L"应用图案"),[this]{commitPointer();},true,Mark::Check,!image);
}
void App::indexEvents(){
    desk.events.clear();desk.pinnedEvent=-1;
    const auto& track=desk.data.cues;
    for(uint32_t i=0;i<track.size();++i)
        if((track[i].action==1 || track[i].action==2) && track[i].time<clip.duration)desk.events.push_back(i);
    canRegenerate=!desk.events.empty();
}
int App::nearestEvent(Tick time) const {
    auto& events=desk.events;
    if(events.empty())return -1;
    auto at=[&](uint32_t index){return desk.data.cues[index].time;};
    int pinned=desk.pinnedEvent;
    if(pinned>=0 && pinned<int(events.size()) && at(events[pinned])==time)return pinned;
    auto it=std::lower_bound(events.begin(),events.end(),time,[&](uint32_t id,Tick t){return at(id)<t;});
    if(it==events.end() || (it!=events.begin() && time-at(*(it-1))<at(*it)-time))--it;
    return int(it-events.begin());
}
void App::jumpEvent(int index) {
    if(desk.events.empty())return;
    index=std::clamp(index,0,int(desk.events.size())-1);
    desk.pinnedEvent=index;
    auto& click=desk.data.cues[desk.events[index]];
    desk.cursorPanel=desk.mark=desk.raw=false;desk.reviewPanel=true;
    seek(click.time);
}
void App::addEventShot() {
    int index=nearestEvent(previewTime);
    if(index<0){addShot();return;}
    auto& cue=desk.data.cues[desk.events[index]];
    jumpEvent(index);
    int existing=shotAt(desk.data,cue.time);
    if(existing>=0){
        if(desk.data.edits.zoomMuted){changed();desk.data.edits.zoomMuted=false;}
        selectShot(false,existing,false);
    } else {
        addShot(&cue);
        if(shotAt(desk.data,cue.time)<0)return;
    }
    desk.reviewPanel=false;
    tell(existing>=0?tr(L"此处已有放大，可拖动区段调整"):tr(L"已添加这次放大，可拖动两端调整起止时间"));
}
void App::switchZoom() {
    auto& e=desk.data.edits;
    if(e.shots.empty()){
        if(desk.events.empty()){addShot();desk.reviewPanel=false;return;}
        changed();chooseShots(desk.data,clip.duration,opt.zoomPercent);
        if(!e.shots.empty())selectShot(false,0);
        tell(tr(L"已精简生成 ")+to_wstring(e.shots.size())+tr(L" 段放大，可撤销"));
    } else {
        changed();e.zoomMuted=!e.zoomMuted;
        if(e.zoomMuted)tell(tr(L"已关闭放大，时间段仍会保留"));
    }
    desk.raw=false;
}
void App::switchPointer() {
    auto& s=desk.data.edits.cursor;
    if(!s.separate || desk.data.cues.empty())return;
    changed();desk.raw=false;
    bool disable=s.shown();
    if(!s.shape)s.shape=1;
    s.hidden=disable;
}
void App::reviewOptions() {
    auto& s=desk;auto& e=s.data.edits;auto& c=canvas;auto& style=e.cursor;
    const int count=int(s.events.size());
    const int selected=nearestEvent(previewTime);
    auto number=to_wstring(e.shots.size());
    bool manual=style.separate && !s.data.cues.empty();
    auto tiny=[&](Box r,const wstring& label,const wstring& hint,Action fn,bool strong=false,bool disabled=false) {
        bool hot=!disabled && link(r,hint,std::move(fn));
        c.box(r,12,strong?ink::hint:hot?ink::hover:ink::inset);
        c.text(label,r,13,disabled?ink::faint:hot?ink::accent:ink::text,strong?600:500,center);
    };
    auto toggle=[&](float y,const wstring& label,bool on,Action fn,bool locked=false){
        bool hot=!locked && link({617,y,265,34},label,std::move(fn));
        c.text(label,{621,y,213,34},13.5f,locked?ink::faint:ink::text,550);
        if(locked)c.text(tr(L"无轨迹"),{803,y,77,34},12,ink::muted,450,right);
        else c.toggle({841,y+6,39,22},on,hot);
    };
    c.symbol(Mark::Focus,621,81,19,ink::accent);
    c.text(tr(L"录后选择"),{648,73,124,35},15,ink::title,650);
    tiny({777,76,104,31},tr(L"编辑镜头"),tr(L"调整开始、结束、倍率和焦点"),[this]{desk.reviewPanel=false;});
    bool on=!e.zoomMuted&&!e.shots.empty();
    toggle(116,e.shots.empty()?(count?tr(L"自动放大"):tr(L"放大")):tr(L"放大    ·    ")+number+tr(L" 段"),on,[this]{switchZoom();});
    if(count) {
        auto& hit=s.data.cues[s.events[selected]];
        bool at=abs(previewTime-hit.time)<ms;
        wstring title=hit.action==2?tr(L"标记 "):tr(L"点击 ");
        title+=to_wstring(selected+1)+L" / "+to_wstring(count)+L"   "+timeText(hit.time,true);
        iconButton({617,154,30,30},Mark::Back,tr(L"上一次点击  ["),[this,selected]{jumpEvent(selected-1);},15);
        tiny({649,154,202,30},title,tr(L"跳到这次点击"),[this,selected]{jumpEvent(selected);},at);
        iconButton({852,154,30,30},Mark::Next,tr(L"下一次点击  ]"),[this,selected]{jumpEvent(selected+1);},15);
        bool inside=shotAt(s.data,hit.time)>=0;
        tiny({621,193,126,32},inside?tr(L"编辑这段放大"):hit.action==2?tr(L"放大此处标记"):tr(L"放大这次点击"),tr(L"只定位到这次操作"),[this]{addEventShot();},true);
        tiny({755,193,126,32},tr(L"批量生成   ▾"),tr(L"手动选择按哪些点击生成镜头"),[this]{generateMenu({651,193,230,32});});
    } else {
        c.text(tr(L"没有点击标记，可拖动时间线后手动添加。"),{621,153,263,33},12,ink::muted);
        tiny({621,193,260,32},tr(L"在当前时刻放大"),tr(L"手动添加  Z"),[this]{addShot();desk.reviewPanel=false;},true);
    }
    c.line({621,240},{881,240},ink::border);
    toggle(248,tr(L"鼠标图案"),style.shown(),[this]{switchPointer();},!manual);
    toggle(285,tr(L"点击特效"),style.pulse,[this]{changed();desk.raw=false;auto& p=desk.data.edits.cursor.pulse;p=!p;},!manual);
    tiny({621,329,126,32},style.art?tr(L"自定义图案"):tr(L"导入鼠标图片"),tr(L"导入图片并校准点击点"),[this]{openPointer();},false,!manual);
    tiny({755,329,126,32},tr(L"样式与高亮"),tr(L"大小、平滑、点击色彩和高亮  C"),[this]{
        desk.cursorPanel=true;desk.raw=desk.mark=false;
    },false,!manual);
    if(!manual)c.text(tr(L"原片中的指针无法单独隐藏。"),{621,372,263,35},12.2f,ink::muted,450);
    else if(s.events.size() && e.shots.empty())c.text(tr(L"选择一次点击，也可以只录原画面。"),{621,372,263,35},12.2f,ink::muted,450);
}
} // namespace qf
