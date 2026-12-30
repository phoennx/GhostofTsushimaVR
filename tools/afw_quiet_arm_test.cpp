// A stationary forearm at a narrow occlusion must be present in both
// guides before it can displace the fresh seed's distant scenery.
#include "../mod/src/afwseed.h"
#include <cstdio>
#include <cstdlib>
#include <limits>
using namespace afwref;
// A stationary marked glove at 27 cm projects over an unmarked
// object at 37 cm. A projected center or a direct neighbor must verify
// the glove independently. The depth must stay with the fresh surface.
enum GloveCase { Adjacent, Center, TwoAway, Dark, Untagged, TooClose,
                 Moving, Moved, OldPair, Effect, WrongDepth };
static bool gloveCase(int side,int mode,int shift) {
    using namespace afwseed;
    constexpr int W=192,H=64;
    const int X=W/2+shift,Y=H/2,id=Y*W+X;
    float k[128]{};
    for(int c=0;c<3;c++) {
        float* p=k+20*c;
        p[3]=.1f;p[4]=p[9]=p[14]=1;
        p[16]=-1;p[17]=1;p[18]=1;p[19]=-1;
    }
    k[0]=side*.064f;
    for(int i=60;i<68;i++)k[i]=(i&1)?H:W;
    k[70]=k[75]=k[78]=k[83]=1;
    float glove=.274f,wall=mode==TooClose?.322f:.373f;
    const auto depth=[](float z,u32 m){return (asU(.1f/z)&~63u)|m;};
    std::vector<u32> da(W*H,depth(wall,mode==Effect?4u:1u));
    std::vector<u32> db(W*H,depth(glove,mode==Moved?49u:33u));
    std::vector<float> ca(W*H*3,.04f),cb(W*H*3,.53f);
    const int p=int(X+.5f-side*.064f*W/(2*glove));
    const int dx=mode==Center?0:mode==TwoAway?2:1;
    da[p+Y*W]=depth(8.4f,1);
    da[p+Y*W+dx]=depth(glove+(mode==WrongDepth?.005f:0.f),mode==Untagged?1u:33u);
    for(int x=p-1;x<=p+1;x++)std::fill_n(ca.data()+3*(Y*W+x),3,mode==Dark?.04f:.51f);
    Src a{{W,H,ca.data()},{W,H,da.data()}},b{{W,H,cb.data()},{W,H,db.data()}};
    GripT g{};g.mask=3;g.reach=1.2f;g.q[0][3]=g.q[1][3]=1;
    afw_surface::Pair pair{};
    pair.tip[3]=1;pair.j[0].h[3]=mode==OldPair?42.f:14.f;
    pair.j[3].f[3]=1;
    for(int j:{0,1,4,5}) {
       auto& joint=pair.j[j];
       joint.f[3]=joint.q[3]=1; joint.f[0]=joint.h[0]=j%2==0?.04f:-.4f;
       joint.f[2]=joint.h[2]=-glove;
    }
    SCfg cfg; cfg.material=&pair;cfg.ownership=12;cfg.grid=3;cfg.handsStill=mode!=Moving;cfg.heldMoveBit=true;
    Out out;SStats st;PixelProbe px{X,Y,1,1,1};
    warpS(k,a,b,true,true,cfg,out,st,nullptr,0,&g,&px);
    const auto& v=px.samples[0];
    const bool restore=mode==Center || mode==Adjacent;
    return v.fresh.ok && !v.fresh.fg && v.held.ok && v.held.fg &&
           v.rule==(restore?4:2) && fabsf(out.c[3*id]-(restore?.53f:.04f))<.001f &&
           fabsf(.1f/out.d[id]-wall)<.0001f;
}
int main() {
    for(int side:{-1,1})for(int test=Adjacent;test<=WrongDepth;test++)for(int shift:{-1,0,1}) {
        if(!gloveCase(side,test,shift)) {
            std::fprintf(stderr,"glove case %d side %d shift %d failed\n",test,side,shift);
            return 1;
        }
    }
    constexpr int W=64,center=(W/2)*W+W/2;
    constexpr float Z=.414f;
    auto depth=[](float z,unsigned bits){return (asU(.1f/z)&~63u)|bits;};
    std::vector<u32> db(W*W,depth(2.f,0u));
    Src b{{W,W,nullptr},{W,W,db.data()}};
    afwseed::SrcCam past{&b,CB_,W,W,.1f,true,.60f};
    afwseed::Cand f{},h{};
    f.ok=h.ok=h.fg=true;
    f.tz=2.07f; h.su={.5f,.5f}; h.sz=h.tz=Z; h.err=.08f;
    const f3 point={0.f,0.f,-Z};
    int n=0;
    const float nan=std::numeric_limits<float>::quiet_NaN();
    for(int side:{0,1})for(float hz:{30.f,60.f,72.f,80.f,90.f,120.f,144.f,165.f,240.f}){
        afw_surface::Pair p{};
        for(int i:{0,1,4,5}) {
            auto& j=p.j[i];
            j.f[3]=j.q[3]=1;
            j.h[0]=j.f[0]=(i%2==side?.045f:-.48f);
            j.h[1]=j.f[1]=(i>=4?.125f:-.125f);
            j.h[2]=j.f[2]=-Z;
        }
        p.tip[3]=1.f; p.j[0].h[3]=1000.f/hz;
        auto& elbow=p.j[side+4];
        const auto saved=elbow;
        float measured=Z;
        unsigned a=33;
        db[center]=depth(Z,33);
        f2 shift{};
        auto check=[&](bool expected,const char* why,bool edge=false) {
            bool color=true;
            const bool got=afwseed::quietArm(past,past,p,f,h,point,Z,measured,depth(Z,a),{.5f,.5f},shift,color);
            if(got!=expected || color!=edge) {
                std::fprintf(stderr,"quiet arm %d %s got %d want %d\n",n,why,int(got),int(expected));
                std::exit(1);
            }
            ++n;
        };
        check(true,"direct support");
        for(unsigned i=0;i<64;i++)for(unsigned j=0;j<64;j++) {
            a=i; db[center]=depth(Z,j);
            check((i==32u || i==33u) && (j==32u || j==33u),"two stationary guides");
        }
        a=33; db[center]=depth(Z,33);
        for(float dt:{-1.f,0.f,34.001f,50.f,nan}){
            p.j[0].h[3]=dt;
            check(false,"invalid age");
        }
        p.j[0].h[3]=1000.f/hz;
        for(float q:{0.f,2.f,3.f,nan}){p.tip[3]=q;check(false,"source distance");}
        p.tip[3]=1;
        for(int i:{0,1,4,5}){
            p.j[i].f[3]=0;check(false,"missing joint");p.j[i].f[3]=1;
        }
        p.j[3].f[3]=1;check(false,"blade");p.j[3].f[3]=0;
        p.j[1].h[3]=1;check(false,"animation-only");p.j[1].h[3]=0;
        f.ok=false;check(false,"no fresh");f.ok=true;
        f.fg=true;f.su={.25f,.25f};check(false,"distant marked actor");
        const auto index=(W/4)*W+W/4;
        db[index]=depth(Z+.025f,33);
        f.tz=Z+.025f;check(true,"deeper stationary glove");
        db[index]=depth(Z+.025f,49);check(false,"moving glove");
        db[index]=depth(Z+.025f,32);
        f.tz=Z+.010f;check(false,"ordinary depth rule");
        f.tz=Z-.030f;check(false,"new foreground");
        f.tz=Z+.061f;check(false,"unrelated actor");
        f.fg=false;
        f.tz=.82f;check(false,"competing near layer");f.tz=2.07f;
        h.ok=false;check(false,"no history");h.ok=true;
        h.fg=false;check(false,"held world");h.fg=true;
        for(float z:{.21f,.25f,.60f,1.f,nan}){h.sz=z;check(false,"outside hand reach");}
        h.sz=Z;
        h.err=.2f;check(true,"tight solve");
        h.err=.201f;check(false,"poor solve");
        h.err=nan;check(false,"invalid solve");h.err=.08f;
        for(float sign:{-1.f,1.f}) {
            measured=Z+sign*.0029f;check(true,"same sheet");
            measured=Z+sign*.0032f;check(false,"different surface");
        }
        measured=nan;check(false,"invalid surface");measured=Z;
        elbow.h[1]+=.00055f;check(false,"elbow shift");elbow=saved;
        elbow.q[2]=.0011f;check(false,"elbow turn");elbow=saved;
        past.jitter={1.1f/W,0.f};check(false,"jitter crosses foreground");
        db[center+1]=depth(Z,33);check(true,"jittered confirmation");
        db[center+1]=depth(2.f,0);past.jitter={};
        measured=2.f;db[index]=depth(2.f,1u);a=1;
        check(false,"scenery alone");
        for(int off:{-W,-1,1,W}) {
            for(unsigned tag=0;tag<64;tag++) {
                db[center+off]=depth(Z,tag);
                const bool ok=tag==32u || tag==33u;
                check(ok,"stationary arm edge",ok);
            }
            db[center+off]=depth(Z+.0032f,33);check(false,"other body layer");
            db[center+off]=depth(Z-.0029f,33);check(true,"same body layer",true);
            shift={.13f,.13f};check(true,"same subpixel",true);
            shift={.15f,.15f};check(false,"drifting edge");
            shift={.201f,0.f};check(false,"moving held eye");shift={};
            db[center+off]=depth(2.f,0);
        }
        db[center+W+1]=depth(Z,33);check(false,"diagonal only");
        db[center+W+1]=depth(2.f,0);
        db[center+1]=depth(Z,33);
        for(unsigned tag=0;tag<64;tag++) {
            bool ok=tag<2;
            a=tag;check(ok,"fresh projected field",ok);a=1;
            db[index]=depth(2.f,tag);check(ok,"fresh world field",ok);db[index]=depth(2.f,1);
        }
        db[center+1]=depth(2.f,0);
        a=33;measured=Z;
        p.j[side].f[0]=p.j[side].h[0]=.36f;
        elbow.f[0]=elbow.h[0]=.36f;
        check(false,"not near either arm");
        // Cover the finger reach outside both forearm capsules.
        auto &hand=p.j[side],&other=p.j[1-side];
        hand.f[1]=hand.h[1]=elbow.f[1]=elbow.h[1]=0;
        hand.f[0]=hand.h[0]=elbow.f[0]=elbow.h[0]=.188f;
        check(true,"stationary fingertips");
        shift={.21f,0.f};check(false,"moving fingertips");shift={};
        other.f[0]=other.h[0]=-.21f;other.f[1]=other.h[1]=0;
        check(false,"ambiguous hand");other.f[0]=other.h[0]=-.48f;
        hand.f[0]=hand.h[0]=.191f;check(false,"beyond fingertip reach");
    }
    // An independently visible current sample must support the nearest
    // wrist, its tracked motion and the held arm's material and color.
    for(int side:{0,1})for(float move:{0.f,.00003f,.004f,.00595f}) {
        using namespace afwseed;
        std::vector<u32> da(W*W,depth(2.f,1));
        std::vector<float> ca(W*W*3,.72f),cb(W*W*3,.72f);
        const int base=W*W/4+W/4;
        auto backdrop=[&](float c){
            for(int off:{0,-1,-W,-W-1})std::fill_n(ca.data()+3*(base+off),3,c);
        };
        backdrop(.15f);
        Src fresh{{W,W,ca.data()},{W,W,da.data()}},prior{{W,W,cb.data()},{W,W,db.data()}};
        SrcCam F{&fresh,CA_,W,W,.1f,true,.60f},H{&prior,CB_,W,W,.1f,true,.60f};
        float packed[128]{};
        packed[75]=packed[83]=1;
        packed[36]=packed[39]=-1;packed[37]=packed[38]=1;
        const K k{packed};
        GripT grip{};grip.mask=3;grip.reach=1.2f;
        grip.q[0][3]=grip.q[1][3]=1;
        grip.b[side][0]=move;
        H.g=&grip;
        afw_surface::Pair p{};
        for(int i:{0,1,4,5}) {
            auto& j=p.j[i];j.f[3]=j.q[3]=1;
            j.f[0]=i%2==side?.045f:-.4f;
            j.h[0]=j.f[0]-(i%2==side?move:0.f);
            j.f[1]=j.h[1]=i<4?0.f:-.15f;
            j.f[2]=j.h[2]=-Z;
        }
        p.j[0].h[3]=14.f;p.tip[3]=1.f;
        SCfg cfg;cfg.material=&p;
        f.su={.25f,.25f};h.su={.5f,.5f};
        f2 target=h.su;
        unsigned raw=depth(Z,33);
        db[center]=depth(Z,33);
        auto check=[&](bool expected,const char* why) {
            const bool got=armWitness(k,F,H,cfg,f,h,target,point,{.5f,.5f},Z,raw);
            if(got!=expected) {
                std::fprintf(stderr,"tracked arm %d %s got %d want %d\n",n,why,int(got),int(expected));
                std::exit(1);
            }
            ++n;
        };
        check(true,"measured wrist");
        packed[83]=0;check(true,"unchanged with transparency off");packed[83]=1;
        packed[75]=0;check(false,"coverage bits unavailable");packed[75]=1;
        for(unsigned a=0;a<64;a++)for(unsigned btag=0;btag<64;btag++) {
            raw=depth(Z,a);db[center]=depth(Z,btag);
            check((btag&46u)==32u && (a&62u)==(btag&62u),"matching arm and motion bits");
        }
        db[center]=depth(Z,33);raw=depth(2,1);
        check(false,"unwitnessed history");
        for(int off:{-W,-1,1,W}) {
            for(unsigned tag=0;tag<64;tag++) {
                da[center+off]=depth(Z,tag);
                check(tag==32u || tag==33u,"adjacent current arm");
            }
            da[center+off]=depth(Z+.0032f,33);check(false,"adjacent other sheet");
            da[center+off]=depth(2.f,1u);
        }
        da[center+1]=depth(Z,33);
        for(unsigned tag=0;tag<64;tag++) {
            raw=depth(2,tag);check(tag<2,"projected center ownership");
            raw=depth(2,1);da[base]=depth(2,tag);check(tag<2,"background ownership");
            da[base]=depth(2,1);
        }
        da[center+1]=depth(2.f,1u);raw=depth(Z,33);
        auto& wrist=p.j[side];auto& elbow=p.j[side+4];
        p.tip[3]=2;check(false,"older pair");p.tip[3]=1;
        p.j[0].h[3]=34.01f;check(false,"slow pair");p.j[0].h[3]=14;
        p.j[1].h[3]=1;check(false,"animation only");p.j[1].h[3]=0;
        p.j[1-side].f[0]=-.046f;check(false,"crossed hands");p.j[1-side].f[0]=-.4f;
        grip.mask=1;check(false,"incomplete tracking");grip.mask=3;
        grip.q[side][0]=.0011f;check(false,"controller rotation");grip.q[side][0]=0;
        wrist.q[0]=.0011f;check(false,"wrist rotation");wrist.q[0]=0;
        elbow.q[0]=.0031f;check(false,"elbow rotation");elbow.q[0]=0;
        wrist.h[1]=.00055f;check(false,"wrist motion");wrist.h[1]=0;
        elbow.h[1]=-.151f;check(false,"elbow motion");elbow.h[1]=-.15f;
        grip.b[side][0]=.0061f;elbow.h[0]=wrist.h[0]=wrist.f[0]-.0061f;
        check(false,"large movement");
        grip.b[side][0]=move;elbow.h[0]=wrist.h[0]=wrist.f[0]-move;
        packed[20]=.0071f;check(false,"far camera");packed[20]=.0068f;
        target.x=.5101f;check(false,"large turn");target.x=.5098f;
        check(true,"small head turn");
        backdrop(.72f);check(false,"ambiguous color");
        std::fill(cb.begin(),cb.end(),.15f);check(false,"fresh backdrop closer than history");
        std::fill(ca.begin(),ca.end(),.18f);backdrop(.76f);
        check(true,"confirmed dark sleeve");
    }

    std::printf("quiet arm passed %d checks\n",n);
}
