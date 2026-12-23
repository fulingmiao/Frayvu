// These fixtures use just the recorder's test window and generated pixels.
// Do not enumerate the user's library unless explicitly running the walls task.
void backdropTests(HINSTANCE instance) {
    auto root=dir/L"layout"/to_wstring(clockNow());
    fs::create_directories(root);
    auto fillPixels=[](int w,int h,UINT rgb){
        Image image{w,h,vector<BYTE>(size_t(w)*h*4)};
        for(size_t i=0;i<image.bgra.size();i+=4)memcpy(&image.bgra[i],&rgb,4);
        return image;
    };
    auto colorAt=[](const Image& frame,int x,int y){
        UINT value=0;memcpy(&value,&frame.bgra[4*(size_t(y)*frame.w+x)],4);return value;
    };
    constexpr UINT fg=0xffe5c858u,red=0xfff23728u,blue=0xff325bd3u;
    auto image=root/L"示例 图.png";
    auto pixels=fillPixels(640,360,red);
    for(int y=0;y<360;y++)for(int x=320;x<640;x++)memcpy(&pixels.bgra[4*(y*640+x)],&blue,4);
    savePng(image,pixels);
    auto projects=root/L"431960";
    auto make=[&](const wchar_t* name,const char* content) {
        auto folder=projects/name;
        fs::create_directories(folder);
        std::ofstream data(folder/L"project.json");data<<content;data.close();
        fs::copy_file(image,folder/L"preview.png");
        return folder;
    };
    auto movieFolder=make(L"电影",R"({"title":"Movie","type":"Video","preview":"preview.png","file":"clip.mp4"})");
    make(L"场景",R"({"title":"Scene","type":"scene","preview":"preview.png","file":"scene.pkg"})");
    make(L"网页",R"({"type":"web","preview":"preview.png","file":"index.html"})");
    make(L"malformed",R"({"type":"scene",})");
    make(L"escape",R"({"type":"video","file":"../电影/clip.mp4"})");
    make(L"remote",R"({"type":"web","file":"https://invalid.local/no.jpg","preview":"file://invalid/no.jpg"})");
    auto wallMovie=movieFolder/L"clip.mp4";
    fs::copy_file(dir/L"tone-memory.mp4",wallMovie);
    auto gallery=wallpapers(projects);
    expect(gallery.size()==3 && gallery.front().movie && gallery[1].previewOnly && gallery[2].previewOnly,
           L"video and static scene/web previews, invalid metadata ignored");
    expect(wallpapers(movieFolder).size()==1,L"single project folder");
    auto source=fillPixels(640,360,fg);
    CaptureGraph graph({640,360});
    Project project;
    auto& b=project.edits.backdrop;
    b.style=3;b.file=image;b.video=50;b.x=0;b.y=50;b.radius=25;
    auto draw=[&](Tick t=0) {
        graph.upload(source);graph.apply(viewAt(project,t));
        return graph.pixels();
    };
    auto frame=draw();
    expect(colorAt(frame,140,180)==fg && colorAt(frame,471,180)==blue &&
           colorAt(frame,70,30)==red && colorAt(frame,0,90)!=fg,L"independent positioning and rounded edge");
    b.zoom=200;b.bx=0;
    auto zoomed=draw();
    expect(colorAt(zoomed,471,180)==red && colorAt(zoomed,140,180)==fg,L"crop background only");
    b.zoom=50;b.bx=100;b.by=0;
    frame=draw();
    expect(colorAt(frame,400,40)==red && colorAt(frame,540,40)==blue && colorAt(frame,400,312)==0xff090c11u,
        L"background smaller than the canvas");
    b.zoom=100;b.bx=b.by=b.x=b.y=50;
    project.edits.shots.push_back({0,2*sec,.5f,.5f,175,false});
    project.edits.covers.push_back({0,2*sec,.45f,.4f,.55f,.6f});
    frame=draw(sec);
    expect((colorAt(frame,320,180)&0xffffffu)==0x091317u && colorAt(frame,198,175)==fg &&
           colorAt(frame,10,50)==red,L"mask and zoom in scaled source coordinates");
    savePng(root/L"layout.png",frame);
    logLine(L"GPU layout, percentage scaling, position, radius, zoom and opaque covers verified");
    auto portrait=b;
    portrait.width=432;portrait.height=768;portrait.x=portrait.y=50;portrait.video=100;portrait.radius=0;
    CaptureGraph tall({640,360},portrait.output({640,360}));
    auto look=viewAt(project,0);look.backdrop=portrait;
    tall.upload(source);tall.apply(look);
    auto inside=tall.pixels();
    savePng(root/L"portrait.png",inside);
    expect(inside.w==432 && inside.h==768 && colorAt(inside,5,384)==fg &&
        colorAt(inside,5,82)==red && colorAt(inside,397,498)==fg && colorAt(inside,397,705)==blue,
        L"landscape subject centered on a portrait canvas without stretching");
    b.width=432;b.height=768;
    auto own=root/L"source.mp4";fs::copy_file(dir/L"tone-device.mp4",own);
    Clip clip;auto sample=readVideo(own,0,300,&clip);
    auto len=fs::file_size(clip.file);
    Options prefs;prefs.folder=root;prefs.wallFolder=projects;prefs.backdrop=b;
    saveOptions(prefs);
    auto roundtrip=loadOptions();
    expect(roundtrip.wallFolder==projects && roundtrip.backdrop==b,L"layout preferences and Unicode paths");
    saveProject(clip,project);
    Project opened;
    expect(loadProject(clip,opened) && opened.edits.backdrop.file.parent_path()==root/L"WinkNya Assets" &&
        opened.edits.covers.size()==1 && opened.edits.shots.size()==1 && opened.edits.backdrop.height==768,L"reload PNG, zoom and mask");
    saveProject(clip,project,true);
    int count=0;
    for(auto& f:fs::directory_iterator(root/L"WinkNya Assets"))if(f.is_regular_file())++count;
    expect(count==1,L"one asset per distinct media file");
    auto moved=clip;moved.file=root/L"移到 另一台电脑"/L"renamed.mp4";
    fs::create_directories(moved.file.parent_path());
    fs::copy_file(clip.file,moved.file);
    fs::copy_file(focusPath(clip.file),focusPath(moved.file));
    Project absent;
    expect(loadProject(moved,absent) && absent.edits.covers.size()==1 && !mediaAvailable(absent.edits.backdrop),
        L"missing asset keeps privacy mask");
    bool blocked=false;
    try{graph.upload(source);graph.apply(viewAt(absent,sec));}catch(...){blocked=true;}
    expect(blocked,L"missing asset blocks export");
    auto asset=opened.edits.backdrop.file;
    auto oldAsset=moved.file.parent_path()/L"Frayvu Assets"/asset.filename();
    fs::create_directories(oldAsset.parent_path());fs::copy_file(asset,oldAsset);
    expect(loadProject(moved,absent) && absent.edits.backdrop.file==oldAsset &&
           mediaAvailable(absent.edits.backdrop),L"Frayvu projects resolve their original background");
    fs::remove(oldAsset);
    auto newAsset=moved.file.parent_path()/L"轻帧素材"/asset.filename();
    fs::create_directories(newAsset.parent_path());fs::copy_file(asset,newAsset);
    const int originalLanguage=winknya::i18n::current();
    for(int id=1;id<=winknya::i18n::count;++id){
        winknya::i18n::use(id);
        Project localized;
        expect(loadProject(moved,localized) && localized.edits.backdrop.file==newAsset &&
               mediaAvailable(localized.edits.backdrop),L"legacy asset directory stays valid in every UI language");
    }
    winknya::i18n::use(originalLanguage);
    {std::ofstream file(newAsset,std::ios::binary|std::ios::trunc);file<<"bad";}
    expect(loadProject(moved,absent) && !mediaAvailable(absent.edits.backdrop),L"replaced media");
    b.video=235;blocked=false;
    try{saveProject(clip,project,true);}catch(...){blocked=true;}
    expect(blocked && loadProject(clip,opened) && opened.edits.backdrop.video==50,L"invalid scale leaves old settings intact");
    b.video=64;b.style=4;b.file=wallMovie;
    Clip wall;readVideo(wallMovie,0,160,&wall);
    BackdropSource stream;
    auto first=*stream.frame(b,0,360);
    expect(!stream.frame(b,0,360) && !stream.frame(b,ms,360),L"reuse current video texture");
    auto middle=stream.frame(b,sec,360);
    expect(middle && middle->bgra!=first.bgra,L"motion in wallpaper");
    auto loop=stream.frame(b,wall.duration,360);
    expect(loop && loop->bgra==first.bgra,L"video loop and backward seek");
    auto late=*stream.frame(b,1730*ms,360);
    stream.reset();
    auto seek=*stream.frame(b,1730*ms,360);
    expect(late.bgra==seek.bgra,L"seek in a video background");
    saveProject(clip,project,true);
    expect(loadProject(clip,opened) && opened.edits.backdrop.style==4 && movieFormat(opened.edits.backdrop.file),L"portable video");
    auto excerpt=clip;excerpt.duration=sec;excerpt.file=root/L"exports"/L"cut.mp4";
    fs::create_directories(excerpt.file.parent_path());fs::copy_file(clip.file,excerpt.file);
    trimProject(clip,570*ms,excerpt);
    Project trimmed;
    expect(excerpt.hasProject && loadProject(excerpt,trimmed) && trimmed.edits.backdrop.offset==570*ms &&
       mediaAvailable(trimmed.edits.backdrop),L"trimmed wallpaper timeline and copy");
    auto png=root/L"still.png";
    renderStill(clip,opened,sec,png);
    auto still=readPng(png,0);
    expect(still && still.w==432 && still.h==768 && (colorAt(still,still.w/2,still.h/2)&0xffffff)==0x091317,L"export still with cover");
    logLine(L"Portable layout, deduplication, missing media, invalid projects, video timeline and PNG verified");
    for(int mode=0;mode<3;mode++){
        Export job;
        job.project=std::make_unique<Project>(mode==0?opened:project);
        if(mode==1)job.project->edits.backdrop=roundtrip.backdrop;
        job.interpolate=mode==1;
        if(mode==2){job.gif=GifOptions{10,480,true};job.begin=350*ms;job.end=1350*ms;}
        std::thread worker([&]{smoothVideo(clip,prefs,job);});worker.join();
        if(!job.error.empty())fail(job.error);
        note(job.result);
        if(mode==2)expect(job.result.gif && job.result.frames==10 && job.result.size.w==270 && job.result.size.h==480,L"animated export");
        else {
            Clip result;
            auto output=readVideo(job.result.file,sec,640,&result);
            expect(result.size.w==432 && result.size.h==768 && result.hasAudio && abs(result.fps-(mode==1?60:30))<.1 && abs(result.duration-clip.duration)<80*ms,
                L"export preserves main audio, timing and rate");
            auto c=colorAt(output,output.w/2,output.h/2);
            expect((c&255)<38 && ((c>>8)&255)<32 && ((c>>16)&255)<22,L"exported privacy cover");
            if(mode==1)expect(((colorAt(output,15,14)>>16)&255)>190,L"red still appears on interpolated frames");
        }
    }
    expect(fs::file_size(own)==len,L"original media preserved");
    App app(instance);app.createWindow();app.opt=prefs;
    app.enter(Page::Effects);app.openDecor();
    app.importBackdrop(wallMovie);app.finishDecor(false);
    expect(app.opt.backdrop==prefs.backdrop && app.page==Page::Effects,L"cancel layout");
    app.openDecor();app.decorPreset(1);app.finishDecor(true);
    expect(app.opt.backdrop.style==1,L"recording layout applied");
    app.enter(Page::Home);app.file(own);app.setupStudio();
    app.openDecor();app.importBackdrop(image);
    app.decor.sizing=true;app.decor.field=0;app.decor.overwrite=true;
    for(int code:{int('1'),int('0'),int('8'),int('0'),int(VK_TAB),int('1'),int('9'),int('2'),int('1'),int(VK_RETURN)})
        app.onKey(code);
    expect(app.decor.sizing,L"reject odd sizes");
    app.onKey(VK_BACK);app.onKey('0');app.onKey(VK_RETURN);
    expect(!app.decor.sizing && app.decor.choice.width==1080 && app.decor.choice.height==1920,L"numeric canvas size");
    app.chooseCanvas({432,768});
    app.decorNudge(0,3);auto saved=app.decor.choice;
    app.finishDecor(true);
    expect(app.page==Page::Studio && app.desk.dirty && app.desk.data.edits.backdrop==saved,L"studio layout applied");
    app.undoEdit();expect(app.desk.data.edits.backdrop.style==4,L"undo layout");
    app.undoEdit(true);expect(app.desk.data.edits.backdrop==saved,L"redo layout");
    app.saveEdits();app.desk.dirty=false;
    auto durable=app.desk.data.edits.backdrop;
    expect(durable.file!=image && durable.file.parent_path().filename()==L"WinkNya Assets" &&
        mediaAvailable(durable),L"current editor switches to archived asset at save");
    app.openDecor();app.decor.choice.video=100;app.importBackdrop(image);
    expect(app.decor.choice.video==100,L"replacing wallpaper preserves an explicit full size");
    app.finishDecor(false);
    DestroyWindow(app.hwnd);
    logLine(L"MP4, GIF, PNG, 60 fps, audio metadata, apply, cancel, undo and redo passed");
}
