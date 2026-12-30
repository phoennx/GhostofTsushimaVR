// Exercise the moving grip at and across the two eyes' common coverage.
// Reference pixels use an exact 3D grip, independently projected to both
// eyes. A nearer hand or an unsupported edge must retain the original hit.
#include "../mod/src/afwseed.h"
#include <cstdio>
#include <algorithm>
#include <cmath>
#include <vector>
using namespace afwref;
using namespace afwseed;
static int yes,no,errors,combinations;
static float maxUV=0,maxDepth=0;
static unsigned bits(float depth,unsigned mark){return (asU(.1f/depth)&~63u)|mark;}
static void vec(float* dst,f3 p) {dst[0]=p.x;dst[1]=p.y;dst[2]=p.z;}
static void orient(float* m,float yaw) {
    m[3]=.1f;
    m[4]=m[14]=cosf(yaw);m[6]=sinf(yaw);m[9]=1;m[12]=-m[6];
    m[16]=-1.28f;m[17]=1.05f;m[18]=.94f;m[19]=-.91f;
}

#include "../mod/src/afw_grid.h"
#include "../mod/src/afw_surface.h"
struct Image {
    uint32_t imgFrame=40,imgFlags=GV_SLOT_CUT_VALID;
    uint64_t guideCutSerial=2;
    bool ancOk=true;
    uint32_t localOrigin=1,epoch=7;
    GvSurface surface{};
};
static int nearTransitions,borderRefusals,acceptedGrid,rejectedGrid,matched[2],disjoint[2],vetoes;
static void control(bool test,const char* label) {
    if(!test) {
        if(errors<10)printf("failed %s\n",label);
        ++errors;
    }
    ++vetoes;
}
static void metadata() {
    for(unsigned phase:{0u,1u}) {
        Image A,B;
        A.imgFlags|=phase?GV_SLOT_AFW_SECOND:0;
        B.imgFlags|=phase?0:GV_SLOT_AFW_SECOND;
        if(!phase)B.imgFrame-=2;
        for(auto e:{&A,&B}) {
            auto& s=e->surface;s.frame=afw_frame::actual(e->imgFrame,e->imgFlags);
            s.mask=15;s.rig=3;s.root=20;s.epoch=7;
        }
        auto allow=[&](const Image &a,const Image& b) {return (afw_surface::common(a,b)&15u)==15u;};
        control(allow(A,B),"common pair");control(!allow(B,A),"role reversal");
        control(!allow(B,B),"repeated source");
        auto test=[&](const Image& b){control(!allow(A,b),"incoherent source B");};
        Image C=B;C.guideCutSerial++;test(C);
        C=B;C.ancOk=false;test(C);
        C=B;C.localOrigin++;test(C);
        C=B;C.epoch++;test(C);
        C=B;C.surface.root++;test(C);
        C=B;C.surface.frame--;test(C);
        C=B;C.surface.epoch=0;test(C);
        C=B;C.surface.rig=0;test(C);
        C=B;C.surface.mask|=afw_surface::NativePose;test(C);
        C=B;C.surface.mask=afw_surface::SheathedHilt|7;test(C);
        C=B;C.imgFlags=0;test(C);
        C=B;C.imgFrame-=3;C.surface.frame-=3;test(C);
        C=B;C.surface={};test(C);
        C=B;C.surface.mask&=~8u;test(C);
        C=B;C.surface.mask&=~4u;test(C);
        C=B;C.surface.mask&=~2u;test(C);
        C=B;C.surface.mask&=~1u;test(C);
    }
}
struct Grid {
    int fw,fh,hw,hh,width;
    float lens[2][4]{},grid[2][4]{};
    std::vector<unsigned> A,B;
    float colors[3*13*17]{};
    Grid(int w,int h,int bw,int bh,int out,float outer,float inner):fw(w),fh(h),hw(bw),hh(bh),width(out),A(w*h),B(bw*bh) {
        for(int i:{0,1}){
            auto l=lens[i];l[0]=-afw_grid::rad*(i?inner:outer);l[1]=afw_grid::rad*(i?outer:inner);
            l[2]=afw_grid::rad*44;l[3]=-afw_grid::rad*54.3f;
            for(int j=0;j<4;j++)grid[i][j]=l[j]+(l[j]>0?1.f:-1.f)*3.f*afw_grid::rad;
        }
        bool packed=afw_grid::pack(lens,grid,width);if(packed)++acceptedGrid;else ++rejectedGrid;
        control(packed,"usable matched grid");
        for(int i:{0,1}) {
            auto m=[&](int a,int b,int dst) {return afw_grid::match(grid[a],grid[b],dst,lens[0],lens[1]);};
            control(m(1-i,i,i),"paired view");control(!m(i,1-i,i),"swapped destination");
            control(!m(i,i,i),"repeated eye");
            float save=grid[i][0];grid[i][0]+=.00001f;control(!m(1-i,i,i),"grid change");grid[i][0]=save;
        }
        for(int i=0;i<13*17;++i) {
            colors[i*3]=(i%13)/13.f;colors[i*3+1]=.85f*(i/13)/17.f;colors[i*3+2]=(i%7)/7.f;
        }
    }
    void run(int side,int phase,int path,int hz,float ipd,float z,float edge,int toLens,int serial) {
        int dst=side>0;float k[204]{};
        float yaw=phase*.51f;
        orient(k,yaw);orient(k+20,yaw+phase*.003f);orient(k+40,yaw);
        for(int j=0;j<4;++j) {
            k[16+j]=tanf(grid[1-dst][j]);k[36+j]=tanf(grid[dst][j]);
            k[56+j]=tanf((toLens?lens:grid)[dst][j]);
        }
        K cam{k};
        const f3 paths[]={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1},{.36f,-.48f,.8f},{-.48f,.8f,-.36f}};
        const f3 move=rotR(cam,CD_,paths[path])*(.105f/hz);
        vec(k,rotR(cam,CD_,{-ipd*side,0,0}));vec(k+20,move);
        const float tx=side*(tanf(grid[0][1])+edge-ipd/z),ty=(serial%11)*.12f-.72f;
        f3 p{tx*z,ty*z,-z},P=rotR(cam,CD_,p);
        f3 axis=rotR(cam,CD_,serial%2?f3{.36f,.61f,.27f}:f3{.745f,-.144f,-.093f});
        f3 b=rotT(cam,CB_,P);
        f2 t=proj(cam,CD_,p),hit=proj(cam,CB_,b);
        const f3 af=rotT(cam,CA_,P-pos(cam,CA_));
        const f2 fa=proj(cam,CA_,af);
        if(!inside(t)||!inside(hit)||-b.z<.1001f)return;
        const bool outside=!inside(fa);
        afw_surface::Pair pair{};
        pair.tip[3]=1;
        for(int i=0;i<4;++i) {
            auto& j=pair.j[i];
            j.f[3]=j.q[3]=1;
            f3 joint=i==3?P+axis*.29f:f3{.04f*i,1.4f,-.2f};
            vec(j.f,joint);vec(j.h,joint+move);
            if(i==3)vec(pair.tip,joint+axis);
        }
        pair.j[0].h[3]=1000.f/hz;
        Src a{{},{fw,fh,A.data()}},held{{13,17,colors},{hw,hh,B.data()}};
        SrcCam F{&a,CA_,fw,fh,.1f,true,.6f},H{&held,CB_,hw,hh,.1f,true,.6f};
        F.jitter={phase*.35f/fw,-phase*.42f/fh};H.jitter={-phase*.34f/hw,phase*.21f/hh};
        int hx=H.dx(hit.x),hy=H.dy(hit.y);
        int fx=outside?(fa.x<0?0:fw-1):F.dx(fa.x),fy=F.dy(fa.y);
        if(hx<2||hx>=hw-2||hy<2||hy>=hh-2||fx<0||fx>=fw||fy<2||fy>=fh-2)return;
        const int ia=fx+fw*fy,ib=hx+hw*hy;
        const int da[4]={0,(fx==0 || (fx<fw-1 && side<0))?1:-1,-fw,fw};
        auto fresh=[&](float d,unsigned tag) {for(int off:da)A[ia+off]=bits(d,tag);};
        auto history=[&](float d,unsigned tag) {for(int o:{-hw,0,hw})for(int i=-1;i<=1;++i)B[ib+o+i]=bits(d,tag);};
        history(-b.z,17u);fresh(-af.z,17u);
        Cand f{},r{};
        f.su={.5f,.5f};f.ok=f.have=true;f.err=0;f.sz=f.tz=1.21f;
        A[F.dx(.5f)+fw*F.dy(.5f)]=bits(1.21f,1);
        r.su=hit;r.err=1.1f;r.sz=-b.z;r.tz=z;
        bool stale=false;int cls=2;float chosen=1.21f;
        const auto estimate=[&](){return afw_grip_slide::estimate(pair,k);};
        const bool holdRange= -b.z<.16f;
        if(!holdRange)++nearTransitions;
        // Coordinate uncertainty within one thousandth of a texel: a real neighboring
        // sample may be absent where sub-texel projection changes the support ring.
        auto nearBoundary=[](float x) {return fabsf(roundf(x)-x)<.001f;};
        const bool unstableRaster=nearBoundary(hit.x*hw-phase*.34f)||nearBoundary(hit.y*hh+phase*.21f)||
                                  nearBoundary(fa.x*fw+phase*.35f)||nearBoundary(fa.y*fh-phase*.42f);
        auto check=[&](bool want,const char* name) {
            f2 uv{};float depth=0;
            const auto motion=estimate();
            const bool got=carriedGrip(cam,F,H,motion,t,f,r,stale,cls,chosen,uv,depth);
            const float uvErr=std::max(fabsf(uv.x-hit.x)*hw,fabsf(uv.y-hit.y)*hh);
            const float err=fabsf(depth-z);
            want=want&&holdRange;
            if(got&&want){maxUV=std::max(maxUV,uvErr);maxDepth=std::max(maxDepth,err);}
            if(!got && want && unstableRaster) {++borderRefusals;want=false;}
            if(got!=want || (got && (uvErr>.02f||err>.0001f))) {
                if(errors<12)printf("bad %s: want %d got %d dst %d z %.6f yaw %d path %d edge %.4f fx %d fy %d H %.5f V %.5f err %.6f shift %.0f\n",name,want,got,dst,z,phase,path,edge,fx,fy,uvErr,hit.y,err,motion.valid);
                ++errors;
            }
            if(want)++yes;else ++no;
        };
        ++combinations;
        if(outside)++disjoint[dst];else ++matched[dst];
        check(true,"paired wrap");
        fresh(1.21f,1u);check(outside,"unsupported fresh near projection");
        fresh(-af.z,17u);
        for(int off:da) {
            A[ia+off]=bits(.105f,49);check(false,"near foreground hand");
            A[ia+off]=bits(.115f,33);check(false,"arm");
            A[ia+off]=bits(-af.z,17u);
        }
        for(int j=1;j<4;++j) {
            fresh(-af.z,17u);
            A[ia+da[j]]=bits(1.3f,1);check(true,"marked border, one far tap");
            A[ia+da[(j%3)+1]]=bits(1.3f,1);check(false,"unsupported marked edge");
            fresh(1.3f,1);
            A[ia+da[j]]=bits(-af.z,17);check(outside,"rear border with one marked tap");
            A[ia+da[j]]=bits(-af.z+.028f,17);check(false,"unrelated moving tap");
            A[ia+da[j]]=bits(-af.z-.0025f,17);check(false,"closer marked tap");
            A[ia+da[j]]=bits(-af.z,49);check(false,"closer actor tap");
            fresh(-af.z,17);
            A[ia+da[j]]=bits(.19f,1);check(false,"unmarked nearby tap");
        }
        fresh(-af.z-.005f,17u);check(false,"verified nearer marked occluder");
        fresh(-af.z+.025f,17u);check(false,"mismatched foreground");
        fresh(-af.z,17u);
        for(int off:{-hw-1,-hw,-hw+1,-1,0,1,hw-1,hw,hw+1}) {
            B[ib+off]=bits(-b.z,49u);check(false,"occluding held glove");B[ib+off]=bits(-b.z,17u);
        }
        if(!outside) {
            const auto before=f;
            f.su=fa;f.ok=false;f.have=true;f.err=5;f.sz=f.tz=-af.z;
            check(true,"both rays match failed marked edge");
            f.sz=-af.z+.005f;check(false,"wrong marked edge depth");
            f.sz=-af.z;f.err=3;check(false,"small refinement error");
            f.err=7;f.su.x+=side>0?-.012f:.012f;
            int j=F.dy(f.su.y)*fw+F.dx(f.su.x);
            A[j]=bits(-af.z,17u);check(true,"crossed seed with direct two-eye support");
            cls=6;check(true,"near miss with direct two-eye support");
            A[ia]=bits(-af.z+.0007f,17u);check(false,"no millimeter agreement");
            A[ia]=bits(-af.z,17u);f.sz=-af.z-.005f;check(false,"nearer failed seed");
            f.sz=-af.z;f.have=false;check(false,"incomplete seed");f.have=true;
            A[ia+da[1]]=bits(-af.z,49u);check(false,"forearm on recovery side");
            A[ia+da[1]]=bits(-af.z,17u);
            A[ia]=bits(.9f,1);check(false,"inside without direct support");
            A[ia]=bits(-af.z,17u);cls=2;
            f.su=fa;f.sz=f.tz=1.21f;f.su.x+=side>0?-.006f:.006f;
            j=F.dy(f.su.y)*fw+F.dx(f.su.x);
            A[j]=bits(1.21f,1u);check(true,"depth-raster miss with two-eye support");
            A[j]=bits(.118f,49u);check(false,"failed actor seed");
            f=before;fresh(-af.z,17u);
        }
        history(-b.z,0u);check(false,"held unmarked");history(-b.z,17u);
        history(.5f,17u);check(false,"invalid range");history(-b.z,17u);
        for(float zNear:{.1002f,.163f,.3499f,.350f}) {chosen=zNear;check(false,"keep near hit");}
        chosen=.3501f;check(true,"far arbitration");chosen=1.21f;
        r.ok=true;r.err=.1f;check(false,"retain valid held");stale=true;check(true,"stale supported");
        r.ok=false;r.err=1.1f;stale=false;
        for(int other:{0,3,4,7}) {
            cls=other;check(false,"preserve unrelated class");
        }
        cls=2;
        f.fg=true;check(false,"valid fresh actor");f.fg=false;
        r.fg=true;check(false,"valid held actor");r.fg=false;
        const auto saved=pair;
        for(float align:{.10f,.119f,.124f,.375f,.382f,.5f}) {
            const f3 delta=axis*(align-.29f);
            vec(pair.j[3].f,xyz(saved.j[3].f)+delta);vec(pair.j[3].h,xyz(saved.j[3].h)+delta);
            vec(pair.tip,xyz(saved.tip)+delta);check(align>.12f&&align<.38f,"near handle axial range");
        }
        pair=saved;
        for(int j:{0,1,2,3})vec(pair.j[j].h,xyz(pair.j[j].f));
        check(false,"camera only");pair=saved;
        vec(k+20,{});check(false,"abrupt stop");vec(k+20,move*-1.f);check(false,"reversal");vec(k+20,move*2.f);check(false,"wrong target time");vec(k+20,move);
        pair.tip[3]=0;check(false,"missing B");pair=saved;
        pair.tip[3]=3;check(false,"older B");pair=saved;
        pair.j[1].h[3]=1;check(false,"native pose");pair=saved;
        pair.j[3].h[3]=1;check(false,"switch sheath");pair=saved;
        pair.j[3].f[3]=0;check(false,"undrawn");pair=saved;
        pair.j[0].h[3]=0;check(false,"missing clock");pair=saved;
        pair.j[0].h[3]=24.1f;check(false,"stale clock");pair=saved;
        pair.j[3].q[1]=.002f;check(false,"turning wrist");pair=saved;
        pair.j[2].h[0]+=.001f;check(false,"body diverges");pair=saved;
        pair.j[1].f[3]=0;check(false,"untracked hand");pair=saved;
        pair.j[3].q[3]=0;check(false,"invalid rotation");pair=saved;
        k[47]=1;check(false,"target bar");k[47]=0;
        check(true,"valid after reacquisition");
    }
};

// At 16-50 cm the nearest surface in A can be visible at another
// position in B. Build two distinct visible layers and vary each
// independently to check the stereo visibility proof.
static void crossing() {
    const int aw=731,ah=797,bw=627,bh=659;
    std::vector<u32> a(aw*ah),b(bw*bh);
    for(int side:{-1,1})for(int hz:{60,72,90,120,144,165})for(float ipd:{.048f,.064f,.076f})
    for(float z:{.163f,.190f,.280f,.350f,.459f,.505f})for(int mount:{0,1})for(int turn:{-1,1}) {
        float k[88]{};const float yaw=.4f*turn;
        orient(k,yaw);orient(k+20,yaw);orient(k+40,yaw);
        K cam{k};
        f3 eye{-ipd*side,0,0},move=rotR(cam,CD_,{.28f*side/hz,.071f*turn/hz,-.02f/hz});
        vec(k,rotR(cam,CD_,eye));vec(k+20,move);
        const f3 p{.18f*turn*z,-.155f*z,-z},P=rotR(cam,CD_,p);
        const f3 axis=rotR(cam,CD_,{.22f,.71f,.13f});
        afw_surface::Pair pair{};
        pair.tip[3]=1;
        for(int j=0;j<4;++j) {
            auto& v=pair.j[j];v.f[3]=v.q[3]=1;
            const f3 o=P+axis*(j==3?(mount?.01f:.32f):.16f);
            vec(v.f,o);vec(v.h,o+move);if(j==3)vec(pair.tip,o+axis);
        }
        pair.j[0].h[3]=1000.f/hz;
        const f2 t=proj(cam,CD_,p),uv=proj(cam,CA_,p-eye);
        Src fa{{},{aw,ah,a.data()}},hb{{},{bw,bh,b.data()}};
        SrcCam F{&fa,CA_,aw,ah,.1f,true,.6f},H{&hb,CB_,bw,bh,.1f,true,.6f};
        F.jitter={.32f*turn/aw,-.29f*side/ah};H.jitter={-.41f*turn/bw,.24f*side/bh};
        const int ac=F.dx(uv.x)+aw*F.dy(uv.y),hc=H.dx(t.x)+bw*H.dy(t.y);
        const float frontZ=.75f*z;
        const f2 frontB=proj(cam,CB_,eye+(p-eye)*.75f);
        const f2 frontA=proj(cam,CA_,p*.75f-eye);
        const int bc=H.dx(frontB.x)+bw*H.dy(frontB.y),second=F.dx(frontA.x)+aw*F.dy(frontA.y);
        auto fresh=[&](float value,u32 mask){for(int off:{0,-1,1,-aw,aw})a[ac+off]=bits(value,mask);};
        auto hold=[&](float value,u32 mask){for(int y:{-bw,0,bw})for(int x:{-1,0,1})b[hc+x+y]=bits(value,mask);};
        Cand f{},h{};
        f.ok=f.have=true;f.tz=f.sz=1.9f;f.su=uv;
        h.have=true;h.tz=h.sz=z;h.err=1.4f;h.su=t;
        bool stale=false;int cls=2;float chosen=1.9f;
        auto check=[&](bool want,const char* name) {
            const auto shift=afw_grip_slide::estimate(pair,k);
            float hit=0;f2 v{};
            const bool yes=carriedGrip(cam,F,H,shift,t,f,h,stale,cls,chosen,v,hit);
            want=want && z<.5f;
            const bool ok=yes==want && (!yes || (fabsf(hit-z)<.00002f &&
               fabsf(v.x-t.x)*bw<.002f && fabsf(v.y-t.y)*bh<.002f));
            if(!ok && errors<8)printf("cross %.3f %d %d %.3f expected %d got %d flag %.1f ",z,hz,side,ipd,want,yes,shift.valid);
            control(ok,name);
        };
        hold(z,17u);fresh(z,17u);check(true,"both eyes see the grip");
        a[ac+1]=bits(z,49u);check(false,"actor crosses fresh support");
        fresh(z,17u);b[hc+bw+1]=bits(z,49u);check(false,"actor crosses held support");
        hold(z,17u);
        for(unsigned mask:{16u,48u}) {
            fresh(frontZ,mask);b[bc]=bits(frontZ,mask);a[second]=bits(.9f,1u);
            check(true,"visible beyond nearer off-axis surface");
            b[bc]=bits(frontZ+.004f,mask);check(false,"no matching depth in held eye");
            b[bc]=bits(frontZ,mask^32u);check(false,"wrong surface in held eye");
            b[bc]=bits(frontZ,mask);a[second]=bits(frontZ,mask);check(false,"near occluder also crosses target ray");
            a[second]=bits(z+.005f,mask);check(false,"insufficient line of sight");
            a[second]=bits(.9f,1u);f.fg=true;check(false,"accepted fresh actor");f.fg=false;
            h.fg=true;check(false,"accepted held actor");h.fg=false;
            h.err=.12f;h.ok=true;check(false,"valid unstale held");
            stale=true;check(true,"occluder confirmed through stale rejection");
            h.err=1.4f;h.ok=false;stale=false;
            for(int other:{1,3,4,7}) {cls=other;check(false,"keep unrelated class");}
            cls=2;chosen=.61f;check(false,"keep accepted near hit");chosen=1.9f;
            vec(k+20,{});check(false,"sudden stop");vec(k+20,move);
            pair.tip[3]=3;check(false,"skip unpaired earlier frame");pair.tip[3]=1;
        }
    }
}

// Confirm that two rotating elbows can support the rigid hand and tool
// while the torso turns independently. A stop, missing elbow or loose
// forearm must leave rejected motion disabled.
static void forearms() {
    for(int side:{-1,1})for(int rate:{60,72,80,90,100,110,120,144,165})
    for(float dt:{.0021f,.0032f,.0046f,.0058f})for(float dir:{-.28f,.58f,1.1f}) {
        float k[88]{};orient(k,dir);orient(k+20,dir);orient(k+40,dir);
        K camera{k};const f3 delta=rotR(camera,CD_,{side*dt,0,0});
        vec(k,rotR(camera,CD_,{side*.064f,0,0}));vec(k+20,delta);
        afw_surface::Pair pair{};pair.tip[3]=1.f;
        const f3 point=rotR(camera,CD_,{.012f,-.04f,-.31f});
        for(int i=0;i<6;++i) {
            auto& j=pair.j[i];j.f[3]=j.q[3]=1.f;
            const f3 p=point+f3{(i&1)?.1f:-.1f,i>3?-.245f:0.f,0};
            vec(j.f,p);vec(j.h,p+delta*(i==2?.4f:1.f));
            if(i==3)vec(pair.tip,p+rotR(camera,CD_,{0,.65f,-.32f}));
        }
        pair.j[0].h[3]=1000.f/rate;pair.j[2].q[1]=.005f;

        const bool ok=dt>.003f && dt<.00036f*1000.f/rate;
        auto check=[&](bool want,const char* name) {
            auto a=afw_grip_slide::estimate(pair,k);
            control(a.valid==(want ? 2.f : 0.f),name);
        };
        check(ok,"two rigid wrists and confirmed forearms");
        const auto save=pair;
        for(int i:{4,5}) {
            auto& j=pair.j[i];
            j.f[3]=0;check(false,"elbow confidence");pair=save;
            j.q[3]=0;check(false,"lost orientation");pair=save;
            j.q[1]=.006f;check(false,"independent elbow yaw");pair=save;
            j.h[1]+=.0011f;check(false,"elbow drifting off axis");pair=save;
            j.f[1]+=.24f;j.h[1]+=.24f;check(false,"bad forearm length");pair=save;
        }
        pair.j[0].h[3]=26;check(false,"time interval overrun");pair=save;
        vec(k+20,{});check(false,"stopped view");vec(k+20,delta);
        pair.j[0].h[1]+=.00042f;check(false,"wrist motion mismatch");pair=save;
        pair.j[3].h[1]+=.00060f;check(false,"hilt motion mismatch");pair=save;
        pair.j[2].q[1]=.011f;check(false,"torso twisting fast");pair=save;
        pair.j[2].h[1]+=.0042f;check(false,"torso lag too large");pair=save;
        vec(pair.j[2].h,point+f3{-.1f,0,0}-delta*.05f);
        check(false,"chest moving away from hands");pair=save;
        pair.tip[3]=3;check(false,"old motion sample");pair=save;
        pair.j[3].f[3]=0;check(false,"lost socket");pair=save;
        check(ok,"forearms reacquired");
    }
}

int main() {
    metadata();
    crossing();
    forearms();
    for(int j:{0,1,2,3}) {
        int fw[]={896,1023,1200,1800},fh[]={960,1097,1280,1920},dw[]={1440,1728,2696,3200};
        int bw[]={896,911,1200,1632},bh[]={960,972,1280,1750};
        float outer[]={54,46,54,62},inner[]={40,34,40,44};
        Grid g(fw[j],fh[j],bw[j],bh[j],dw[j],outer[j],inner[j]);
        int serial=0;
        for(int side:{-1,1})for(int phase:{-1,0,1})for(int path=0;path<8;++path)
        for(int current:{0,1})for(float edge:{-.12f,-.035f,.035f,.15f})for(float z:{.103f,.115f,.146f,.1597f}) {
            int n=serial++;
            const int rates[]={60,72,80,90,120,144,165};
            const float ipd[]={.048f,.058f,.064f,.076f};
            g.run(side,phase,path,rates[(n+n/13)%7],ipd[(n/7+n/3)%4],z,edge,current,n);
        }
    }
    printf("%d paired %d accepted %d refused %d bad %.6f mm %.6f px\n",combinations,yes,no,errors,maxDepth*1000,maxUV);
    printf("grids %d+%d vetoes %d F inside L/R %d,%d outside L/R %d,%d\n",acceptedGrid,rejectedGrid,vetoes,matched[0],matched[1],disjoint[0],disjoint[1]);
    printf("H range veto poses %d exact subtexel guard refusals %d\n",nearTransitions,borderRefusals);
    return errors || combinations!=6144 || !yes || !no || rejectedGrid ||
           !matched[0] || !matched[1] || !disjoint[0] || !disjoint[1];
}
