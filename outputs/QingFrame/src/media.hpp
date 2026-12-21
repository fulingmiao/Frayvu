#pragma once
#include "base.hpp"
#include "../codecs/api.hpp"
#include "focus.hpp"
#include <mfapi.h>
#include <mfobjects.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <d3d11.h>

namespace qf {
inline com_ptr<IMFAttributes> attributes(UINT32 n = 4) {
    com_ptr<IMFAttributes> a;
    check_hresult(MFCreateAttributes(a.put(),n));
    return a;
}
inline com_ptr<IMFMediaType> typeOf(REFGUID major, REFGUID subtype) {
    com_ptr<IMFMediaType> t;
    check_hresult(MFCreateMediaType(t.put()));
    check_hresult(t->SetGUID(MF_MT_MAJOR_TYPE,major));
    check_hresult(t->SetGUID(MF_MT_SUBTYPE,subtype));
    return t;
}
inline com_ptr<IMFSample> makeSample(DWORD bytes, const void* data = nullptr) {
    com_ptr<IMFSample> sample;
    com_ptr<IMFMediaBuffer> b;
    check_hresult(MFCreateSample(sample.put()));
    check_hresult(MFCreateMemoryBuffer(bytes,b.put()));
    if (data) {
        BYTE* p;
        check_hresult(b->Lock(&p,nullptr,nullptr));
        memcpy(p,data,bytes);
        check_hresult(b->Unlock());
    }
    check_hresult(b->SetCurrentLength(bytes));
    check_hresult(sample->AddBuffer(b.get()));
    return sample;
}
class Camera {
    struct Impl;
    std::unique_ptr<Impl> impl;
public:
    explicit Camera(const wstring&);
    ~Camera();
    Image next();
};
class CaptureGraph {
    struct Impl;
    std::unique_ptr<Impl> g;
public:
    CaptureGraph(const Target&, const Options&, bool still, bool whiteOnly=false);
    explicit CaptureGraph(Dims source,Dims output={}); // File export. Does not create a graphics capture session.
    ~CaptureGraph();
    ID3D11Device* device() const;
    ID3D11RenderTargetView* destination() const;
    Dims size() const;
    Dims sourceSize() const;
    bool update(bool start, State& control);
    void refreshFirstFrame();
    void render(Effects, Tick at=0, InkFeed* ink=nullptr);
    Pointer mapPointer(Pointer) const;
    void upload(const Image&);
    void apply(const FocusFrame&);
    Image pixels();
    void gpuSample(IMFSample*);
    com_ptr<IMFSample> cpuSample();
#ifdef QF_TEST
    static void checkComposition();
#endif
};
constexpr int audioRate = 48000;
constexpr int audioBlock = 480;
using AudioBlock = std::array<int16_t,2*audioBlock>;
class Mix {
    struct Impl;
    std::unique_ptr<Impl> data;
public:
    explicit Mix(const Options&);
    ~Mix();
    void start();
    void stop();
    void pump();
    void read(Tick absolute, AudioBlock& out, State&);
#ifdef QF_TEST
    static void checkSynthetic();
#endif
};
const frmedia::Api& codecApi();
void codecCheck(int result,const wstring& message);
bool systemEncoder(int codec);
class Movie {
    struct Impl;
    std::unique_ptr<Impl> data;
public:
    Movie(const fs::path&, const Options&, CaptureGraph&, Clip&, IMFMediaType* passthrough=nullptr,bool exporting=false);
    ~Movie();
    void video(CaptureGraph&, Tick, Tick);
    void audio(const AudioBlock&, Tick);
    void packet(IMFSample*,Tick t,Tick len);
    void close();
};
Image sampleBgra(IMFSample* smp, Dims size, int stride, int cap = 0, RECT visible={},Image reuse={});
struct FrameFormat {
    Dims buffer{};
    RECT crop{};
    LONG stride{};
    Dims visible() const {return sizeOf(crop);}
    Image image(IMFSample* s,int cap=0) const {return sampleBgra(s,buffer,stride,cap,crop);}
};
FrameFormat displayLayout(IMFMediaType*, Dims preferred={});
class Flow {
    struct Impl;
    std::unique_ptr<Impl> impl;
public:
    explicit Flow(CaptureGraph&,const Options* options=nullptr,Export* report=nullptr);
    ~Flow();
    // Returns storage the decoder may reuse for the next sample.
    Image push(Image,bool anticipated=false);
    bool turning() const;
    void anticipate(const Image&,Tick previous,Tick gap,Tick future);
    bool render(float phase);
    bool cut() const;
};
} // namespace qf
