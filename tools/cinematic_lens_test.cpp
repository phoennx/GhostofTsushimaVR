#include "../mod/src/cinematic_lens.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
#include <limits>

// Compare the relative variable-lens CoC scale against an unchanged shot.
// At constant sensor size/aspect the focal length varies as 1/tan(FOV/2).
static double scale(double fov) {
    const double focal=1.0/std::tan(fov*0.5);
    return focal*focal/(300.0-focal);
}

int main() {
    using namespace cinematic_lens;
    particle_fov::AuthoredFov owned;
    constexpr float live=2.1991148f;
    const auto lens=[&](float angle,bool coc=true,bool stereo=true,bool scene=true) {
        return lensInput(owned,10,angle,coc,stereo,scene);
    };
    assert(!shot(0,false,false,0,false));
    assert(shot(0,true,false,0,false) && shot(0,false,true,0,false));
    assert(shot(1,false,false,0,false) && shot(0,false,false,5,false));
    assert(shot(0,false,false,6,false) && shot(0,false,false,12,false));
    assert(!shot(0,true,true,12,true) && !shot(2,true,true,12,false) && !shot(3,true,true,12,false));
    assert(lens(live)==live);
    for(float shotAngle : {0.718f, 0.797f, 1.0f}) {
        owned.remember(10,shotAngle,live);
        for(int eye=0;eye<2;++eye) {
            assert(lens(live)==shotAngle);
            assert(scale(lens(live))==scale(shotAngle));
            assert(scale(live)<0.09*scale(shotAngle));
        }
        assert(lensInput(owned,11,live,true,true,true)==live);
        assert(lens(live,false)==live && lens(live,true,false)==live && lens(live,true,true,false)==live);
        assert(lens(0.74f)==0.74f); // a newer native write wins
        assert(owned.forSimulation(10,live)==shotAngle); // particle repair still owns the same pair
    }
    owned.forget(10);
    assert(lens(live)==live);
    owned.remember(10,std::numeric_limits<float>::quiet_NaN(),live);
    assert(lens(live)==live);
    std::puts("PASS variable cinematic lens: both eyes, shot changes, ownership, flat and gameplay exclusions");
}
