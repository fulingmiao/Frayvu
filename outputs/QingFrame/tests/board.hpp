// All inputs are generated. Tests address only this process's windows.
void checkInkRaster() {
    using namespace qf::paint;
    Raster raster;
    Sheet screen,board;
    constexpr int w=640,h=360;
    vector<uint32_t> pixels(w*h);
    raster.attach(pixels.data(),{w,h},false);
    raster.repaint(screen);
    expect(pixels.front()==hitPixel && pixels.back()==hitPixel,L"hit-test alpha");
    auto draw=[&](Sheet& sheet,Nib nib,uint32_t c,float width,std::initializer_list<POINT> path,bool shift=false) {
        Stroke s{nib,c,width/h};
        for(auto p:path)raster.add(s,p.x,p.y,shift);
        raster.commit(sheet,std::move(s));
    };
    draw(screen,Nib::Marker,swatches[2],22,{{50,50},{250,50},{80,50},{180,50}});
    auto gold=pixels[50*w+99];
    expect((gold>>24)==105 && pixels[50*w+220]==gold,L"uniform highlighter without self-darkening");
    draw(screen,Nib::Marker,swatches[2],22,{{80,50},{125,50}});
    expect((pixels[50*w+99]>>24)>150,L"two independent marker strokes");
    draw(screen,Nib::Eraser,0,30,{{50,50},{250,50}});
    expect(pixels[50*w+99]==hitPixel,L"erase to transparent screen");
    draw(screen,Nib::Box,swatches[3],6,{{200,80},{520,220},{310,165}},true);
    expect(pixels[135*w+310]==(0xff000000u|swatches[3]) && pixels[188*w+260]!=(hitPixel) &&
        pixels[126*w+520]==hitPixel,L"constrained box and old draft removed");
    draw(screen,Nib::Pen,swatches[0],5,{{0,0},{639,359},{-170,580},{639,0},{0,0}});
    auto finished=pixels;
    raster.repaint(screen);
    expect(finished==pixels,L"screen replay exact");
    raster.attach(pixels.data(),{w,h},true);raster.repaint(board);
    expect(std::all_of(pixels.begin(),pixels.end(),[](auto p){return p==0xffffffffu;}),L"opaque clean board");
    draw(board,Nib::Oval,swatches[4],8,{{80,80},{250,240}},true);
    draw(board,Nib::Arrow,swatches[0],8,{{380,290},{565,245}},true);
    expect(pixels[165*w+80]==(0xff000000u|swatches[4]) && pixels[290*w+486]==(0xff000000u|swatches[0]),L"circle and snapped arrow");
    draw(board,Nib::Eraser,0,20,{{80,165}});
    expect(pixels[165*w+80]==0xffffffffu,L"erase to opaque board");
    const auto marked=pixels;
    raster.commit(board,{Nib::Clear});
    expect(!board.hasInk() && pixels[290*w+486]==0xffffffffu,L"board clear");
    --board.head;raster.repaint(board);
    expect(board.hasInk() && marked==pixels,L"undo clear");
    ++board.head;raster.repaint(board);
    expect(!board.hasInk(),L"redo clear");
    --board.head;
    draw(board,Nib::Pen,swatches[5],8,{{530,150}});
    expect(board.strokes.size()==board.head && board.hasInk(),L"branch after undo drops redo");
    raster.attach(pixels.data(),{w,h},false);raster.repaint(screen);
    expect(pixels==finished,L"independent page histories");
    raster.attach(pixels.data(),{w/2,h/2},true);raster.repaint(board);
    expect(pixels[75*w/2+265]==(0xff000000u|swatches[5]),L"relative coordinates survive resize");
    for(int i=0;i<800;++i)draw(board,Nib::Pen,swatches[5],6,{{i%270,20}});
    expect(!board.base.empty() && board.head<=768 && pixels[75*w/2+265]==(0xff000000u|swatches[5]),L"bounded undo preserves frozen drawing");
    logLine(L"Screen, board, transparent eraser, single-stroke opacity, snapping, undo/redo, resize and history limits passed");
}
