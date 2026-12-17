#include "../mod/src/afw_layer_lease.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>

static GvShared storage,*S=&storage;
static int texGen=5;
struct Fence {uint64_t done=0;uint64_t GetCompletedValue(){return done;}} fence;
static Fence *ownFence=&fence;
#include "../mod/src/host_image_leases.inc"

using afw_layer_lease::Source;
using borrowed_images::owns;
constexpr unsigned base=GV_TEXCOUNT;
static Source a{5,8,301,1,40,40};
static unsigned claims,uses,drops;
static void reset() {
    *S={};S->texGen=5;S->renderEpoch=8;fence={};
    for(auto& e:borrowed_images::entries)e={};
    claims=uses=drops=0;
}
static void publish(unsigned i,unsigned flag=GV_LAYER_HERO,uint64_t f=40) {
    auto& x=S->layer[i];gvWriteBegin(&x.seq);
    x.tex=i;x.gen=a.generation;x.frameA=a.frame;x.fence=f;x.eyeA=a.eye;x.eyeB=1-a.eye;
    x.w=640;x.h=480;x.nearM=.1f;x.flags=flag;x.poseB.q[3]=1;
    gvWriteEnd(&x.seq);
}
static auto selectLayer(unsigned mask=GV_LAYER_HERO,int race=0,bool keep=false,Source source=a) {
    return afw_layer_lease::select(S,source,mask,
        [&](const GvLayer& x){
            if(race==9)++S->renderEpoch;
            return race!=7 && x.w && x.h && x.nearM>0;
        },
        [&](unsigned i){
            assert(i>=base && i<base+GV_LAYCOUNT);++claims;
            auto &x=S->layer[i-base];
            if(race==1)publish(i-base,GV_LAYER_HERO,42);
            if(race==2){gvWriteBegin(&x.seq);x.tex=0;gvWriteEnd(&x.seq);}
            if(race==3){gvWriteBegin(&x.seq);x.poseB.p[0]=.12f;gvWriteEnd(&x.seq);}
            if(race==4)gvWriteBegin(&x.seq); // torn publication
            bool ok=borrowed_images::take(i);
            if(race==5)++S->renderEpoch;
            if(race==6)++S->texGen;
            if(race==8)S->imageLease[i]=image_lease::token(6,image_lease::Writer);
            return ok;
        },owns,[&](unsigned i){++drops;borrowed_images::dropUnread(i);},
        [&](unsigned i){++uses;borrowed_images::use(i,keep||borrowed_images::entries[i].keep);});
}
static unsigned writable() {
    unsigned count=0;uint32_t next=0;
    GvWriteLease one(S),two(S),three(S);
    for(auto* p:{&one,&two,&three})count+=p->reserve(next,base,GV_LAYCOUNT)>=0;
    return count;
}
int main(){
    reset();
    assert(!selectLayer().any&&!claims&&writable()==3); // mask only
    for(unsigned i=0;i<3;++i)publish(i,GV_LAYER_HERO,i+30);
    auto stale=selectLayer();
    assert(stale.any&&!stale.matched&&!claims&&writable()==3);
    for(auto flag:{GV_LAYER_TRANS,GV_LAYER_NEAR,GV_LAYER_HERO}){
        reset();publish(0,flag,39);publish(1,flag);publish(2,flag,41);
        assert(selectLayer(flag==GV_LAYER_HERO?GV_LAYER_TRANS|GV_LAYER_NEAR:GV_LAYER_HERO).index<0&&!claims);
        auto r=selectLayer(flag);
        assert(r.index==1&&r.layer.eyeA==1&&r.layer.frameA==301&&r.layer.fence==40);
        assert(claims==1&&uses==1&&!drops&&owns(base+1)&&writable()==2);
        borrowed_images::submitted(31);
        borrowed_images::begin();
        assert(owns(base+1)&&writable()==2);
        assert(selectLayer(flag,7).index<0&&!drops&&owns(base+1));
        fence.done=31;borrowed_images::retire();
        assert(!owns(base+1)&&writable()==3);
    }
    for(int race=1;race<=9;++race){
        reset();publish(2);
        assert(selectLayer(GV_LAYER_HERO,race).index<0&&claims==1&&!uses&&drops==1);
        assert(!owns(base+2));
        if(race==8)assert(uint64_t(S->imageLease[base+2])==image_lease::token(6,image_lease::Writer));
        else assert(!S->imageLease[base+2]);
    }
    reset();publish(2);
    assert(borrowed_images::take(base+2));
    assert(selectLayer(GV_LAYER_HERO,3).index<0&&!drops&&owns(base+2)); // prior CPU reader
    assert(selectLayer(GV_LAYER_HERO,0,true).index==2);
    assert(selectLayer(GV_LAYER_HERO,7).index<0&&!drops&&owns(base+2)); // active GPU reader
    assert(selectLayer().index==2&&borrowed_images::entries[base+2].keep);
    reset();publish(2);
    {
        uint32_t next=2;
        GvWriteLease writer(S);assert(writer.reserve(next,base,GV_LAYCOUNT)==2);
        assert(selectLayer().index<0&&claims==1&&!drops&&!uses);
        assert(uint64_t(S->imageLease[base+2])==image_lease::token(5,image_lease::Writer));
    }
    assert(writable()==3);
    for(int bad=0;bad<9;++bad){
        reset();publish(1);auto src=a;
        switch(bad){
        case 0:++src.generation;break;case 1:++src.epoch;break;case 2:++src.frame;break;
        case 3:src.eye=0;break;case 4:src.completed=UINT64_MAX;break;case 5:src.completed=39;break;
        case 6:S->layer[1].tex=0;break;case 7:S->layer[1].eyeB=1;break;case 8:S->layer[1].seq=3;break;
        }
        assert(selectLayer(GV_LAYER_HERO,0,false,src).index<0&&!claims&&writable()==3);
    }
    puts("PASS AFW layer leases, mask only, hero, transparency, near, stale, generation, epoch, races, retained GPU readers");
}