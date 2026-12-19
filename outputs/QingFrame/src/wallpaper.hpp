#pragma once
#include "base.hpp"
namespace qf {
struct Layer {
    float x{},y{},w{1},h{1};
};
struct Placement {
    Layer front,back;
    float radius{}; // fraction of shorter side
};
// Fit the source into a differently shaped canvas before applying user scale.
inline Layer letterbox(Dims input,Dims output) {
    if(!input.w || !input.h || !output.w || !output.h)return {};
    float ratio=float(double(input.w)*output.h/(double(input.h)*output.w));
    if(abs(ratio-1.f)<.0001f)return {};
    float w=std::min(1.f,ratio),h=std::min(1.f,1.f/ratio);
    return {(.5f-.5f*w),(.5f-.5f*h),w,h};
}
Placement place(const Backdrop&,Dims canvas,Dims background,float fitX=1,float fitY=1);
struct Wallpaper {
    wstring name,kind;
    fs::path media,thumb;
    bool movie{},previewOnly{};
};
vector<fs::path> steamLibraries();
vector<Wallpaper> wallpapers(const fs::path& folder={});
fs::path desktopWallpaper();
fs::path pickBackdrop(HWND);
bool stillFormat(const fs::path&);
bool movieFormat(const fs::path&);
bool mediaAvailable(const Backdrop&);
class BackdropSource {
    struct State;
    std::unique_ptr<State> data;
public:
    BackdropSource();
    ~BackdropSource();
    void reset();
    // Null when the previous texture is still current.
    const Image* frame(const Backdrop&, Tick, int cap);
};
} // namespace qf
