#include "ui.hpp"
namespace qf {
namespace {
constexpr Box picture{22,64,568,320};
constexpr Box ruler{100,442,779,109};
constexpr Box zoomLane{100,475,779,30},coverLane{100,512,779,27};
constexpr auto center=Align::Center;
constexpr auto right=Align::Right;
Box contained(Dims im) {
    if(!im.w||!im.h)return picture;
    float r=std::min(picture.w/im.w,picture.h/im.h);
    return {picture.cx()-im.w*r*.5f,picture.cy()-im.h*r*.5f,im.w*r,im.h*r};
}
float timelineX(const StudioState& s,Tick t) {
    return ruler.x+float(double(t-s.start)*ruler.w/std::max<Tick>(1,s.range));
}
Tick timeAt(const StudioState& s,float x) {
    return s.start+Tick(std::clamp((x-ruler.x)/ruler.w,0.f,1.f)*s.range);
}
int total(const StudioState& s) {
    return int(s.area?s.data.edits.covers.size():s.data.edits.shots.size());
}
bool selected(const StudioState& s) {
    return s.selected>=0 && s.selected<total(s);
}
struct Span {Tick* a;Tick* b;};
Span segment(StudioState& s,int i) {
    if(s.area) {
        auto& c=s.data.edits.covers.at(i);return {&c.begin,&c.end};
    }
    auto& q=s.data.edits.shots.at(i);return {&q.begin,&q.end};
}
void boundaries(const StudioState& s,Tick& left,Tick& rightEdge) {
    if(s.area)return;
    if(s.selected>0)left=s.data.edits.shots[s.selected-1].end;
    if(s.selected+1<total(s))rightEdge=s.data.edits.shots[s.selected+1].begin;
}
bool hasClicks(const Project& p) {
    return std::any_of(p.cues.begin(),p.cues.end(),[](auto& c){return c.action==1 || c.action==2;});
}
wstring countLabel(int count,const wchar_t* unit) {
    return to_wstring(count)+unit;
}
}
bool App::prepareProject() {
    if(clip.file==desk.source && (desk.backed || desk.dirty))return desk.backed;
    desk={};desk.source=clip.file;desk.range=clip.duration;
    desk.backed=loadProject(clip,desk.data);
    clip.hasProject=desk.backed;
    return desk.backed;
}
void App::setupStudio(bool automatic) {
    if(clip.png || clip.duration<minShot || clip.duration>72*3600*sec || !preview){
        tell(L"请使用可预览且时长至少 0.2 秒的视频");return;
    }
    bool loadedPlan=false;wstring issue;
    try {loadedPlan=prepareProject();}
    catch (...) {issue=L"无法加载镜头文件，已打开未遮挡的原片";}
    indexEvents();
    desk.reviewPanel=opt.reviewFirst() && (automatic || (loadedPlan && desk.data.edits.cursor.separate &&
        desk.data.edits.shots.empty() && desk.data.edits.covers.empty()));
    desk.cursorPanel=false;
    if(automatic && !opt.reviewFirst() && issue.empty() && opt.autoSmooth && clip.fps<59.9) {
        auto& edits=desk.data.edits;
        if(loadedPlan && (!edits.shots.empty() || !edits.covers.empty() || edits.halo || edits.cursor.separate || edits.backdrop.style))renderStudio(true);
        else process(true);
        return;
    }
    enter(Page::Studio);
    if(!desk.data.edits.shots.empty())selectShot(false,0);
    else if(!desk.data.edits.covers.empty())selectShot(true,0);
    else seek(0);
    if(!mediaAvailable(desk.data.edits.backdrop))tell(L"缺少背景文件，请在「背景」中重新选择");
    else if(!issue.empty())tell(issue);
    else if(automatic && opt.reviewFirst())tell(L"原片已保存，可选择放大时间、鼠标图案和点击特效");
    else if(automatic)tell(desk.data.edits.shots.empty()?L"录制已保存，可手动添加镜头":
        L"录制已保存，已生成 "+countLabel(int(desk.data.edits.shots.size()),L" 个镜头"));
}
void App::renderStudio(bool interpolate) {
    stopPlay();
    if(desk.mark){tell(L"请先框选遮挡范围，或按 Esc 取消");return;}
    if(desk.dirty && desk.backed) {
        try {saveEdits();}
        catch (...) {
            auto message=describe()+L"\n\n要用当前设置继续导出副本吗？本次改动不会写入工程。";
            if(MessageBoxW(hwnd,message.c_str(),L"工程没有保存",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)!=IDYES)return;
        }
    }
    newExport(interpolate,true);
}
void App::stopPlay() {
    if(desk.playing) {
        stopPreview=true;
        desk.playing=false;
        ++token;pendingPreview=false;
    }
}
void App::play() {
    if(desk.playing) {stopPlay();redraw();return;}
    if(previewTime>=clip.duration-90*ms)previewTime=0;
    if(previewTime<desk.start || previewTime>desk.start+desk.range)
        desk.start=std::clamp<Tick>(previewTime,0,clip.duration-desk.range);
    desk.mark=false;desk.raw=false;desk.playing=true;
    token++;pendingPreview=true;tryPreview();redraw();
}
void App::seek(Tick t,bool sync) {
    stopPlay();
    t=std::clamp<Tick>(t,0,clip.duration-1);
    if(sync) {
        desk.selected=shotAt(desk.data,t);desk.area=false;
    }
    if(t<desk.start || t>desk.start+desk.range)
        desk.start=std::clamp<Tick>(t-desk.range/2,0,clip.duration-desk.range);
    loadFrame(t);redraw();
}
void App::changed() {
    stopPlay();
    if(desk.undo.size()>=24) desk.undo.pop_front();
    desk.undo.push_back(desk.data.edits);
    desk.redo.clear();
    desk.dirty=true;redraw();
}
void App::undoEdit(bool redo) {
    stopPlay();
    auto& source=redo?desk.redo:desk.undo;
    auto& dst=redo?desk.undo:desk.redo;
    if(source.empty())return;
    dst.push_back(std::move(desk.data.edits));
    desk.data.edits=std::move(source.back());source.pop_back();
    desk.dirty=true;desk.mark=false;
    desk.area=false;desk.selected=shotAt(desk.data,previewTime);redraw();
}
void App::selectShot(bool area,int which,bool jump) {
    stopPlay();desk.area=area;desk.selected=which;desk.mark=false;desk.cursorPanel=false;
    if(!selected(desk)){desk.selected=-1;redraw();return;}
    auto [a,b]=segment(desk,which);
    if(jump)seek(*a+std::min<Tick>(520*ms,(*b-*a)/2),false);
}
void App::generateMenu(Box anchor) {
    if(!hasClicks(desk.data)){tell(L"没有录制点击信息，可手动添加镜头");return;}
    stopPlay();
    beginMenu(anchor,{{L"精简 · 普通点击间隔 6 秒以上",false},{L"全部 · 合并相邻点击",false},
        {L"只用快捷键标记",false},{L"清空放大，保留点击标记",false}},[this](int i){
        if(i==2 && std::none_of(desk.events.begin(),desk.events.end(),[this](uint32_t id){
            return desk.data.cues[id].action==2;
        })){tell(L"没有快捷键标记，已保留原有镜头");return;}
        changed();
        if(i==3){desk.data.edits.shots.clear();desk.data.edits.zoomMuted=false;}
        else if(i==1)generateShots(desk.data,clip.duration,opt.zoomPercent);
        else chooseShots(desk.data,clip.duration,opt.zoomPercent,i==2);
        desk.selected=-1;desk.area=desk.raw=false;
        if(!desk.data.edits.shots.empty())selectShot(false,0);
        tell(i==3?L"已清空放大，可撤销":L"已生成 "+countLabel(total(desk),L" 个镜头，可撤销"));
    });
}
void App::insertShot(Tick a,Tick b,const Cue* click) {
    auto& shots=desk.data.edits.shots;
    if(shots.size()>=maxShots){tell(L"镜头数量已达上限");return;}
    auto at=std::lower_bound(shots.begin(),shots.end(),a,[](auto& s,Tick t){return s.begin<t;});
    if(at!=shots.begin())a=std::max(a,(at-1)->end);
    b=std::min(b,at==shots.end()?clip.duration:at->begin);
    if(a<0 || b-a<minShot){tell(L"请在空白处选择至少 0.2 秒");return;}
    int i=int(at-shots.begin());
    changed();desk.data.edits.zoomMuted=false;
    shots.insert(at,{a,b,click?click->x:.5f,click?click->y:.5f,opt.zoomPercent,false});
    desk.reviewPanel=desk.raw=desk.cursorPanel=false;
    selectShot(false,i,!click);
    if(click)seek(click->time,false);
}
void App::addShot(const Cue* click) {
    stopPlay();
    int here=shotAt(desk.data,previewTime);
    if(here>=0){
        selectShot(false,here,false);desk.reviewPanel=false;
        if(desk.data.edits.zoomMuted){changed();desk.data.edits.zoomMuted=false;}
        tell(L"此处已有镜头，可直接调整");return;
    }
    auto& shots=desk.data.edits.shots;
    auto at=std::lower_bound(shots.begin(),shots.end(),previewTime,[](auto& s,Tick t){return s.begin<t;});
    Tick left=at==shots.begin()?0:(at-1)->end,rightEdge=at==shots.end()?clip.duration:at->begin;
    if(rightEdge-left<minShot){tell(L"此处空隙不足 0.2 秒");return;}
    // A manual lens begins at the playhead. A recorded click needs a short
    // lead-in so it is legible even if the pointer moves on immediately.
    Tick a=std::clamp(previewTime-(click?280*ms:0),left,rightEdge-minShot);
    Tick b=std::min(rightEdge,click?previewTime+1720*ms:a+2400*ms);
    if(click){
        // Keep a distinct subsequent action selectable. Rapid double-clicks
        // share one lens and never shorten it to just a few frames.
        auto& events=desk.events;
        auto next=std::upper_bound(events.begin(),events.end(),previewTime+400*ms,
            [&](Tick t,uint32_t id){return t<desk.data.cues[id].time;});
        if(next!=events.end())b=std::min(b,desk.data.cues[*next].time);
    }
    insertShot(a,b,click);
}
void App::maskMode() {
    stopPlay();
    if(desk.data.edits.covers.size()>=maxCovers){tell(L"最多添加 32 个遮挡区域");return;}
    desk.reviewPanel=desk.cursorPanel=false;
    desk.mark=!desk.mark;
    if(desk.mark)tell(L"在原画面拖出矩形，默认遮挡整个片段");
    redraw();
}
void App::cutSelection() {
    if(!selected(desk))return;
    changed();
    if(desk.area) {
        auto& items=desk.data.edits.covers;
        items.erase(items.begin()+desk.selected);
    } else {
        auto& items=desk.data.edits.shots;
        items.erase(items.begin()+desk.selected);
    }
    desk.selected=-1;desk.mark=false;
}
void App::saveEdits() {
    stopPlay();
    auto asset=saveProject(clip,desk.data,desk.backed);
    // Use the portable copy immediately, including after an undo/redo.
    auto& active=desk.data.edits.backdrop;
    if(!asset.empty() && asset!=active.file) {
        for(auto* versions:{&desk.undo,&desk.redo})
            for(auto& v:*versions)if(v.backdrop.file==active.file)v.backdrop.file=asset;
        active.file=std::move(asset);
        decor.clearFrame();
    }
    clip.hasProject=desk.backed=true;desk.dirty=false;
    tell(L"已保存工程和所用素材");
}
bool App::confirmLeave() {
    stopPlay();
    if(!desk.dirty)return true;
    int vote=MessageBoxW(hwnd,L"将镜头、遮挡和背景保存到原片旁的工程吗？\n选择“否”会放弃未保存的更改。原片不会改变。",
        L"保存镜头设置",MB_YESNOCANCEL|MB_ICONQUESTION);
    if(vote==IDCANCEL)return false;
    if(vote==IDYES)saveEdits();
    else desk.source.clear();
    return true;
}
void App::stillFrame() {
    stopPlay();
    fs::create_directories(opt.folder);
    auto out=newName(opt.folder,true);
    auto temp=out;temp+=L"."+to_wstring(clockNow())+L".part";
    HANDLE file=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)fail(L"截图无法写入，请检查保存文件夹。");
    CloseHandle(file);
    Finally remove([&]{DeleteFileW(temp.c_str());});
    renderStill(clip,desk.data,previewTime,temp);
    if(!MoveFileExW(temp.c_str(),out.c_str(),MOVEFILE_WRITE_THROUGH))fail(L"无法保存当前画面。");
    tell(L"已将当前效果保存为 PNG，可在最近文件中查看");
}
void App::adjustRange(int change) {
    stopPlay();
    Tick before=desk.range;
    Tick span=std::clamp<Tick>(change>0?before/2:before*2,std::min(sec,clip.duration),clip.duration);
    Tick anchor=std::clamp<Tick>(previewTime,desk.start,desk.start+before);
    desk.start=std::clamp<Tick>(anchor-Tick(double(anchor-desk.start)*span/before),0,clip.duration-span);
    desk.range=span;redraw();
}
void App::adjustBoundary(bool finish,Tick delta) {
    if(!selected(desk))return;
    Tick l=0,r=clip.duration;boundaries(desk,l,r);
    auto [a,b]=segment(desk,desk.selected);
    Tick minimum=std::min(minShot,*b-*a);
    changed();
    if(finish)*b=std::clamp(*b+delta,*a+minimum,r);
    else *a=std::clamp(*a+delta,l,*b-minimum);
    seek(finish?*b-1:*a,false);
}
bool App::studioPress(Pt pt) {
    Box canvasBox=contained(clip.size);
    if(!desk.raw && !desk.mark && desk.data.edits.backdrop.style) {
        auto output=desk.data.edits.backdrop.output(clip.size);
        canvasBox=contained(output);
        auto fit=letterbox(clip.size,output);
        auto f=place(desk.data.edits.backdrop,output,{},fit.w,fit.h).front;
        canvasBox={canvasBox.x+f.x*canvasBox.w,canvasBox.y+f.y*canvasBox.h,f.w*canvasBox.w,f.h*canvasBox.h};
    }
    if(!canvasBox.contains(pt)&&!ruler.contains(pt))return false;
    stopPlay();keyboardNav=false;
    desk.anchor=desk.corner=pt;desk.dragMoved=false;
    pressed=-1;
    if(canvasBox.contains(pt)) {
        desk.reviewPanel=false;
        if(desk.mark)desk.drag=Drag::Region;
        else {
            auto view=desk.raw?Effects{}:viewAt(desk.data,previewTime).view;
            desk.anchor={view.originX+(pt.x-canvasBox.x)/canvasBox.w*view.span,
                         view.originY+(pt.y-canvasBox.y)/canvasBox.h*view.span};
            int here=shotAt(desk.data,previewTime);
            if(here<0) {desk.selected=-1;addShot();}
            else {selectShot(false,here,false);changed();desk.data.edits.zoomMuted=false;}
            if(!selected(desk))return true;
            auto& q=desk.data.edits.shots[desk.selected];
            q.x=desk.anchor.x;q.y=desk.anchor.y;q.follow=false;
            desk.drag=Drag::Focus;
        }
    } else {
        desk.mark=false;
        Tick at=std::min(timeAt(desk,pt.x),clip.duration-1);
        if(pt.y>=459 && pt.y<475 && !desk.events.empty()){
            auto index=nearestEvent(at);
            auto t=desk.data.cues[desk.events[index]].time;
            if(abs(timelineX(desk,t)-pt.x)<=8){jumpEvent(index);return true;}
        }
        desk.grab=at;
        desk.drag=Drag::Seek;
        auto pick=[&](bool cover) {
            int found=-1;
            if(cover) {
                auto& regions=desk.data.edits.covers;
                for(int i=int(regions.size())-1;i>=0;--i) {
                    auto& a=regions[i];
                    if(at>=a.begin && at<a.end){found=i;break;}
                }
            } else found=shotAt(desk.data,at);
            if(found<0)return;
            desk.reviewPanel=desk.cursorPanel=false;
            selectShot(cover,found,false);
            auto [a,b]=segment(desk,desk.selected);
            desk.oldBegin=*a;desk.oldEnd=*b;
            float x1=timelineX(desk,*a),x2=timelineX(desk,*b);
            float handle=std::min(9.f,(x2-x1)*.29f);
            desk.drag=pt.x<x1+handle?Drag::Start:pt.x>x2-handle?Drag::End:Drag::Shift;
        };
        if(zoomLane.contains(pt)) {
            pick(false);
            if(desk.drag==Drag::Seek) {
                desk.drag=Drag::Insert;
                auto& shots=desk.data.edits.shots;
                auto next=std::lower_bound(shots.begin(),shots.end(),at,[](auto& s,Tick t){return s.begin<t;});
                desk.oldBegin=next==shots.begin()?0:(next-1)->end;
                desk.oldEnd=next==shots.end()?clip.duration:next->begin;
            }
        }
        if(coverLane.contains(pt))pick(true);
        seek(at,desk.drag==Drag::Seek || desk.drag==Drag::Insert);
    }
    SetCapture(hwnd);redraw();
    return true;
}
void App::studioDrag(Pt pt,bool finish) {
    auto kind=desk.drag;
    if(kind==Drag::None)return;
    if(kind==Drag::Seek)seek(timeAt(desk,pt.x));
    else if(kind==Drag::Insert) {
        if(abs(pt.x-desk.anchor.x)>=4 || desk.dragMoved) {
            desk.dragMoved=true;
            auto edge=std::clamp(timeAt(desk,pt.x),desk.oldBegin,desk.oldEnd);
            desk.corner.x=timelineX(desk,edge);
            if(finish)insertShot(std::min(desk.grab,edge),std::max(desk.grab,edge));
            else seek(edge>desk.grab?edge-1:edge,false);
        }
    }
    else if(kind==Drag::Focus || kind==Drag::Region) {
        auto box=contained(clip.size);
        Pt at{std::clamp(pt.x,box.x,box.right()),std::clamp(pt.y,box.y,box.bottom())};
        if(kind==Drag::Region) {
            desk.corner=at;
            if(finish) {
                auto p=desk.anchor;
                if(abs(p.x-at.x)>=5 && abs(p.y-at.y)>=5) {
                    changed();
                    auto unit=[](float n){return std::clamp(n,0.f,1.f);};
                    desk.data.edits.covers.push_back({0,clip.duration,
                        unit((std::min(p.x,at.x)-box.x)/box.w),unit((std::min(p.y,at.y)-box.y)/box.h),
                        unit((std::max(p.x,at.x)-box.x)/box.w),unit((std::max(p.y,at.y)-box.y)/box.h)});
                    selectShot(true,int(desk.data.edits.covers.size())-1,false);
                } else tell(L"请按住鼠标拖出一个矩形");
            }
        } else if(selected(desk) && !desk.area) {
            // While dragging display the uncropped source, so the pointer
            // remains in image space even when the selected zoom is large.
            if(!desk.dragMoved && (abs(pt.x-desk.corner.x)+abs(pt.y-desk.corner.y)>4))desk.dragMoved=true;
            if(desk.dragMoved) {
                auto& q=desk.data.edits.shots[desk.selected];
                q.x=std::clamp((at.x-box.x)/box.w,0.f,1.f);q.y=std::clamp((at.y-box.y)/box.h,0.f,1.f);
            }
        }
    } else if(selected(desk)) {
        Tick t=timeAt(desk,pt.x);
        if(abs(pt.x-desk.anchor.x)>2 || desk.dragMoved) {
            if(!desk.dragMoved){changed();desk.dragMoved=true;}
            auto [a,b]=segment(desk,desk.selected);
            Tick l=0,r=clip.duration;boundaries(desk,l,r);
            Tick amount=std::min(minShot,desk.oldEnd-desk.oldBegin);
            if(kind==Drag::Start) {*a=std::clamp(t,l,*b-amount);seek(*a,false);}
            else if(kind==Drag::End) {*b=std::clamp(t,*a+amount,r);seek(*b-1,false);}
            else {
                Tick length=desk.oldEnd-desk.oldBegin;
                *a=std::clamp(desk.oldBegin+t-desk.grab,l,r-length);*b=*a+length;
                seek(*a+std::clamp<Tick>(desk.grab-desk.oldBegin,0,length-1),false);
            }
        }
    }
    if(finish)desk.drag=Drag::None;
    redraw();
}
void App::studioKey(int key) {
    if(desk.drag!=Drag::None)return;
    if(key=='B'){openDecor();return;}
    bool ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0;
    if(ctrl && key=='Z')undoEdit();
    else if(ctrl && key=='Y')undoEdit(true);
    else if(ctrl && key=='S')saveEdits();
    else if(key==VK_SPACE)play();
    else if(key==VK_DELETE)cutSelection();
    else if(key==VK_HOME)seek(0);
    else if(key==VK_END)seek(clip.duration-1);
    else if(key==VK_LEFT || key==VK_RIGHT) {
        Tick delta=ctrl?sec:std::max<Tick>(1,Tick(sec/std::clamp(clip.fps,1.,240.)));
        seek(previewTime+(key==VK_LEFT?-delta:delta));
    } else if(key=='Z'){addShot();desk.reviewPanel=desk.cursorPanel=false;}
    else if(key==VK_OEM_4 || key==VK_OEM_6)jumpEvent(nearestEvent(previewTime)+(key==VK_OEM_4?-1:1));
    else if(key=='R' && !ctrl){desk.reviewPanel=!desk.reviewPanel;desk.cursorPanel=desk.mark=false;redraw();}
    else if(key=='I' && !ctrl)openPointer();
    else if(!ctrl && key=='C' && desk.data.edits.cursor.separate){
        desk.raw=false;desk.mark=false;desk.cursorPanel=!desk.cursorPanel;redraw();
    }
    else if(key=='M')maskMode();
}
void Canvas::cursorArt(Box img,const FocusFrame& fx) {
    auto at=[&](const Pointer& p) {
        return Pt{img.x+img.w*(p.x-fx.view.originX)/fx.view.span,
                  img.y+img.h*(p.y-fx.view.originY)/fx.view.span};
    };
    float side=std::min(img.w,img.h);
    auto color=FocusFrame::colors[fx.tint];
    if(fx.halo.inside) {
        auto p=at(fx.halo);
        dot(p.x,p.y,side*.033f,color,.29f);
        ring(p.x,p.y,side*.033f,color,std::max(.75f,.0057f*side),.93f);
    }
    if(fx.click.inside) {
        auto p=at(fx.click);
        float r=side*(.014f+.058f*fx.pulse*(2.f-fx.pulse));
        ring(p.x,p.y,r,color,std::max(.85f,side*.0048f),1.f-fx.pulse);
    }
    if(!fx.tip.inside)return;
    auto p=at(fx.tip);
    float z=fx.tipSize(side);
    if(fx.shape==5 && fx.art) {
        float factor=z/std::max(fx.art->w,fx.art->h);
        float w=fx.art->w*factor,h=fx.art->h*factor;
        alphaImage(*fx.art,{p.x-fx.hotX*w,p.y-fx.hotY*h,w,h});
        return;
    }
    auto point=[&](float x,float y){return Pt{p.x+x*z,p.y+y*z};};
    auto lineColor=fx.shape==1?0xffffffu:0x0e2428u;
    auto fill=fx.shape==1?0x0e2428u:fx.shape==2?0xffffffu:color;
    float border=std::max(.48f,.061f*z);
    if(fx.shape==4) {
        dot(p.x,p.y,.26f*z+border,lineColor);
        dot(p.x,p.y,.26f*z,fill);
    } else {
        std::initializer_list<Pt> arrow{p,point(.045f,.875f),point(.275f,.66f),
            point(.46f,1.f),point(.625f,.905f),point(.44f,.565f),point(.765f,.555f),p};
        poly(arrow,lineColor,false,2*border);
        poly(arrow,fill,true);
    }
}
void App::studio() {
    auto& c=canvas;auto& s=desk;auto& edit=s.data.edits;
    const Color warm=0xbf6c23;
    bool chosen=selected(s);
    bool zoom=chosen && !s.area;
    bool raw=s.raw || s.mark || (s.drag==Drag::Focus && s.dragMoved);
    auto icon=[&](float x,float y,Mark m,const wstring& name,Action fn,float size=18) {
        iconButton({x,y,32,32},m,name,std::move(fn),size);
    };
    icon(15,14,Mark::Back,L"返回原片",[this]{back();},21);
    c.text(L"镜头编辑",{55,10,107,41},18,ink::title,650);
    c.text(clip.file.stem().wstring(),{148,12,79,38},11.5f,ink::muted,450);
    link({148,12,79,38},clip.file.filename().wstring(),[this]{reveal(clip.file,true);});
    auto tiny=[&](Box r,const wstring& label,const wstring& hint,Action fn,bool active=false,bool disabled=false) {
        bool hot=!disabled && link(r,hint,std::move(fn));
        c.box(r,8,active?ink::hint:hot?0xe9f4f1:ink::paper);
        c.stroke(r.inset(.5f),8,active?0xb3e4d5:ink::border,1);
        c.text(label,r,12.5f,disabled?ink::faint:active||hot?ink::accent:ink::text,550,center);
    };
    tiny({232,15,93,32},L"录后选择",L"放大、鼠标图案与点击特效  R",[this]{
        stopPlay();desk.reviewPanel=!desk.reviewPanel || desk.cursorPanel;desk.mark=desk.cursorPanel=desk.raw=false;
    },s.reviewPanel&&!s.cursorPanel);
    tiny({332,15,72,32},L"背景",L"更换背景和视频布局  B",[this]{openDecor();},edit.backdrop.style!=0);
    tiny({414,15,61,32},L"GIF",L"带镜头和遮挡导出为动图",[this]{gifStart();});
    tiny({486,15,58,32},L"撤销",L"撤销  Ctrl + Z",[this]{undoEdit();},false,s.undo.empty());
    tiny({551,15,58,32},L"重做",L"重做  Ctrl + Y",[this]{undoEdit(true);},false,s.redo.empty());
    tiny({620,15,102,32},s.dirty?L"保存工程  ·":L"保存工程",L"在原片旁保存 .qfz 镜头文件  Ctrl + S",[this]{saveEdits();},s.dirty);
    icon(734,15,Mark::Screenshot,L"保存当前效果为 PNG",[this]{stillFrame();},19);
    icon(776,15,Mark::Folder,L"打开原片所在文件夹",[this]{reveal(clip.file,true);});
    c.box({823,21,1,19},0,ink::border);
    icon(837,15,Mark::Minus,L"最小化",[this]{ShowWindow(hwnd,SW_MINIMIZE);});
    iconButton({876,15,32,32},Mark::Close,L"关闭",[this]{SendMessageW(hwnd,WM_CLOSE,0,0);},18,true);
    c.box(picture,13,0x142326);
    auto effects=viewAt(s.data,previewTime);
    Effects view=raw?Effects{}:effects.view;
    Box img=picture;
    if(preview)img=drawBackdrop(img,raw?Backdrop{}:edit.backdrop,&preview,view,previewTime);
    link(img,L"",[]{});
    auto at=[&](float x,float y) {
        return Pt{img.x+(x-view.originX)*img.w/view.span,img.y+(y-view.originY)*img.h/view.span};
    };
    c.clip(img);
    if(!raw)c.cursorArt(img,effects);
    for(size_t j=0;j<edit.covers.size();++j) {
        auto& a=edit.covers[j];if(previewTime<a.begin || previewTime>=a.end)continue;
        Pt p=at(a.left,a.top),q=at(a.right,a.bottom);
        Box box{p.x,p.y,q.x-p.x,q.y-p.y};
        c.box(box,0,0x091318);
        if(s.area && s.selected==int(j) && !s.playing)c.stroke(box,0,0xf3ac60,1.6f);
    }
    if(s.drag==Drag::Region) {
        Box box{std::min(s.anchor.x,s.corner.x),std::min(s.anchor.y,s.corner.y),
            abs(s.anchor.x-s.corner.x),abs(s.anchor.y-s.corner.y)};
        c.box(box,2,0x0e1920,.83f);c.stroke(box,2,0xfbc27c,1.8f);
    } else if(zoom && !s.playing && !s.mark && !edit.zoomMuted && !s.reviewPanel && shotAt(s.data,previewTime)==s.selected) {
        auto& lens=edit.shots[s.selected];
        if(raw) {
            float extent=100.f/lens.percent;
            Pt a=at(std::clamp(lens.x-extent*.5f,0.f,1.f-extent),std::clamp(lens.y-extent*.5f,0.f,1.f-extent));
            c.stroke({a.x,a.y,img.w*extent,img.h*extent},3,0x49e8b9,1.6f);
        }
        if(!lens.follow || raw) {
            Pt p=at(lens.x,lens.y);c.ring(p.x,p.y,9,0x0f2624,4,.48f);
            c.ring(p.x,p.y,9,0x8affe1,2);c.dot(p.x,p.y,2.5f,0xffffff);
        }
    }
    c.unclip();
    if(s.mark || (!s.playing && (raw || (chosen && zoom && !s.reviewPanel && !s.cursorPanel)))) {
        wstring tip=s.mark?L"拖动框选遮挡区域，Esc 取消":raw?L"原画面 · 点击定焦":L"点击画面设置放大位置";
        float w=c.measure(tip,12,500)+24;
        c.box({34,346,w,26},6,0x0e2123,.78f);
        c.text(tip,{34,346,w,26},12,ink::paper,500,center);
    }
    icon(22,391,s.playing?Mark::Pause:Mark::Play,s.playing?L"暂停  空格":L"静音预览  空格",[this]{play();},21);
    c.text(timeText(previewTime,true)+L"  /  "+timeText(clip.duration,true),{62,390,245,34},13,ink::text,550);
    tiny({333,392,74,30},s.raw?L"看效果":L"看原画",L"切换放大前后的画面",[this]{stopPlay();desk.raw=!desk.raw;},s.raw);
    tiny({414,392,82,30},L"＋ 镜头",L"在当前时间添加放大镜头  Z",[this]{addShot();});
    tiny({503,392,87,30},s.mark?L"取消框选":L"＋ 遮挡",L"在原画面框选区域  M",[this]{maskMode();},s.mark);

    c.card({604,64,294,359},14);
    if(s.cursorPanel && edit.cursor.separate) {
        auto& style=edit.cursor;
        c.symbol(Mark::Cursor,621,81,20,ink::accent);
        c.text(L"指针效果",{649,73,115,35},15,ink::title,650);
        tiny({779,76,102,32},s.reviewPanel?L"返回选择":L"返回镜头",L"返回放大和遮挡设置  C",[this]{desk.cursorPanel=false;});
        tiny({621,110,260,30},style.art?L"更换图片与校准点击点":L"＋ 导入鼠标图片",L"支持透明 PNG、CUR 和 ICO  I",[this]{openPointer();},bool(style.art));
        c.line({621,139},{881,139},ink::border);
        auto picker=[&](float y,const wchar_t* label,vector<wstring> names,vector<int> numbers,int CursorStyle::*field) {
            int value=style.*field;
            if(field==&CursorStyle::shape){
                if(style.hidden)value=0;
                if(style.art){names.push_back(L"自定义图片");numbers.push_back(5);}
            }
            vector<Choice> choices;wstring current;
            for(size_t i=0;i<numbers.size();++i) {
                choices.push_back({names[i],value==numbers[i]});
                if(value==numbers[i])current=names[i];
            }
            c.text(label,{621,y,105,33},13,ink::text,500);
            Box anchor{732,y,149,33};
            tiny(anchor,current+L"   ▾",label,[this,anchor,choices,numbers,field]{
                beginMenu(anchor,choices,[this,numbers,field](int i){
                    auto& setting=desk.data.edits.cursor.*field;
                    auto& cursorStyle=desk.data.edits.cursor;
                    if(field==&CursorStyle::shape) {
                        if((cursorStyle.hidden?0:setting)==numbers.at(i))return;
                        changed();desk.raw=false;cursorStyle.hidden=numbers.at(i)==0;
                        if(!cursorStyle.hidden)setting=numbers.at(i);
                    } else {
                        if(setting==numbers.at(i))return;
                        changed();desk.raw=false;setting=numbers.at(i);
                    }
                });
            });
        };
        picker(150,L"指针样式",{L"隐藏",L"深色箭头",L"白色箭头",L"彩色箭头",L"圆点"},
            {0,1,2,3,4},&CursorStyle::shape);
        picker(192,L"指针大小",{L"75%",L"100%",L"125%",L"150%",L"175%",L"200%",L"250%"},
            {75,100,125,150,175,200,250},&CursorStyle::scale);
        picker(234,L"移动平滑",{L"原始轨迹",L"自然",L"舒缓"},{0,1,2},&CursorStyle::smooth);
        c.text(L"强调色",{621,276,100,29},13,ink::text,500);
        const wchar_t* names[]{L"金黄",L"青绿",L"天蓝",L"玫红"};
        for(int i=0;i<4;++i) {
            float x=749.f+i*38.f;
            bool hoverColor=link({x-17,274,34,34},names[i],[this,i]{
                if(desk.data.edits.cursor.color==i)return;
                changed();desk.raw=false;desk.data.edits.cursor.color=i;
            });
            c.dot(x,291,9.5f,FocusFrame::colors[i]);
            if(style.color==i || hoverColor)c.ring(x,291,12.5f,style.color==i?ink::accent:ink::border,1.5f);
        }
        c.line({621,316},{881,316},ink::border);
        auto toggle=[&](float y,const wchar_t* text,bool value,bool pulse){
            c.text(text,{621,y,202,37},13,ink::text,500);
            bool hot=link({619,y,263,37},text,[this,pulse]{
                changed();desk.raw=false;auto& e=desk.data.edits;
                bool& flag=pulse?e.cursor.pulse:e.halo;flag=!flag;
            });
            c.toggle({841,y+7,39,22},value,hot);
        };
        toggle(325,L"鼠标高亮",edit.halo,false);
        toggle(366,L"点击涟漪与回弹",style.pulse,true);
    } else if(s.reviewPanel) {
        reviewOptions();
    } else {
        bool canGenerate=canRegenerate;
        c.symbol(Mark::Focus,621,80,21,ink::accent);
        c.text(edit.zoomMuted?L"放大已关闭":L"放大镜头",{649,74,115,33},15,ink::title,650);
        tiny({779,76,102,32},L"批量生成   ▾",L"手动选择按哪些点击生成镜头",[this]{generateMenu({651,76,230,32});},canGenerate,!canGenerate);
        if(!edit.shots.empty()) {
            tiny({621,111,260,28},edit.zoomMuted?L"恢复全部放大":L"关闭全部放大，保留时间段",L"不删除已设置镜头",[this]{switchZoom();},edit.zoomMuted);
        } else c.text(canGenerate?L"点「录后选择」可只放大指定点击。":L"没有点击轨迹，点击预览可手动定焦。",
            {621,110,263,28},12,ink::muted);
        c.line({621,144},{880,144},ink::border);
        wstring selectedLabel=!chosen?L"镜头设置":wstring(s.area?L"遮挡  ":L"镜头  ")+to_wstring(s.selected+1)+L" / "+to_wstring(total(s));
        c.text(selectedLabel,{621,151,141,35},14.5f,chosen&&s.area?warm:ink::title,600);
        if(chosen) {
            if(total(s)>1) {
                icon(756,152,Mark::Back,L"上一段",[this]{selectShot(desk.area,(desk.selected+total(desk)-1)%total(desk));},15);
                icon(788,152,Mark::Next,L"下一段",[this]{selectShot(desk.area,(desk.selected+1)%total(desk));},15);
            }
            tiny({827,153,54,29},L"删除",L"移除选中段  Delete",[this]{cutSelection();});
        }
        if(zoom) {
            auto& a=edit.shots[s.selected];
            Box magnify{621,191,122,34};
            tiny(magnify,to_wstring(a.percent)+L"%   ▾",L"选择镜头倍率",[this,magnify]{
                vector<Choice> list;auto z=desk.data.edits.shots[desk.selected].percent;
                for(int n:{115,125,150,175,200,250,300,400,450}) list.push_back({to_wstring(n)+L"%",z==n});
                beginMenu(magnify,std::move(list),[this](int i){
                    constexpr int choicesZ[]{115,125,150,175,200,250,300,400,450};
                    changed();desk.data.edits.shots.at(desk.selected).percent=choicesZ[i];desk.raw=false;
                });
            },true);
            tiny({752,191,129,34},a.follow?L"跟随鼠标":L"固定焦点",L"切换固定焦点与跟随鼠标",[this]{
                if(desk.data.cues.empty()){tell(L"原片没有鼠标轨迹");return;}
                changed();auto& q=desk.data.edits.shots.at(desk.selected);q.follow=!q.follow;
            },a.follow,s.data.cues.empty());
        } else if(chosen) {
            c.text(L"橙色区间内，所选区域将完全遮住。",{621,187,260,39},12.5f,warm,500);
        } else {
            c.text(L"选择时间线上的区段，可在这里更改倍率、焦点或持续时间。拖动区段两端可调整开始和结束时间。",
                {621,185,258,95},13,ink::muted,400,Align::Left,true);
        }
        if(chosen) {
            auto [a,b]=segment(s,s.selected);
            for(int k=0;k<2;k++) {
                float x=621+133.f*k;
                c.text(k?L"结束":L"开始",{x,228,119,24},11.5f,ink::muted,450);
                Box bar{x,254,126,32};
                c.box(bar,8,0xf2f6f6);
                iconButton({x,254,26,32},Mark::Minus,L"减少 0.1 秒",[this,k]{adjustBoundary(k!=0,-100*ms);},13);
                c.text(timeText(k?*b:*a,true),{x+21,254,84,32},11.5f,ink::text,550,center);
                iconButton({x+100,254,26,32},Mark::Plus,L"增加 0.1 秒",[this,k]{adjustBoundary(k!=0,100*ms);},13);
            }
        }
        c.line({621,301},{881,301},ink::border);
        c.text(L"镜头缓动",{621,307,132,40},13,ink::text,500);
        Box menuSpeed{764,312,117,31};
        tiny(menuSpeed,edit.easing==0?L"直接切换   ▾":edit.easing<=220?L"快速   ▾":edit.easing<=400?L"自然   ▾":L"舒缓   ▾",
            L"所有镜头的进入和退出速度",[this,menuSpeed]{
                vector<Choice> list;
                int e=desk.data.edits.easing;
                list={{L"直接切换",!e},{L"快速 · 0.2 秒",e==200},{L"自然 · 0.36 秒",e==360},{L"舒缓 · 0.6 秒",e==600}};
                beginMenu(menuSpeed,std::move(list),[this](int i){
                    constexpr int values[]{0,200,360,600};changed();desk.data.edits.easing=values[i];
                });
            });
        c.text(L"鼠标高亮",{621,352,117,28},13,ink::text,500);
        bool hot=link({619,348,263,37},L"为鼠标位置添加黄色光圈",[this]{
            if(desk.data.cues.empty()){tell(L"这段视频没有鼠标轨迹");return;}
            changed();desk.data.edits.halo=!desk.data.edits.halo;
        });
        if(!s.data.cues.empty())c.toggle({841,355,39,22},edit.halo,hot);
        else c.text(L"无轨迹",{790,347,91,37},12,ink::faint,450,right);
        if(edit.cursor.separate) {
            tiny({621,384,260,29},L"指针样式与动效    ›",L"指针效果  C",[this]{
                desk.cursorPanel=true;desk.raw=false;desk.mark=false;
            },true);
        } else c.text(L"导出会另存副本，原片保持不变。",{621,384,261,27},12,ink::muted);
    }
    c.card({22,435,876,126},13);
    c.text(edit.zoomMuted?L"已关闭":L"放大",{39,474,60,32},13,edit.zoomMuted?ink::muted:ink::accent,600);
    c.text(L"遮挡",{39,510,60,32},13,warm,600);
    c.box(zoomLane,6,0xeff4f3);c.box(coverLane,6,0xf6f3f0);
    // Anchor ruler labels to real time rather than rounding equal-width
    // subdivisions. They stay on the same ticks as the viewport moves.
    static constexpr int steps[]{100,200,500,1000,2000,5000,10000,15000,30000,60000,
        120000,300000,600000,900000,1800000,3600000,7200000,14400000,28800000};
    Tick step=steps[std::size(steps)-1]*ms;
    for(int n:steps)if(9*n*ms>=s.range){step=n*ms;break;}
    Tick minor=step/5,first=(s.start+minor-1)/minor*minor;
    for(Tick t=first;t<=s.start+s.range;t+=minor) {
        float x=timelineX(s,t);
        if(t%step==0) {
            float left=std::clamp(x-41.5f,48.f,811.f);
            c.text(timeText(t,step<sec),{left,441,83,24},11.5f,ink::muted,450,center);
            c.line({x,465},{x,471},0xb9c9c6,1.2f);
        } else c.line({x,467},{x,471},0xcbd7d4,1);
    }
    // Draw at most one event per four screen pixels. Dense typing/click
    // sequences stay cheap, while the previous/next controls visit every cue.
    if(!s.events.empty()) {
        auto& list=s.events;
        auto it=std::lower_bound(list.begin(),list.end(),s.start,[&](uint32_t id,Tick t){return s.data.cues[id].time<t;});
        auto nearest=nearestEvent(previewTime);
        while(it!=list.end()) {
            auto& evt=s.data.cues[*it];if(evt.time>s.start+s.range)break;
            float x=timelineX(s,evt.time);
            bool on=s.reviewPanel && int(it-list.begin())==nearest;
            c.dot(x,467,on?4.4f:3,evt.action==2?0x9276df:on?ink::accent:0xe09538);
            auto next=evt.time+std::max<Tick>(ms,Tick(s.range*5/ruler.w));
            ++it;
            if(it!=list.end() && s.data.cues[*it].time<next)
                it=std::lower_bound(it,list.end(),next,[&](uint32_t id,Tick t){return s.data.cues[id].time<t;});
        }
    }
    auto block=[&](Box lane,Tick from,Tick to,bool active,bool cover,const wstring& label) {
        if(to<=s.start || from>=s.start+s.range)return;
        float x=std::max(lane.x,timelineX(s,from)),end=std::min(lane.right(),timelineX(s,to));
        Box r{x,lane.y,std::max(2.f,end-x),lane.h};
        auto tone=cover?warm:edit.zoomMuted?ink::faint:ink::accent;
        c.box(r,4,active?tone:cover?0xf5d5ae:edit.zoomMuted?0xdde4e5:0xb3e6d8);
        if(r.w>62)c.text(label,r.inset(4),11.5f,active?ink::paper:tone,600,center);
        if(active && r.w>16)for(float pos:{x+5,end-5})c.box({pos,r.cy()-7,2,14},1,0xffffff,.9f);
    };
    for(int j=0;j<int(edit.shots.size());++j) {
        auto& lens=edit.shots[j];
        if(lens.begin>s.start+s.range)break;
        if(lens.end<=s.start)continue;
        block(zoomLane,lens.begin,lens.end,!s.area && s.selected==j,false,to_wstring(lens.percent)+L"%");
    }
    // Draw the selected mask last, including when several masks share times.
    for(int pass=0;pass<2;pass++) for(int j=0;j<int(edit.covers.size());++j) {
        bool active=s.area&&s.selected==j;
        if(active!=(pass==1))continue;
        auto& a=edit.covers[j];
        block(coverLane,a.begin,a.end,active,true,L"遮挡 "+to_wstring(j+1));
    }
    bool inserting=s.drag==Drag::Insert && s.dragMoved;
    if(inserting) {
        auto left=std::min(s.anchor.x,s.corner.x);
        Box pending{left,zoomLane.y,std::max(1.f,abs(s.anchor.x-s.corner.x)),zoomLane.h};
        c.box(pending,4,ink::green,.22f);c.stroke(pending,4,ink::accent,1.2f);
    } else if(edit.shots.empty())c.text(L"在这里拖选放大时间段，或按 Z 添加镜头",zoomLane,11.5f,ink::muted,400,center);
    if(edit.covers.empty())c.text(L"按 M 后在画面里框选遮挡区域",coverLane,11.5f,ink::muted,400,center);
    if(previewTime>=s.start && previewTime<=s.start+s.range) {
        float x=timelineX(s,previewTime);
        c.box({x-1,466,2,80},.8f,0x172f31);
        c.poly({{x-5,462},{x+5,462},{x+5,468},{x,474},{x-5,468}},0x172f31,true);
    }
    if(s.range<clip.duration) {
        c.box({ruler.x,551,ruler.w,3},1.5f,ink::hover);
        c.box({ruler.x+ruler.w*float(s.start)/clip.duration,551,std::max(4.f,ruler.w*float(s.range)/clip.duration),3},1.5f,ink::accent);
    }
    link(ruler,L"",[]{});
    icon(26,563,Mark::Minus,L"缩小时间线",[this]{adjustRange(-1);},16);
    icon(60,563,Mark::Plus,L"放大时间线",[this]{adjustRange(1);},16);
    if(inserting){
        auto edge=std::clamp(timeAt(s,s.corner.x),s.oldBegin,s.oldEnd);
        auto label=L"放大   "+timeText(std::min(s.grab,edge),true)+L"  –  "+timeText(std::max(s.grab,edge),true);
        c.text(label,{102,562,382,34},13,ink::accent,550);
    } else c.text(L"滚轮缩放时间线，拖选空白处添加镜头，点击画面定焦。",{102,562,381,34},12,ink::muted);
    c.symbol(Mark::Folder,30,603,17,ink::accent);
    c.text(opt.folder.wstring(),{54,594,350,35},12.5f,ink::accent,500);
    link({26,596,383,30},opt.folder.wstring(),[this]{stopPlay();changeFolder();});
    bool canSmooth=clip.fps<59.9;
    if(canSmooth) {
        auto label=wstring(L"补帧引擎   ")+(opt.engine?L"本机 LSFG":L"轻帧内置")+(opt.turnGuard?L"    ·    转向保护":L"");
        bool hoverEngine=link({491,563,405,29},L"更改补帧引擎",[this]{openEngine();});
        c.text(label,{490,562,384,31},12.5f,hoverEngine?ink::accent:ink::muted,500,right);
        c.symbol(Mark::Next,881,570,14,ink::muted);
        button({492,593,179,42},L"按原帧率导出",[this]{renderStudio(false);});
        button({681,593,217,42},L"补到 60 帧并导出",[this]{renderStudio(true);},true,Mark::Video);
    } else button({632,582,266,48},L"导出视频副本",[this]{renderStudio(false);},true,Mark::Video);
}
} // namespace qf
