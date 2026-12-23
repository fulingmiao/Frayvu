#include "media.hpp"
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <functiondiscoverykeys_devpkey.h>
#include <ks.h>
#include <ksmedia.h>

namespace qf {
namespace {
com_ptr<IMMDeviceEnumerator> enumerator() {
    com_ptr<IMMDeviceEnumerator> dev;
    check_hresult(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(dev.put())));
    return dev;
}
struct Packet {
    Tick begin{}, end{};
    vector<float> pcm;
};
struct Input {
    com_ptr<IAudioClient> client;
    com_ptr<IAudioCaptureClient> port;
    std::deque<Packet> queue;
    UINT channels{}, hz{}, bytesPerSample{}, bytesPerFrame{};
    bool real{}, isSystem{}, running{};
    float level{};
    Tick next{};
    ~Input() { stop(); }
    void open(bool system, const wstring& id, int gain) {
        auto e = enumerator();
        com_ptr<IMMDevice> endpoint;
        isSystem = system;
        level = float(gain)*.01f;
        const wstring kind = system ? tr(L"系统声音") : tr(L"麦克风");
        HRESULT hr = id.empty() ? e->GetDefaultAudioEndpoint(system?eRender:eCapture,eConsole,endpoint.put()) :
            e->GetDevice(id.c_str(),endpoint.put());
        require(hr,kind+L" · "+tr(L"未找到设备。请重新选择，或关闭该声源后重试。"));
        require(endpoint->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,client.put_void()),kind+L" · "+tr(L"无法打开设备。"));
        WAVEFORMATEX* f{};
        check_hresult(client->GetMixFormat(&f));
        Finally release([&]{ CoTaskMemFree(f); });
        GUID fmt{};
        if (f->wFormatTag == WAVE_FORMAT_EXTENSIBLE && f->cbSize >= 22)
            fmt = reinterpret_cast<WAVEFORMATEXTENSIBLE*>(f)->SubFormat;
        else if (f->wFormatTag == WAVE_FORMAT_PCM) fmt = KSDATAFORMAT_SUBTYPE_PCM;
        else if (f->wFormatTag == WAVE_FORMAT_IEEE_FLOAT) fmt = KSDATAFORMAT_SUBTYPE_IEEE_FLOAT;
        real = fmt == KSDATAFORMAT_SUBTYPE_IEEE_FLOAT;
        bytesPerSample = f->wBitsPerSample/8; bytesPerFrame = f->nBlockAlign;
        channels = f->nChannels; hz = f->nSamplesPerSec;
        if (!channels || !hz || bytesPerFrame < channels*bytesPerSample ||
            (real ? bytesPerSample != 4 : (fmt != KSDATAFORMAT_SUBTYPE_PCM || bytesPerSample < 2 || bytesPerSample > 4)))
            fail(kind+L" · "+tr(L"音频格式不受支持，请改用其他设备。"));
        DWORD flags = system ? AUDCLNT_STREAMFLAGS_LOOPBACK : 0u;
        require(client->Initialize(AUDCLNT_SHAREMODE_SHARED,flags,400*ms,0,f,nullptr),
            kind+L" · "+tr(L"无法初始化。请检查设备占用和 Windows 隐私设置。"));
        check_hresult(client->GetService(IID_PPV_ARGS(port.put())));
    }
    float value(const BYTE* sample) const {
        if (real) {
            float v;
            memcpy(&v,sample,4);
            return std::isfinite(v) ? v : 0.f;
        }
        int32_t v{};
        memcpy(reinterpret_cast<BYTE*>(&v)+4-bytesPerSample,sample,bytesPerSample);
        return float(v) / 2147483648.f;
    }
    void start() {
        if (client && !running) {
            require(client->Start(),isSystem?tr(L"无法启动系统声音。"):tr(L"无法启用麦克风，请确认权限。"));
            running = true; next = 0;
        }
    }
    void stop() {
        if (client && running) { client->Stop(); client->Reset(); running = false; }
        queue.clear(); next=0;
    }
    void pump() {
        if (!running) return;
        for (int k=0;k<256;k++) {
            UINT frames{};
            DWORD flags{};
            BYTE* data{};
            UINT64 stamp{};
            auto hr = port->GetBuffer(&data,&frames,&flags,nullptr,&stamp);
            if (hr == AUDCLNT_S_BUFFER_EMPTY) break;
            require(hr,isSystem?tr(L"系统声音设备断开，录制已停止。"):tr(L"麦克风断开，录制已停止。"));
            Finally release([&]{ port->ReleaseBuffer(frames); });
            if (!frames) break;
            const Tick now = clockNow();
            const Tick len = (Tick(frames)*sec+hz/2) / hz;
            Tick first = Tick(stamp);
            if ((flags & AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR) || abs(now-first)>2*sec)
                first = next && abs(now-next-len)<40*ms ? next : now-len;
            // Smooth sub-millisecond timestamp noise, but retain genuine gaps (loopback silence).
            if (next && abs(next-first) < ms) first=next;
            next = first + len;
            while (!queue.empty() && queue.front().end < now-3*sec) queue.pop_front();
            if ((flags & AUDCLNT_BUFFERFLAGS_SILENT) || !data) continue;
            auto& block = queue.emplace_back();
            block.begin=first; block.end=next; block.pcm.resize(frames*2);
            for (UINT j=0;j<frames;j++) {
                const BYTE* row = data+size_t(j)*bytesPerFrame;
                float l=value(row), r=channels>1?value(row+bytesPerSample):l;
                if (channels > 2) {
                    const float center = .7071f*value(row+2*bytesPerSample);
                    l+=center; r+=center;
                    for (UINT n=4;n<channels;n++) (n%2 ? r:l) += .5f * value(row+n*bytesPerSample);
                }
                block.pcm[2*j]=l*level; block.pcm[2*j+1]=r*level;
            }
        }
    }
    void mix(Tick at, std::array<float,2*audioBlock>& dest, bool muted) {
        if (!running) return;
        while (!queue.empty() && queue.front().end <= at) queue.pop_front();
        if (muted) return;
        for (auto& part : queue) {
            if (part.begin >= at+10*ms) break;
            const int n = int(part.pcm.size()/2);
            const int begin = std::max(0,int(((part.begin-at)*audioRate+sec-1)/sec));
            const int end = std::min(audioBlock,int(((part.end-at)*audioRate+sec-1)/sec));
            const double offset = double(at-part.begin)*hz/sec;
            for (int i=begin;i<end;i++) {
                const double pos = std::clamp(offset+double(i)*hz/audioRate,0.,double(n-1));
                const int a=int(pos), b=std::min(n-1,a+1);
                const float frac=float(pos-a);
                for (int c=0;c<2;c++)
                    dest[2*i+c] += std::lerp(part.pcm[2*a+c],part.pcm[2*b+c],frac);
            }
        }
    }
};
} // namespace
vector<Device> microphones(bool output) {
    vector<Device> result;
    auto e = enumerator();
    com_ptr<IMMDeviceCollection> list;
    check_hresult(e->EnumAudioEndpoints(output?eRender:eCapture,DEVICE_STATE_ACTIVE,list.put()));
    UINT count{};
    check_hresult(list->GetCount(&count));
    for (UINT idx=0;idx<count;idx++) {
        com_ptr<IMMDevice> dev;
        com_ptr<IPropertyStore> props;
        if (FAILED(list->Item(idx,dev.put())) || FAILED(dev->OpenPropertyStore(STGM_READ,props.put()))) continue;
        LPWSTR id{};
        if (FAILED(dev->GetId(&id))) continue;
        PROPVARIANT name{};
        if (SUCCEEDED(props->GetValue(PKEY_Device_FriendlyName,&name)) && name.vt==VT_LPWSTR)
            result.push_back({name.pwszVal,id});
        PropVariantClear(&name); CoTaskMemFree(id);
    }
    return result;
}
struct Mix::Impl { Input system, mic; };
Mix::Mix(const Options& o) : data(std::make_unique<Impl>()) {
    if (o.loopback) data->system.open(true,o.outputId,o.systemLevel);
    if (o.mic) data->mic.open(false,o.micId,o.micLevel);
}
Mix::~Mix() = default;
void Mix::start() { data->system.start(); data->mic.start(); }
void Mix::stop() { data->system.stop(); data->mic.stop(); }
void Mix::pump() { data->system.pump(); data->mic.pump(); }
void Mix::read(Tick at, AudioBlock& out, State& control) {
    std::array<float,2*audioBlock> raw{};
    data->system.mix(at,raw,control.systemMuted);
    data->mic.mix(at,raw,control.micMuted);
    float peak=0;
    for (size_t i=0;i<raw.size();i++) {
        float a=std::abs(raw[i]);
        if (a>.85f) a=.85f+.15f*(1.f-1.f/(1.f+(a-.85f)/.15f));
        peak=std::max(peak,a);
        out[i]=int16_t(std::lround(std::copysign(a,raw[i])*32767.f));
    }
    control.level=std::max(control.level.load()*.92f,peak);
}
#ifdef QF_TEST
#include "../tests/mixer.hpp"
#endif
} // namespace qf
