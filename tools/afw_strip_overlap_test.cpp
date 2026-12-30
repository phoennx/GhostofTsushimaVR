// Keep near armor just inside the opposite camera only with both
// local projections, both adjacent held texels and a shared endpoint.
#include "afw_near_fixture.h"

using namespace near_fixture;

static void overlap(Scene& s){
    constexpr float z=.104f;
    s.reset(.863f,.191f,32,z,49,true);
    // Aim upright and update the fresh candidate.
    for(int i=0;i<3;++i){
        auto* p=s.k+20*i;
        p[9]=p[14]=1;p[10]=p[13]=0;
    }
    s.rayD=rotR(s.cam,CD_,ray(s.cam,CD_,s.t));s.projectFresh();
    for(int i:{0,1,4,5})s.pair.j[i].f[3]=1;
    Cand h=s.f;h.su=s.t;h.sz=h.tz=z;
    f2 uv{};float expected=0;
    if(!mapToCam(s.cam,s.rayD*z,CA_,uv,expected) || !inside(uv)){
        s.check("direct projection",false);return;
    }
    const int row=s.F.dy(uv.y),x=s.F.dx(uv.x);
    const int end=s.side>0?Scene::W-1:0;
    if(abs(x-end)<3 || abs(x-end)>15){s.check("overlap width",false);return;}
    auto& direct=s.da[row*Scene::W+x];
    auto& edge=s.da[row*Scene::W+end];
    auto& neighbor=s.da[row*Scene::W+end-s.side];
    direct=edge=neighbor=Scene::mark(z,49);
    auto probe=[&](const char* title,bool valid=false){
        s.check(title,stillStrip(s.cam,s.F,s.B,s.cfg,s.f,h,s.t)==valid);
    };
    probe("supported near overlap",true);
    h.err=.01f;probe("held ray shifted at the silhouette");h.err=0;
    direct=Scene::mark(z,33);probe("motion disagrees");
    direct=Scene::mark(z,48);probe("coverage disagrees");
    direct=Scene::mark(z,17);probe("missing actor");
    direct=Scene::mark(z+.001f,49);probe("direct depth farther");
    direct=Scene::mark(z-.001f,49);probe("direct depth nearer");
    direct=Scene::mark(z,49);
    for(int dx:{-1,1}){
        auto& local=s.db[s.center+dx];
        local=Scene::mark(z+.001f,49);probe("held neighbor farther");
        local=Scene::mark(z,48);probe("held neighbor coverage disagrees");
        local=Scene::mark(z,49);
    }
    edge=Scene::mark(z,0);probe("missing common end");edge=Scene::mark(z,49);
    neighbor=Scene::mark(z+.004f,49);probe("split common end");neighbor=Scene::mark(z,49);
    s.f.tz=z+.046f;probe("insufficient layer separation");s.f.tz=.191f;
    s.cfg.handsStill=false;probe("moving hand");s.cfg.handsStill=true;
    s.pair.j[0].h[3]=35;probe("stale hand");s.pair.j[0].h[3]=11;
    s.k[20]=.00051f;probe("eye moved");
}

int main(){
    int checks=0,failures=0;
    for(int side:{-1,1}){
        Scene scene(side);
        overlap(scene);
        checks+=scene.checks;failures+=scene.failures;
    }
    printf("AFW near strip, %d checks, %d failures\n",checks,failures);
    return failures?1:0;
}
