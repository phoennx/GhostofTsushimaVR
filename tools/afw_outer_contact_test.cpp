// An empty ray just beyond the other camera and an elbow under a
// stationary grip require distinct evidence for the held foreground.
#include "afw_near_fixture.h"

using namespace near_fixture;

static void outside(Scene& s){
    s.reset(1.23f,.135f,48,.1015f,48,false,.325f,3*.1f/Scene::W);
    s.k[16]=-1.16f;s.k[17]=1.16f;
    s.db[s.center]=Scene::mark(.119f,16);
    auto probe=[&](const char* label,bool expected=false,bool local=false,bool remote=false){
        f2 a{},b{};f3 rgb{};float z=0;int use=0;
        bool got=clippedSheet(s.cam,s.F,s.B,s.cfg,s.t,rgb,z,a,b,use,local,remote);
        s.check(label,got==expected && (!got || (use==2 && fabsf(z-.1015f)<.00002f &&
            s.B.dx(b.x)==s.x+s.side && s.B.dy(b.y)==Scene::H/2 && rgb.y>.999f && rgb.x<.001f)));
    };
    probe("empty outer cut",true);
    probe("local evidence already available",false,true);
    probe("remote evidence already available",false,false,true);
    s.cfg.surfaceAgeMs=18;probe("late outer cut");s.cfg.surfaceAgeMs=11;
    s.g.mask=1;probe("only one grip");s.g.mask=3;
    s.cfg.ownership=4;probe("no material ownership");s.cfg.ownership=12;
    s.pair.j[3].f[3]=1;probe("active blade");s.pair.j[3].f[3]=0;
    for(int col=1;col<=2;++col)for(int row=-1;row<=1;++row){
        auto& d=s.db[s.center+s.side*col+Scene::W*row];
        d=Scene::mark(.1015f,49);probe("partial outer contact");
        d=Scene::mark(.1045f,48);probe("split outer contact");
        d=Scene::mark(.1015f,48);
    }
    s.pair.j[2].h[0]=s.pair.j[2].f[0];probe("stationary hole");
}

static void elbow(Scene& s,bool retry){
    s.reset(0,.269f,32,.251f,33,true);
    s.k[0]=s.side*.064f;s.projectFresh();
    Cand h{};h.ok=h.have=h.fg=true;h.err=0;h.su=s.t;h.tz=h.sz=.251f;
    const f3 p=s.rayD*h.sz;
    auto& arm=s.pair.j[s.side>0?4:5];
    arm.f[3]=1;
    arm.f[0]=arm.h[0]=p.x;arm.f[1]=arm.h[1]=p.y;arm.f[2]=arm.h[2]=p.z;
    float z=0;f2 uv{};
    if(!mapToCam(s.cam,p,CA_,uv,z)||!inside(uv)){s.check("elbow projection",false);return;}
    const int at=s.F.dx(uv.x)+Scene::W*s.F.dy(uv.y);
    const int contact=at+(retry?2*s.side:0);
    const float fold=retry?.2508f:.2485f;
    s.f.err=retry?.736f:0;
    s.da[at]=Scene::mark(.269f,33);
    s.da[contact]=s.db[s.center+s.side]=Scene::mark(fold,33);
    auto probe=[&](const char* label,bool expected=false){
        bool got=gripContact(s.cam,s.F,s.B,s.cfg,s.t,s.f,h,true);
        s.check(label,got==expected);
    };
    probe(retry?"alternate elbow fold":"stationary elbow",true);
    s.da[contact]=Scene::mark(fold,32);probe("unmarked inner fold");
    s.da[contact]=Scene::mark(.263f,33);probe("backing at fold");
    s.da[contact]=Scene::mark(fold,33);
    s.db[s.center+s.side]=Scene::mark(.253f,33);probe("inside deeper than rim");
    s.db[s.center+s.side]=Scene::mark(fold,33);
    s.db[s.center+Scene::W]=Scene::mark(.25f,32);
    probe("one rim witness",true);
    s.db[s.center-Scene::W]=Scene::mark(.255f,33);probe("both rim witnesses missing");
    s.db[s.center+Scene::W]=Scene::mark(.251f,33);
    s.pair.j[0].h[3]=18;probe("late elbow");s.pair.j[0].h[3]=11;
    arm.h[0]+=.0003f;probe("moving arm");arm.h[0]=arm.f[0];
    arm.q[2]=.0004f;probe("turning arm");arm.q[2]=0;
    s.k[20]=.0001f;probe("moving destination");s.k[20]=0;
    s.cfg.handsStill=false;probe("moving grip");s.cfg.handsStill=true;
    s.f.err=.27f;probe("ambiguous refinement");
}

int main(){
    int checks=0,failed=0;
    for(int eye:{-1,1}){
        Scene scene(eye);
        outside(scene);elbow(scene,false);elbow(scene,true);
        checks+=scene.checks;failed+=scene.failures;
    }
    printf("AFW outer contact, %d checks, %d failures\n",checks,failed);
    return failed?1:0;
}
