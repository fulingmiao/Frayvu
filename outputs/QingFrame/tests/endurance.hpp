// Optional extended run. The only captured surface is the test's own 1280x720 window.
// Report pacing instead of asserting perfect real-time scheduling on a shared machine.
void endurance(Target t) {
    expect(t.mode==Mode::Window && t.pid==GetCurrentProcessId(),L"owned fixture only");
    Options opt;
    opt.loopback=opt.mic=opt.camera=opt.ripple=opt.cursor=false;
    opt.folder=dir/L"endurance";
    opt.fps=30; opt.maxSide=1280;opt.limitMinutes=1;
    auto run=[&](int plannedSeconds) {
        State s;
        std::atomic<bool> done{};
        logLine(L"Recording "+to_wstring(plannedSeconds)+L"s @ "+to_wstring(opt.fps)+L", prefer GPU "+to_wstring(opt.gpu));
        auto thread=std::thread([&]{capture(t,opt,s);done=true;});
        auto created=clockNow();
        while (!s.ready && !done && clockNow()-created<18000*ms) Sleep(10);
        auto start=clockNow();
        int last=0;
        while(!done && clockNow()-start<sec*(plannedSeconds+int(bool(opt.limitMinutes))*10)) {
            if (s.elapsed>=Tick(last+15)*sec) {
                last+=15;
                logLine(L"  "+to_wstring(last)+L"s, "+to_wstring(s.frames.load())+L" submitted frames");
            }
            Sleep(15);
        }
        s.finish=true;
        thread.join();
        if (!s.error.empty()) fail(s.error);
        expect(s.result.warning.empty(),L"unexpected capture warning");
        note(s.result);
        Clip check;
        auto pic=readVideo(s.result.file,sec*(plannedSeconds-1),0,&check);
        colors(pic);
        expect(check.size.w==1280 && check.size.h==720 && !check.hasAudio,L"720p silent");
        expect(abs(check.duration-plannedSeconds*sec)<500*ms,L"timed stop");
        expect(abs(check.fps-opt.fps)<.2,L"expected playback rate");
        logLine(L"  Average frames submitted per second "+to_wstring(double(s.result.frames)*sec/check.duration));
        return check;
    };
    auto full=run(60);
    logLine(L"Offline pass with automatic encoder selection");
    Export job;
    auto begin=clockNow();
    smoothVideo(full,opt,job);
    if (!job.error.empty()) fail(job.error);
    note(job.result);
    logLine(L"  Conversion time "+to_wstring((clockNow()-begin)/ms)+L" ms, "+
        to_wstring(job.inserted.load())+L" synthesized frames");
    expect(fs::exists(full.file) && job.result.file!=full.file && job.progress==100,L"destructive export");
    expect(abs(job.result.duration-full.duration)<100*ms && job.result.fps==60,L"one minute export");
    opt.limitMinutes=0; opt.fps=60;
    run(4);
    opt.fps=30; opt.gpu=false;
    auto cpu=run(5);
    logLine(L"Offline pass with software H.264");
    Export soft;
    smoothVideo(cpu,opt,soft);
    if (!soft.error.empty()) fail(soft.error);
    note(soft.result);
    expect(abs(soft.result.duration-cpu.duration)<100*ms && soft.result.fps==60,L"software export");
}

