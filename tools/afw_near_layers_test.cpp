// Regression tests for drawn and sheathed depth ownership. Each solve
// must land on the measured cell, including a single permitted retry.
#include "afw_near_fixture.h"

using namespace near_fixture;

static void hip(Scene& s,bool moving){
    // The ridge tile reaches the backing scene. Only the fresh camera
    // sees the complete unmarked hilt on this ray.
    const u32 bits=moving?16u:0u;
    s.reset(.35f,.96f,32,.54f,bits,false);
    s.cfg.handsStill=!moving;
    // The measured camera moved enough to exclude the stationary fallback.
    s.k[20]=.0012f*s.side;
    const f2 held=InverseRay(s.cam,CB_,s.t).uv(.54f);
    const int prior=s.B.dx(held.x)+Scene::W*s.B.dy(held.y);
    f2 aim{};float z=0;
    if(!mapToCam(s.cam,s.rayD*.54f,CA_,aim,z)||!inside(aim)){
        s.check("hilt projection",false);return;
    }
    const int at=s.F.dx(aim.x)+Scene::W*s.F.dy(aim.y);
    for(int j=-4;j<=4;++j)for(int i=-4;i<=4;++i)
        s.da[at+i+j*Scene::W]=Scene::mark(.54f,bits);
    s.db[prior+3*Scene::W+3]=Scene::mark(.84f,0);
    auto probe=[&](const char* label,bool expected=false){
        f2 uv{};float depth=0,gap=0;bool fg=false,recent=false;
        bool own=body(s.cam,s.F,s.B,s.cfg,s.t,s.f,gap,uv,depth,fg,nullptr,&recent);
        f2 dest=moving?aim:held;
        s.check(label,own==expected && gap==0 && (!own ||
            (!fg && recent==moving && fabsf(depth-.54f)<.00002f &&
             fabsf(uv.x-dest.x)*Scene::W<.01f && fabsf(uv.y-dest.y)*Scene::H<.01f)));
    };
    probe(moving?"moving hip edge":"quiet hip edge",true);
    s.da[at+Scene::W]=Scene::mark(.54f,32);probe("armor in exposed hilt footprint");
    s.da[at+Scene::W]=Scene::mark(.54f,bits);
    s.db[prior+1]=Scene::mark(.54f,32);probe("armor in held hilt footprint");
    s.db[prior+1]=Scene::mark(.54f,bits);
    s.da[at]=Scene::mark(.68f,bits);probe("far hilt sample");
    s.da[at]=Scene::mark(.54f,bits);
    s.pair.j[3].f[3]=1;probe("blade no longer sheathed");
}

static void stationary(Scene& s){
    // A nearer blocker must be independently visible at its own
    // projection, clear of the farther held garment at the target.
    s.reset(.37f,.249f,33,.146f,32,false);
    f2 uv{};float z=0;
    const f3 p=s.rayD*.146f;
    if(!mapToCam(s.cam,p,CA_,uv,z)||!inside(uv)){s.check("panel projection",false);return;}
    auto& front=s.da[s.F.dx(uv.x)+Scene::W*s.F.dy(uv.y)];
    front=Scene::mark(.119f,32);
    const f3 origin=pos(s.cam,CA_),blocker=origin+(p-origin)*(.119f/z);
    if(!mapToCam(s.cam,blocker,CB_,uv,z)||!inside(uv)){s.check("blocker projection",false);return;}
    auto& witness=s.db[s.B.dx(uv.x)+Scene::W*s.B.dy(uv.y)];
    witness=Scene::mark(.119f,32);s.bodyCheck("independently visible blocker",.146f);
    witness=Scene::mark(.125f,32);s.bodyCheck("wrong blocker depth");
    witness=Scene::mark(.119f,0);s.bodyCheck("unmarked blocker");
    witness=Scene::mark(.119f,32);
    front=Scene::mark(.119f,48);s.bodyCheck("moving blocker");
    s.reset(1.12f,.249f,33,.146f,49,false);
    s.bodyCheck("motion bit beyond opposite camera",.146f);
    s.pair.j[2].h[0]+=.00016f;s.bodyCheck("garment shift at rest");
}

static void travel(Scene& s){
    // Narrow the vertical field to exercise measured vertical travel
    // without allocating a full-size display image.
    s.reset(1.f,.175f,48,.11f,48,false,.29f);
    for(int i=0;i<3;++i){s.k[i*20+18]=.10f;s.k[i*20+19]=-.10f;}
    s.k[22]=.0003f;s.cfg.handsStill=false;
    s.rayD=rotR(s.cam,CD_,ray(s.cam,CD_,s.t));s.projectFresh();
    auto& j=s.pair.j[2];
    j.f[2]=.11f*s.rayD.z;j.h[2]=j.f[2]+.002f;
    auto probe=[&](const char* label,bool expected=false){
        f2 uv{};float z=0,gap=0;bool fg=false;
        bool own=body(s.cam,s.F,s.B,s.cfg,s.t,s.f,gap,uv,z,fg);
        s.check(label,own==expected && gap==0 && (!own ||
            (fg && fabsf(z-.11f)<.00002f && s.B.dx(uv.x)==s.x && s.B.dy(uv.y)==Scene::H/2+10)));
    };
    for(int i=0;i<2;++i)s.g.a[i][2]=.002f;
    probe("translating chest",true);
    auto& measured=s.db[s.center+10*Scene::W];
    measured=Scene::mark(.11f,49);probe("coverage alternates while crossing",true);
    measured=Scene::mark(.11f,50);probe("larger coverage change");
    measured=Scene::mark(.11f,33);probe("tracked cell lost motion");
    measured=Scene::mark(.11f,17);probe("tracked cell lost actor");
    measured=Scene::mark(.11f,48);
    s.db[s.center-2*Scene::W]=Scene::mark(.11f,49);
    probe("coverage clears while crossing",true);
    s.db[s.center-2*Scene::W]=Scene::mark(.11f,48);
    for(int i=0;i<2;++i)s.g.a[i][2]=.0014f;
    probe("wrists trail chest");
    for(int i=0;i<2;++i)s.g.a[i][2]=.002f;
    s.k[22]=-.0003f;probe("opposed camera motion");s.k[22]=.0003f;
    s.db[s.center+13*Scene::W+3]=Scene::mark(.11f,32);
    probe("outer patch lost motion");
}

static void parked(Scene& s){
    s.reset(1.09f,.18f,33,.135f,32,true,.28f);
    s.bodyCheck("parked chest behind blade",.135f);
    const int corner=s.center+3*Scene::W+3;
    s.db[corner]=Scene::mark(.135f,0);
    s.bodyCheck("unmarked corner");
    s.db[corner]=Scene::mark(.135f,32);
    s.pair.j[0].h[3]=18;s.bodyCheck("old blade");
    s.pair.j[0].h[3]=11;
    s.k[0]=0;s.bodyCheck("opposite camera also sees fold");
    s.k[0]=-s.side*.064f;
    s.pair.tip[0]=0;s.bodyCheck("blade points toward fold");
    s.pair.tip[0]=s.side*1.25f;
    s.g.b[0][0]+=.0002f;s.bodyCheck("one grip moved");
}

static void clearing(Scene& s){
    // A narrow tracked move resolves a partial edge to continuous
    // armor a fraction of a millimeter behind both starter marks.
    s.reset(1.f,.167f,49,.1025f,49,false,.326f,.00027f,.00025f);
    auto& measured=s.db[s.center];
    measured=Scene::mark(.1026f,48);s.bodyCheck("solid armor just beyond partial sample",.1026f);
    measured=Scene::mark(.1025f,48);s.bodyCheck("tag alone cannot change depth");
    measured=Scene::mark(.1024f,48);s.bodyCheck("coverage clears in front");
    measured=Scene::mark(.1026f,32);s.bodyCheck("coverage clears without motion");
    measured=Scene::mark(.1026f,50);s.bodyCheck("coverage still partial");
    measured=Scene::mark(.1026f,48);
    auto& outside=s.db[s.center+3*s.side+3*Scene::W];
    outside=Scene::mark(.1025f,33);s.bodyCheck("untracked corner behind partial edge");
    outside=Scene::mark(.1025f,49);
    std::fill(s.da.begin(),s.da.end(),Scene::mark(.167f,48));
    s.bodyCheck("fresh ray lacks partial mark");
}

static void rim(Scene& s){
    for(u32 mb:{48u,49u}){
        s.reset(1.f,.167f,49,.1025f,mb,false,.326f,.00027f,.00025f);
        s.bodyCheck("tracked near garment",.1025f);
        const int inner=s.center-Scene::W;
        s.db[inner]=Scene::mark(.112f,mb);
        s.bodyCheck("broken garment depth");
        s.db[inner]=Scene::mark(.1025f,mb);
        s.k[0]=0;s.bodyCheck("near garment visible to opposite camera");
        s.k[0]=-s.side*.064f;
        s.pair.j[0].h[3]=18;s.bodyCheck("old rim");
        s.pair.j[0].h[3]=11;
        s.pair.j[2].h[0]=s.pair.j[2].f[0];s.bodyCheck("no tracked rim motion");
    }
}

static void resting(Scene& s){
    // Without camera or grip movement a small measured torso shift
    // still carries this partially covered garment across a guide cell.
    s.reset(1.09f,.266f,32,.103f,33,false,.345f,.000165f);
    s.bodyCheck("quiet tracked garment",.103f,1);
    auto& tracked=s.db[s.center+s.side];
    tracked=Scene::mark(.103f,32);s.bodyCheck("tracked coverage changed at rest");
    tracked=Scene::mark(.103f,33);
    auto& corner=s.db[s.center+4*s.side+3*Scene::W];
    corner=Scene::mark(.103f,49);s.bodyCheck("resting garment has moving corner");
    corner=Scene::mark(.103f,33);
    s.pair.j[0].h[3]=18;s.bodyCheck("late stationary garment");s.pair.j[0].h[3]=11;
    s.k[20]=s.side*.00008f;s.bodyCheck("camera moved at rest");s.k[20]=0;
    s.g.b[0][0]+=.0002f;s.bodyCheck("hand drift at rest");s.g.b[0][0]=s.g.a[0][0];
    s.pair.j[2].h[0]=s.pair.j[2].f[0]+s.side*.0004f;s.bodyCheck("torso drift too large");
    s.reset(1.09f,.266f,32,.101f,33,false,.345f);
    s.bodyCheck("close fixed garment",.101f);
    s.k[0]=0;s.bodyCheck("other camera sees near garment");
}

static void hem(Scene& s){
    s.reset(1.22f,.18f,49,.19f,48,false,.325f,-.00034f,.00025f);
    s.f.ok=false;s.f.err=9;
    const int outer=s.center+s.side;
    for(int i=-1;i<=1;++i)s.db[outer+i*Scene::W]=Scene::mark(1.5f,0);
    s.bodyCheck("one garment column inward",.19f,-1);
    s.db[outer]=Scene::mark(.4f,0);s.bodyCheck("close outer blocker");
    s.db[outer]=Scene::mark(1.5f,32);s.bodyCheck("marked outer blocker");
    s.db[outer]=Scene::mark(1.5f,0);
    s.f.err=8;s.bodyCheck("fresh solve still usable");
    s.f.err=9;
    s.pair.j[2].h[0]=s.pair.j[2].f[0];s.bodyCheck("no garment shift");
}

static void steep(Scene& s){
    // Only a closer outer tap can exceed the ordinary slope limit,
    // and only if the held mesh agrees with the tracked center.
    constexpr float move=.00187f;
    s.reset(1.08f,.225f,49,.125f,48,false,.325f,move,move);
    s.cfg.handsStill=false;
    for(int i=0;i<2;++i)s.g.a[i][0]+=s.side*move;
    s.db[s.center-5*s.side]=Scene::mark(.21f,48);
    auto& outer=s.db[s.center+3*Scene::W+3*s.side];
    outer=Scene::mark(.121f,48);
    Seed anchor{};anchor.ok=anchor.fg=1;anchor.z=.125f;
    auto probe=[&](const char* label,bool expected=false){
        f2 uv{};float z=0,gap=0;bool fg=false;
        bool own=body(s.cam,s.F,s.B,s.cfg,s.t,s.f,gap,uv,z,fg,nullptr,nullptr,anchor);
        s.check(label,own==expected && gap==0 && (!own ||
            (fg && fabsf(z-.125f)<.00002f && s.B.dx(uv.x)==s.x && s.B.dy(uv.y)==Scene::H/2)));
    };
    probe("steep side of tracked fold",true);
    anchor.ok=0;probe("missing mesh");anchor.ok=1;
    anchor.fg=0;probe("mesh on background");anchor.fg=1;
    anchor.sheet=1;probe("discontinuous mesh");anchor.sheet=0;
    anchor.z=.1256f;probe("mesh behind tracked hit");anchor.z=.125f;
    s.f.err=.25f;probe("fresh guide mismatch");s.f.err=0;
    s.cfg.handsStill=true;probe("hands at rest");s.cfg.handsStill=false;
    outer=Scene::mark(.129f,48);probe("farther outer tap");
    outer=Scene::mark(.119f,48);probe("outer tap too close");
    outer=Scene::mark(.121f,50);probe("different outer coverage");
    outer=Scene::mark(.121f,32);probe("outer tap lost motion");
    outer=Scene::mark(.125f,48);
    s.db[s.center+Scene::W]=Scene::mark(.121f,48);probe("steep inside first ring");
}

static void steepCorrection(Scene& s){
    // The angular start falls on one side of a slope. Tracking the
    // chest moves three depth columns onto the supported surface.
    constexpr float eye=.00187f,move=eye-2.f*3.f*.125f/Scene::W;
    for(float z:{.1315f,.1345f}){
        s.reset(1.08f,.225f,49,z,48,false,.325f,move,eye);
        s.cfg.handsStill=false;
        for(int i=0;i<2;++i)s.g.a[i][0]+=s.side*move;
        s.db[s.center-5*s.side]=Scene::mark(.125f,48);
        if(z>.132f){s.bodyCheck("excessive slope correction");continue;}
        s.bodyCheck("tracked slope correction",z,-2);
        s.db[s.center-2*s.side+Scene::W]=Scene::mark(z,32);
        s.bodyCheck("slope corner lost motion");
    }
}

static void moving(Scene& s){
    // Static refinement walks five columns back onto deeper cloth.
    // Reprojecting the angular depth lands close to a cell boundary.
    // At 126 mm the correction crosses that boundary. At 126.2 mm
    // it must lock there, without walking farther.
    constexpr float eye=.00187f;
    for(bool retry:{false,true}){
        const float move=eye-(retry?1.504f*3*.125f/Scene::W:0.f);
        s.reset(1.08f,.225f,49,.125f,48,false,.325f,move,eye);
        s.cfg.handsStill=false;
        for(int i=0;i<2;++i)s.g.a[i][0]+=s.side*move;
        s.db[s.center-5*s.side]=Scene::mark(.21f,48);
        const int last=s.center-s.side;
        if(retry){
            s.db[s.center-2*s.side]=Scene::mark(.126f,48);
            s.db[last]=Scene::mark(.1262f,48);
            s.bodyCheck("corrected moving cell",.1262f,-1);
            s.db[last]=Scene::mark(.128f,48);s.bodyCheck("retry jumps too far");
            s.db[last]=Scene::mark(.1262f,49);s.bodyCheck("retry changes owner");
            s.db[last]=Scene::mark(.1262f,48);
        }else s.bodyCheck("angular proposal",.125f);
        s.pair.j[0].h[3]=18;s.bodyCheck("stale moving fold");
        s.pair.j[0].h[3]=11;
        s.g.a[0][1]+=.001f;s.bodyCheck("grip pair splits");
    }
}

int main(){
    int checks=0,failed=0;
    for(int eye:{-1,1}){
        Scene scene(eye);
        hip(scene,false);hip(scene,true);stationary(scene);travel(scene);parked(scene);rim(scene);clearing(scene);resting(scene);hem(scene);steep(scene);steepCorrection(scene);moving(scene);
        checks+=scene.checks;failed+=scene.failures;
    }
    printf("AFW near layers, %d checks, %d failures\n",checks,failed);
    return failed?1:0;
}
