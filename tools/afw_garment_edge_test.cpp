// A partially covered outer guide must keep the measured held collar
// without moving its center across an unsupported depth footprint.
#include "afw_near_fixture.h"
using namespace near_fixture;

static void edge(Scene& s) {
    constexpr float z=.18f,shift=.002f;
    // A torso shift of .596 guide texel relative to camera motion
    // puts the projected center close to the next cell boundary.
    constexpr float eye=shift-.596f*(3.f*z)/Scene::W;
    s.reset(1.28f,z,49,z,49,false,.18f,shift,eye);
    s.cfg.handsStill=false;
    s.f.ok=false;
    auto* j=s.pair.j;
    for(int i:{0,1,2,4,5})j[i].f[3]=1;
    j[0].f[0]=-.9f;j[1].f[0]=.9f;
    const f3 p=s.rayD*z;
    j[2].f[1]=j[2].h[1]=p.y-.18f;
    j[2].f[0]-=s.side*.25f;j[2].h[0]-=s.side*.25f;
    Cand h{};h.have=h.ok=h.fg=true;h.sz=h.tz=z;h.err=0;
    h.su=s.t;h.su.x+=s.side*3.f/Scene::W;
    auto trial=[&](const char* label,bool patch) {
        const f2 uv=garmentEdge(s.cam,s.F,s.B,s.cfg,s.f,h,s.t);
        const float step=(uv.x-s.t.x)*Scene::W*s.side;
        s.check(label,patch ? step>.43f && step<.5f && s.B.dx(uv.x)==s.x :
                              uv.x==h.su.x && uv.y==h.su.y);
    };

    // Keep the original footprint when the adjusted color would
    // cross a guide boundary, even on a continuous depth sheet.
    for(float sgn:{-1.f,1.f})for(float radius:{.42f,.596f,.84f}) {
        const float cell=sgn*radius;
        s.k[20]=s.side*(shift-cell*(3.f*z)/Scene::W);
        s.db[s.center+2*s.side]=Scene::mark(z,49);
        s.db[s.center-2*s.side]=Scene::mark(z,49);
        const f2 c=garmentEdge(s.cam,s.F,s.B,s.cfg,s.f,h,s.t);
        const float step=(c.x-s.t.x)*Scene::W*s.side;
        const bool crosses=radius==.596f;
        const float expected=cell*(crosses?.75f:.875f);
        s.check(crosses?"hold original cell":"track same cell",fabsf(step-expected)<.001f);
        // A partially covered corner of that original footprint
        // blocks both color coordinates regardless of adjustment.
        const int owner=s.B.dx(s.t.x+cell*.75f*s.side/Scene::W);
        const int column=s.center+owner-s.x;
        s.db[column+Scene::W]=Scene::mark(z,50);
        trial("partial neighbor blocks both coordinates",false);
        s.db[column+Scene::W]=Scene::mark(z,49);
    }
    s.k[20]=s.side*eye;
    s.db[s.center+2*s.side]=Scene::mark(z,50);
    trial("outer coverage change",true);
    s.db[s.center+2*s.side]=Scene::mark(z+.003f,49);
    trial("outer depth change",true);
    s.db[s.center+s.side]=Scene::mark(z,50);
    trial("partial on actual ring",false);
    s.db[s.center+s.side]=Scene::mark(z+.003f,49);
    trial("depth step on actual ring",false);
    s.db[s.center+s.side]=Scene::mark(z,49);
    s.f.ok=true;
    trial("fresh in view",false);
    s.f.ok=false;
    j[3].f[3]=1;
    trial("blade drawn",false);
    j[3].f[3]=0;
    j[0].h[3]=18;
    trial("late frame",false);
    j[0].h[3]=11;
    j[2].h[0]+=s.side*.001f;
    trial("independent motion",false);
}

int main(){
    int n=0,fail=0;
    for(int side:{-1,1}) {
        Scene scene(side);
        edge(scene);
        n+=scene.checks;fail+=scene.failures;
    }
    printf("AFW outer garment, %d checks, %d failures\n",n,fail);
    return fail ? 1 : 0;
}
