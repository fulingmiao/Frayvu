#pragma once
#include <algorithm>
#include <cmath>

// Inspect the rendered BGRA surface, not just the presence of an EXE resource.
// The three bright patches alternate with dark hair in the supplied portrait.
// Coordinates are independent of the renderer so clipping and missing art fail.
namespace winknya::test {
struct PortraitCheck {
    float left{},top{},width{},height{};

    bool matches(const unsigned char* data,int w,int h,float sx,float sy) const {
        if(!width)return false;
        auto green=[&](float u,float v){
            const int x=int((left+width*u)*sx);
            const int y=int((top+height*.5f+width*v)*sy);
            if(x<1 || y<1 || x>=w-1 || y>=h-1)return -1;
            int sum=0;
            for(int j=y-1;j<=y+1;++j)
                for(int i=x-1;i<=x+1;++i)sum+=data[(j*w+i)*4+1];
            return sum/9;
        };
        const int hair=green(.67f,-.20f),side=green(.45f,.04f);
        return hair>=0 && side>=0 && std::max(hair,side)<155 &&
               green(.46f,-.20f)>170 && green(.59f,.04f)>178 &&
               green(.65f,.22f)>178;
    }

    // Check UI colours everywhere outside the artwork. The picture has
    // iridescent highlights and is placed to the right of all controls.
    bool contains(float x,float y) const {
        return x>=left && x<left+width && y>=top && y<top+height;
    }
};
} // namespace winknya::test
