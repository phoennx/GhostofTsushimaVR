// Two genuine near occluders hide the only valid destination. Detect
// stale camera age, covered edges, depth seams and invalid samples.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwseed;
static int testClip(int side,int phase,int scale) {
    constexpr int W=168,H=84;
    const int dw=W*scale/3,dh=H*scale/3;
    constexpr float nearM=.1f,dist=.105f;
    const auto mark=[](float z,u32 m){return (asU(nearM/z)&~63u)|m;};
    std::vector<u32> da(dw*dh,mark(dist,32)),db(dw*dh,mark(dist,48));
    std::vector<float> ac(W*H*3),bc(W*H*3);
    for(int i=0;i<W*H;++i){ac[3*i]=1;bc[3*i+1]=1;}
    Src a{{W,H,ac.data()},{dw,dh,da.data()}},b{{W,H,bc.data()},{dw,dh,db.data()}};
    float k[88]{};
    for(int i=0;i<3;++i){
        float *p=k+i*20;
        p[3]=nearM;p[4]=p[9]=p[14]=1;p[16]=-1;p[17]=1;p[18]=1;p[19]=-1;
    }
    k[0]=-.064f*side;
    k[11]=phase*.37f/dw;k[15]=-phase*.29f/dh;
    k[31]=-phase*.41f/dw;k[35]=phase*.33f/dh;
    k[60]=W;k[61]=H;for(int i=62;i<68;++i)k[i]=(i&1)?dh:dw;
    k[75]=k[78]=k[79]=1;
    K cam{k};
    SrcCam F{&a,CA_,dw,dh,nearM,true,.6f},B{&b,CB_,dw,dh,nearM,true,.6f};
    F.jitter={k[11],k[15]};B.jitter={k[31],k[35]};
    SCfg cfg;cfg.disabled=afw_live::Policy{}.disabled;cfg.grid=3;
    cfg.ownership=8;cfg.heldMoveBit=true;cfg.surfaceAgeMs=11;
    afw_surface::Pair pair{};pair.tip[3]=1;pair.j[0].h[3]=11;
    cfg.material=&pair;
    f2 t{(W/2+.5f)/W,(H/2+.5f)/H};
    const int ca=F.dx(t.x)+F.dy(t.y)*dw,cb=B.dx(t.x)+B.dy(t.y)*dw;
    int fails=0;
    int checked=0;
    auto check=[&](const char *name,bool rejected,bool want,int src=0,float depth=0,bool remote=false) {
        ++checked;
        f3 rgb{};float z=0;f2 ah{},bh{};int used=0;
        const bool ok=clippedSheet(cam,F,B,cfg,t,rgb,z,ah,bh,used,rejected,remote);
        bool passed=ok==want && (ok || (used==0 && rgb.x==0 && rgb.y==0 && rgb.z==0));
        if(passed && want) {
            passed=std::isfinite(z) && z>=nearM && (src==0 || used==src) &&
                  (!depth || fabsf(z-depth)<.001f) &&
                  (!(used&1) || inside(ah)) && (!(used&2) || inside(bh));
            if(src==1)passed=passed && rgb.x>.99f && rgb.y<.01f;
            if(src==2)passed=passed && rgb.y>.99f && rgb.x<.01f;
        }
        if(passed)return;
        std::printf("clip %s side %d phase %d scale %d, got %d src %d depth %.6f\n",name,side,phase,scale,ok,used,z);
        ++fails;
    };
    // A normal convergence miss and a rejected held tap have distinct paths.
    check("stale when still",true,true,2,dist);
    check("static",false,true,2,dist);
    for(float age:{0.f,-1.f,50.001f}){
        cfg.surfaceAgeMs=age;check("age",true,false);
    }
    cfg.surfaceAgeMs=50;check("inclusive age",true,true,2,dist);cfg.surfaceAgeMs=11;
    cfg.heldMoveBit=false;check("no motion mask",true,false);cfg.heldMoveBit=true;
    k[75]=0;check("no coverage",true,false);k[75]=1;
    k[78]=0;check("unmarked source",true,false);k[78]=1;
    db[cb]=0;check("invalid depth",true,false);
    db[cb]=mark(.9f,48);check("background",true,false);
    db[cb]=mark(dist,50);check("effect",true,false);
    db[cb]=mark(dist,49);check("fur",true,true,2,dist);
    da[ca]=mark(dist,35);check("effect in fresh",true,false);
    da[ca]=mark(dist,0);db[cb]=mark(dist,16);check("no hero",true,false);
    da[ca]=mark(dist,32);
    check("foreground edge",true,true,2,dist);
    db[cb]=mark(dist,48);
    db[cb+1]=db[cb-1]=db[cb+dw]=mark(.4f,0);
    check("edge with mixed neighbors",false,true,2,dist);
    db[cb+1]=db[cb-1]=db[cb+dw]=mark(dist,48);
    k[20]=.009f*side;
    check("turn edge",true,true,1,dist);
    k[20]=.021f*side;check("too far",true,false);k[20]=.009f*side;
    db[cb]=mark(.22f,48);check("outside near plane",true,false);db[cb]=mark(dist,48);
    k[24]=k[34]=cosf(.042f);k[26]=sinf(.042f);k[32]=-k[26];
    check("turn too large",true,false);
    k[24]=k[34]=1;k[26]=k[32]=0;
    const auto mid=InverseRay(cam,CB_,t).uv(dist*2);
    const int m=B.dx(mid.x)+B.dy(mid.y)*dw;
    db[m]=mark(.38f,16);check("far donor",true,true,1,.38f);
    db[m]=mark(.38f,18);check("masked donor",true,false);
    db[m]=0;check("empty donor",true,false);
    db[m]=mark(2.1f,16);check("distant donor",true,false);
    db[m]=mark(.38f,17);
    const auto opp=InverseRay(cam,CA_,t).uv(dist);
    const int n=F.dx(opp.x)+F.dy(opp.y)*dw;
    da[n]=mark(1,4);check("fresh effect",true,false);
    da[n]=mark(1,1);
    for(int i=0;i<W*H;++i)ac[3*i+1]=1;
    check("do not brighten",true,true,2,.38f);
    k[0]=-.5f*side;check("invalid projection",true,false);
    // With no row and no valid hit, follow a verified same-eye
    // midpoint. A rejected held hit must never enter this path.
    std::fill(da.begin(),da.end(),mark(.18f,32));
    std::fill(db.begin(),db.end(),mark(.40f,48));
    k[0]=-.064f*side;k[20]=.009f*side;
    check("unresolved fold",false,true,2,.40f);
    check("rejected fold",true,false);
    db[cb]=mark(.40f,50);check("covered fold",false,false);db[cb]=mark(.40f,48);
    da[ca]=mark(.18f,0);check("unmarked fold",false,false);da[ca]=mark(.18f,32);
    k[20]=.013f*side;check("fold translation",false,false);

    // A close foreground point has gone past the other eye's border.
    // Require a fresh drawn sample specifically on that border.
    k[0]=-.18f*side;k[20]=.035f*side;
    std::fill(da.begin(),da.end(),mark(.9f,0));
    std::fill(db.begin(),db.end(),mark(dist,48));
    check("no border evidence",false,false);
    const auto edge=InverseRay(cam,CA_,t).uv(dist);
    const int border=clampi(F.dx(sat(edge.x)),0,dw-1)+F.dy(edge.y)*dw;
    da[border]=mark(.12f,32);check("clipped border",false,true,2,dist);
    cfg.surfaceAgeMs=25.01f;check("old border",false,false);cfg.surfaceAgeMs=11;
    da[border]=mark(.12f,34);check("covered border",false,false);

    // A remote scenery donor can be displaced only by foreground
    // support at both the angular and projected points in both views.
    k[0]=-.064f*side;k[20]=.006f*side;
    std::fill(da.begin(),da.end(),mark(.18f,32));
    std::fill(db.begin(),db.end(),mark(.18f,48));
    check("fold over distant row",false,true,3,.18f,true);
    check("stale row",true,false,0,0,true);
    const auto pa=InverseRay(cam,CA_,t).uv(.18f),pb=InverseRay(cam,CB_,t).uv(.18f);
    const int ia=F.dx(pa.x)+F.dy(pa.y)*dw,ib=B.dx(pb.x)+B.dy(pb.y)*dw;
    da[ia]=mark(.18f,34);check("covered fresh projection",false,false,0,0,true);da[ia]=mark(.18f,32);
    db[ib]=mark(.45f,48);check("far held projection",false,false,0,0,true);db[ib]=mark(.18f,48);
    da[ca]=mark(.18f,0);check("unmarked fresh angle",false,false,0,0,true);da[ca]=mark(.18f,32);
    db[cb]=mark(.18f,50);check("covered held angle",false,false,0,0,true);db[cb]=mark(.18f,48);
    k[20]=0;check("moving color mismatch",false,false,0,0,true);
    db[cb]=mark(.18f,32);check("stable color",false,true,3,.18f,true);
    cfg.surfaceAgeMs=50.01f;check("expired row",false,false,0,0,true);cfg.surfaceAgeMs=11;
    cfg.heldMoveBit=false;check("no held motion bit",false,false,0,0,true);cfg.heldMoveBit=true;
    k[20]=.006f*side;
    db[cb]=mark(.101f,48);
    check("departing near layer",false,false,0,0,true);
    // A true hole near the outer lens can lose even the angular
    // sample in the fresh eye. Both views must show the clipped fold.
    t.x=.5f+.4f*side;
    k[16]=-1.185f;k[17]=1.185f;
    k[36]=k[56]=-1.5f;k[37]=k[57]=1.5f;
    k[20]=0;
    std::fill(da.begin(),da.end(),mark(.18f,49));
    std::fill(db.begin(),db.end(),mark(dist,49));
    check("fresh angular edge",false,true,2,dist);
    check("angular stale",true,false);
    check("angular row",false,false,0,0,true);
    k[16]=-1.16f;k[17]=1.16f;check("outside margin",false,false);
    k[16]=-1.185f;k[17]=1.185f;
    k[20]=.0081f;check("edge translation",false,false);k[20]=0;
    std::fill(da.begin(),da.end(),mark(.18f,35));check("covered border fold",false,false);
    std::fill(da.begin(),da.end(),mark(.18f,49));
    std::fill(db.begin(),db.end(),mark(1.4f,1));check("outside without held fold",false,false);
    // Here the fresh angular ray is inside, yet the near sheet
    // shifts beyond its edge. A distant angle needs a held near cut.
    k[16]=-1.5f;k[17]=1.5f;k[20]=.006f*side;
    const auto half=InverseRay(cam,CB_,t).uv(2*nearM);
    const int at=B.dx(half.x)+B.dy(half.y)*dw;
    check("no held clip",false,false);
    db[at]=mark(dist,48);check("held horizontal cut",false,true,2,1.4f);
    db[at]=mark(dist,49);check("matched fringe",false,true,2,dist);
    k[43]=.107f;check("departed fringe",false,true,2,1.4f);k[43]=nearM;
    db[at]=mark(dist,33);check("stationary fringe",false,true,2,1.4f);
    db[at]=mark(dist,49);
    check("cut stale",true,false);
    check("cut row",false,false,0,0,true);
    db[at]=mark(dist,50);check("cut effect",false,false);
    db[at]=mark(.14f,49);check("cut too deep",false,false);
    db[at]=mark(dist,49);
    const int held=B.dx(t.x)+B.dy(t.y)*dw;
    db[held]=mark(1.4f,17);check("moving wall",false,false);
    db[held]=mark(1.4f,3);check("covered wall",false,false);
    db[held]=mark(3.2f,1);check("distant wall",false,false);
    db[held]=mark(1.4f,1);
    k[0]=0;check("fresh projection inside",false,false);
    k[0]=-.064f*side;
    const auto sideCut=InverseRay(cam,CA_,t).uv(.18f);
    const int rim=clampi(F.dx(sideCut.x),0,dw-1)+F.dy(sideCut.y)*dw;
    da[rim]=mark(.18f,0);check("missing border mark",false,false);
    da[rim]=mark(.18f,49);
    k[24]=k[34]=cosf(.021f);k[26]=sinf(.021f);k[32]=-k[26];
    check("edge rotation",false,false);
    // A projected wall lands on a moving near-plane texel that has
    // already crossed the target cut. Jitter remains source specific.
    constexpr float wall=1.35f;
    k[20]=side*.0009f;k[26]=-side*sinf(.021f);k[32]=-k[26];
    const float backDepth=nearM/asF(mark(wall,1));
    int wallId=-1,heroId=-1,backId=-1;float expected=0.f;
    for(int sample=0;sample<768 && wallId<0;++sample) {
        t.x=.5f+side*(.39f+sample*(1.f/(256.f*W)));
        const InverseRay bRay(cam,CB_,t);
        const f2 hit=bRay.uv(backDepth);
        const int px=B.dx(bRay.inf.x),py=B.dy(bRay.inf.y);
        const int hx=B.dx(hit.x),hy=B.dy(hit.y);
        if(std::abs(px-hx)!=1 || py!=hy || px<2 || px>=dw-2)continue;
        expected=bRay.distance(backDepth);
        wallId=px+py*dw;heroId=hx+hy*dw;backId=2*wallId-heroId;
    }
    if(wallId<0) {std::printf("no crossed pair side %d phase %d scale %d\n",side,phase,scale);return fails+1;}
    std::fill(db.begin(),db.end(),mark(wall,1));
    db[heroId]=mark(.1001f,49);
    check("wall behind departing cut",false,true,2,expected);
    check("stale world",true,false);
    check("remote departure",false,false,0,0,true);
    db[heroId]=mark(.1001f,48);check("moving blocker",false,true,2,expected);
    db[heroId]=mark(.1001f,32);check("untracked blocker",false,false);
    db[heroId]=mark(.1001f,50);check("effect over blocker",false,false);
    db[heroId]=mark(.099f,49);check("invalid near sample",false,false);
    db[heroId]=mark(.107f,49);check("blocker still visible",false,false);
    db[heroId]=mark(.1001f,49);
    db[backId]=mark(wall,17);check("moving support",false,false);
    db[backId]=mark(wall,3);check("covered support",false,false);
    db[backId]=mark(wall+.025f,1);check("background seam",false,false);
    db[backId]=0;check("absent backing",false,false);
    db[backId]=mark(wall,1);
    db[wallId]=mark(wall,3);check("wall effect",false,false);
    db[wallId]=mark(wall,17);check("wall motion",false,false);
    db[wallId]=mark(wall,1);
    k[20]=side*.0021f;check("large movement",false,false);
    k[20]=side*.0009f;
    k[60]=W*100.f;check("travel exceeds a pixel",false,false);
    k[60]=W;
    k[43]=.09f;check("near plane still exposes blocker",false,false);
    k[43]=nearM;
    std::fill(da.begin(),da.end(),mark(.18f,17));check("no opposite cut",false,false);
    std::fill(da.begin(),da.end(),mark(.18f,49));
    k[24]=k[34]=cosf(.036f);k[26]=-side*sinf(.036f);k[32]=-k[26];
    check("excess turn",false,false);
    if(!fails && checked<89)++fails;
    if(side==1 && phase==1 && scale==3)std::printf("checked per grid %d\n",checked);
    return fails;
}
static int testWideClip(int side,int phase,int scale,int layout) {
    constexpr int W=720,H=240;
    const int dw=W*scale/3,dh=H*scale/3;
    auto mark=[](float z,u32 m){return (asU(.1f/z)&~63u)|m;};
    std::vector<u32> da(dw*dh,mark(.16f,49)),db(dw*dh);
    std::vector<float> ca(W*H*3),cb(W*H*3);
    for(int i=0;i<W*H;++i){ca[3*i]=1.f;cb[3*i+1]=1.f;}
    Src a{{W,H,ca.data()},{dw,dh,da.data()}},b{{W,H,cb.data()},{dw,dh,db.data()}};
    float k[128]{};
    const float span=layout?3.18f:2.86f,center=layout?.063f*side:0.f;
    for(int j=0;j<3;++j){
        auto p=k+20*j;
        p[3]=.1f;p[4]=p[9]=p[14]=1;
        const float cx=center+(j==0?-.132f*side*span:j==1?.017f*side:0.f);
        p[16]=cx-span*.5f;p[17]=cx+span*.5f;p[18]=1.12f;p[19]=-1.48f;
    }
    k[0]=-.064f*side;k[20]=side*.0053f;
    auto rotate=[&](float rad){k[24]=k[34]=cosf(rad);k[26]=-side*sinf(rad);k[32]=-k[26];};
    rotate(.021f);k[11]=phase*.39f/dw;k[15]=-phase*.28f/dh;k[31]=-phase*.41f/dw;k[35]=phase*.37f/dh;
    k[60]=W;k[61]=H;for(int i=62;i<68;i++)k[i]=(i&1)?dh:dw;
    k[75]=k[78]=k[79]=1;
    K cam{k};SrcCam F{&a,CA_,dw,dh,.1f,true,.6f},B{&b,CB_,dw,dh,.1f,true,.6f};
    F.jitter={k[11],k[15]};B.jitter={k[31],k[35]};
    SCfg cfg;cfg.surfaceAgeMs=41;cfg.heldMoveBit=true;
    f2 t{.5f+side*.4f,.59f};
    const InverseRay br(cam,CB_,t);
    const auto idx=[&](f2 uv){return B.dx(uv.x)+dw*B.dy(uv.y);};
    const int front=idx(br.inf),mid=idx(br.uv(.202f)),back=idx(br.uv(.147f));
    if(front==mid||mid==back||front==back||!inside(br.uv(.147f)))return 1;
    for(int i=0;i<dw*dh;i++) {
        float u=float(i%dw-back%dw)/dw;
        db[i]=mark(.147f+.3f*u*u,49);
    }
    db[front]=mark(.101f,48);
    int fail=0,count=0;
    auto check=[&](const char* name,bool want,bool reject=false,bool remote=false) {
        f3 col{};f2 ah{},bh{};float z=0;int used=0;
        bool ok=clippedSheet(cam,F,B,cfg,t,col,z,ah,bh,used,reject,remote);
        ++count;
        if(ok==want && (!ok || (used==2 && col.y>.99f && col.x<.01f && inside(bh) &&
                    fabsf(z-br.distance(.147f))<.001f)))return;
        if(fail++<2)std::printf("wide cut %s eye %d phase %d grid %d layout %d ok %d z %.5f\n",name,side,phase,scale,layout,ok,z);
    };
    check("bracket",true);check("stale",false,true);check("row",false,false,true);
    cfg.surfaceAgeMs=51;check("age",false);cfg.surfaceAgeMs=41;
    k[20]=side*.009f;check("shift",false);k[20]=side*.0053f;
    rotate(.031f);check("rotation",false);rotate(.021f);
    for(auto mask:{0u,16u,32u,33u,50u,63u}){
        db[front]=mark(.101f,mask);check("angular mark",false);db[front]=mark(.101f,48);
        auto saved=db[mid];db[mid]=mark(.147f,mask);check("middle mark",false);db[mid]=saved;
        saved=db[back];db[back]=mark(.147f,mask);check("measured mark",false);db[back]=saved;
        std::fill(da.begin(),da.end(),mark(.16f,mask));check("opposite mark",false);
        std::fill(da.begin(),da.end(),mark(.16f,49));
    }
    db[front]=mark(.105f,49);check("not clipped",false);db[front]=mark(.101f,49);
    db[mid]=mark(.10f,49);check("one fold",false);
    db[mid]=mark(.147f,49);db[back]=mark(.166f,49);check("depth break",false);
    db[back]=mark(.147f,49);check("restored",true);
    // A depth discontinuity just below 1% can oscillate across a
    // single texel on the same fold. Avoid relying on a particular phase.
    const auto cycle=[&](const char* name,float gap,u32 other,bool expect){
        for(int j=0;j<169;j++){
            float za=.132f+j*.0002f,zb=za*(1.f+gap);
            int p=idx(br.uv(za)),q=idx(br.uv(zb));
            if(p==q || p==mid || q==mid || p==front || q==front ||
               std::abs(p%dw-q%dw)>1 || std::abs(p/dw-q/dw)>1)continue;
            db[mid]=mark(za,49);db[p]=mark(zb,49);db[q]=mark(za,other);
            f3 col{};f2 ah{},bh{};float z=0;int used=0;
            bool ok=clippedSheet(cam,F,B,cfg,t,col,z,ah,bh,used,false,false);
            bool valid=ok?(used==2 && col.y>.99f && col.x<.01f && inside(bh) &&
                    (idx(bh)==p || idx(bh)==q) && fabsf(z-br.distance(.1f/asF(db[idx(bh)])))<.0001f):true;
            ++count;
            if(ok!=expect || !valid){
                ++fail;std::printf("wide cycle %s eye %d phase %d grid %d layout %d ok %d z %.5f\n",name,side,phase,scale,layout,ok,z);}
            return;
        }
        ++fail;std::printf("fixture %s case not found\n",name);
    };
    cycle("reciprocal",.01f,49,true);
    cycle("tag disagreement",.01f,48,false);
    cycle("missing mark",.01f,32,false);
    cycle("separate layers",.018f,49,false);
    return fail+(count!=38);

}


int main(){
    int fails=0;
    for(int side:{-1,1})for(int phase:{-1,0,1})for(int scale:{2,3})fails+=testClip(side,phase,scale);
    for(int side:{-1,1})for(int phase:{-1,0,1})for(int scale:{2,3})for(int layout:{0,1})
        fails+=testWideClip(side,phase,scale,layout);
    std::printf("AFW empty near clip (12 grids, both eyes) %d failures\n",fails);
    return fails!=0;
}
