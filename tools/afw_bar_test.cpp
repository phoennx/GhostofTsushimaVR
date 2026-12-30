#include "../mod/src/afwseed.h"
#include "afw_bar_fixture.h"
int main() {
    using namespace afw_bar_test;
    return check([](const Plane &p,int& cases) {
        afwref::Src views[2];
        for(int b=0;b<2;b++) {
            views[b].c={w,h,p.color[b].data()};
            views[b].d={w/p.scale,h/p.scale,p.depth[b].data()};
        }
        afwseed::SCfg cfg;
        cfg.disabled=afw_live::Policy{}.disabled;
        cfg.grid=3;cfg.early=.5f;cfg.worldColorFootprint=true;
        afwref::Out out;afwseed::SStats stats;
        afwseed::warpS(p.k,views[0],views[1],true,true,cfg,out,stats);
        return p.verify([&](int i,int c){return out.c[3*i+c];},
                        [&](int i){return out.d[i];},cases);
    });
}
