// Hand-built vector worksheet and PNG. Test data contains no user files.
void makeLessonPdf(const fs::path& path) {
    std::ofstream file(path,std::ios::binary|std::ios::trunc);
    std::vector<std::string> objects{
        "<< /Type /Catalog /Pages 2 0 R >>",
        "<< /Type /Pages /Kids [3 0 R 5 0 R] /Count 2 >>"
    };
    for(int i=0;i<2;i++) {
        std::string data=i?
            "1 0.96 0.90 rg 0 0 600 800 re f 0.95 0.39 0.12 rg 0 770 600 30 re f ":
            "0.91 0.95 1 rg 0 0 960 540 re f 0.06 0.39 0.85 rg 0 524 960 16 re f ";
        data+=i?
            "BT /F 18 Tf 70 660 Td (03   /   PRACTICE) Tj 0 -65 Td /F 33 Tf (Find the next angle.) Tj ET\n":
            "BT /F 18 Tf 78 434 Td (02   /   SOLUTION) Tj 0 -58 Td /F 33 Tf (Add the two angles you know.) Tj ET\n";
        data+=i?
            "0.98 0.82 0.66 rg 95 206 m 495 206 l 225 487 l h f 0.80 0.29 0.05 RG 4 w 95 206 m 495 206 l 225 487 l h S "
            "BT /F 23 Tf 128 229 Td (65) Tj 270 0 Td (46) Tj -170 194 Td (?) Tj ET\n":
            "1 1 1 rg 77 82 806 230 re f 0.06 0.19 0.36 rg BT /F 36 Tf 123 222 Td (180 - 60 - 45 = 75) Tj ET "
            "0.06 0.39 0.85 rg BT /F 21 Tf 125 146 Td (The three interior angles add up to 180 degrees.) Tj ET\n";
        objects.push_back(std::string("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 ")+(i?"600 800":"960 540")+
            "] /Resources << /Font << /F 7 0 R >> >> /Contents "+std::to_string(i?6:4)+" 0 R >>");
        objects.push_back("<< /Length "+std::to_string(data.size())+" >>\nstream\n"+data+"endstream");
    }
    objects.push_back("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold >>");
    file<<"%PDF-1.4\n";
    std::ostringstream offsets;
    for(int i=0;i<int(objects.size());i++){
        offsets<<std::setw(10)<<std::setfill('0')<<file.tellp()<<" 00000 n \n";
        file<<i+1<<" 0 obj\n"<<objects[i]<<"\nendobj\n";
    }
    auto xref=file.tellp();
    file<<"xref\n0 8\n0000000000 65535 f \n"<<offsets.str()
        <<"trailer\n<< /Root 1 0 R /Size 8 >>\nstartxref\n"<<xref<<"\n%%EOF\n";
}
void makeLessonImage(const fs::path& path) {
    HDC dc=CreateCompatibleDC(nullptr);
    Finally release([&]{DeleteDC(dc);});
    BITMAPINFO info{};void* bits{};
    constexpr int w=1600,h=900;
    info.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB};
    auto bmp=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
    expect(bmp && bits,L"lesson bitmap");
    auto old=SelectObject(dc,bmp);
    Finally free([&]{SelectObject(dc,old);DeleteObject(bmp);});
    Canvas c;c.begin(dc,w,h,96);
    c.box({0,0,w,h},0,0xf6f9ff);
    c.symbol(Mark::Logo,96,72,46,ink::accent);
    c.text(L"WinkNya   /   几何课",{161,66,400,60},25,0x15375f,650);
    c.text(L"01   /   03",{1220,66,280,58},23,ink::accent,600,Align::Right);
    c.line({97,152},{1502,152},0xd6e1f0,2);
    c.text(L"三角形的内角和",{96,218,708,111},66,0x0b2141,700);
    c.text(L"已知两个内角，第三个角是多少度？",{98,345,680,73},31,0x314c69);
    c.box({96,505,536,119},26,0xe1edff);
    c.text(L"60°   +   45°   +   ?   =   180°",{134,505,483,119},36,0x165db7,650);
    c.text(L"画出辅助线，试着解释你的思路。",{100,704,700,85},25,ink::muted);
    c.box({740,215,762,562},38,0xffffff);
    c.poly({{831,669},{1394,669},{1037,312}},0xe5f1ff,true);
    c.poly({{831,669},{1394,669},{1037,312},{831,669}},0x1768d6,false,6);
    for(Pt p:{Pt{831,669},Pt{1394,669},Pt{1037,312}})c.dot(p.x,p.y,9,0x1768d6);
    c.text(L"60°",{902,580,115,73},36,0x14499a,650);
    c.text(L"45°",{1230,580,115,73},36,0x14499a,650);
    c.text(L"?",{1035,367,81,78},44,0xcb5122,700);
    c.end();GdiFlush();
    auto p=static_cast<BYTE*>(bits);
    Image im{w,h,vector<BYTE>(p,p+size_t(w)*h*4)};
    for(size_t i=3;i<im.bgra.size();i+=4)im.bgra[i]=255;
    savePng(path,im);
}
void keyChecks(App& app) {
    auto win=app.hwnd;
    auto old=app.opt;
    Finally restore([&]{app.unbind();app.opt=old;app.savePending=false;app.enter(Page::Home);});
    fs::create_directories(configPath().parent_path());
    {
        std::ofstream prefs(configPath(),std::ios::binary|std::ios::trunc);
        wstring s=L"\xfeff[WinkNya]\r\nkey0=84\r\n";
        prefs.write((const char*)s.data(),s.size()*sizeof(wchar_t));
    }
    auto saved=loadOptions();
    expect(saved.sharedRecordKey() && saved.keys[RecordStop].key=='T',L"legacy key0 migrates to both actions");
    app.enter(Page::Keys);
    app.opt.shortcuts=true;
    for(int i=0;i<ShortcutCount;++i)app.opt.keys[i]={UINT(VK_F14+i),MOD_CONTROL|MOD_ALT|MOD_SHIFT};
    app.opt.keys[RecordStop]=app.opt.keys[RecordStart];
    app.keymap();
    expect(app.keys[RecordStart] && app.keys[RecordStop] && app.registeredTogether,L"shared registration");
    app.shortcut(RecordStart);
    app.assignKey(app.opt.keys[ManualZoom]);
    expect(app.requestKey==RecordStart && app.opt.sharedRecordKey(),L"reject duplicate action");
    app.onKey(VK_ESCAPE);
    expect(app.page==Page::Keys && app.requestKey<0,L"cancel key assignment");
    app.shortcut(RecordStop);
    app.assignKey({'Y',0});app.assignKey({VK_F12,0});
    expect(app.requestKey==RecordStop && app.opt.sharedRecordKey(),L"no text or reserved keys");
    expect(RegisterHotKey(win,222,MOD_CONTROL|MOD_SHIFT|MOD_NOREPEAT,VK_F19)!=FALSE,L"conflict fixture");
    app.assignKey({VK_F19,MOD_CONTROL|MOD_SHIFT});
    UnregisterHotKey(win,222);
    expect(app.requestKey==RecordStop && app.opt.sharedRecordKey(),L"occupied chord keeps old keys");
    SendMessageW(win,WM_KEYDOWN,VK_F20,0);
    expect(app.requestKey<0 && app.opt.keys[RecordStop].key==VK_F20 && app.keys[RecordStop] &&
           !app.opt.sharedRecordKey(),L"F20 stop assigned independently");
    app.shortcut(RecordStart);
    app.assignKey({'7',MOD_CONTROL|MOD_SHIFT});
    SendMessageW(win,WM_TIMER,4,0);
    expect(loadOptions().keys==app.opt.keys,L"full chord persisted");
    app.shortcut(RecordStop);
    auto start=app.opt.keys[RecordStart];
    SendMessageW(win,WM_HOTKEY,100,MAKELPARAM(start.mods,start.key));
    expect(app.requestKey<0 && app.opt.sharedRecordKey() && app.registeredTogether,L"merge using current hotkey");
    app.opt.shortcuts=false;app.keymap();
    expect(std::none_of(app.keys.begin(),app.keys.end(),[](auto k){return k;}),L"unbind all");
    logLine(L"Global keys: legacy pairing, duplicate, reserved, conflict, separate chord, reuse and persistence passed");
}
