// Offline fixture: the same Movie and CaptureGraph used for live recording.
// No existing media, display session, camera, or microphone is required.
void codecTests() {
    fs::path root=dir/L"编码回读";
    fs::create_directories(root);
    int errors=0;
    auto check=[&](auto fn){
        try {fn();}
        catch(...){++errors;logLine(L"FAIL  "+describe());}
    };
    auto image=[](int n){
        Image im{640,360,vector<BYTE>(640*360*4)};
        auto p=reinterpret_cast<UINT*>(im.bgra.data());
        for(int y=0;y<360;y++)for(int x=0;x<640;x++)
            p[640*y+x]=x<85&&y<85?0xffe82b38u:x>=555&&y<85?0xff28cd65u:x<85&&y>=275?
                0xff2346ebu:(x>=40+n*8 && x<128+n*8 && y>=130 && y<=210)?0xfffac346u:0xff17314fu;
        return im;
    };
    auto verify=[&](const fs::path& file,int codec,int rate,bool audio){
        Clip c;
        auto preview=readVideo(file,0,800,&c);
        colors(preview);
        expect(c.codec==codec && c.hasAudio==audio && std::abs(c.duration-sec)<55*ms && std::abs(c.fps-rate)<.2,
               L"codec, nominal rate, duration and audio on disk");
        auto mid=readVideo(file,500*ms,800);
        expect(mid && mid.bgra[(size_t(170)*640+195)*4+2]>180,L"seek to moving tile");
        return c;
    };
    for(int codec:{0,1,2})for(bool hw:{false,true})check([&]{
        auto stem=to_wstring(codec)+(hw?L"-auto":L"-cpu");
        auto file=root/(stem+L".mp4");
        logLine(L"Round trip "+file.filename().wstring());
        Options o;o.fps=30;o.gpu=hw;o.mic=false;o.loopback=true;o.recordCodec=codec;
        o.bitrateMbps=4;
        CaptureGraph graph({640,360});
        graph.upload(image(0));
        Clip c;c.file=file;c.size=graph.size();
        Movie movie(file,o,graph,c);
        int next=0;
        for(int i=0;i<30;++i) {
            if(i){graph.upload(image(i));movie.video(graph,i*sec/30,(i+1)*sec/30-i*sec/30);}
            while(next*30<(i+1)*100) {
                AudioBlock audio{};
                for(int j=0;j<audioBlock;++j)
                    audio[2*j]=audio[2*j+1]=int16_t(7500*std::sin((next*audioBlock+j)*.0575958653));
                movie.audio(audio,next++*10*ms);
            }
        }
        movie.close();c.duration=sec;c.frames=30;note(c);
        expect(c.codec==codec && (hw || !c.hardware),L"record codec and software switch");
        auto source=verify(file,codec,30,true);
        int target=(codec+1)%3;
        o.exportCodec=target;o.folder=root/stem;o.smoothFps=hw?144:60;
        Export job;
        if(hw)job.project=std::make_unique<Project>();
        smoothVideo(source,o,job);
        if(!job.error.empty())fail(job.error);
        note(job.result);
        expect(job.inserted>0 && job.result.edited==hw && job.result.codec==target &&
               job.result.frames==o.smoothFps,L"cross-codec interpolation");
        verify(job.result.file,target,o.smoothFps,true);
        if(!hw && codec) {
            Export edit;edit.interpolate=false;edit.project=std::make_unique<Project>();
            o.exportCodec=codec;
            smoothVideo(source,o,edit);
            if(!edit.error.empty())fail(edit.error);
            verify(edit.result.file,codec,30,true);
            for(bool mute:{false,true}){
                Export trim;trim.trim=true;trim.interpolate=false;trim.mute=mute;
                trim.begin=173*ms;trim.end=793*ms;
                o.exportCodec=mute?0:3-codec;
                smoothVideo(source,o,trim);
                if(!trim.error.empty())fail(trim.error);
                Clip checkTrim;
                auto shot=readVideo(trim.result.file,200*ms,256,&checkTrim);
                expect(shot && checkTrim.codec==o.exportCodec && checkTrim.hasAudio==!mute &&
                       abs(checkTrim.duration-620*ms)<45*ms,L"precise modern trim and mute");
            }
            Export gif;gif.begin=0;gif.end=sec;gif.gif=GifOptions{10,320,true};
            smoothVideo(source,o,gif);
            expect(gif.error.empty() && gif.result.gif && fs::file_size(gif.result.file)>100,L"GIF from compressed video");
        }
    });
    expect(!errors,L"codec round trips");
}

// Exercise real capture timing, the first GPU frame and file publication.
// The window belongs to this test process. No audio input is enabled.
void recordedCodecs(const Target& window) {
    expect(window.mode==Mode::Window && window.pid==GetCurrentProcessId(),L"owned codec recording fixture");
    for(int codec : {1,2}) {
        Options opts;
        opts.folder=dir/L"recorded-codecs";
        opts.loopback=opts.mic=opts.camera=opts.cursor=opts.ripple=false;
        opts.recordCodec=codec;opts.exportCodec=3-codec;
        opts.topic=wstring(codecName(codec))+L" 录制测试";
        opts.studio=true;opts.editCursor=true;
        State st;
        st.pointerFixture=[](Tick t){return Pointer{t<500*ms?.3f:.7f,.4f,true,false};};
        std::atomic<bool> done{};
        std::thread worker([&]{capture(window,opts,st,false);done=true;});
        auto limit=clockNow()+30*sec;
        while(!done && !st.ready && clockNow()<limit)Sleep(10);
        if(st.ready) {
            Sleep(700);st.pause=true;Sleep(300);st.pause=false;Sleep(850);
        }
        st.finish=true;worker.join();
        if(!st.error.empty())fail(st.error);
        auto& raw=st.result;
        note(raw);
        expect(raw.warning.empty() && raw.hasProject && raw.codec==codec && raw.frames>2 &&
               raw.file.parent_path().parent_path()==opts.folder/L"窗口录制"/opts.topic,L"published structured codec recording");
        expect(!fs::exists(pendingName(raw.file)),L"no stale recording reservation");
        Clip check;
        auto frame=readVideo(raw.file,800*ms,0,&check);colors(frame);
        expect(check.codec==codec && !check.hasAudio && abs(check.duration-1550*ms)<230*ms,L"paused capture in selected codec");
        Project project;
        expect(loadProject(check,project) && project.edits.cursor.separate,L"reopen modern codec with editable pointer");
        Export job;job.project=std::make_unique<Project>(project);
        smoothVideo(check,opts,job);
        if(!job.error.empty())fail(job.error);
        note(job.result);
        expect(job.result.file.parent_path()==raw.file.parent_path() && job.result.codec==opts.exportCodec &&
               abs(job.result.fps-60)<.15 && !job.result.hasAudio && fs::exists(raw.file) &&
               fs::exists(focusPath(raw.file)),L"record, re-open, interpolate, change codec and keep source");
        auto first=readVideo(job.result.file,0,0);colors(first);
    }
}
