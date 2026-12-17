// AFW Resolve 3. The nearer contact in the other eye can cover a second
// surface on one destination ray. The correct eye independently observes
// that second surface. A real moving occluder must retain the nearer hit.
// Standalone, deterministic C++17 fixture. No game or XR runtime required.
#include "../mod/src/afwseed.h"
#include <cstdio>

using namespace afwref;
static int probe(int side,int phase) {
    constexpr int W=480,H=144;
    constexpr float nearM=.08f,panel=.145f,front=.115f;
    std::vector<float> aRGB(3*W*H),bRGB(3*W*H);
    auto mark=[](float z,u32 bits){return (asU(nearM/z)&~63u)|bits;};
    std::vector<u32> da(W*H,mark(panel,32)),db=da;
    for(int i=0;i<W*H;i++){aRGB[3*i]=1;bRGB[3*i+1]=1;}
    Src a{{W,H,aRGB.data()},{W,H,da.data()}},b{{W,H,bRGB.data()},{W,H,db.data()}};
    float k[88]{};
    for(int i=0;i<3;i++){
        float *p=k+i*20;
        p[3]=nearM;p[4]=1;p[10]=1;p[13]=-1;
        p[16]=-1.52f;p[17]=1.52f;p[18]=.50f;p[19]=-.50f;
    }
    k[0]=.064f*side;
    k[11]=phase*.37f/W;k[15]=-phase*.29f/H;
    k[31]=-phase*.41f/W;k[35]=phase*.33f/H;
    for(int i=60;i<68;i++)k[i]=(i&1)?H:W;
    k[70]=k[75]=k[78]=1;
    K cam{k};
    afwseed::SCfg c;c.grid=3;c.disabled=afw_live::Policy{}.disabled;c.heldMoveBit=true;
    c.handsStill=true;c.ownership=12;c.surfaceAgeMs=11.1f;
    afwseed::GripT g;g.mask=3;g.reach=1.2f;
    for(int j=0;j<2;j++){
        g.q[j][3]=1;
        g.a[j][0]=g.b[j][0]=j?.56f:-.56f;
        g.a[j][1]=g.b[j][1]=-.43f;
    }
    afwseed::SrcCam F{&a,CA_,W,H,nearM,true,.6f},B{&b,CB_,W,H,nearM,true,.6f};
    B.g=&g;F.jitter={k[11],k[15]};B.jitter={k[31],k[35]};
    const int px=int((1.52f-side*.69f)*W/3.04f),py=H/2;
    const f2 target{(px+.5f)/W,(py+.5f)/H};
    const f3 dir=rotR(cam,CD_,ray(cam,CD_,target));
    afwseed::Cand f;f.ok=f.have=f.fg=true;f.err=0;f.tz=f.sz=front;
    float z;f2 alt;
    if(!afwseed::mapToCam(cam,dir*front,CA_,f.su,z)||
       !afwseed::mapToCam(cam,dir*panel,CA_,alt,z))return 1;
    const int center=F.dx(f.su.x)+W*F.dy(f.su.y);
    const int alternate=F.dx(alt.x)+W*F.dy(alt.y);
    for(int y=-9;y<=9;y++)for(int x=-6;x<=6;x++)da[center+x+W*y]=mark(front,48);
    int failures=0;
    auto check=[&](const char* label,bool expected){
        f2 uv;float z=0,gap=0;bool fg=false;
        bool own=afwseed::body(cam,F,B,c,target,f,gap,uv,z,fg);
        bool ok=own==expected && (!expected || (fg && fabsf(z-panel)<.00001f &&
                    fabsf(uv.x-target.x)<1e-5f && fabsf(uv.y-target.y)<1e-5f)) && gap==0;
        if(!ok){printf("FAIL %d %d %s own=%d depth=%.6f\n",side,phase,label,own,z);failures++;}
    };
    auto warp=[&](const char* label,bool expected){
        Out out;afwseed::SStats st;afwseed::warpS(k,a,b,true,true,c,out,st,nullptr,0,&g);
        const int i=px+py*W;const float z=out.d[i]>0?nearM/out.d[i]:1e30f;
        if(out.c[i*3+(expected?1:0)]<.99f || fabsf(z-(expected?panel:front))>.0001f){
            printf("FAIL %d %d %s color=%.5f,%.5f depth=%.6f\n",side,phase,label,out.c[3*i],out.c[3*i+1],z);
            failures++;
        }
    };
    check("oblique contact",true);warp("visible panel",true);
    da[alternate]=mark(panel,48);check("independent motion",false);
    da[alternate]=mark(panel,32);
    da[alternate+1]=mark(panel,35);check("covered neighbor",false);
    da[alternate+1]=mark(panel,32);
    c.surfaceAgeMs=20;
    const int origin=B.dx(target.x)+W*B.dy(target.y);
    // The earlier cloth position is 15 mm from its current position.
    auto cloth=[&](float z,u32 bits){
        const int offset=int(std::nearbyint(side*.015f*W/(3.04f*front)));
        for(int y=-9;y<=9;y++)for(int x=-5;x<=5;x++)
            db[origin+offset+x+W*y]=mark(z,bits);
    };
    cloth(.118f,48);check("crossing with depth change",false);warp("moving occluder",false);
    cloth(.112f,32);check("starting from rest",false);
    cloth(panel,32);check("unobstructed at 20ms",true);
    // 5.5 mm fabric traveling 1.05 m/s laterally while moving in Z.
    // Contact is near the trailing edge. The earlier strip can sit
    // just outside a rounded 16 mm footprint on the held raster.
    for(float ms:{14.86f,14.88f,16.f,17.f,22.22f,29.6f,34.f}){
        c.surfaceAgeMs=ms;
        const float pastZ=front+.00012f*ms;
        for(int x=0;x<W;x++){
            const float heldX=(B.ux(x)*3.04f-1.52f)*pastZ;
            const float dx=side*(heldX-dir.x*front)-.00105f*ms-.0025f;
            if(fabsf(dx)<.00275f)
                for(int y=-10;y<=10;y++)db[x+W*(py+y)]=mark(pastZ,48);
        }
        check("narrow cloth at edge",false);
        if(ms==14.86f)warp("narrow cloth crossing",false);
        std::fill(db.begin(),db.end(),mark(panel,32));
    }
    // A diagonal corner of the square search can intersect another
    // piece of armor. It cannot reach this contact at the earlier age.
    for(int y=0;y<H;y++)for(int x=0;x<W;x++){
        const float hx=(B.ux(x)*3.04f-1.52f)*front-dir.x*front;
        const float hy=(.5f-B.uy(y))*front-(.5f-target.y)*front;
        if(side*hx>.018f && hy>.017f)db[x+W*y]=mark(front,32);
    }
    c.surfaceAgeMs=16;check("distant diagonal armor",true);
    c.surfaceAgeMs=23;check("late diagonal crossing",false);
    std::fill(db.begin(),db.end(),mark(panel,32));
    c.ownership=4;check("missing timing lane",false);warp("old layout",false);
    c.ownership=8;check("torso disabled",false);
    c.ownership=12;c.surfaceAgeMs=0;check("missing elapsed time",false);
    c.surfaceAgeMs=34;check("last reliable interval",true);
    c.surfaceAgeMs=std::nextafter(34.f,35.f);check("just past cutoff",false);
    c.surfaceAgeMs=48;check("long hitch",false);warp("stale sample",false);
    c.surfaceAgeMs=10;
    f.err=.4f;check("unconverged fresh ray",false);
    f.err=0;c.handsStill=false;check("independent hands",false);
    // Whole-rig turn without relative hand motion. A material mismatch
    // may keep the held eye color but must retain the measured fresh Z.
    constexpr float spin=.011f;
    k[29]=sinf(spin);k[30]=cosf(spin);k[33]=-cosf(spin);k[34]=sinf(spin);
    for(int j=0;j<2;j++){
        g.q[j][0]=-sinf(.5f*spin);g.q[j][3]=cosf(.5f*spin);
        g.a[j][1]=g.b[j][1]*cosf(spin);g.a[j][2]=g.b[j][1]*sinf(spin);
    }
    auto turn=[&](const char *label,float expected){
        f2 uv;float z=0,gap=0;bool fg=false;
        bool own=afwseed::body(cam,F,B,c,target,f,gap,uv,z,fg);
        if(!own || !fg || fabsf(z-expected)>.0001f || gap!=0){
            printf("FAIL %d %d %s own=%d depth=%.6f\n",side,phase,label,own,z);failures++;
        }
    };
    turn("coherent turn",panel);
    da[alternate]=mark(panel,48);turn("conflicting movement keeps fresh Z",front);
    constexpr float tiny=.006f;
    k[29]=sinf(tiny);k[30]=cosf(tiny);k[33]=-cosf(tiny);k[34]=sinf(tiny);
    for(int j=0;j<2;j++){
        g.q[j][0]=-sinf(.5f*tiny);g.q[j][3]=cosf(.5f*tiny);
        g.a[j][1]=g.b[j][1]*cosf(tiny);g.a[j][2]=g.b[j][1]*sinf(tiny);
    }
    turn("one pixel round trip confirms small turn",panel);
    da[alternate]=mark(panel+.003f,48);
    turn("fresh alternate misses held depth pixel",front);
    da[alternate]=mark(panel,48);
    c.surfaceAgeMs=17.1f;turn("late movement disagreement",front);
    c.surfaceAgeMs=20;cloth(.112f,32);check("turn with sudden movement",false);
    // Outside A, just beyond the regular chest band. An exact, marked
    // B ray may be held in reserve. It must not win over a valid hit.
    std::fill(db.begin(),db.end(),mark(.210f,32));
    auto gapCheck=[&](const char* label,bool eligible,bool fresh){
        f2 u{(1.52f-side*1.36f)/3.04f,.5f},uv;
        float z=0,gap=0;bool fg=false;
        afwseed::Cand absent;
        bool own=afwseed::body(cam,F,B,c,u,fresh?f:absent,gap,uv,z,fg);
        if(own || fabsf(gap-(eligible?.210f:0.f))>.0001f){
            printf("FAIL %d %d %s own=%d gap=%.6f\n",side,phase,label,own,gap);failures++;
        }
    };
    gapCheck("late gap reserve",true,false);
    gapCheck("no reserve with valid fresh",false,true);
    c.surfaceAgeMs=34;gapCheck("last reliable reserve",true,false);
    c.surfaceAgeMs=std::nextafter(34.f,35.f);gapCheck("stale reserve",false,false);
    c.surfaceAgeMs=48;gapCheck("no reserve after hitch",false,false);
    c.surfaceAgeMs=10;c.ownership=4;gapCheck("no reserve without timing",false,false);
    return failures;
}
int main() {
    int failed=0;
    for(int eye:{-1,1})for(int phase:{-1,0,1})failed+=probe(eye,phase);
    printf("AFW oblique chest, both eyes and three depth phases, failures %d\n",failed);
    return failed?1:0;
}
