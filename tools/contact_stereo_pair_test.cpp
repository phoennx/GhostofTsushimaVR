#include "../mod/src/contact_stereo.h"
#include <cassert>
#include <cstdio>

int main() {
    using namespace contact_stereo;
    assert(frozenView(true,-1));   // frozen alternate-eye tick
    assert(frozenView(false,1));   // native right eye within the same tick
    assert(!frozenView(false,-1) && !frozenView(false,0));
    std::array<float,16> node{};
    node[0]=node[5]=node[10]=node[15]=1;
    std::array<float,64> raw{};
    for (size_t i=0;i<4;++i) std::memcpy(raw.data()+i*16,node.data(),sizeof(node));
    auto shown=raw;
    shown[12]=.35f; shown[28]=-.17f;
    Tick tick{{42,7,4},100,3};
    GripTarget support;
    const float left[3]={1.f,2.f,-1.f}, right[3]={1.25f,2.f,-1.5f};
    support.remember(tick,node.data(),left,right,-2.75f);
    float seat=0;
    auto secondGoal=std::array<float,3>{1.f,2.f,-1.f};
    auto sameAxes=node;sameAxes[4]=-0.f;sameAxes[12]=.25f;
    assert(support.apply(tick,sameAxes.data(),secondGoal.data(),&seat));
    assert(seat==-2.75f);
    for(unsigned i=0;i<3;++i)assert(secondGoal[i]==right[i]);
    auto stale=tick;++stale.simulation;
    seat=0;
    assert(!support.apply(stale,node.data(),secondGoal.data(),&seat) && seat==0.f);
    sameAxes[0]=.5f;assert(!support.apply(tick,sameAxes.data(),secondGoal.data()));
    Pair pair;
    pair.remember(tick,node.data(),raw.data(),shown.data(),true,false);
    for (bool alternate : {false,true}) {
        assert(frozenView(alternate,alternate?-1:1));
        auto second=raw;
        second[47]=.7f; // an unrelated native attachment has its own render state
        assert(pair.show(tick,node.data(),second.data())==Replay::Applied);
        assert(second[12]==shown[12] && second[28]==shown[28] && second[47]==.7f);
        assert(pair.show(tick,node.data(),second.data())==Replay::Identical);
    }
    // Matrix multiplication and axis reflection can give either sign to an exact
    // zero. Geometry and the driven joint remain identical in the partner eye.
    for (bool alternate : {false,true}) {
        assert(frozenView(alternate,alternate?-1:1));
        auto zeroNode=node;
        zeroNode[4]=-0.0f;
        auto second=raw;
        second[1]=-0.0f;
        assert(pair.show(tick,zeroNode.data(),second.data())==Replay::Applied);
        assert(second[12]==shown[12] && second[28]==shown[28]);
        second[1]=1e-8f;
        assert(pair.show(tick,zeroNode.data(),second.data())==Replay::DifferentPose);
    }
    auto mixed=shown; mixed[12]=raw[12]; mixed[28]=.6f;
    // A fresh wrist and an already-corrected palm can both drift on the same
    // partner job. Replay the primary result exactly without changing the head.
    for (bool alternate : {false,true}) {
        assert(frozenView(alternate,alternate?-1:1));
        auto rebuilt=raw;
        rebuilt[12]+=.01f;
        rebuilt[28]=shown[28];rebuilt[30]+=.015f;
        rebuilt[44]=4.f;
        auto expected=shown;expected[44]=4.f;
        assert(pair.show(tick,node.data(),rebuilt.data())==Replay::Applied && rebuilt==expected);
        assert(pair.show(tick,node.data(),rebuilt.data())==Replay::Identical);
        rebuilt[28]+=.01f;
        assert(pair.show(tick,node.data(),rebuilt.data())==Replay::Applied && rebuilt==expected);
        rebuilt=raw;rebuilt[12]=.01f;rebuilt[29]=rebuilt[30]=.016f;
        auto unchanged=rebuilt;
        assert(pair.show(tick,node.data(),rebuilt.data())==Replay::DifferentPose && rebuilt==unchanged);
        auto shifted=node;shifted[12]=.0001f;rebuilt=raw;
        assert(pair.show(tick,shifted.data(),rebuilt.data())==Replay::DifferentPose && rebuilt==raw);
        auto other=tick;++other.world;
        assert(pair.show(other,node.data(),rebuilt.data())==Replay::Unavailable && rebuilt==raw);
        assert(pair.show(stale,node.data(),rebuilt.data())==Replay::Unavailable && rebuilt==raw);
    }
    assert(pair.show(tick,node.data(),mixed.data())==Replay::DifferentPose && mixed[12]==raw[12]);
    auto newRoot=node; newRoot[13]=.2f;
    assert(pair.show(tick,newRoot.data(),mixed.data())==Replay::DifferentPose);
    auto next=tick; ++next.simulation;
    pair.remember(next,newRoot.data(),shown.data(),shown.data(),false,true);
    mixed=raw;
    assert(pair.show(next,newRoot.data(),mixed.data())==Replay::Applied && mixed==shown);
    pair.remember(tick,node.data(),raw.data(),raw.data(),false,false);
    assert(pair.show(next,newRoot.data(),mixed.data())==Replay::Identical);
    auto respawn=next; ++respawn.actor.epoch;
    assert(pair.show(respawn,newRoot.data(),mixed.data())==Replay::Unavailable);
    ++next.simulation;
    pair.remember(next,newRoot.data(),raw.data(),raw.data(),false,false);
    assert(pair.show(next,newRoot.data(),raw.data())==Replay::Identical);
    pair.clear();
    assert(pair.show(next,newRoot.data(),raw.data())==Replay::Unavailable);
    std::puts("stereo contact: AER and native partners share corrected joints, copies, tracking ticks and actor epochs passed");
}
