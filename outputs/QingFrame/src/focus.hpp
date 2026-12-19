#pragma once
#include "base.hpp"
namespace qf {
constexpr size_t maxCovers=32, maxShots=16384, maxCues=4'000'000;
constexpr Tick minShot=200*ms;
struct FocusFrame {
    Effects view;
    Backdrop backdrop;
    Tick time{};
    Pointer halo,tip,click;
    int shape{},tint{};
    std::shared_ptr<const Image> art;
    float hotX{},hotY{};
    Dims artSize() const {return art?Dims{art->w,art->h}:Dims{};}
    float scale{},pulse{-1.f};
    float tipSize(float side) const {return tip.inside?side*.039f*scale:0.f;}
    static constexpr unsigned colors[]{0xffc62d,0x2ddab5,0x6bbbff,0xff7991};
    unsigned count{};
    std::array<std::array<float,4>,maxCovers> areas{};
    bool active() const { return backdrop.style || count || halo.inside || tip.inside || click.inside || view.span<.99999f; }
};
void sampleCursor(Project&,Pointer,Tick,bool manual);
void generateShots(Project&,Tick duration,int percent);
void chooseShots(Project&,Tick duration,int percent,bool marksOnly=false);
CursorStyle importPointer(const fs::path&);
CursorStyle preferredPointer() noexcept;
void saveDefaultPointer(const CursorStyle&);
fs::path pickPointer(HWND);
int shotAt(const Project&,Tick at);
void trimProject(const Clip& source,Tick start,Clip& excerpt);
FocusFrame viewAt(const Project&,Tick at);
fs::path focusPath(const fs::path& movie);
bool loadProject(const Clip&,Project&);  // false if there is no companion file
fs::path saveProject(const Clip&,const Project&,bool replace=false);
} // namespace qf
