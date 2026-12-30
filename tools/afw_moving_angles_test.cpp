// A poorly converged fresh haze sample can face a converged arm
// reconstruction in the held eye. Test the geometric gate in isolation.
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
    for(float pitch:{-1.f,-.49f,0.f,.49f,1.f})for(float z:{.115f,.19f,.243f})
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
        data[0]=-dir*.89f*z;data[20]=data[0]+dir*.064f;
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
        f.su={.5f+dir*.445f,.5f};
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
        const int first=F.dx(f.su.x)+w*F.dy(f.su.y);
        const int prior=H.dx(old.su.x)+w*H.dy(old.su.y);
        bool enabled=true,still=false,stale=false,foreground=true;
        auto invoke=[&](){
            bool fold=false,coat=false;
            int wrist=0;
            f2 uv{};float strength=0,turn=0;
            bool accepted=lighting(k,F,H,f,pair,still,false,uv,strength,
                foreground && !stale && old.ok && old.fg && old.err<=.35f &&
                fabsf(old.tz-f.tz)<.0035f*f.tz+.00035f,&turn,&wrist,&coat,true,
                enabled?&old:nullptr,&fold);
            if(fold){
                check(accepted && uv.x==old.su.x && uv.y==old.su.y,true,"held sole coordinate");
                check(!coat && !turn && strength==1,true,"isolated path");
            }
            return accepted && fold;
        };
        auto swapCheck=[&](auto& slot,auto replacement,const char* why,bool expected=false){
            auto saved=slot;slot=replacement;check(invoke(),expected,why);slot=saved;
        };
        check(invoke(),true,"same-depth forearm");
        for(int flags=0;flags<64;flags++) {
            swapCheck(a[first],marked(z,flags),"fresh mark",flags==49);
            swapCheck(b[prior],marked(z,flags),"held mark",flags==48||flags==49);
        }
        // The historical marker at the projection and the marker
        // under the converged solve each have an independent veto.
        swapCheck(old.su.x,old.su.x+3.2f/width,"lateral disagreement");
        swapCheck(old.su.x,old.su.x-2.8f/width,"lateral agreement",true);
        swapCheck(old.su.y,old.su.y+3.2f/h,"vertical disagreement");
        swapCheck(old.su.y,old.su.y-2.8f/h,"vertical agreement",true);
        swapCheck(b[prior],marked(z+.0025f,49),"translated depth discontinuity");
        swapCheck(b[prior],marked(z+.001f,49),"translated depth tolerance",true);
        const float save=old.su.x;
        old.su.x+=2.8f/width;
        const int second=H.dx(old.su.x)+w*H.dy(old.su.y);
        check(second!=prior,true,"distinct samples");
        for(int flags=0;flags<64;flags++) {
            swapCheck(b[prior],marked(z,flags),"projected mark",flags==48||flags==49);
            swapCheck(b[second],marked(z,flags),"confirmed mark",flags==48||flags==49);
        }
        old.su.x=save;
        swapCheck(f.err,1.45f,"fresh converged");
        swapCheck(f.err,1.451f,"fresh above limit",true);
        swapCheck(old.err,.1f,"held residual");
        swapCheck(old.err,.099f,"held below limit",true);
        swapCheck(f.su.x,.981f,"source margin");
        swapCheck(old.su.x,0.f,"held ring margin");
        swapCheck(old.tz,z+.0014f,"other depth");
        swapCheck(old.tz,z+.00068f,"within depth tolerance",true);
        swapCheck(f.su.x,.929f,"central region");
        swapCheck(f.tz,.321f,"depth ceiling");
        swapCheck(old.sz,.11f,"lower depth boundary");
        swapCheck(old.sz,.25f,"upper depth boundary");
        swapCheck(f.ok,false,"fresh unavailable");
        swapCheck(old.ok,false,"held unavailable");
        swapCheck(old.fg,false,"held backdrop");
        swapCheck(f.fg,false,"fresh backdrop");
        swapCheck(F.hero,false,"fresh mask");
        swapCheck(H.hero,false,"held mask");
        swapCheck(data[75],0,"coverage");
        swapCheck(enabled,false,"policy disabled");
        swapCheck(foreground,false,"class");
        swapCheck(still,true,"still");
        swapCheck(stale,true,"stale");
        swapCheck(pair.tip[3],3.f,"gap");
        swapCheck(pair.j[3].f[3],0.f,"sheathed");
        swapCheck(pair.j[1].h[3],1.f,"native");
        swapCheck(pair.j[0].h[3],0.f,"unknown age");
        swapCheck(pair.j[0].h[3],24.f,"permitted age",true);
        swapCheck(pair.j[0].h[3],24.1f,"too old");
        swapCheck(pair.j[hand].f[3],0.f,"missing wrist");
        swapCheck(pair.j[hand+4].f[3],0.f,"missing elbow");
        swapCheck(pair.j[hand+4].q[0],.008f,"elbow rotation");
        swapCheck(pair.j[hand+4].q[0],.00004f,"small angular error",true);
        pair.j[hand].h[0]+=sign*.009f;pair.j[hand+4].h[0]+=sign*.009f;
        check(invoke(),false,"rigid travel over limit");
        pair.j[hand].h[0]-=sign*.009f;pair.j[hand+4].h[0]-=sign*.009f;
        for(int mask=0;mask<4;mask++)swapCheck(g.mask,mask,"grip mask",mask==3);
    }
    std::printf("moving fold %d checks %d failures\n",n,bad);
    return bad!=0;
}
