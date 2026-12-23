#pragma once
#include "settings.hpp"
#include "session.hpp"
#include <d2d1.h>
#include <dwrite.h>
#include <map>
#include <tuple>
#include "portrait.hpp"
namespace live {
enum class Act:int {
    None,Options,Help,Back,Choose,Fixed,Target,X2,X3,X4,Fps,Adaptive,Fast,Fine,
    ToggleHud,Go,Camera,Analysis,Queue,Delay,Key,ToTray,Profiles,Reset,Forget,Report,Gpu,Feedback,Language
};
struct Hit{Act id;D2D1_RECT_F box;wstring name;};
struct Page {
    int section{};
    int left{};
    int refresh=60;
    bool dark{},captureKey{},keyOk{true},specific{},hasProfile{},active{},lastValid{},alert{};
    Options o;
    Result r;
    wstring title,message,adapterName;
    Act hover{},focus{},pressed{};
};
constexpr int panelW=604,panelH=550;
struct Painter {
    com_ptr<ID2D1Factory> factory;
    com_ptr<IDWriteFactory> fonts;
    com_ptr<ID2D1DCRenderTarget> canvas;
    winknya::art::Portrait portrait;
    com_ptr<ID2D1SolidColorBrush> ink;
    // Cache the fixed set of text styles for the panel, never window titles or data.
    using FontKey=std::tuple<int,int,int,int,bool,wstring>;
    std::map<FontKey,com_ptr<IDWriteTextFormat>> styles;
    vector<Hit> controls;
    void init();
    void draw(HDC dc,RECT client,const Page& state);
    Act locate(float x,float y)const;
    const Hit* item(Act act)const;
};
int program(HINSTANCE app,int show);
#ifdef LIVE_TEST
void testAppPanel();
#endif
}
