#include "media.hpp"
#include <timeapi.h>
namespace qf {
namespace {
float smooth(float t) { t = std::clamp(t,0.f,1.f); return t*t*(3-2*t); }
Pointer mousePosition(const Target& t, bool press, HWND controls = nullptr) {
    POINT pt{};
    if (!GetCursorPos(&pt)) return {};
    RECT bounds = t.mode==Mode::Area ? t.area : t.screen;
    if (t.mode==Mode::Window) {
        if (FAILED(DwmGetWindowAttribute(t.window,DWMWA_EXTENDED_FRAME_BOUNDS,&bounds,sizeof bounds)))
            GetWindowRect(t.window,&bounds);
    }
    if (!PtInRect(&bounds,pt)) return {};
    const HWND selected = GetAncestor(WindowFromPoint(pt),GA_ROOT);
    if (selected && (selected==controls || (t.mode==Mode::Window && selected!=t.window))) return {};
    DWORD pid{};
    GetWindowThreadProcessId(selected,&pid);
    if (pid==GetCurrentProcessId()) return {};
    return {float(pt.x-bounds.left)/width(bounds),float(pt.y-bounds.top)/height(bounds),true,press};
}
void publish(fs::path partial, Clip& out) {
    if (!MoveFileExW(partial.c_str(),out.file.c_str(),MOVEFILE_WRITE_THROUGH)) {
        auto err = GetLastError();
        out.file=partial;
        out.warning = L"录制已保存，文件未能改名。"+hrText(HRESULT_FROM_WIN32(err));
    }
}
void run(const Target& target, Options o, State& st, bool still) {
    const bool board=st.board!=BoardSession::Off;
    const bool paperOnly=st.board==BoardSession::WhiteOnly;
    if(board) {
        if(still)fail(L"请在白板中使用保存图片。");
        // The drawing workspace has its own clean source. Keep the user's
        // ordinary review settings intact and out of board captures.
        o.studio=o.editCursor=o.ripple=o.follow=false;
        o.cursor=!paperOnly && o.cursor;
        o.backdrop={};
        std::lock_guard lock(st.ink.guard);
        if(!st.ink.visible || !st.ink.white || !st.ink.drawing || st.ink.pixels.empty())
            fail(L"白板尚未就绪，已取消录制。");
        // A failed encoder attempt may have already drained a prepared page.
        // Each fresh video graph needs the complete first frame independently.
        st.ink.publish({0,0,st.ink.size.w,st.ink.size.h});
    }
    // Post-recording pointer graphics must not be burned into the source.
    Project studio;
    // A studio recording keeps a clean source. Its layout is composed after
    // interpolation so a moving wallpaper cannot confuse motion estimation.
    if(!still && o.studio) {
        studio.edits.backdrop=o.backdrop;
        o.backdrop={};
    }
    if(!still && o.separateCursor()) {
        auto& cursor=studio.edits.cursor;
        cursor=preferredPointer();
        cursor.separate=true;cursor.pulse=o.ripple;cursor.hidden=!o.cursor;
        o.cursor=false;o.ripple=false;
    }
    Target t=target;
    if (!validate(t)) fail(L"录制目标已改变，请重新选择。");
    fs::create_directories(o.folder);
    ensureSpace(o.folder,(still ? 12ull : 128ull)*1024*1024);
    Clip clip;
    clip.file=newName(o.folder,still);
    clip.png=still;
    // Reserve a sibling before opening the encoder, then publish with a no-overwrite rename.
    fs::path part = clip.file.parent_path() / (L"."+clip.file.stem().wstring()+L".partial"+clip.file.extension().wstring());
    HANDLE reservation=CreateFileW(part.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (reservation==INVALID_HANDLE_VALUE) fail(L"无法写入保存文件夹，请选择其他位置。",HRESULT_FROM_WIN32(GetLastError()));
    CloseHandle(reservation);
    bool keep=false;
    Finally clean([&] { if (!keep) DeleteFileW(part.c_str()); });
    CaptureGraph graph(t,o,still,paperOnly);
    clip.size=graph.size();
    if (!graph.update(true,st)) {
        if (!st.finish) fail(L"录制目标已经关闭。");
        return;
    }
    graph.render({},0,board?&st.ink:nullptr);
    if (still) {
        savePng(part,graph.pixels());
        keep=true;
        publish(part,clip);
        st.result=clip;
        return;
    }
    Mix mixer(o);
    if (!graph.update(false,st) || st.finish) return;
    graph.render({},0,board?&st.ink:nullptr);
    Movie film(part,o,graph,clip);
    keep=true;
    Director movement;
    Tick sampleAt=0;
    const Tick step=sec/o.fps;
    Tick videoIndex=1, audioTime=0, base=0, at=0, nextCheck=2*sec;
    bool suspended=false, held=false, drawing=board;
    int frames=1;
    auto sendSound = [&](Tick end) {
        if (!clip.hasAudio) return;
        mixer.pump();
        while (audioTime+10*ms<=end) {
            AudioBlock samples{};
            mixer.read(base+audioTime,samples,st);
            film.audio(samples,audioTime);
            audioTime+=10*ms;
        }
    };
    auto timer = timeBeginPeriod(1);
    SetThreadExecutionState(ES_CONTINUOUS|ES_SYSTEM_REQUIRED|ES_DISPLAY_REQUIRED);
    Finally restore([&] {
        SetThreadExecutionState(ES_CONTINUOUS);
        if (timer==TIMERR_NOERROR) timeEndPeriod(1);
    });
    try {
        mixer.start();
        base=clockNow(); st.ready=true; st.frames=1;
        for (;;) {
            const bool window = t.mode==Mode::Window;
            if (window && !IsWindow(t.window)) { clip.warning=L"目标窗口已关闭，已保留录制内容。"; break; }
            bool iconic=window && IsIconic(t.window);
            st.hiddenTarget=iconic;
            if (st.finish) break;
            if (st.pause || iconic) {
                if (!suspended) {
                    at=clockNow()-base;
                    sendSound(at);
                    mixer.stop(); st.level=0;
                    suspended=true; st.elapsed=at;
                }
                Sleep(30);
                continue;
            }
            if (suspended) {
                mixer.start();
                base=clockNow()-at;
                suspended=false;
                held=false;
                if(o.studio) {sampleCursor(studio,{},at,false);sampleAt=at;}
            }
            at=clockNow()-base;
            st.elapsed=at;
            if (o.limitMinutes && at>=Tick(o.limitMinutes)*60*sec) break;
            if (at>=nextCheck) {
                ensureSpace(o.folder,64ull*1024*1024);
                nextCheck=at+2*sec;
            }
            // Leave 80 ms to align differently buffered WASAPI endpoints to one clock.
            sendSound(at-80*ms);
            if(drawing!=st.ink.drawing.load()) {
                drawing=!drawing;
                movement={};
                if(o.studio && drawing)sampleCursor(studio,{},at,false);
                sampleAt=at;
            }
            bool wantsPointer=o.follow||o.ripple||o.studio;
            const bool down=wantsPointer && ((GetAsyncKeyState(VK_LBUTTON)|GetAsyncKeyState(VK_RBUTTON))&0x8000);
            bool action=st.manual.exchange(false);
            if (!drawing && (action || (down&&!held) || (o.studio && at>=sampleAt))) {
#ifdef QF_TEST
                Pointer pos=st.pointerFixture?st.pointerFixture(at):mousePosition(t,down&&!held);
#else
                Pointer pos=mousePosition(t,down&&!held);
#endif
                if(o.studio) {
                    if(o.separateCursor() && pos.inside && !action) {
#ifdef QF_TEST
                        if(!st.pointerFixture)
#endif
                        {
                            CURSORINFO info{sizeof(CURSORINFO)};
                            if(GetCursorInfo(&info) && !(info.flags&CURSOR_SHOWING))pos={};
                        }
                    }
                    Tick cueTime=studio.cues.empty() && at<16*ms && !action && !pos.clicked?0:at;
                    sampleCursor(studio,graph.mapPointer(pos),cueTime,action);
                    sampleAt=at+33*ms;
                }
                if(action || pos.clicked)movement.evaluate(o,pos,at,action);
            }
            held=down;
            if (at>=videoIndex*sec/o.fps) {
                if (!graph.update(false,st)) { clip.warning=L"录制目标已关闭。"; break; }
                // Never let a slow encode change playback speed by generating a backlog.
                videoIndex=std::max(videoIndex,at*o.fps/sec);
                Tick timestamp=videoIndex*sec/o.fps;
                Pointer pos{};
                if (!drawing && (o.follow || at-movement.lastZoom<4*sec)) pos=mousePosition(t,false);
                graph.render(drawing ? Effects{} : movement.evaluate(o,pos,at,false),timestamp,&st.ink);
                film.video(graph,timestamp,(videoIndex+1)*sec/o.fps-timestamp);
                st.frames=++frames;
                videoIndex++;
            }
            Tick wait=videoIndex*sec/o.fps-(clockNow()-base);
            if (wait>0) Sleep(DWORD(std::clamp<Tick>(wait/ms,1,wantsPointer ? 6 : (clip.hasAudio?12:25))));
        }
        if (!suspended) { at=clockNow()-base; sendSound(at); }
    } catch (...) { clip.warning=describe(); }
    mixer.stop();
    st.saving=true;
    clip.frames=frames;
    clip.duration=std::max(step,at);
    try { film.close(); }
    catch (...) { fail(describe()+L"\n"+part.wstring()); }
    std::error_code ec;
    auto bytes=fs::file_size(part,ec);
    if (ec || bytes<256) fail(L"未能生成有效 MP4，请检查磁盘或关闭硬件加速。");
    publish(part,clip);
    if(o.studio && (!studio.cues.empty() || studio.edits.backdrop.style || o.separateCursor())) {
        try {
            chooseShots(studio,clip.duration,o.zoomPercent,o.reviewFirst());
            try {saveProject(clip,studio);}
            catch (...) {
                // Wallpaper libraries can disappear during capture. The
                // pointer track and edit decisions cannot be recovered later.
                if(!studio.edits.backdrop.external())throw;
                studio.edits.backdrop={};
                saveProject(clip,studio);
                clip.warning+=L"已保留指针轨迹和镜头，背景未能保存，请重新选择。";
            }
            clip.hasProject=true;
            if(studio.cues.size()==maxCues) clip.warning+=L"录制过长，后段鼠标轨迹未保存。";
        } catch (...) {clip.warning+=L"原片已保存。"+describe();}
    }
    st.result=clip;
}
} // namespace
Effects Director::evaluate(const Options& o, Pointer p, Tick t, bool manual) {
    if (p.inside && p.clicked && o.ripple) { lastClick=t; px=p.x; py=p.y; }
    // Repeated clicks should never keep a live recording zoomed indefinitely.
    bool focus=!o.studio && p.inside && (manual || (o.follow && p.clicked && t-lastZoom>=5*sec));
    if (focus) { if (scale<1.01f) {cx=p.x; cy=p.y;} lastZoom=t; }
    const float dt=std::clamp(float(t-previous)/sec,0.f,.20f);
    previous=t;
    const float age=float(t-lastZoom)/sec;
    float k=1.f-std::exp(-dt*8.5f);
    if (p.inside && age<2.1f) {
        cx=std::lerp(cx,p.x,k); cy=std::lerp(cy,p.y,k);
    }
    float desire=1.f+(o.zoomPercent*.01f-1.f)*(1.f-smooth((age-1.75f)/.72f));
    scale=std::lerp(scale,desire,k);
    if (age>3.05f) scale=1;
    float span=1/scale, range=1-span;
    Effects fx{};
    fx.originX=std::clamp(cx,0.f,1.f)*range;
    fx.originY=std::clamp(cy,0.f,1.f)*range;
    fx.span=span;
    fx.pulseX=px; fx.pulseY=py;
    if (o.ripple && t-lastClick<480*ms) fx.phase=float(t-lastClick)/(480*ms);
    return fx;
}
void capture(const Target& t,const Options& o,State& st,bool png) {
    try {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        Finally release([]{winrt::uninit_apartment();});
        run(t,o,st,png);
    } catch (...) { st.error=describe(); }
}
} // namespace qf
