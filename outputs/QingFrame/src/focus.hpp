#pragma once
#include "base.hpp"
namespace qf {
constexpr size_t maxCovers=32, maxShots=16384, maxCues=4'000'000;
constexpr Tick minShot=200*ms;
struct FocusFrame {
    Effects view;
    Pointer halo;
    unsigned count{};
    std::array<std::array<float,4>,maxCovers> areas{};
    bool active() const { return count || halo.inside || view.span<.99999f; }
};
void sampleCursor(Project&,Pointer,Tick,bool manual);
void generateShots(Project&,Tick duration,int percent);
int shotAt(const Project&,Tick at);
void trimProject(const Clip& source,Tick start,Clip& excerpt);
FocusFrame viewAt(const Project&,Tick at);
fs::path focusPath(const fs::path& movie);
bool loadProject(const Clip&,Project&);  // false if there is no companion file
void saveProject(const Clip&,const Project&,bool replace=false);
} // namespace qf
