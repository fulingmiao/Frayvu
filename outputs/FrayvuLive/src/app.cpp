#include "panel.hpp"
#include "feedback.hpp"
#include "gpu.hpp"
#include <shellapi.h>
#include <clocale>

namespace live {
namespace {
constexpr UINT trayEvent=WM_APP+7;
constexpr UINT_PTR countdown=101,track=102,notice=103;
constexpr UINT trayId=901;
constexpr auto menuFlags=TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON;
int popup(HWND owner,POINT pt,const vector<wstring>& names,int selected=-1){
    HMENU menu=CreatePopupMenu();
    if(!menu)return -1;
    AtExit end{[&]{DestroyMenu(menu);}};
    for(int i=0;i<int(names.size());i++){
        wstring shown;
        for(auto ch:names[i]){
            if(ch==L'&')shown+=L'&';
            shown+=ch;
        }
        if(shown.empty())AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
        else AppendMenuW(menu,MF_STRING|(i==selected?MF_CHECKED:0),UINT_PTR(i+1),shown.c_str());
    }
    return int(TrackPopupMenuEx(menu,menuFlags,pt.x,pt.y,owner,nullptr))-1;
}
int menuValue(HWND owner,POINT pt,std::initializer_list<const wchar_t*> items,int index){
    vector<wstring> labels;
    for(auto t:items)labels.emplace_back(t);
    return popup(owner,pt,labels,index);
}
template<size_t N>int menuNumber(HWND owner,POINT pt,const int (&values)[N],int current,const wchar_t* unit){
    vector<wstring> entries;
    int pos=-1;
    for(auto n:values){
        if(n==current)pos=int(entries.size());
        entries.push_back(n?to_wstring(n)+unit:tr(L"跟随画质"));
    }
    int picked=popup(owner,pt,entries,pos);
    return picked<0?current:values[picked];
}
struct Choice{WindowRef ref;wstring title;};
BOOL CALLBACK collect(HWND window,LPARAM context){
    auto& entries=*reinterpret_cast<vector<Choice>*>(context);
    try{
        auto w=WindowRef::from(window);
        if(!isTarget(w))return TRUE;
        if(GetWindow(window,GW_OWNER) && !(GetWindowLongPtrW(window,GWL_EXSTYLE)&WS_EX_APPWINDOW))return TRUE;
        auto title=windowTitle(w);
        if(title.empty())return TRUE;
        entries.push_back({w,std::move(title)});
        return entries.size()<100;
    }catch(...){return FALSE;}
}
int displayHz(HWND h){return int(refreshRate(MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST))+.5);}
int winSize(HWND window,int dpi,bool move,int x=0,int y=0){
    RECT bounds{0,0,MulDiv(panelW,dpi,96),MulDiv(panelH,dpi,96)};
    AdjustWindowRectExForDpi(&bounds,DWORD(GetWindowLongPtrW(window,GWL_STYLE)),FALSE,
                               DWORD(GetWindowLongPtrW(window,GWL_EXSTYLE)),dpi);
    MONITORINFO mon{sizeof mon};
    HMONITOR current=move?MonitorFromPoint({x,y},MONITOR_DEFAULTTONEAREST):MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST);
    GetMonitorInfoW(current,&mon);
    auto area=mon.rcWork;
    int gap=MulDiv(16,dpi,96);
    int clientW=MulDiv(panelW,dpi,96),clientH=MulDiv(panelH,dpi,96);
    int frameW=width(bounds)-clientW,frameH=height(bounds)-clientH;
    float factor=std::min({1.f,float(width(area)-gap-frameW)/clientW,float(height(area)-gap-frameH)/clientH});
    int w=frameW+int(clientW*factor),h=frameH+int(clientH*factor);
    if(!move){x=area.left+(width(area)-w)/2;y=area.top+(height(area)-h)/2;}
    x=std::clamp(x,int(area.left),std::max(int(area.left),int(area.right)-w));
    y=std::clamp(y,int(area.top),std::max(int(area.top),int(area.bottom)-h));
    SetWindowPos(window,nullptr,x,y,w,h,SWP_NOACTIVATE|SWP_NOZORDER);
    return h;
}
class App{
    HINSTANCE instance;
    HWND h{};
    Page page;
    Painter paint;
    WindowRef specific{};
    Options defaults;
    wstring profile;
    std::unique_ptr<Playback> job;
    bool tray{},escape{},closing{},armed{},watching{};
    UINT globalId=0;
    UINT restart=RegisterWindowMessageW(L"TaskbarCreated");
    double expires{},lastReport{};
    void redraw(){InvalidateRect(h,nullptr,FALSE);}
    void cleanInput(){
        page.hover=page.focus=page.pressed=Act::None;
        page.captureKey=false;
        page.message.clear();page.alert=false;
        KillTimer(h,notice);
    }
    HMONITOR currentMonitor()const{
        return MonitorFromWindow(page.specific?specific.hwnd:h,MONITOR_DEFAULTTONEAREST);
    }
    void updateAdapterName(){
        page.adapterName.clear();
        if(!page.o.adapter)return;
        try{
            for(const auto& card:adaptersFor(currentMonitor(),false))
                if(card.id==page.o.adapter){page.adapterName=card.label;return;}
        }catch(...){}
    }
    void pageTo(int section){
        cleanInput();page.section=section;paint.controls.clear();
        if(section==1)updateAdapterName();
        redraw();
    }
    NOTIFYICONDATAW iconInfo(){
        NOTIFYICONDATAW ni{};ni.cbSize=sizeof ni;ni.hWnd=h;ni.uID=trayId;
        ni.uFlags=NIF_ICON|NIF_TIP|NIF_MESSAGE;ni.uCallbackMessage=trayEvent;
        ni.hIcon=reinterpret_cast<HICON>(GetClassLongPtrW(h,GCLP_HICONSM));
        if(!ni.hIcon)ni.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(101));
        auto tip=wstring(product)+(job?tr(L" · 补帧中"):L"")+L"   "+hotkey(page.o);
        wcsncpy_s(ni.szTip,tip.c_str(),_TRUNCATE);
        return ni;
    }
    bool putTray(){
        auto ni=iconInfo();
        if(tray && Shell_NotifyIconW(NIM_MODIFY,&ni))return true;
        tray=Shell_NotifyIconW(NIM_ADD,&ni)!=FALSE;return tray;
    }
    void removeTray(){
        if(tray){auto ni=iconInfo();Shell_NotifyIconW(NIM_DELETE,&ni);tray=false;}
    }
    void front(){
#ifndef LIVE_TEST
        ShowWindow(h,SW_RESTORE);SetForegroundWindow(h);
#endif
        removeTray();redraw();
    }
    void fold(){
        if(page.o.tray && putTray())ShowWindow(h,SW_HIDE);
        else ShowWindow(h,SW_MINIMIZE);
    }
    void notify(wstring text,bool alert=false,bool lasting=false){
        page.message=std::move(text);page.alert=alert;
        KillTimer(h,notice);
        if(!lasting)SetTimer(h,notice,alert?9800:5500,nullptr);
        redraw();
    }
    bool setKey(UINT mods,UINT key){
        if(!validKey(mods,key))return false;
        if(globalId && mods==page.o.mods && key==page.o.key)return true;
        UINT replacement=globalId==hotToggle?hotAlternate:hotToggle;
        // Keep the old binding until the new one has actually been reserved.
        if(!RegisterHotKey(h,int(replacement),mods|MOD_NOREPEAT,key))return false;
        if(globalId)UnregisterHotKey(h,int(globalId));
        globalId=replacement;page.keyOk=true;
        page.o.key=key;page.o.mods=mods;return true;
    }
    void changeProfile(WindowRef ref){
        specific=ref;
        page.o=defaults;
        page.specific=specific.alive();
        page.title=page.specific?windowTitle(specific):L"";
        page.refresh=displayHz(page.specific?specific.hwnd:h);
        profile=page.specific && page.o.perApp?profileId(specific):L"";
        page.hasProfile=page.o.perApp && restoreProfile(profile,page.o);
        if(page.section==1)updateAdapterName();
    }
    void chooseAdapter(POINT where){
        vector<AdapterChoice> cards;
        try{cards=adaptersFor(currentMonitor());}
        catch(...){
            if(!page.o.adapter){notify(tr(L"无法获取可用显卡，请检查驱动。"),true);return;}
        }
        vector<wstring> names{tr(L"自动 · 跟随目标屏幕"),L""};
        int selected=page.o.adapter?-1:0;
        for(auto& c:cards){
            if(c.id==page.o.adapter)selected=int(names.size());
            auto label=c.label;
            if(c.drivesMonitor)label+=page.specific?tr(L"   （连接目标屏幕）"):tr(L"   （连接当前屏幕）");
            names.push_back(std::move(label));
        }
        auto picked=popup(h,where,names,selected);
        if(picked==0){
            page.o.adapter=0;page.adapterName.clear();
            notify(tr(L"补帧将优先使用连接目标屏幕的显卡。"));
        }else if(picked>=2 && picked-2<int(cards.size())){
            const auto& c=cards[picked-2];
            page.o.adapter=c.id;page.adapterName=c.label;
            notify(c.drivesMonitor?tr(L"已选择 ")+c.label:tr(L"已选择 ")+c.label+tr(L"。跨显卡传输可能增加延迟。"));
        }else return;
        persist(true);
    }
    void persist(bool flow){
        auto o=canonical(page.o);
        defaults.key=o.key;defaults.mods=o.mods;defaults.delay=o.delay;defaults.tray=o.tray;
        defaults.perApp=o.perApp;defaults.language=o.language;
        bool own=page.specific && !profile.empty() && o.perApp;
        if(flow && own){
            if(!storeProfile(profile,o))notify(tr(L"无法保存此应用配置。"),true);
            else page.hasProfile=true;
        }else if(flow)defaults=o;
        if(!saveOptions(defaults))notify(tr(L"设置仅在本次运行期间有效，无法写入本机。"),true);
        redraw();
    }
    void choose(POINT point){
        vector<Choice> entries;
        EnumWindows(collect,reinterpret_cast<LPARAM>(&entries));
        vector<wstring> rows{tr(L"自动选择前台窗口"),L""};
        int current=0;
        for(auto& e:entries){
            if(specific==e.ref)current=int(rows.size());
            auto title=e.title;
            if(title.size()>44){title.resize(43);if(IS_HIGH_SURROGATE(title.back()))title.pop_back();title+=L"…";}
            rows.push_back(std::move(title));
        }
        if(entries.empty())rows.push_back(tr(L"暂无其他可用窗口"));
        auto k=popup(h,point,rows,current);
        if(k==0)changeProfile({});
        else if(k>=2 && k-2<int(entries.size())){
            auto candidate=entries[k-2].ref;
            if(isTarget(candidate))changeProfile(candidate);
            else notify(tr(L"窗口已关闭或最小化，请重新选择。"),true);
        }
        redraw();
    }
    void unarm(){
        if(escape){UnregisterHotKey(h,hotEscape);escape=false;}
        KillTimer(h,countdown);page.left=0;armed=false;
    }
    void failStart(const wstring& reason){
        unarm();page.active=false;changeProfile(specific);front();notify(reason,true,true);
    }
    bool arm(){
        if(escape)return true;
        if(RegisterHotKey(h,hotEscape,emergencyMask|MOD_NOREPEAT,emergencyKey)){escape=true;return true;}
        failStart(tr(L"紧急停止键 Ctrl + Shift + End 已被占用。请释放该快捷键后重试。"));
        return false;
    }
    void start(WindowRef source,bool chosen){
        if(job || closing)return;
        if(!isTarget(source) || !foreground(source)){failStart(tr(L"没有选中可用的前台窗口。请切换到窗口化的游戏后再试。"));return;}
        if(!arm())return;
        KillTimer(h,countdown);page.left=0;armed=false;
        auto cfg=defaults;
        bool hasProfile=false;
        if(chosen && source==specific){cfg=page.o;hasProfile=page.hasProfile;}
        else if(cfg.perApp)hasProfile=restoreProfile(profileId(source),cfg);
        pageTo(0);
        try{
            job=std::make_unique<Playback>(h,source,cfg);
            page.o=cfg;page.active=true;page.title=windowTitle(source);
            page.refresh=displayHz(source.hwnd);page.r={};page.lastValid=false;
            page.hasProfile=hasProfile;
            if(!SetTimer(h,track,16,nullptr))fail(tr(L"无法启动显示计时器。"));
            lastReport=now();
            if(cfg.tray && putTray())ShowWindow(h,SW_HIDE);
            else if(IsWindowVisible(h) && !IsIconic(h))ShowWindow(h,SW_SHOWMINNOACTIVE);
            redraw();
        }catch(...){job.reset();failStart(currentError());}
    }
    void request(){
        if(job){job->cancel();return;}
        if(armed){unarm();front();notify(tr(L"已取消倒计时"));return;}
        if(page.specific){
            if(!isTarget(specific)){changeProfile({});notify(tr(L"之前的窗口已不可用，请重新选择。"),true);return;}
            if(!arm())return;
            SetForegroundWindow(specific.hwnd);
            if(!foreground(specific)){failStart(tr(L"请切到目标窗口后按 ")+hotkey(page.o)+L"。");return;}
            start(specific,true);return;
        }
        if(!arm())return;
        cleanInput();
        armed=true;page.left=page.o.delay;expires=now()+page.left;
        if(!SetTimer(h,countdown,100,nullptr))failStart(tr(L"无法启动倒计时。"));
        redraw();
    }
    void finish(){
        if(!job || !job->finished())return;
        KillTimer(h,track);unarm();
        auto completed=job->stats();job.reset();page.active=false;
        if(closing){DestroyWindow(h);return;}
        changeProfile(specific);pageTo(0);page.r=completed;
        page.lastValid=!completed.error && completed.totalFrames>0;
        if(tray)putTray();
        if(completed.error){
            front();notify(completed.reason,true,true);
        }else{
            wstring note=completed.reason;
            if(completed.generated){
                if(completed.seconds>=.5)
                    note+=tr(L"   ·   平均 ")+to_wstring(int(completed.totalFrames/completed.seconds+.5))+L" → "+
                        to_wstring(int(completed.presents/completed.seconds+.5))+L" FPS";
                note+=tr(L"   ·   生成 ")+to_wstring(completed.generated)+tr(L" 帧");
            }else if(completed.totalFrames>=2){
                note=tr(L"未生成中间帧，可能是画面静止或已接近刷新率。");
            }
            if(completed.adapterFallback)note=tr(L"指定显卡不可用，本次已改用 ")+completed.gpu+L"。";
            notify(note,completed.adapterFallback,true);
        }

    }

    void action(Act act){
        if(act==Act::None)return;
        if(act==Act::Go){request();return;}
        if(job || armed)return;
        if(act==Act::Feedback){
            winknya::feedback::open(h,winknya::feedback::Product::Live);
            return;
        }
        if(act!=Act::Key)page.captureKey=false;
        POINT anchor{};
        if(auto item=paint.item(act)){
            RECT c{};GetClientRect(h,&c);
            anchor.x=LONG(item->box.left*width(c)/panelW);
            anchor.y=LONG((item->box.bottom+2)*height(c)/panelH);
            ClientToScreen(h,&anchor);
        }else GetCursorPos(&anchor);
        auto& o=page.o;
        bool flow=true;
        page.alert=false;page.message.clear();
        switch(act){
        case Act::Options:pageTo(1);return;
        case Act::Language:{
            vector<wstring> choices;
            for(int i=0;i<=i18n::count;++i)choices.push_back(i18n::label(i));
            int picked=popup(h,anchor,choices,o.language);
            if(picked<0 || picked==o.language)return;
            o.language=picked;
            i18n::use(picked);
            pageTo(1);
            flow=false;break;
        }
        case Act::Help:pageTo(2);return;
        case Act::Report:if(page.lastValid)pageTo(3);return;
        case Act::Back:pageTo(0);return;
        case Act::Choose:choose(anchor);return;
        case Act::Fixed:o.target=0;break;
        case Act::Target:
            if(!o.target){
                o.target=60;
                for(int n:goals)if(n<=std::min(120,page.refresh))o.target=n;
            }
            break;
        case Act::X2:case Act::X3:case Act::X4:
            o.multiplier=2+int(act)-int(Act::X2);o.target=0;break;
        case Act::Fps:
            o.target=menuNumber(h,anchor,goals,o.target,L" FPS");
            if(o.target>page.refresh)notify(tr(L"当前屏幕为 ")+to_wstring(page.refresh)+tr(L" Hz，提交帧率会自动按刷新率限制。"));
            break;
        case Act::Adaptive:case Act::Fast:case Act::Fine:
            o.quality=Quality(int(act)-int(Act::Adaptive));break;
        case Act::ToggleHud:o.hud=!o.hud;break;
        case Act::Camera:o.camera=!o.camera;break;
        case Act::Queue:{
            int q=menuValue(h,anchor,{tr(L"低延迟"),tr(L"优先流畅")},o.smooth?1:0);
            if(q>=0)o.smooth=q!=0;break;
        }
        case Act::Delay:o.delay=menuNumber(h,anchor,delays,o.delay,tr(L" 秒"));flow=false;break;
        case Act::Gpu:chooseAdapter(anchor);return;
        case Act::Analysis:o.analysis=menuNumber(h,anchor,analysisLevels,o.analysis,L"%");break;
        case Act::Key:page.captureKey=!page.captureKey;redraw();return;
        case Act::ToTray:o.tray=!o.tray;flow=false;break;
        case Act::Profiles:
            defaults.perApp=!o.perApp;
            changeProfile(specific);flow=false;
            if(o.perApp){
                if(page.specific && profile.empty())notify(tr(L"无法读取这个程序的标识，当前使用通用设置。"),true);
                else if(!page.specific)notify(tr(L"回主页选择窗口后，修改画质或倍数即可为它单独保存。"));
                else if(page.hasProfile)notify(tr(L"已载入这个程序的补帧配置。"));
                else notify(tr(L"修改画质或倍数后，将为已选程序单独保存。"));
            }
            break;
        case Act::Forget:
            if(!forgetProfile(profile))notify(tr(L"无法清除此应用配置。"),true);
            else {changeProfile(specific);notify(tr(L"已恢复该应用的通用配置"));}
            return;
        case Act::Reset:{
            Options clean;
            clean.language=o.language;
            if(!setKey(clean.mods,clean.key)){
                clean.key=o.key;clean.mods=o.mods;
                notify(tr(L"默认键被占用，已保留原快捷键。"),true);
            }else notify(tr(L"已恢复默认设置，已保存的应用配置仍然保留。"));
            defaults=clean;changeProfile(specific);flow=false;break;
        }
        default:return;
        }
        persist(flow);
    }
    void keyboard(UINT key,bool repeat){
        if(repeat)return;
        if(page.captureKey){
            if(key==VK_ESCAPE){page.captureKey=false;redraw();return;}
            if(key==VK_CONTROL || key==VK_MENU || key==VK_SHIFT || key==VK_LWIN || key==VK_RWIN)return;
            UINT mods=(GetKeyState(VK_CONTROL)<0?MOD_CONTROL:0)|(GetKeyState(VK_MENU)<0?MOD_ALT:0)|
                (GetKeyState(VK_SHIFT)<0?MOD_SHIFT:0);
            if(!validKey(mods,key) || GetKeyState(VK_LWIN)<0 || GetKeyState(VK_RWIN)<0){
                notify(tr(L"请按 Ctrl 或 Alt 加字母、数字，也可以使用 F1 到 F11。"),true);return;
            }
            if(!setKey(mods,key)){notify(tr(L"快捷键已被占用，原按键仍然保留。请换一个组合。"),true);return;}
            page.captureKey=false;persist(false);notify(tr(L"快捷键已改为 ")+hotkey(page.o));return;
        }
        switch(key){
        case VK_ESCAPE:
            if(armed || job)request();
            else if(page.section)pageTo(0);
            else fold();
            break;
        case VK_TAB:case VK_UP:case VK_DOWN:case VK_LEFT:case VK_RIGHT:{
            auto& controls=paint.controls;
            int n=int(controls.size());
            if(!n)return;
            bool back=(key==VK_TAB && GetKeyState(VK_SHIFT)<0) || key==VK_UP || key==VK_LEFT;
            int idx=back?0:-1;
            for(int i=0;i<n;i++)if(page.focus==controls[i].id)idx=i;
            page.focus=controls[(idx+(back?n-1:1))%n].id;redraw();break;
        }
        case VK_F1:if(!job && !armed)pageTo(2);break;
        case VK_RETURN:case VK_SPACE:
            action(page.focus!=Act::None && paint.item(page.focus)?page.focus:(page.section?Act::Back:Act::Go));break;
        }
    }
    Act hit(LPARAM lp){
        RECT c{};GetClientRect(h,&c);
        return paint.locate(float(GET_X_LPARAM(lp))*panelW/std::max(width(c),1),float(GET_Y_LPARAM(lp))*panelH/std::max(height(c),1));
    }
    void onTimer(UINT_PTR id){
        if(id==track && job){
            if(job->finished()){finish();return;}
            job->position();
            if(now()-lastReport>.4){
                lastReport=now();page.r=job->stats();
                if(IsWindowVisible(h) && !IsIconic(h))redraw();
            }
        }else if(id==countdown && armed){
            int left=int(std::ceil(expires-now()));
            if(left<=0)start(WindowRef::from(GetForegroundWindow()),false);
            else if(left!=page.left){page.left=left;redraw();}
        }else if(id==notice){
            KillTimer(h,notice);page.message.clear();page.alert=false;redraw();
        }
    }
    void eventKey(UINT id){
        if(id==hotEscape && escape){if(job || armed)request();return;}
        if(id!=globalId || closing)return;
        if(job || armed){request();return;}
        if(page.captureKey && GetForegroundWindow()==h){
            page.captureKey=false;notify(tr(L"已保留原快捷键"));return;
        }
        auto target=WindowRef::from(GetForegroundWindow());
        if(target.hwnd==h){
            if(page.section)pageTo(0);
            request();return;
        }
        start(target,target==specific);
    }
    void cleanup(){
        if(job)job->cancel();
        job.reset();unarm();removeTray();
        if(globalId)UnregisterHotKey(h,globalId);
        globalId=0;
    }
    void syncAppearance(){
        DWORD light=1,bytes=sizeof(light);
        if(RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                       L"AppsUseLightTheme",RRF_RT_REG_DWORD,nullptr,&light,&bytes)!=ERROR_SUCCESS)light=1;
        page.dark=light==0;
        BOOL dark=page.dark;
        DwmSetWindowAttribute(h,DWMWA_USE_IMMERSIVE_DARK_MODE,&dark,sizeof dark);
        COLORREF title=page.dark?RGB(20,33,52):RGB(249,251,255);
        DwmSetWindowAttribute(h,DWMWA_CAPTION_COLOR,&title,sizeof title);
    }
    LRESULT dispatch(UINT msg,WPARAM wp,LPARAM lp){
        switch(msg){
        case WM_CREATE:{
            defaults=loadOptions();i18n::use(defaults.language);changeProfile({});
            setKey(defaults.mods,defaults.key);
            page.keyOk=globalId!=0;
            syncAppearance();
            int corner=2;DwmSetWindowAttribute(h,33,&corner,sizeof corner);
            return 0;
        }
        case WM_SETTINGCHANGE:case WM_THEMECHANGED:
            if(!defaults.language)i18n::use(0);
            syncAppearance();redraw();break;
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:{
            PAINTSTRUCT ps{};
            HDC dc=BeginPaint(h,&ps);AtExit end{[&]{EndPaint(h,&ps);}};
            RECT rect{};GetClientRect(h,&rect);
            try{paint.draw(dc,rect,page);}
            catch(...){
                FillRect(dc,&rect,HBRUSH(GetStockObject(WHITE_BRUSH)));
                DrawTextW(dc,tr(L"显示初始化失败，请重启 WinkNya Live。"),-1,&rect,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
            }
            return 0;
        }
        case WM_MOUSEMOVE:{
            if(!watching){TRACKMOUSEEVENT evt{sizeof evt,TME_LEAVE,h,0};watching=TrackMouseEvent(&evt)!=FALSE;}
            auto over=hit(lp);
            if(page.hover!=over){page.hover=over;redraw();}
            SetCursor(LoadCursorW(nullptr,over==Act::None?IDC_ARROW:IDC_HAND));return 0;
        }
        case WM_MOUSELEAVE:watching=false;page.hover=Act::None;redraw();return 0;
        case WM_LBUTTONDOWN:
            page.focus=Act::None;page.pressed=hit(lp);
            if(page.pressed!=Act::None)SetCapture(h);
            else page.captureKey=false;
            redraw();return 0;
        case WM_LBUTTONUP:{
            auto pressed=page.pressed;
            page.pressed=Act::None;
            if(GetCapture()==h)ReleaseCapture();
            if(pressed==hit(lp))action(pressed);
            redraw();return 0;
        }
        case WM_CAPTURECHANGED:page.pressed=Act::None;redraw();break;
        case WM_KEYDOWN:keyboard(UINT(wp),(lp&(1LL<<30))!=0);return 0;
        case WM_SYSKEYDOWN:
            if(page.captureKey){keyboard(UINT(wp),(lp&(1LL<<30))!=0);return 0;}
            break;
        case WM_ACTIVATE:
            if(LOWORD(wp)==WA_INACTIVE){page.captureKey=false;page.hover=Act::None;redraw();}
            else if(!job && page.specific && !isTarget(specific)){
                changeProfile({});notify(tr(L"之前的窗口不可用，已切换回自动选择。"));
            }
            break;
        case WM_HOTKEY:eventKey(UINT(wp));return 0;
        case WM_TIMER:onTimer(wp);return 0;
        case msgPresent:if(job)job->position();return 0;
        case msgDone:finish();return 0;
        case msgShow:front();return 0;
        case WM_DISPLAYCHANGE:
            page.refresh=displayHz(page.specific?specific.hwnd:h);
            if(page.section==1)updateAdapterName();
            redraw();break;
        case WM_DPICHANGED:{
            auto r=reinterpret_cast<RECT*>(lp);
            winSize(h,HIWORD(wp),true,r->left,r->top);redraw();return 0;
        }
        case WM_SYSCOMMAND:
            if((wp&0xfff0)==SC_MINIMIZE && page.o.tray && putTray()){ShowWindow(h,SW_HIDE);return 0;}
            break;
        case trayEvent:
            if(lp==WM_LBUTTONUP)front();
            else if(lp==WM_RBUTTONUP){
                POINT pt;GetCursorPos(&pt);SetForegroundWindow(h);
                int item=menuValue(h,pt,{tr(L"打开 WinkNya Live"),job?tr(L"停止补帧"):tr(L"显示设置"),tr(L"退出")},-1);
                if(item==0)front();
                if(item==1){if(job)job->cancel();else{if(armed)unarm();front();pageTo(1);}}
                if(item==2)PostMessageW(h,WM_CLOSE,0,0);
                PostMessageW(h,WM_NULL,0,0);
            }
            return 0;
        case WM_CLOSE:
            if(job){closing=true;job->cancel();}else DestroyWindow(h);
            return 0;
        case WM_ENDSESSION:if(wp)cleanup();return 0;
        case WM_DESTROY:cleanup();PostQuitMessage(0);return 0;
        }
        if(restart && msg==restart && tray){tray=false;if(!putTray())ShowWindow(h,SW_SHOWNOACTIVATE);}
        return DefWindowProcW(h,msg,wp,lp);
    }
    static LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
        App* self=reinterpret_cast<App*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
        if(msg==WM_NCCREATE){
            self=static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);self->h=hwnd;
            SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
        }
        if(self){
            try{return self->dispatch(msg,wp,lp);}
            catch(...){
                if(self->job)self->job->cancel();
                if(msg==WM_CREATE)return -1;
                self->notify(currentError(),true);return 0;
            }
        }
        return DefWindowProcW(hwnd,msg,wp,lp);
    }
public:
    explicit App(HINSTANCE inst):instance(inst){}
    HWND makeWindow(){
        WNDCLASSEXW w{};w.cbSize=sizeof w;w.hInstance=instance;
        w.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(101));
        w.hIconSm=static_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(101),IMAGE_ICON,
                                                GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_SHARED));
        w.hCursor=LoadCursorW(nullptr,IDC_ARROW);w.lpszClassName=appClass;w.lpfnWndProc=proc;
        if(!RegisterClassExW(&w))fail(tr(L"无法创建程序窗口。"));
        auto window=CreateWindowExW(0,appClass,product,WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,
            CW_USEDEFAULT,CW_USEDEFAULT,panelW,panelH,nullptr,nullptr,instance,this);
        if(!window)fail(tr(L"初始化程序失败。"));
        winSize(window,int(GetDpiForWindow(window)),false);
        return window;
    }
#ifdef LIVE_TEST
    void testUI(){
        // Use our own hidden panel and test-only preferences. No messages
        // or simulated input go to another application.
        Options seed;
        seed.key=VK_F10;seed.mods=MOD_ALT|MOD_CONTROL|MOD_SHIFT;
        if(!saveOptions(seed))fail(L"自测设置初始化失败");
        auto window=makeWindow();
        AtExit cleanupWindow{[&]{if(IsWindow(window))DestroyWindow(window);}};
        auto command=[&](UINT m,WPARAM w){return SendMessageW(window,m,w,0);};
        auto confirm=[](bool condition,const wchar_t* why){if(!condition)fail(why);};
        confirm(page.section==0 && !IsWindowVisible(window),L"窗口初始状态");
        action(Act::Feedback);
        confirm(page.section==0 && !job && !armed && winknya::feedback::lastDraft==
            L"https://github.com/fulingmiao/WinkNya/issues/new?template=feedback.yml&build=WinkNya%20Live%201.4.0&title=%5BWinkNya%20Live%5D%20",
            L"反馈草稿地址错误");
        winknya::feedback::lastDraft.clear();
        const bool initialTheme=page.dark;
        page.dark=!initialTheme;command(WM_THEMECHANGED,0);
        confirm(page.dark==initialTheme && page.section==0,L"系统外观切换未生效");
        if(!globalId){
            for(int key=VK_F1;key<=VK_F11 && !globalId;key++)setKey(seed.mods,key);
        }
        confirm(globalId!=0,L"无法注册测试快捷键");
        auto id=globalId;
        auto key=page.o.key;
        int reserved=VK_F1;
        while(reserved<=VK_F11 && (UINT(reserved)==key ||
              !RegisterHotKey(window,919,seed.mods|MOD_NOREPEAT,reserved)))++reserved;
        confirm(reserved<=VK_F11,L"无法注册冲突按键");
        confirm(!setKey(seed.mods,reserved) && key==page.o.key && id==globalId,L"冲突替换了原快捷键");
        UnregisterHotKey(window,919);
        confirm(setKey(seed.mods,reserved) && globalId!=id,L"未切换快捷键");
        persist(false);
        action(Act::Options);
        action(Act::Key);
        confirm(page.captureKey,L"未进入快捷键设置");
        command(WM_KEYDOWN,VK_ESCAPE);
        confirm(!page.captureKey && page.section==1,L"未退出快捷键设置");
        action(Act::Camera);action(Act::ToTray);
        confirm(!page.o.camera && page.o.tray && loadOptions().tray,L"设置页选项失效");
        action(Act::ToTray);
        action(Act::Back);
        action(Act::Target);
        confirm(page.o.target>0,L"目标模式未开启");
        action(Act::X3);action(Act::Fine);
        confirm(!page.o.target && page.o.multiplier==3 && page.o.quality==Quality::Fine,L"模式切换错误");
        action(Act::Profiles);
        changeProfile(WindowRef::from(h));
        auto cards=adaptersFor(currentMonitor());
        confirm(!cards.empty(),L"显卡列表为空");
        page.o.adapter=cards.back().id;
        action(Act::X4);
        confirm(page.hasProfile && page.o.multiplier==4 && defaults.multiplier==3,L"应用配置隔离");
        changeProfile({});
        confirm(!page.hasProfile && page.o.multiplier==3,L"通用设置污染");
        changeProfile(WindowRef::from(h));
        action(Act::Options);
        confirm(page.hasProfile && page.o.multiplier==4 && page.o.adapter==cards.back().id &&
                page.adapterName==cards.back().label,L"应用显卡配置未恢复");
        action(Act::Forget);
        confirm(!page.hasProfile && page.o.multiplier==3 && !page.o.adapter &&
                page.adapterName.empty(),L"应用配置未清除");
        action(Act::Back);
        changeProfile({});
        command(WM_KEYDOWN,VK_F1);
        confirm(page.section==2,L"帮助快捷键");
        command(WM_KEYDOWN,VK_ESCAPE);
        confirm(page.section==0,L"帮助页返回");
        command(WM_KEYDOWN,VK_RETURN);
        confirm(armed && page.left==page.o.delay && escape,L"启动倒计时");
        action(Act::Feedback);
        confirm(winknya::feedback::lastDraft.empty() && armed,L"倒计时中不应打开浏览器");
        action(Act::X2);
        confirm(page.o.multiplier==3,L"倒计时中选项发生更改");
        command(WM_HOTKEY,hotEscape);
        confirm(!escape && !armed && !page.left,L"紧急停止未取消倒计时");
        request();command(WM_HOTKEY,globalId);
        confirm(!escape && !armed && !page.left,L"切换键未取消倒计时");
        confirm(!IsWindowVisible(window),L"测试窗口不应显示");
        command(WM_CLOSE,0);
        confirm(!IsWindow(window) && !globalId,L"热键清理");
    }
#endif
    int loop(int show){
        makeWindow();
        ShowWindow(h,show==SW_SHOWMAXIMIZED?SW_SHOWNORMAL:show);UpdateWindow(h);
        MSG m;int state;
        while((state=GetMessageW(&m,nullptr,0,0))>0){TranslateMessage(&m);DispatchMessageW(&m);}
        return state<0?1:0;
    }
};
}
#ifdef LIVE_TEST
void testAppPanel(){
    App(GetModuleHandleW(nullptr)).testUI();
}
#endif
int program(HINSTANCE app,int show){
    Handle instance(CreateMutexW(nullptr,FALSE,L"Local\\FrayvuLive.0AB6A393-9B6C-4DD4-9ECE-DF486CC17CDC"));
    if(instance && GetLastError()==ERROR_ALREADY_EXISTS){
        HWND panel=FindWindowW(appClass,product);
        if(!panel)panel=FindWindowW(L"Frayvu.Live.1.Panel",L"Frayvu Live");
        if(panel)PostMessageW(panel,msgShow,0,0);
        return 0;
    }
    App ui(app);return ui.loop(show);
}
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int show){
    winknya::i18n::use(0);
    try {
        winrt::init_apartment(winrt::apartment_type::single_threaded);
        live::AtExit done{[]{winrt::uninit_apartment();}};
        return live::program(instance,show);
    }catch(...){
        MessageBoxW(nullptr,live::currentError().c_str(),live::product,MB_OK|MB_ICONERROR);return 1;
    }
}
