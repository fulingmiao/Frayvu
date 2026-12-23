#include "media.hpp"
#include <mftransform.h>
namespace qf {
namespace {
struct VideoInputs {
    IMFActivate** list{};
    UINT32 count{};
    VideoInputs() {
        auto attr = attributes();
        check_hresult(attr->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID));
        check_hresult(MFEnumDeviceSources(attr.get(),&list,&count));
    }
    ~VideoInputs() { for (UINT i=0;i<count;i++) list[i]->Release(); CoTaskMemFree(list); }
    wstring value(UINT i, REFGUID key) const {
        wchar_t* text{};
        if (FAILED(list[i]->GetAllocatedString(key,&text,nullptr))) return {};
        wstring out(text);
        CoTaskMemFree(text);
        return out;
    }
    wstring id(UINT i) const { return value(i,MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK); }
};
struct Incoming : winrt::implements<Incoming,IMFSourceReaderCallback> {
    std::mutex guard;
    com_ptr<IMFSample> current;
    HRESULT hr{S_OK};
    bool waiting{};
    HRESULT __stdcall OnReadSample(HRESULT result, DWORD, DWORD flags, LONGLONG, IMFSample* sample) noexcept override {
        std::lock_guard lock(guard);
        hr = (flags & (MF_SOURCE_READERF_ENDOFSTREAM|MF_SOURCE_READERF_ERROR)) ? E_ABORT : result;
        if (sample) current.copy_from(sample);
        waiting = false;
        return S_OK;
    }
    HRESULT __stdcall OnFlush(DWORD) noexcept override { return S_OK; }
    HRESULT __stdcall OnEvent(DWORD, IMFMediaEvent*) noexcept override { return S_OK; }
};
}
vector<Device> cameras() {
    VideoInputs input;
    vector<Device> result;
    for (UINT i=0;i<input.count;i++)
        result.push_back({input.value(i,MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME),input.id(i)});
    return result;
}
struct Camera::Impl {
    com_ptr<IMFMediaSource> media;
    com_ptr<IMFSourceReader> reader;
    com_ptr<Incoming> request = winrt::make_self<Incoming>();
    FrameFormat layout{};
    Tick last{};
    ~Impl() {
        if (reader) reader->Flush(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM));
        reader = nullptr;
        if (media) media->Shutdown();
    }
    void open(const wstring& id) {
        VideoInputs input;
        for (UINT i=0;i<input.count;i++) {
            if (!id.empty() && id != input.id(i)) continue;
            require(input.list[i]->ActivateObject(__uuidof(IMFMediaSource),media.put_void()),
                tr(L"无法打开摄像头。请检查 Windows 相机权限，或关闭正在使用相机的程序。"));
            break;
        }
        if (!media) fail(tr(L"未找到摄像头，请选择其他设备或者关闭画中画。"));
        auto a = attributes();
        check_hresult(a->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING,TRUE));
        check_hresult(a->SetUnknown(MF_SOURCE_READER_ASYNC_CALLBACK,static_cast<IMFSourceReaderCallback*>(request.get())));
        check_hresult(MFCreateSourceReaderFromMediaSource(media.get(),a.get(),reader.put()));
        constexpr auto stream = DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM);
        // A small circular inset does not benefit from a multi-megapixel camera stream.
        double best = 1e9;
        com_ptr<IMFMediaType> preferred;
        for (DWORD k=0;k<256;k++) {
            com_ptr<IMFMediaType> t;
            if (FAILED(reader->GetNativeMediaType(stream,k,t.put()))) break;
            UINT w{},h{},n{},d{};
            if (FAILED(MFGetAttributeSize(t.get(),MF_MT_FRAME_SIZE,&w,&h)) || !w || !h) continue;
            MFGetAttributeRatio(t.get(),MF_MT_FRAME_RATE,&n,&d);
            double fps = d ? double(n)/d : 30;
            double score = std::abs(double(h)-480) + std::abs(fps-30)*12 + (fps<15 ? 1000 : 0);
            if (score < best) { best=score; preferred=t; }
        }
        if (preferred) reader->SetCurrentMediaType(stream,nullptr,preferred.get());
        auto rgb = typeOf(MFMediaType_Video,MFVideoFormat_RGB32);
        require(reader->SetCurrentMediaType(stream,nullptr,rgb.get()),tr(L"摄像头不支持可用的视频格式。"));
        com_ptr<IMFMediaType> actual;
        check_hresult(reader->GetCurrentMediaType(stream,actual.put()));
        layout = displayLayout(actual.get());
        last = clockNow();
    }
};
Camera::Camera(const wstring& id) : impl(std::make_unique<Impl>()) { impl->open(id); }
Camera::~Camera() = default;
Image Camera::next() {
    auto& i = *impl;
    com_ptr<IMFSample> sample;
    bool ask{};
    {
        std::lock_guard lock(i.request->guard);
        require(i.request->hr,tr(L"摄像头已断开，或相机访问权限被关闭。"));
        sample = std::move(i.request->current);
        ask = !i.request->waiting;
        i.request->waiting = true;
    }
    if (ask) require(i.reader->ReadSample(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM),0,nullptr,nullptr,nullptr,nullptr),
        tr(L"读取摄像头失败，请检查相机权限。"));
    if (!sample) {
        if (clockNow()-i.last > 10*sec) fail(tr(L"摄像头长时间没有返回画面。"));
        return {};
    }
    i.last = clockNow();
    return i.layout.image(sample.get());
}
} // namespace qf

