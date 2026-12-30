// A moving surface can veto its own outlier. It must never borrow a
// previous color, cross another depth, or change a stable detail edge.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwseed;
using namespace afwref;
int main() {
    int total=0,errors=0;
    constexpr float nearM=.08f,limit=3.5f,amount=.1875f;
    auto bits=[](float depth,u32 mark){return (asU(nearM/depth)&~63u)|mark;};
    for(int W:{960,1536,2696,4224})for(int scale:{6,4,3})for(int side:{1,-1}) {
        constexpr int H=24;
        const int x=W/2,y=H/2,dw=W*scale/6,dh=H*scale/6;
        std::vector<u32> da(dw*dh),db(dw*dh);
        std::vector<float> ca(W*H*3,.5f),cb=ca;
        Src fresh{{W,H,ca.data()},{dw,dh,da.data()}},past{{W,H,cb.data()},{dw,dh,db.data()}};
        SrcCam A{&fresh,CA_,dw,dh,nearM,true,.6f},B{&past,CB_,dw,dh,nearM,true,.6f};
        A.jitter={side*.23f/dw,.17f/dh};B.jitter={-side*.29f/dw,-.13f/dh};
        float data[88]{};
        data[60]=W;data[61]=H;data[62]=1.f/W;data[63]=1.f/H;
        data[64]=data[66]=dw;data[65]=data[67]=dh;
        data[70]=data[75]=data[78]=1;
        const K k{data};const f2 center{(x+.5f)/W,(y+.5f)/H};
        const int ac=A.dx(center.x)+dw*A.dy(center.y),bc=B.dx(center.x)+dw*B.dy(center.y);
        for(float z:{1.16f,1.95f,2.4f,3.99f}) {
            const u32 surface=bits(z,17);
            std::fill(da.begin(),da.end(),surface);std::fill(db.begin(),db.end(),surface);
            for(int offset:{-1,1,-dw,dw})for(int sign:{1,-1})for(int test=0;test<24;++test) {
                Cand f{},h{};f.initialTile=h.initialTile=f.ok=h.ok=true;
                f.err=h.err=0;f.sz=h.sz=f.tz=h.tz=z;f.su=h.su=center;
                const float peak=.5f+sign*(test==2?8.f:80.f)/255.f;
                const float prior=test==1?peak-sign*8.f/255.f:test==3?peak:test==4?peak+sign*.05f:.5f;
                for(int i=0;i<3;i++) {
                    ca[3*(x+y*W)+i]=peak;
                    // The held reference is uniform across the sample footprint.
                    for(int dx:{-1,0,1})for(int dy:{-1,0,1})
                        cb[3*(x+dx+(y+dy)*W)+i]=prior;
                }
                if(test==5)da[ac]=bits(z,1);
                if(test==6)db[bc]=bits(z,33);
                if(test==7)da[ac+offset]=bits(z,16);
                if(test==8)da[ac+offset]=bits(.98f*z,17);
                if(test==9)db[bc+offset]=bits(.80f*z,17);
                if(test==10)db[bc+offset]=bits(z,49);
                if(test==11)f.initialTile=false;
                if(test==12)h.initialTile=false;
                if(test==13)h.tz=z*1.02f+.005f;
                if(test==14)f.tz=1.15f;
                if(test==15)f.tz=4.f;
                if(test==16)f.err=.201f;
                if(test==17)h.err=.401f;
                if(test==18)f.fg=true;
                if(test==19)h.fg=true;
                if(test==20)f.ok=false;
                if(test==21)h.ok=false;
                if(test==22)db[bc]=bits(z,18);
                if(test==23)da[ac+offset]=bits(z,33);
                f3 color{peak,peak,peak};
                bool applied=actorLuma(k,A,B,f,h,color);
                float goal=peak-sign*(test==0?limit:test<=2?8.f*amount:0.f)/255.f;
                bool pass=(applied==(test<=2)) && fabsf(color.x-goal)<.0001f &&
                          fabsf(color.y-goal)<.0001f && fabsf(color.z-goal)<.0001f;
                ++total;
                if(!pass && ++errors<10)
                    printf("case%d W%d d%d z%.3f expected %.6f got %.6f applied%d\n",test,W,dw,z,goal,color.x,applied);
                da[ac]=db[bc]=da[ac+offset]=db[bc+offset]=surface;
            }
        }
    }
    printf("AFW moving-material controls %d/%d passed\n",total-errors,total);
    return errors!=0;
}
