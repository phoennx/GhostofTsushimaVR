#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwseed;
int main() {
    int n=0,bad=0;
    auto check=[&](bool actual,bool expected,const char* why) {
        ++n;
        if(actual!=expected && bad++<12)std::printf("FAIL %s got %d expected %d\n",why,actual,expected);
    };
    auto marked=[](float z,unsigned tag){return (asU(.1f/z)&~63u)|tag;};
    for(float yaw:{-2.6f,-1.57f,-.77f,0.f,.77f,1.57f,2.6f})
    for(float pitch:{-.40f,0.f,.49f,1.f})for(float z:{.115f,.19f,.243f})
    for(bool paused:{false,true})for(float side:{.05f,.25f,.445f})
    for(int width:{120,2274,2696,3456})for(int div:{1,2})for(int hand:{0,1})for(int sign:{-1,1}) {
        const int w=width/div,h=48;

        float data[88]{};
        for(int i=0;i<3;i++) {
            data[20*i+3]=.1f;
            data[20*i+16]=data[20*i+19]=-1.f;
            data[20*i+17]=data[20*i+18]=1.f;
            data[20*i+4]=data[20*i+9]=data[20*i+14]=1;
        }
        data[60]=width;data[61]=h;data[75]=1;data[78]=2;
        // A 64 mm stereo pair and a selected arm near either eye's peripheral column.
        const float dir=hand?-1.f:1.f;
        data[0]=-dir*2*side*z;data[40]=data[20]=data[0]+dir*.064f;
        K k{data};
        std::vector<u32> a(w*h,marked(z,49)),b(w*h,marked(z,49));
        Src A{{},{w,h,a.data()}},B{{},{w,h,b.data()}};
        GripT g{};g.mask=3;
        SrcCam F{&A,CA_,w,h,.1f,true,.60f},H{&B,CB_,w,h,.1f,true,.60f};
        H.g=&g;
        F.jitter={-.22f/w,.18f/h};
        H.jitter={.26f/w,-.16f/h};
        afw_surface::Pair pair{};pair.tip[3]=1;
        pair.j[0].h[3]=13.90f;
        for(int i:{0,1,3,4,5}) {
            auto& j=pair.j[i];
            j.f[3]=j.q[3]=1;
            j.f[0]=i==3?.26f:(i%2==hand?.040f:-.46f);
            j.h[0]=j.f[0]+sign*.002f;
            j.h[1]=j.f[1]=i>=4?.06f:-.18f;
            j.h[2]=j.f[2]=-z;
        }
        pair.tip[0]=.26f;pair.tip[2]=-1.f;
        Cand f{},old{};
        old.fg=f.fg=old.ok=f.ok=old.have=f.have=true;
        old.tz=f.tz=old.sz=f.sz=z;
        f.err=1.653f;old.err=.019f;
        f.su={.5f+dir*side,.5f};
        f.err=paused?.04f:1.8f;
        f2 target={.5f-data[40]/(2.f*z),.5f};
        old.su={.5f+(sign*.002f-data[20])/(2.f*z),.5f};
        // Rotate both cameras and the tracked points about their
        // common origin. Image coordinates and controller-local
        // displacement remain fixed across facing angles.
        const float cy=cosf(yaw),sy=sinf(yaw),cp=cosf(pitch),sp=sinf(pitch);
        auto frame=[&](float* v) {
            const float x=v[0],y=v[1],z=v[2];
            v[0]=cy*x+sy*sp*y+sy*cp*z;
            v[1]=cp*y-sp*z;
            v[2]=-sy*x+cy*sp*y+cy*cp*z;
        };
        for(int i=0;i<3;i++){
            float* r=data+20*i;
            frame(r);
            for(int a=0;a<3;a++){
                float col[3]={r[4+a],r[8+a],r[12+a]};
                frame(col);
                for(int b=0;b<3;b++)r[4+a+4*b]=col[b];
            }
        }
        for(auto& j:pair.j){frame(j.f);frame(j.h);}
        frame(pair.tip);
        int first=F.dx(f.su.x)+w*F.dy(f.su.y);
        a[first]=marked(z,paused?33:49);
        bool enabled=true,still=false,allow=true;
        f2 uv{};
        auto probe=[&](){
            int handIndex=0;
            bool coat=false;
            float strength=0,turn=0;
            bool ok=lighting(k,F,H,f,pair,still,false,uv,strength,false,&turn,&handIndex,
                &coat,allow,nullptr,nullptr,enabled,target);
            return ok && turn==-2 && !coat && strength==1;
        };
        check(probe(),true,"tracked arm");
        check(fabsf(uv.x-old.su.x)<1.e-5f && fabsf(uv.y-old.su.y)<1.e-5f,true,"projected color");
        const int prior=H.dx(uv.x)+w*H.dy(uv.y);
        auto swapCheck=[&](auto& item,auto value,const char* why,bool expected=false){
            auto was=item;
            item=value;
            check(probe(),expected,why);
            item=was;
        };
        for(unsigned tag=0;tag<64;tag++) {
            swapCheck(a[first],marked(z,tag),"fresh marker",tag==(paused?33:49));
            for(int o:{0,-1,1,-w,w})
                swapCheck(b[prior+o],marked(z,tag),"held marker",tag==33||tag==49);
        }
        swapCheck(f.ok,false,"fresh invalid");
        swapCheck(f.fg,false,"fresh background");
        swapCheck(f.sz,.11f,"too close");
        swapCheck(f.sz,.25f,"too far");
        for(float v:{.01f,.10f,.11f,1.4f,1.45f,1.46f,2.2f,2.21f})
            swapCheck(f.err,v,"reprojection interval",paused?v<=.10f:(v>1.45f && v<=2.2f));
        swapCheck(enabled,false,"policy");
        swapCheck(F.hero,false,"fresh hero");
        swapCheck(H.hero,false,"held hero");
        swapCheck(still,true,"still hand");
        swapCheck(allow,false,"stale or background");
        swapCheck(data[75],0,"coverage");
        swapCheck(data[50],.43f,"tilted down");
        swapCheck(pair.tip[3],2.f,"not adjacent");
        swapCheck(pair.j[3].f[3],0.f,"sheathed");
        swapCheck(pair.j[1].h[3],1.f,"fixed");
        swapCheck(pair.j[0].h[3],0.f,"age unknown");
        swapCheck(pair.j[0].h[3],24.f,"age maximum",true);
        swapCheck(pair.j[0].h[3],24.01f,"age expired");
        swapCheck(pair.j[hand].f[3],0.f,"wrist absent");
        swapCheck(pair.j[hand+4].f[3],0.f,"elbow absent");
        swapCheck(pair.j[hand+4].q[0],.008f,"rapid rotation");
        swapCheck(pair.j[hand+4].h[0],pair.j[hand+4].h[0]+.01f,"fast motion");
        for(int id=0;id<4;id++)swapCheck(g.mask,id,"two hand mask",id==3);
        for(int signZ:{-1,1}) {
            swapCheck(b[prior],marked(z+signZ*.0025f,49),"center mismatch");
            swapCheck(b[prior],marked(z+signZ*.001f,49),"center aligned",true);
            for(int o:{-1,1,-w,w})
                swapCheck(b[prior+o],marked(z+signZ*.006f,49),"edge mismatch");
        }
    }
    std::printf("arm highlights %d checks %d failures\n",n,bad);
    return bad!=0;
}
