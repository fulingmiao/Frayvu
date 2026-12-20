#pragma once
#include "base.hpp"

namespace qf {
struct App;
enum class Nib { Pen, Marker, Arrow, Box, Oval, Eraser, Clear };
inline constexpr uint32_t swatches[]{0xe6384e,0xf57c19,0xffcc0f,0x00996d,0x1976e5,0x8950d8,0x1e293b,0xffffff};

struct Sketch {
    struct Surface;
    std::unique_ptr<Surface> surface;
    bool editing{}, white{}, folded{}, modified{};
    bool open() const {return editing && !folded;}
    Nib tool=Nib::Pen;
    int tone=0, weight=1, markerTone=2;
    int color() const { return tool==Nib::Marker?markerTone:tone; }
    void setColor(int n) { (tool==Nib::Marker?markerTone:tone)=n; }
    Sketch();
    ~Sketch();
    void begin(App& owner,bool board);
    void leave();
    void sync();
    void reset();
    bool canUndo() const;
    bool canRedo() const;
    bool hasInk() const;
    void undo(bool redo=false);
    void clear();
    Image snapshot();
    int page{};
    void displayPage(int index,Image picture);
    int otherChanges() const;
    HWND window() const;
};
} // namespace qf
