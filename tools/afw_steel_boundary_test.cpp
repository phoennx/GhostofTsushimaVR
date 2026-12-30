#include "../mod/src/afwseed.h"
#include <cstdio>
#include <vector>
using namespace afwref;
using namespace afwseed;
int main() {
    int total=0,bad=0;
    constexpr float nearM=.1f;
    for(int w:{72,96})for(int eye:{-1,1})for(float jitter:{-.31f,.24f})
    for(float z:{.48f,.68f,1.02f})for(int sx:{-1,1})for(int sy:{-1,1})for(bool outer:{false,true}) {
        const int h=w;
        float values[128]{};
        for(int ci:{0,20,40}) {
            auto* m=values+ci;
            m[3]=nearM;
            m[4]=m[9]=m[14]=1.f;
            m[16]=m[19]=-1.f;
            m[17]=m[18]=1.f;
        }
        values[0]=.064f*eye;
        values[60]=values[61]=values[64]=values[65]=values[66]=values[67]=float(w);
        K k{values};
        const f3 hit={0,0,-z};const f2 uv={.5f,.5f};
        f2 live;float tz;
        if(!mapToCam(k,hit,CA_,live,tz))return 2;
        for(int mode=0;mode<20;mode++) {
            auto depth=[](float v,u32 flags){return (asU(nearM/v)&~63u)|flags;};
            std::vector<u32> da(w*h,depth(14.f,0)),db(w*h,depth(14.f,0));
            std::vector<float> ca(3*w*h,.55f),cb(3*w*h,mode==14?.25f:.61f);
            Src a{{w,h,ca.data()},{w,h,da.data()}},b{{w,h,cb.data()},{w,h,db.data()}};
            SrcCam F{&a,CA_,w,h,nearM,true,.6f},H{&b,CB_,w,h,nearM,true,.6f};
            F.jitter={jitter/w,-jitter/h};H.jitter={-jitter/w,jitter/h};
            const int x=H.dx(uv.x),y=H.dy(uv.y),j=F.dy(live.y)*w+F.dx(live.x),i=y*w+x;
            const int r=sy*w;
            da[j]=da[j+sx]=da[j+r]=da[j-r]=da[j+sx+r]=da[j+sx-r]=depth(z,17);
            db[i]=db[i+sx]=db[i+r]=db[i+sx+r]=db[i+sx-r]=db[i-sx+r]=depth(z,17);
            if(outer)db[i-sx]=db[i-r]=depth(z,17);
            if(mode==1)da[j]=depth(z,1);
            if(mode==2)da[j]=depth(z,49);
            if(mode==3)da[j]=depth(z-.009f,17);
            if(mode==4)db[i+sx]=depth(z,49);
            if(mode==5)db[i+sx]=depth(z-.004f,1);
            if(mode==6)da[j-sx]=depth(z-.01f,0);
            if(mode==7)da[j-r]=depth(14.f,0);
            if(mode==8)db[i+sx]=depth(14.f,1);
            if(mode==9)db[i+r]=depth(14.f,1);
            if(mode==10)da[j+sx]=depth(z+.026f,17);
            if(mode==11)da[j+r]=depth(z+.012f,17);
            if(mode==12)db[i+sx]=depth(z+.012f,17);
            if(mode==13)db[i+sx-r]=db[i-sx+r]=depth(14.f,1);
            if(mode==15)db[i-sx-r]=depth(z,49);
            if(mode==16)da[j-r]=depth(z,21);
            if(mode==17)db[i+sx]=depth(z,20);
            if(mode==18)da[j-sx-r]=depth(z,49);
            if(mode==19)da[j+sx-r]=depth(z-.001f,1);
            const bool ok=steelBoundary(k,F,H,x,y,uv,hit,z,outer);
            const bool expected=mode==0 || (outer && (mode==11 || mode==12));
            if(ok!=expected && ++bad<8)std::printf("mode=%d outer=%d z=%.2f ok=%d want=%d\n",
                                                  mode,outer,z,int(ok),int(expected));
            ++total;
        }
    }
    std::printf("Boundary support %d/%d passed\n",total-bad,total);
    return bad?1:0;
}
