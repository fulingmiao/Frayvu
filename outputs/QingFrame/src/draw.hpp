#pragma once
#include "base.hpp"
#include <d2d1.h>
#include <dwrite.h>
#include <map>
namespace qf {
struct FocusFrame;
// Literal colours remain unchanged in both themes (video, pointer art and masks).
struct Color {
    uint32_t light,dark;
    constexpr Color(uint32_t fixed):light(fixed),dark(fixed){}
    constexpr Color(uint32_t day,uint32_t night):light(day),dark(night){}
};
using Pt = D2D1_POINT_2F;
struct Box {
    float x{},y{},w{},h{};
    float right() const {return x+w;}
    float bottom() const {return y+h;}
    float cx() const {return x+w*.5f;}
    float cy() const {return y+h*.5f;}
    bool contains(Pt p) const {return p.x>=x&&p.x<right()&&p.y>=y&&p.y<bottom();}
    D2D1_RECT_F rect() const {return {x,y,right(),bottom()};}
    Box inset(float d) const {return {x+d,y+d,w-d-d,h-d-d};}
    Box offset(float dx,float dy) const {return {x+dx,y+dy,w,h};}
};
namespace ink {
// Ink stays black on light paper. Blue is reserved for controls, selection
// and focus. Red means recording or an irreversible action.
constexpr Color bg{0xf6f8fc,0x141b27}, paper{0xffffff,0x1d2736}, raised{0xffffff,0x303f53},
    title{0x000000,0xffffff}, text{0x000000,0xf6f9ff}, muted{0x465568,0xbac9dc},
    faint{0x7d8da3,0x9caec5}, border{0xe0e8f3,0x344358}, line{0xe8eef6,0x2e3c4f},
    accent{0x155dbe,0x91c4ff}, active{0x2073ea,0x78b4ff}, primary{0x1768d6,0x89beff},
    primaryHot{0x0f58c3,0xb0d4ff}, onPrimary{0xffffff,0x0a2244}, hint{0xe9f3ff,0x223e60},
    selection{0xc4dfff,0x32659b}, hover{0xe3efff,0x2b4669}, hoverSoft{0xf0f6ff,0x273951},
    inset{0xf1f5fb,0x182130}, track{0xe6edf6,0x3e5069}, red{0xd7314d,0xff8997},
    alert{0xffebef,0x4c2737}, warn{0x95430d,0xffbc7d}, peach{0xffefe1,0x493127},
    dark{0x121f36,0xf5f9ff}, shadow{0x102f60,0x030b1a};
}
enum class Mark { Logo, Library, Settings, Minus, Close, Back, Folder, Next, Drop, Display, Window, Region,
    Speaker, SpeakerOff, Microphone, MicOff, Camera, CameraOff, Timer, Quality, Cursor, Screenshot, Record,
    Play, Pause, Stop, Check, Plus, Refresh, Copy, Edit, Pin, Hide, Grip, Keyboard, Bell, Clock, Search,
    Arrow, Video, Image, Crop, Link, Send, Info, Color, Focus, Audio, More, Volume, Escape, Up, Down, Theme, Sun, Moon, Expand, Restore, Undo, Redo, Layers, Save, Eye, Build, ZoomOut,
    Pen, Marker, Erase, RectTool, OvalTool, Board, Trash };
enum class Align { Left, Center, Right };
class Canvas {
    com_ptr<ID2D1Factory> factory;
    com_ptr<IDWriteFactory> write;
    com_ptr<ID2D1DCRenderTarget> dc;
    com_ptr<ID2D1SolidColorBrush> solid;
    com_ptr<ID2D1StrokeStyle> round;
    std::map<int,com_ptr<IDWriteTextFormat>> fonts;
    com_ptr<IDWriteTextLayout> layout(const wstring&,float,float,float,int,Align,bool);
    ID2D1SolidColorBrush* brush(Color,float=1);
    void create();
    D2D1_COLOR_F color(Color c,float a=1.f) const {return D2D1::ColorF(dark?c.dark:c.light,a);}
    Pt origin{};
public:
    Canvas();
    bool dark{};
    void translate(float x=0,float y=0);
    Box absolute(Box b) const {return b.offset(origin.x,origin.y);}
    void begin(HDC,int,int,float);
    void end();
    void box(Box,float rad,Color,float alpha=1);
    void stroke(Box,float rad,Color,float thick=1,float alpha=1);
    void gradient(Box,float rad,Color a,Color b,bool vertical=false);
    void line(Pt a,Pt b,Color,float thick=1,float alpha=1);
    void dot(float x,float y,float radius,Color,float alpha=1);
    void ring(float x,float y,float radius,Color,float thick=1,float alpha=1);
    void arc(float x,float y,float radius,float progress,Color,float thickness);
    void poly(std::initializer_list<Pt>,Color,bool filled,float thick=1,float alpha=1);
    void text(const wstring&,Box,float,Color,int weight=400,Align align=Align::Left,bool wrap=false);
    float measure(const wstring&,float,int weight=400);
    void symbol(Mark,float x,float y,float size,Color);
    void landscape(Box,float radius=-1);
    void cursorArt(Box,const FocusFrame&);
    void alphaImage(const Image&,Box);
    void image(const Image&,Box,float radius=0,bool cover=false,Effects crop={});
    void toggle(Box,bool on,bool hover=false,float position=-1);
    void card(Box,float rad=14,Color bg=ink::paper);
    void clip(Box);
    void unclip();
};
} // namespace qf
