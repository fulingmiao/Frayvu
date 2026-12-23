#pragma once
#include "language.hpp"
#include <dwrite.h>
#include <algorithm>
#include <cmath>

namespace winknya::i18n {
// Keep the normal type scale whenever possible. Shrink short translated labels
// only to a readable floor. Long file names still get DirectWrite's ellipsis.
inline void fit(IDWriteTextLayout* layout,const std::wstring& text,float size,bool wrap){
    const float minimum=std::max(11.5f,size*.8f);
    if(text.empty() || size<=minimum || text.size()>512)return;
    auto clipped=[&]{
        DWRITE_LINE_METRICS lines[16]{};
        UINT32 n{};
        if(FAILED(layout->GetLineMetrics(lines,UINT32(std::size(lines)),&n)))return true;
        float h=0;
        for(UINT32 i=0;i<n;++i){
            if(lines[i].isTrimmed)return true;
            h+=lines[i].height;
        }
        return wrap && h>layout->GetMaxHeight()+.5f;
    };
    if(!clipped())return;
    DWRITE_TEXT_RANGE range{0,UINT32(text.size())};
    if(wrap){
        while(size>minimum){
            size=std::max(minimum,size-.5f);
            layout->SetFontSize(size,range);
            if(!clipped())break;
        }
    }else{
        const float width=layout->GetMaxWidth();
        DWRITE_TEXT_METRICS natural{};
        layout->SetMaxWidth(16384);
        auto result=layout->GetMetrics(&natural);
        layout->SetMaxWidth(width);
        if(SUCCEEDED(result) && natural.width>width)
            layout->SetFontSize(std::max(minimum,size*(width-1)/natural.width),range);
    }
}
}
