#include "focus.hpp"
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.Media.Editing.h>
#include <winrt/Windows.Media.MediaProperties.h>
#include <winrt/Windows.Media.Transcoding.h>
namespace qf {
using namespace winrt::Windows;
namespace edit = winrt::Windows::Media::Editing;
namespace props = winrt::Windows::Media::MediaProperties;
namespace {
void render(const Clip& in, Export& job,const fs::path& destination,int storage) {
    const fs::path folder=destination.empty()?in.file.parent_path():destination;
    fs::create_directories(folder);
    ensureSpace(folder,64ull*1024*1024);
    auto file=Storage::StorageFile::GetFileFromPathAsync(in.file.native()).get();
    auto clip=edit::MediaClip::CreateFromFileAsync(file).get();
    const Tick total=clip.OriginalDuration().count();
    const Tick begin=std::clamp<Tick>(job.begin,0,total);
    const Tick end=std::clamp<Tick>(job.end,0,total);
    if (end-begin < 150*ms) fail(tr(L"请至少保留 0.2 秒的内容。"));
    clip.TrimTimeFromStart(Foundation::TimeSpan(begin));
    clip.TrimTimeFromEnd(Foundation::TimeSpan(total-end));
    edit::MediaComposition composition;
    composition.Clips().Append(clip);
    auto encoding=props::MediaEncodingProfile::CreateFromFileAsync(file).get();
    auto v=encoding.Video();
    if (!v) fail(tr(L"文件中没有可用的视频轨。"));
    // A static desktop can have a very low observed bitrate. Keep text sharp on re-encode.
    const uint32_t rate=std::clamp(v.Width()*v.Height()*5u,1000000u,55000000u);
    v.Bitrate(std::max(rate,v.Bitrate()));
    if (job.mute || !in.hasAudio) encoding.Audio(nullptr);
    Options options;options.folder=folder;options.storage=destination.empty()?2:storage;
    auto out=derivedName(options,in.file,L"_剪辑");
    auto parent=Storage::StorageFolder::GetFolderFromPathAsync(out.parent_path().native()).get();
    auto dest=parent.CreateFileAsync(L"."+out.stem().wstring()+L".partial.mp4",Storage::CreationCollisionOption::FailIfExists).get();
    auto pending=fs::path(dest.Path().c_str());
    bool keep=false;
    Finally clean([&] { if (!keep) DeleteFileW(pending.c_str()); });
    if (job.cancel) return;
    auto run=composition.RenderToFileAsync(dest,edit::MediaTrimmingPreference::Precise,encoding);
    auto progress=std::make_shared<std::atomic<int>>(0);
    run.Progress([progress](auto const&,double percent) { progress->store(std::clamp(int(percent),0,99)); });
    while (run.Status()==Foundation::AsyncStatus::Started) {
        job.progress=progress->load();
        if (job.cancel) { run.Cancel(); break; }
        Sleep(40);
    }
    auto result=run.get();
    if (job.cancel) return;
    if (result!=Media::Transcoding::TranscodeFailureReason::None)
        fail(tr(L"系统无法导出这个片段，原视频已保留。"));
    auto check=Storage::StorageFile::GetFileFromPathAsync(pending.native()).get();
    auto profile=props::MediaEncodingProfile::CreateFromFileAsync(check).get();
    if (!profile.Video()) fail(tr(L"剪辑没有生成可用的画面。"));
    check=nullptr;
    if (!MoveFileExW(pending.c_str(),out.c_str(),MOVEFILE_WRITE_THROUGH)) {
        keep=true;
        fail(tr(L"剪辑已完成，请在保存目录中查看临时文件。"));
    }
    keep=true;
    job.result.file=out; job.result.duration=end-begin;
    job.result.size={int(profile.Video().Width()),int(profile.Video().Height())};
    job.result.hasAudio=bool(profile.Audio());
    trimProject(in,begin,job.result);
    job.progress=100;
}
}
void trimVideo(const Clip& original, Export& job,const fs::path& destination,int storage) {
    try {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        Finally release([]{winrt::uninit_apartment();});
        render(original,job,destination,storage);
    } catch (...) { if (!job.cancel) job.error=describe(); }
}
} // namespace qf
