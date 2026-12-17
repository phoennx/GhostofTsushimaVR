// A moving foreground can hide a patch of background in both source
// images and leave an unmarked edge fragment as the only horizontal seed.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwseed;
static int testArm(int side,int trial) {
    constexpr int W=96,H=64;
    float k[88]{};
    for(int c=0;c<3;c++) {
        float* p=k+20*c;
        p[3]=.1f;p[4]=p[9]=p[14]=1;
        p[16]=-1;p[17]=1;p[18]=1;p[19]=-1;
    }
    k[0]=side*.064f;
    for(int i=60;i<68;i++)k[i]=(i&1)?H:W;
    k[70]=1;k[75]=trial==17?0:1;k[78]=trial==8?0:1;
    const float arm=.265f,wall=trial==5?.48f:5.f;
    const auto depth=[](float z,u32 m){return (asU(.1f/z)&~63u)|m;};
    std::vector<u32> da(W*H,depth(wall,trial==9?16u:trial==10?32u:
        trial==11?4u:trial==12?3u:trial==17?15u:0u));
    std::vector<u32> db(W*H,depth(arm,trial==4?32u:48u));
    std::vector<float> rgb(W*H*3);
    Src a{{W,H,rgb.data()},{W,H,da.data()}},b{{W,H,rgb.data()},{W,H,db.data()}};
    GripT grips{};grips.mask=trial==2?1u:0u;
    SrcCam F{&a,CA_,W,H,.1f,trial!=3,.6f},B{&b,CB_,W,H,.1f,true,.6f};
    B.g=&grips;
    const f2 t{(W/2+.5f)/W,(H/2+.5f)/H};
    Cand h;h.su=t;h.tz=h.sz=arm;h.err=trial==1?.8f:0;h.have=h.ok=true;h.fg=trial!=16;
    const int x=int((t.x-side*.064f/(2*arm))*W);
    if(trial==13)da[H/2*W+x+1]=depth(wall,16u);
    if(trial==14)da[H/2*W+x+1]=depth(wall*.5f,0);
    for(int j=W/2-2;j<=W/2+2;j++)
        da[H/2*W+j]=depth(trial==15?.37f:.19f,trial==6?32u:48u);
    SCfg cfg;cfg.heldMoveBit=trial!=7;
    if(trial==18)cfg.disabled|=afw_live::MovingWorld;
    int source=trial==19?-1:1;
    const float z=trial==20?.75f:.295f;
    float bz=z;f2 uv{.12f,.11f};
    db[int(uv.y*H)*W+int(uv.x*W)]=depth(z,trial==21?0u:trial==22?48u:16u);
    if(trial==23)F.hero=false;
    if(trial==24)B.hero=false;
    if(trial==25)h.sz=.65f;
    if(trial==26)h.ok=false;
    if(trial==27)h.tz=.0005f;
    if(trial==28)k[78]=0;
    if(trial==29)k[0]=side*.8f;
    if(trial==30)da[H/2*W+x+1]=depth(wall,4u);
    if(trial==31)cfg.ownership=8;
    if(trial==32)cfg.ownership=12;
    if(trial==33)cfg.ownership=4;
    if(trial==34)cfg.ownership=1;
    if(trial==35)grips.mask=2;
    if(trial==36)grips.mask=3;
    if(trial==37)h.err=.5f;
    if(trial==38)db[H/2*W+W/2]=depth(arm,16u);
    if(trial==39)da[H/2*W+x]=depth(wall,32u);
    if(trial==40)da[H/2*W+x]=depth(128.f,0u);
    if(trial==41)da[H/2*W+x]=depth(.11f,0u);
    if(trial==42)db[int(uv.y*H)*W+int(uv.x*W)]=depth(z,32u);
    const bool yes=uncoverArm(K{k},F,B,cfg,t,h,source,uv,bz);
    const bool expect=trial==0||trial==12||trial==17||trial==33||trial==34;
    const bool result=yes==expect&&(expect?(source==0 && fabsf(bz-wall)<.0001f &&
        int(uv.x*W)==x):(bz==z && uv.x==.12f && uv.y==.11f));
    if(!result)std::printf("Arm gap failure side=%d trial=%d chosen=%d z=%.5f\n",side,trial,yes,bz);
    return !result;
}
int main(){
    int bad=0;
    for(int side:{-1,1})for(int c=0;c<43;c++)bad+=testArm(side,c);
    std::printf("AFW arm occlusion %d/86 passed\n",86-bad);
    return bad!=0;
}
