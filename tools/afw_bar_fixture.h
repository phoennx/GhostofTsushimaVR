// Common AFW row oracle for the software resolver and production GPU pass.
// A plane contains a horizontal ramp and one of two eye-identifying colors.
// Force a projected row into a source bar. The visible fallback must keep
// the target ray's angular column, including the nonoverlapping outside edge.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace afw_bar_test {
constexpr int w=128,h=64;
struct Plane {
    float k[128]{};
    std::vector<float> color[2];
    std::vector<uint32_t> depth[2];
    int side, sign, scale, oldRows, rows;
    Plane(int eye,int top,int div,int held,int fresh=6)
        :side(eye),sign(top),scale(div),oldRows(held),rows(fresh) {
        const int dw=w/div,dh=h/div;
        for(int i=0;i<3;i++) {
            auto p=k+20*i;
            p[3]=.0625f;
            p[4]=p[9]=p[14]=1;
            // Centers offset by ±1/8 tangent, with equal focal lengths.
            p[16]=-1+(i?-1.f:1.f)*eye*.125f;
            p[17]= 1+(i?-1.f:1.f)*eye*.125f;
            p[18]=1;p[19]=-1;
        }
        k[1]=-sign*4.f*2.f*8.f/dh;
        k[47]=float(fresh);k[51]=float(held);
        k[60]=w;k[61]=h;
        for(int i=62;i<68;i++)k[i]=float(i&1?dh:dw);
        k[68]=.03f;k[70]=1;k[71]=128;k[75]=1;k[78]=1;
        k[83]=1;k[84]=.53f;k[95]=1;k[99]=.5f;
        for(int b=0;b<2;b++) {
            color[b].resize(3*w*h);depth[b].resize(dw*dh);
            const float inv=1.f/128;
            uint32_t bits=0;
            std::memcpy(&bits,&inv,sizeof bits);
            // Reversed Z=1 at the matte, real plane depth on the guard row.
            std::fill(depth[b].begin(),depth[b].end(),bits);
            for(int y=0;y<dh;y++)
                if(std::min(y,dh-1-y)<(b?held:fresh))
                    std::fill_n(&depth[b][y*dw],dw,0x3f800000u);
            for(int y=0;y<h;y++)for(int x=0;x<w;x++) {
                if(std::min(y,h-1-y)<(b?held:fresh)*div)continue;
                auto *p=&color[b][3*(x+y*w)];
                p[0]=(x+.5f)/w;
                p[1]=b?.875f:.125f;p[2]=.25f;
            }
        }
    }
    template<class RGB,class Z>
    int verify(RGB pixel,Z z,int& cases) const {
        int errors=0;
        for(int x=0;x<w;x++)for(int y=0;y<(rows+5)*scale;y++) {
            const int row=sign==1?y:h-y-1;
            const int i=row*w+x;
            const bool bar=y<rows*scale;
            // The first visible depth row has no valid reconstructed
            // depth. The next four project into the fresh matte.
            const int sx=x-side*(w/8);
            const bool own=y>=(rows+1)*scale && oldRows<=rows && (sx<0 || sx>=w);
            float ramp=(std::clamp(own?x:sx,0,w-1)+.5f)/w;
            float red=bar?0:ramp, green=bar?0:own?.875f:.125f;
            auto err=[](float val,float ref){return !(std::fabs(val-ref)<.002f);};
            ++cases;
            if(err(pixel(i,0),red)||err(pixel(i,1),green)||err(pixel(i,2),bar?0:.25f)
                 ||err(z(i),y<(rows+1)*scale?0.f:1.f/128)) {
                if(errors++==0)std::printf("bar mismatch eye %d ydir %d scale %d held %d x %d y %d, expected %.4f %.3f, have %.4f %.3f z %.5f\n",
                      side,sign,scale,oldRows,x,row,red,green,pixel(i,0),pixel(i,1),z(i));
            }
        }
        return errors;
    }
};
template<class Run> int check(Run test) {
    int errors=0,cases=0;
    for(int side:{-1,0,1})for(int direction:{-1,1})for(int scale:{1,2})for(int held:{0,6,12})
        errors+=test(Plane(side,direction,scale,held),cases);
    std::printf("AFW cinematic grid %d of %d samples passed\n",cases-errors,cases);
    return errors!=0 || !cases;
}
}
