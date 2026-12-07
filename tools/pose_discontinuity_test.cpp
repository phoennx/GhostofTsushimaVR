#include "pose_discontinuity.h"
#include <cassert>
#include <cstdio>
#include <limits>
using namespace pose_discontinuity;
static History history;
static float pose[History::joints*16];
int main(){
    for(int rate:{45,60,72,80,90,120,144})for(bool two:{false,true}){
        Sample ok{};
        ok.owner={0x10100,4,655};ok.scene=5;ok.origin=3;ok.support=two;
        ok.node={100,100,0};ok.input={5,10,100};ok.target=ok.hand={10,0,110};ok.mode=1;
        ok.sample=1000000000ull;ok.yaw=.2f;
        auto bad=ok;bad.sample+=1000000000ull/rate;bad.mode=2;bad.input.x+=.2f;
        bad.target.x+=3.1f;bad.hand.x-=317.1f;bad.node.y+=32.6f*100/rate;bad.yaw=1.2f;
        float angle=0;
        auto begin=[&](){
            history.clear();pose[0]=9;
            assert(!history.repair(ok,pose,angle));pose[0]=44;
        };
        begin();assert(history.repair(bad,pose,angle));assert(pose[0]==9 && fabsf(angle+1.f)<.0001f);
        pose[0]=45;assert(history.repair(bad,pose,angle)&&pose[0]==9);
        auto again=bad;again.sample+=1000000000ull/rate;
        assert(!history.repair(again,pose,angle));
        auto bypass=[&](Sample change){begin();assert(!history.repair(change,pose,angle)&&pose[0]==44);};
        auto q=bad;q.node.x+=160;bypass(q);
        q=bad;q.mode=16;bypass(q);
        q=bad;q.owner.model++;bypass(q);
        q=bad;q.owner.joints=634;bypass(q);
        q=bad;q.owner.epoch++;bypass(q);
        q=bad;q.scene++;bypass(q);
        q=bad;q.origin++;bypass(q);
        q=bad;q.support=!two;bypass(q);
        q=bad;q.sample+=100000000ull;bypass(q);
        q=bad;q.hand.x+=300;bypass(q);
        q=bad;q.target.x+=44;bypass(q);
        q=bad;q.input.y+=18;bypass(q);
        q=bad;q.target.z=std::numeric_limits<float>::quiet_NaN();bypass(q);
    }
    puts("PASS transition outlier, stereo replay, tracking, native motion and teleport guards");
}
