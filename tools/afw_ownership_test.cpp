// Resolve 3 CPU ownership controls. Red is fresh, green is the held eye.
// Two marked surfaces deliberately align on a destination ray. Their
// measured depths come from the straight-down armor capture.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwref;
int main(){
    constexpr int W=96,H=80;
    std::vector<float> ca(W*H*3),cb(W*H*3);
    std::vector<u32> da(W*H),db(W*H);
    for(int i=0;i<W*H;++i){ca[3*i]=1;cb[3*i+1]=1;}
    Src a{{W,H,ca.data()},{W,H,da.data()}},b{{W,H,cb.data()},{W,H,db.data()}};
    afwseed::SCfg c;c.grid=3;c.disabled=afw_live::Policy{}.disabled;c.heldMoveBit=true;
    afwseed::GripT g;g.mask=3;g.reach=1.2f;g.q[0][3]=g.q[1][3]=1;
    auto fill=[](auto& d,float z,u32 flags){std::fill(d.begin(),d.end(),(asU(.08f/z)&~63u)|flags);};
    float k[88]{};for(int i=60;i<68;i++)k[i]=(i&1)?H:W;
    k[70]=k[75]=k[78]=1;
    auto pose=[&](bool down){
        for(int i=0;i<3;i++) {
            float* p=k+i*20;
            p[3]=.08f;p[4]=1;p[9]=p[14]=down?0:1;p[10]=down?1:0;p[13]=down?-1:0;
            p[16]=-1;p[17]=1;p[18]=1;p[19]=-1;
        }
    };
    int failures=0;
    auto check=[&](const char* label,bool held,float depth){
        Out out;afwseed::SStats st;
        afwseed::warpS(k,a,b,true,true,c,out,st,nullptr,0,&g);
        int i=(H/2)*W+W/2;float z=out.d[i]>0?.08f/out.d[i]:1e7f;
        bool ok=out.c[i*3+(held?1:0)]>.99f && fabsf(z-depth)<.0001f;
        printf("%s held %d depth %.5f %s\n",label,held,z,ok?"ok":"FAIL");failures+=!ok;
    };
    pose(true);
    g.a[0][0]=g.b[0][0]=-.4f;g.a[1][0]=g.b[1][0]=.4f;
    g.a[1][1]=g.b[1][1]=g.a[0][1]=g.b[0][1]=-.45f;
    fill(da,.1185f,32);fill(db,.14245f,32);
    c.handsStill=true;check("old capture without ownership",false,.1185f);
    c.ownership=4;check("two marked chest intersections",true,.14245f);
    k[78]=0;check("no motion marker",false,.1185f);k[78]=1;
    fill(db,.14245f,39);check("covered surface",false,.1185f);
    fill(db,.14245f,48);check("independent movement",false,.1185f);
    fill(db,.14245f,32);c.handsStill=false;
    g.b[1][0]+=.02f;check("chest below a moving grip",true,.14245f);
    g.b[1][0]=0;g.b[1][1]=-.13f;check("nearby grip",false,.1185f);
    pose(false);
    for(int h=0;h<2;++h) {
        g.a[h][1]=g.b[h][1]=0;
        g.a[h][2]=g.b[h][2]=-.33f;
        g.a[h][0]=g.b[h][0]=h?.30f:0.f;
    }
    g.b[1][0]+=.02f;
    fill(da,.33f,32);fill(db,.332f,32);
    c.ownership=4;check("upright",false,.33f);
    c.ownership=5;check("quiet color with fresh depth",true,.33f);
    c.ownership=6;check("wrong quiet controller",false,.33f);
    c.ownership=5;fill(da,.33f,48);check("moving glove",false,.33f);
    return failures?1:0;
}
