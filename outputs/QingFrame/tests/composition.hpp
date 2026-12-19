// CaptureGraph's offline constructor does not open a screen or camera. Use
// artificial frames to validate crop coordinates and camera compositing.
void CaptureGraph::checkComposition() {
    CaptureGraph graph({640,360});
    auto& p=*graph.g;
    p.input={1280,720};p.target.mode=Mode::Area;
    p.target.screen={-1280,400,0,1120};p.target.area={-960,580,-320,940};
    p.screen=p.texture(p.input,bgra,D3D11_BIND_SHADER_RESOURCE);
    check_hresult(p.dev->CreateShaderResourceView(p.screen.get(),nullptr,p.source.put()));
    constexpr UINT outside=0xffff0011,inside=0xff12344b;
    vector<UINT> pixels(1280*720,outside);
    for (int j=180;j<540;j++) std::fill_n(pixels.data()+j*1280+320,640,inside);
    p.dc->UpdateSubresource(p.screen.get(),0,nullptr,pixels.data(),1280*4,0);
    graph.render({});
    Image frame=graph.pixels();
    auto at=[&](int x,int y){
        UINT color{};
        memcpy(&color,frame.bgra.data()+4*(size_t(y)*640+x),4);
        return color;
    };
    for (int y=0;y<360;y++) for(int x=0;x<640;x++)
        if (at(x,y)!=inside) fail(L"An adjacent pixel escaped the selected region");
    InkFeed ink;
    ink.size={640,360};ink.visible=true;ink.drawing=true;
    ink.pixels.assign(640*360,0u);
    for(int y=90;y<110;++y)std::fill_n(ink.pixels.data()+640*y+112,100,0xff3ad051u);
    ink.publish({0,0,640,360});
    graph.render({.25f,.1f,.5f,.35f,.5f,.4f},0,&ink);frame=graph.pixels();
    if(at(132,102)!=0xff3ad051u || at(120,124)!=inside || at(90,180)!=inside)
        fail(L"Screen ink was displaced by crop, zoom or empty pixels");
    // Two UI updates before the next video frame. Neither may be lost.
    ink.pixels[98*640+115]=0xffbfc5c8;
    ink.publish({115,98,116,99});
    ink.pixels[106*640+192]=0xff2dcb74;
    ink.publish({192,106,193,107});
    graph.render({},0,&ink);frame=graph.pixels();
    if(at(115,98)!=0xffbfc5c8 || at(192,106)!=0xff2dcb74 || at(134,101)!=0xff3ad051u)
        fail(L"Dirty regions not merged correctly");
    ink.drawing=false;
    graph.render({.125f,.125f,.5f},0,&ink);frame=graph.pixels();
    if(at(100,110)!=0xff3ad051u || at(100,140)!=inside)fail(L"Screen ink did not follow source zoom");
    ink.drawing=ink.white=true;
    ink.size={320,180};ink.pixels.assign(320*180,0);
    ink.publish({0,0,320,180});
    graph.render({},0,&ink);frame=graph.pixels();
    for(int y=0;y<360;++y)for(int x=0;x<640;++x)
        if(at(x,y)!=0xffffffffu)fail(L"Whiteboard exposed a source pixel");
    ink.white=ink.visible=false;ink.drawing=false;ink.publish({});
    graph.render({},0,&ink);frame=graph.pixels();
    if(at(132,102)!=inside || p.inkView)fail(L"Sketch texture not released");
    p.camSize={192,128};
    p.cam=p.texture(p.camSize,bgra,D3D11_BIND_SHADER_RESOURCE);
    check_hresult(p.dev->CreateShaderResourceView(p.cam.get(),nullptr,p.pip.put()));
    const UINT left=0xff1bcbefu, right=0xffe29123;
    vector<UINT> cam(192*128,right);
    for (int j=0;j<128;j++) std::fill_n(cam.data()+j*192,96,left);
    p.dc->UpdateSubresource(p.cam.get(),0,nullptr,cam.data(),192*4,0);
    p.opt.cameraSize=1;
    for (int corner=0;corner<4;corner++) for (bool mirror:{true,false}) {
        p.opt.corner=corner;p.opt.mirror=mirror;
        graph.render({});
        frame=graph.pixels();
        const int cx=(corner&1)?589:51, cy=(corner&2)?309:51;
        if (at(cx-18,cy)!=(mirror?right:left) || at(cx+18,cy)!=(mirror?left:right) ||
            at(cx+38,cy+38)!=inside || at(310,180)!=inside)
            fail(L"Camera mirror, circle or placement mismatch");
    }
    p.pip=nullptr;
    p.opt.follow=p.opt.ripple=true;
    Director director;
    auto effect=director.evaluate(p.opt,{.44f,.45f,true,true},sec,false);
    effect=director.evaluate(p.opt,{.5f,.5f,true,false},sec+120*ms,false);
    if (effect.span>=.97f || effect.phase<0) fail(L"Pointer zoom and ripple did not start");
    graph.render(effect);
    frame=graph.pixels();
    int changed=0;
    for (int y=0;y<360;y++) for (int x=0;x<640;x++) {
        auto color=at(x,y);
        if(color==outside) fail(L"Zoom crossed the crop boundary");
        if(color!=inside) changed++;
    }
    if (changed<50 || changed>1600) fail(L"Invalid ripple footprint");
    effect=director.evaluate(p.opt,{},5*sec,false);
    if(effect.span!=1 || effect.phase>=0) fail(L"Effects did not return to normal");
    p.opt.backdrop.style=5;p.opt.backdrop.video=50;p.opt.backdrop.x=100;p.opt.backdrop.y=0;p.opt.backdrop.radius=0;
    graph.render({});
    frame=graph.pixels();
    if(at(30,120)!=0xff090c11u || at(510,80)!=inside || at(435,290)!=0xff090c11u)
        fail(L"Captured layer scale or placement differs from the studio");
    auto pos=graph.mapPointer({.5f,.5f,true});
    if(abs(pos.x-.75f)>.0001f || abs(pos.y-.25f)>.0001f)fail(L"Pointer in resized source");
}
