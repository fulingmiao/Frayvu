#pragma once
#include "base.hpp"

namespace qf {
// A page is a reference to a document, not a full-screen bitmap. Only the
// displayed page and the incoming one need to be rasterized at the same time.
struct BoardBook {
    int count{};
    wstring name;
    bool simplified{};
    virtual Image render(int index,Dims size) const=0;
    virtual ~BoardBook()=default;
};
struct BoardPage {
    std::shared_ptr<const BoardBook> source;
    int index{};
    Image render(Dims size) const {return source?source->render(index,size):Image{};}
};
struct BoardLoad {
    vector<BoardPage> pages;
    Image picture;
    int turn{-1};
    wstring error;
    std::atomic<bool> done{};
    std::stop_source cancel;
};
bool handoutFormat(const fs::path&);
vector<fs::path> pickHandouts(HWND);
vector<BoardPage> readHandouts(const vector<fs::path>&,Dims,std::stop_token);
std::shared_ptr<BoardBook> simpleOffice(const fs::path&,std::stop_token);
std::shared_ptr<BoardBook> officeHandout(const fs::path&,Dims,std::stop_token);
std::shared_ptr<BoardBook> pdfHandout(const fs::path&,bool ephemeral=false);
Image paperPicture(IStream*,Dims);
Dims contained(double width,double height,Dims);
// Proportional fit with opaque white margins for the board compositor.
vector<uint32_t> mountPage(const Image&,Dims);
}
