// Included only by the test build of audio.cpp. Feed timestamped in-memory
// packets into the real resampler, mute controls, meter and limiter.
void Mix::checkSynthetic() {
    Options o;
    o.mic=o.loopback=false;
    Mix mixer(o);
    auto& system=mixer.data->system;
    auto& mic=mixer.data->mic;
    auto requireNear=[](double actual,double value,double limit) {
        if (abs(actual-value)>limit) fail(L"Mixed signal differs at "+to_wstring(actual)+L", expected "+to_wstring(value));
    };
    // WASAPI formats found on stereo and mono endpoints.
    int16_t neg=-16384;
    system.bytesPerSample=2;
    requireNear(system.value(reinterpret_cast<const BYTE*>(&neg)),-.5,1.e-6);
    const BYTE positive[3]={0x00,0x00,0x40};
    system.bytesPerSample=3;
    requireNear(system.value(positive),.5,1.e-6);
    float sample=.77f;
    system.bytesPerSample=4;system.real=true;
    requireNear(system.value(reinterpret_cast<const BYTE*>(&sample)),sample,1.e-6);
    auto signal=[](Input& input,UINT rate,Tick start,int lengthMs,float l,float r) {
        input.hz=rate;input.running=true;
        auto& data=input.queue.emplace_back();
        data.begin=start;data.end=start+lengthMs*ms;
        const int n=rate*lengthMs/1000;
        data.pcm.resize(2*n);
        for (int j=0;j<n;j++) {
            data.pcm[2*j]=l;
            data.pcm[2*j+1]=r;
        }
    };
    const Tick start=15*sec;
    signal(system,44100,start,40,.2f,-.1f);
    signal(mic,16000,start+5*ms,30,.15f,.15f);
    AudioBlock block{};
    State state;
    auto check=[&](int i,double l,double r){
        requireNear(block.at(2*i)/32767.,l,1.e-4);
        requireNear(block.at(2*i+1)/32767.,r,1.e-4);
    };
    mixer.read(start,block,state);
    check(0,.2,-.1);check(239,.2,-.1);
    check(240,.35,.05);check(479,.35,.05);
    requireNear(state.level,.35,1.e-4);
    state.micMuted=true;
    mixer.read(start+10*ms,block,state);
    check(0,.2,-.1);check(479,.2,-.1);
    state.micMuted=false;state.systemMuted=true;
    mixer.read(start+20*ms,block,state);
    check(300,.15,.15);
    state.systemMuted=false;
    mixer.read(start+30*ms,block,state);
    check(239,.35,.05);check(240,.2,-.1);
    mixer.read(start+40*ms,block,state);
    check(14,0,0);
    signal(system,44100,start+50*ms,10,.96f,-.96f);
    signal(mic,48000,start+50*ms,10,.9f,-.9f);
    mixer.read(start+50*ms,block,state);
    if (block[0]<30400 || block[0]>=32767 || block[0]!=-block[1]) fail(L"Audio limiter failed");
    // Check sample positions of a resampled 441 Hz signal.
    signal(system,44100,start+60*ms,10,0,0);
    auto& pcm=system.queue.back().pcm;
    for (size_t k=0;k<pcm.size()/2;k++) pcm[2*k]=float(.25*std::sin(2*std::numbers::pi*k/100));
    mixer.read(start+60*ms,block,state);
    for (int k=0;k<479;k++)
        requireNear(block[2*k]/32767.,.25*std::sin(2*std::numbers::pi*441*k/48000),.00016);
    mixer.stop();
    if (!system.queue.empty() || !mic.queue.empty()) fail(L"Buffered audio retained after stop");
}

