// Deterministic local times. All changes are confined to generated test directories.
void storageTests() {
    const auto root=dir/(L"storage-"+to_wstring(clockNow()));
    Options o;o.folder=root;
    Target target;target.mode=Mode::Window;target.title=L"  教学:  向量/图形? *..  ";
    constexpr SYSTEMTIME t{2026,12,1,21,23,59,58,345};
    auto movie=[&]{return recordingName(o,target,BoardSession::Off,false,t);};
    auto touch=[](const fs::path& file){
        fs::create_directories(file.parent_path());
        std::ofstream out(file,std::ios::binary);
        out<<"test";
        expect(out.good(),L"write library fixture");
    };
    {
        // Exercise actual selection and INI round trips, never the user's profile.
        const auto before=fs::current_path();
        auto sandbox=root/L"profiles";
        fs::create_directories(sandbox);
        fs::current_path(sandbox);
        Finally restoreDirectory([&]{fs::current_path(before);});
        auto data=sandbox/L"test-config";
        expect(configPath()==data/L"WinkNya"/L"prefs.ini",L"fresh profile");
        for(auto name:{L"QingFrame",L"Frayvu",L"WinkNya"}){
            auto path=data/name/L"prefs.ini";
            touch(path.parent_path()/L"pointer.qfp");
            expect(configPath()==path,L"existing default cursor selects its settings folder");
            auto content=L"\xfeff["+wstring(name)+L"]\r\nstorage=1\r\nfps=24\r\n";
            std::ofstream(path,std::ios::binary).write(reinterpret_cast<const char*>(content.data()),content.size()*sizeof(wchar_t));
            auto settings=loadOptions();
            expect(settings.storage==1 && settings.fps==24,L"read existing INI section");
            settings.fps=60;
            saveOptions(settings);
            expect(GetPrivateProfileIntW(name,L"fps",0,path.c_str())==60 && fs::file_size(path.parent_path()/L"pointer.qfp")==4,
                   L"save back to the original section without moving cursor");
        }
    }
    expect(safeSubject(L"  ..\\..\\///  ")==L"" && safeSubject(L" . .. ")==L"",L"no traversal");
    expect(safeSubject(L"CON.txt")==L"_CON.txt" && safeSubject(L"COM1")==L"_COM1" &&
        safeSubject(L"nul .bin")==L"_nul .bin" && safeSubject(L"LPT²")==L"_LPT²",L"reserved Windows devices");
    expect(safeSubject(L"测试\U0001F30A",3)==L"测试" && safeSubject(L"测\U0001F30A",3)==L"测\U0001F30A" &&
        safeSubject(wstring(150,L'界')).size()==42,L"UTF-16 filename cap");
    expect(safeSubject(L"课\r\n本\u202eabc")==L"课 本 abc",L"control characters and bidi marks");
    const auto expected=root/L"窗口录制"/L"教学 向量 图形"/L"2026-12-21";
    const auto raw=movie();
    expect(raw==expected/L"WinkNya_20261221_235958_窗口录制_教学 向量 图形.mp4",L"window mode/content/start time");
    touch(raw);touch(focusPath(raw));
    const auto next=movie();
    expect(next!=raw && next.stem().wstring().ends_with(L"_1"),L"no same-second overwrite");
    auto second=derivedName(o,next,L"_60帧");
    expect(second.stem()==next.stem().wstring()+L"_60帧" &&
           derivedName(o,second,L"_动图",L".gif").stem()==next.stem().wstring()+L"_动图",L"keep simultaneous recording index across exports");
    touch(pendingName(next));
    auto other=movie();
    expect(other.stem().wstring().ends_with(L"_2"),L"active recording name is reserved");
    touch(focusPath(other));
    expect(movie().stem().wstring().ends_with(L"_3"),L"preserve orphaned edit projects");
    auto output=derivedName(o,raw,L"_60帧");
    expect(output.parent_path()==expected && output.stem()==raw.stem().wstring()+L"_60帧",L"conversion grouped with source");
    touch(output);
    auto label=recordingLabel(output);
    expect(label.when==L"2026-12-21  23:59:58" && label.title==L"教学 向量 图形  ·  窗口录制  ·  60帧",L"library readable title");
    i18n::use(3);
    const auto localized=recordingLabel(output);
    expect(localized.when==label.when && localized.title==L"教学 向量 图形  ·  Window recording  ·  60 FPS" &&
           derivedName(o,raw,L"_剪辑").parent_path()==expected,L"translated labels preserve subject and paths");
    i18n::use(1);
    auto gif=derivedName(o,output,L"_动图",L".gif");
    expect(gif.parent_path()==expected && gif.extension()==L".gif",L"GIF of a copy uses original day");
    touch(gif);
    auto shot=recordingName(o,target,BoardSession::Off,true,t);
    expect(shot.parent_path()==root/L"窗口截图"/L"教学 向量 图形"/L"2026-12-21",L"separate screenshots");
    touch(shot);
    Options copy=o;copy.folder=root/L"destination";
    auto excerpt=derivedName(copy,raw,L"_剪辑");
    expect(excerpt.lexically_relative(copy.folder).parent_path()==expected.lexically_relative(root),L"selected destination for exports");
    touch(excerpt);
    target.handout=L"第 2 节";
    auto paper=recordingName(o,target,BoardSession::WhiteOnly,false,t);
    expect(paper.parent_path()==root/L"白板录制"/L"第 2 节"/L"2026-12-21",L"handout name");
    touch(paper);
    target.handout.clear();
    auto board=recordingName(o,target,BoardSession::WithScreen,false,t);
    expect(board.parent_path()==root/L"白板与屏幕"/L"自由书写"/L"2026-12-21",L"independent mixed board");
    touch(board);
    target.mode=Mode::Display;
    o.topic=L"系列/第一课";
    auto whole=movie();
    expect(whole.parent_path()==root/L"全屏录制"/L"系列 第一课"/L"2026-12-21",L"custom display subject");
    touch(whole);
    target.mode=Mode::Area;
    auto area=movie();
    expect(area.parent_path()==root/L"区域录制"/L"系列 第一课"/L"2026-12-21",L"area recording");
    touch(area);
    o.storage=1;
    auto hidden=movie();
    expect(hidden==root/L"区域录制"/L"2026-12-21"/L"WinkNya_20261221_235958_区域录制.mp4",L"omit automatic and fixed topics in privacy mode");
    touch(hidden);
    expect(derivedName(o,raw,L"_剪辑")==root/L"窗口录制"/L"2026-12-21"/L"WinkNya_20261221_235958_窗口录制_剪辑.mp4",L"private exports");
    o.storage=2;
    auto flat=movie();
    expect(flat==root/L"WinkNya_20261221_235958.mp4" && derivedName(o,raw,L"_截图",L".png").parent_path()==root,L"legacy flat names");
    touch(flat);
    auto legacy=root/L"轻帧_20250121_123456.png";
    touch(legacy);
    const auto previous=expected/L"Frayvu_20261221_225907_窗口录制_教学 向量 图形.mp4";
    touch(previous);
    auto oldLabel=recordingLabel(previous);
    expect(oldLabel.when==L"2026-12-21  22:59:07" && oldLabel.title==L"教学 向量 图形  ·  窗口录制",
           L"preserve Frayvu title and time");
    expect(derivedName(copy,previous,L"_60帧").stem()==previous.stem().wstring()+L"_60帧",
           L"keep legacy timestamp and export suffix");
    expect(recordingLabel(expected/L"WinkNya_20261221_123.mp4").when.empty(),L"short stamp ignored");
    touch(root/L"unrelated"/L"WinkNya_20261221_235959.mp4");
    touch(root/L"全屏录制"/L"主题"/L"assets"/L"WinkNya_x.mp4");
    touch(root/L".WinkNya_ignored.partial.mp4");
    touch(expected/L"regular.mp4");
    touch(expected/L"WinkNya_fake.partial.mp4");
    fs::last_write_time(paper,fs::file_time_type::clock::now()+std::chrono::minutes{5});
    auto list=recent(root);
    expect(list.size()==12 && list.front()==paper,L"timeline merges legacy and structured folders without unrelated files");
    for(auto& path:{raw,output,gif,shot,paper,board,whole,area,hidden,flat,legacy,previous})
        expect(std::find(list.begin(),list.end(),path)!=list.end(),L"clip reachable in library");
    expect(recent(copy.folder).size()==1,L"new destination remains browsable");
    o.storage=0;o.topic=L"区域录制";
    auto sameCategory=movie();
    expect(derivedName(o,sameCategory,L"_剪辑").parent_path()==sameCategory.parent_path(),L"category name doubles as a topic");
    o.topic=L"2026-12-21";
    auto sameDay=movie();touch(sameDay);
    expect(recent(root).size()==13 && derivedName(o,sameDay,L"_60帧").parent_path()==sameDay.parent_path(),L"date-like topics remain browsable");
    o.folder=root/L"collision";o.topic=L"阻塞";
    touch(o.folder/L"区域录制"/L"阻塞");
    expect(movie().parent_path()==o.folder,L"conflicting folder safely falls back to selected root");
    o.folder=root/wstring(root.native().size()<149?149-root.native().size():1,L'长');o.topic=wstring(66,L'题');
    auto shortened=movie();
    expect(shortened.wstring().size()<=222 && pendingName(shortened).wstring().size()<MAX_PATH,L"reserve enough room for temporary and project names");
    touch(shortened);expect(recent(o.folder).size()==1,L"shortened path remains visible");
    expect(derivedName(o,shortened,L"_镜头_240帧").parent_path()==shortened.parent_path(),L"same long folder for exports");
    auto saved=loadOptions();
    Finally restore([&]{try{saveOptions(saved);}catch(...){}});
    o.topic=L"系列/第一课";o.storage=1;
    saveOptions(o);auto loaded=loadOptions();
    expect(loaded.storage==1 && loaded.topic==L"系列 第一课",L"preference round trip");
    logLine(L"Storage: mode / subject / date, privacy, collisions, projects, library and legacy names passed");
}
