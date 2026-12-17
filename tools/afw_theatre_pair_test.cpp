// AFW to theatre with no complete new pair. Keep the displayed cameras,
// including a synthetic-only eye that has no native acquisition to repeat.
#include "afw_theatre_pair.h"
#include "afw_source_view.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>

struct Eye {
    bool valid=true,afwSyntheticOnly=false,presentationRectValid=true;
    uint32_t frame=30,imgFrame=30,tex=1,flags=0,imgFlags=0,epoch=5,localOrigin=7;
    uint64_t fence=91;
    struct {uint32_t gen=3;} source;
    GvPose pose{},imgPose{};
    float fov[4]{},imgFov[4]{};
};
struct Chain{int sc;bool everReleased=true,broken=false;};
static void repeatDepth(){
    for(int hz:{40,50,60,72,80,90,100,120,144,165})for(int a:{0,1})for(int e:{0,1})
    for(int n=0;n<23;++n){
        const int64_t t=900000000,period=1000000000ll/hz;
        int64_t time=t+period,interval=period;
        int space=2;
        uint32_t gen=3,epoch=5,origin=7;
        Chain color[2]={{11},{12}},depth[2]={{21},{22}};
        Eye pick[2]{};
        pick[1-a].tex=2;pick[1-a].fence=90;pick[1-a].imgFrame=29;
        afw_handoff::Pair<int,int> last;
        last.finish(true,true,false,t,period,gen,epoch,origin,space,color,depth,true,pick);
        switch(n){
            case 0:break;
            case 1:time=t;break;
            case 2:time+=period;break;
            case 3:++interval;break;
            case 4:++space;break;
            case 5:++gen;break;
            case 6:++epoch;break;
            case 7:++origin;break;
            case 8:color[e].broken=true;break;
            case 9:color[e].sc=50;break;
            case 10:color[e].everReleased=false;break;
            case 11:depth[e].broken=true;break;
            case 12:depth[e].everReleased=false;break;
            case 13:depth[e].sc=50;break;
            case 14:++pick[e].tex;break;
            case 15:++pick[e].fence;break;
            case 16:pick[e].valid=false;break;
            case 17:++pick[e].localOrigin;break;
            case 18:pick[e].imgFlags=GV_SLOT_THEATER;break;
            case 19:++pick[e].epoch;break;
            case 20:++pick[e].source.gen;break;
            case 21:++pick[a].imgFrame;break;
            case 22:last.reset();break;
        }
        assert(last.sameDepthPair(a,time,interval,gen,epoch,origin,space,color,depth,pick)==(n==0));
        assert(!last.sameDepthPair(1-a,time,interval,gen,epoch,origin,space,color,depth,pick));
    }
}
int main(){
    repeatDepth();
    constexpr int64_t t=900000000;
    unsigned accepted=0,refused=0;
    for(int hz:{50,72,80,90,100,120,144,165})for(int eye:{0,1})for(int synthetic:{0,1})
    for(int e:{0,1})for(int n=0;n<38;n++) {
        const auto period=1000000000ll/hz;
        Eye shown[2]{},pick[2]{};
        auto& target=shown[1-eye];
        target.afwSyntheticOnly=synthetic;
        if(!synthetic){target.imgFrame=29;target.tex=2;target.fence=90;}
        shown[0].pose.p[0]=-.032f;shown[1].pose.p[0]=.032f;
        shown[0].fov[1]=.73f;shown[1].fov[1]=.88f;
        for(int j=0;j<2;++j){
            pick[j]=shown[j];
            if(pick[j].afwSyntheticOnly)pick[j].valid=false;
            else afw_source_view::restoreNative(pick[j]);
        }
        Chain color[2]={{11},{12}},depth[2]={{21},{22}};
        afw_handoff::Pair<int,int> last;
        uint32_t gen=3,epoch=6,origin=7;
        int space=2;bool enabled=true,afw=false,owned=true;
        int64_t now=t+period;
        auto finish=[&](bool ok,bool active,bool held,int64_t time,int64_t step,bool both=true){
            last.finish(ok,active,held,time,step,3,5,7,2,color,depth,both,shown);
        };
        auto select=[&](){
            return last.select(enabled,afw,now,gen,epoch,origin,space,color,shown,pick,
                               [&](uint32_t){return owned;});
        };
        finish(true,true,false,t,period);
        assert(last.depthOk(depth));
        switch(n){
            case 0:enabled=false;break;
            case 1:gen++;break;
            case 2:epoch++;break;
            case 3:origin++;break;
            case 4:space++;break;
            case 5:now=t;break;
            case 6:now=t+4*period+1;break;
            case 7:owned=false;break;
            case 8:color[e].everReleased=false;break;
            case 9:color[e].broken=true;break;
            case 10:color[e].sc=color[1-e].sc;break;
            case 11:shown[e].presentationRectValid=false;break;
            case 12:shown[e].localOrigin++;break;
            case 13:shown[e].epoch++;break;
            case 14:shown[e].source.gen++;break;
            case 15:shown[e].valid=false;break;
            case 16:shown[e].flags=GV_SLOT_PRACTICE_TITLE;break;
            case 17:shown[e].tex++;break;
            case 18:shown[e].fence++;break;
            case 19:shown[e].frame++;break;
            case 20:pick[e].valid=true;pick[e].fence++;break;
            case 21:for(auto& p:pick){p.valid=true;p.flags=GV_SLOT_THEATER|GV_SLOT_FLAT;}break;
            case 22:for(auto& p:pick){p.valid=true;p.flags=GV_SLOT_NATIVE;}break;
            case 23:afw=true;break; // ordinary missing depth is not a handoff
            case 24:last.reset();break;
            case 25:finish(true,false,false,t+period,period);break;
            case 26:finish(false,true,false,t,period);break;
            case 27:finish(false,false,true,t,period);break;
            case 28:finish(true,true,false,t,0);break;
            case 29:finish(true,true,false,t,25000001);break;
            case 30:afw=true;pick[1].valid=true;pick[1].epoch=epoch;pick[1].fence=100;
                    pick[1].flags=GV_SLOT_PRACTICE_TITLE|GV_SLOT_THEATER;break;
            case 31:depth[e].broken=true;assert(!last.depthOk(depth));break;
            case 32:depth[e].sc++;assert(!last.depthOk(depth));break;
            case 33:finish(true,true,false,t,period,false);assert(!last.depthOk(depth));break;
            case 34:afw=true;pick[1].valid=true;pick[1].epoch=epoch;pick[1].fence=100;
                    pick[1].flags=GV_SLOT_THEATER;break;
            case 35:now=t+4*period;break;
            case 36:epoch=5;break;
        }
        if(n<31){assert(!select());++refused;continue;}
        assert(select());
        for(int j=0;j<2;++j){
            assert(pick[j].valid && !memcmp(&pick[j].pose,&shown[j].pose,sizeof(GvPose)) &&
                   !memcmp(pick[j].fov,shown[j].fov,sizeof(pick[j].fov)));
        }
        // Successful repeats cannot extend the original timeout.
        finish(true,false,true,now,period);now=t+4*period+1;
        assert(!select());++accepted;
    }
    printf("PASS AFW theatre handoff %u eligible, %u rejected, fixed deadline and both eye identities\n",accepted,refused);
}
