// The old projected blade can straddle an armor corner even when
// its four axial guide taps all land on steel. Check both eye orders,
// non-native guide sizes and a control on the same opaque surface.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwref;
using namespace afwseed;
int main() {
    constexpr int W=120,H=72,x=W/2,y=H/2;
    int failures=0,count=0;
    for(int scale:{6,4,3}) for(int side:{1,-1}) for(int q:{0,1,2,3}) for(int layer:{0,1,2,3,4,5,6,7}) {
        const int dw=W*scale/6,dh=H*scale/6;
        float k[88]{};
        const int sx=(q&1)?-1:1,sy=(q&2)?-1:1;
        constexpr float nearM=.08f,z=.50f;
        for(int c=0;c<3;c++) {
            float* r=k+c*20;r[3]=nearM;r[4]=r[9]=r[14]=1;
            r[0]=c==0?.064f*side:0.f;
            r[16]=-1;r[17]=1;r[18]=float(H)/W;r[19]=-r[18];
        }
        k[60]=W;k[61]=H;k[62]=1.f/W;k[63]=1.f/H;
        k[64]=k[66]=dw;k[65]=k[67]=dh;
        k[11]=side*.28f/dw;k[15]=-.14f/dh;
        const float jitter=scale==6?0.f:scale==4?.08f:.28f;
        k[31]=(sx<0?-.025f:jitter)/dw;
        k[35]=(sy<0?-.025f:jitter)/dh;
        k[68]=.03f;k[70]=1;k[71]=128;k[75]=1;k[78]=1;k[83]=1;k[84]=.53f;
        const int ax=int(floorf((x+.5f+sx)*dw/W+k[31]*dw));
        const int ay=int(floorf((y+.5f+sy)*dh/H+k[35]*dh));
        auto bits=[](float d,u32 b){return (asU(nearM/d)&~63u)|b;};
        std::vector<u32> da(dw*dh,bits(z,16)),db=da;
        // A coverage marker on either center, or far scenery, retains
        // the original antialiasing. Both near sheets must be isolated.
        if(layer==5)std::fill(da.begin(),da.end(),bits(z,17));
        if(layer==6)std::fill(db.begin(),db.end(),bits(z,17));
        db[ay*dw+ax]=layer==1?bits(z,48):layer==2?bits(.35f,16):layer==3?bits(.68f,16):
            layer==4?bits(4.f,0):layer>=5?bits(.35f,16):bits(z,16);
        std::vector<float> a(W*H*3),b(W*H*3);
        for(int i=0;i<W*H;i++) {
            a[3*i]=1;
            const bool corner=(i%W)==x+sx && i/W==y+sy;
            b[3*i+(corner?2:1)]=1;
        }
        Src A{{W,H,a.data()},{dw,dh,da.data()}},B{{W,H,b.data()},{dw,dh,db.data()}};
        GripT grips{};grips.mask=3;grips.q[0][3]=grips.q[1][3]=1;grips.reach=1.2f;
        afw_surface::Pair p{};p.tip[3]=1;p.j[0].h[3]=11.11f;
        auto& j=p.j[3];j.f[3]=j.q[3]=1;j.f[2]=j.h[2]=p.tip[2]=-z;
        const float shift=.375f/W;
        j.f[0]=-.25f;j.h[0]=-.25f+sx*shift;j.h[1]=-sy*shift;p.tip[0]=.25f;
        SCfg cfg;cfg.grid=3;cfg.worldColorFootprint=true;cfg.heldMoveBit=true;cfg.ownership=8;
        if(layer==7)cfg.disabled|=afw_live::WorldColorFootprint;
        cfg.material=&p;cfg.surfaceAgeMs=p.j[0].h[3];cfg.early=.5f;g_trComp=1;
        Out out;SStats stats;PixelProbe probe{x,y,1,1,1};
        warpS(k,A,B,true,true,cfg,out,stats,nullptr,0,&grips,&probe);
        const int i=y*W+x;const float* c=&out.c[3*i];
        const float blue=layer>=1 && layer<=3?0.f:.875f*.375f*.375f;
        bool good=fabsf(c[0]-.125f)<.003f && fabsf(c[1]-(.875f-blue))<.003f && fabsf(c[2]-blue)<.003f &&
                  fabsf(out.d[i]-nearM/z)<.00001f;
        count++;
        if(!good && failures++<7)printf("scale%d side%d q%d layer%d %.4f %.4f %.4f z%.6f rule%d uv %.5f %.5f\n",
           scale,side,q,layer,c[0],c[1],c[2],out.d[i],probe.samples[0].rule,probe.samples[0].fresh.su.x,probe.samples[0].fresh.su.y);
    }
    printf("AFW blade lighting footprint %d/%d scenes passed\n",count-failures,count);
    return failures!=0;
}
