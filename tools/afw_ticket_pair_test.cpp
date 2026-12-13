#include <initializer_list>
#include <cassert>
#include <cstdio>
#include "../mod/src/afw_ticket_pair.h"
#include "../mod/src/afwmath.h"

static void locate(float yaw,GvPose (&eye)[2],float shift=0) {
    for(int k=0;k<2;k++) {
        const float cant=k?.055f:-.055f,ipd=k?.032f:-.032f;
        eye[k]={};
        eye[k].q[1]=std::sin(.5f*(yaw+cant)); eye[k].q[3]=std::cos(.5f*(yaw+cant));
        eye[k].p[0]=.9f+shift+ipd*std::cos(yaw);
        eye[k].p[1]=1.4f;
        eye[k].p[2]=-.5f-shift-ipd*std::sin(yaw);
    }
}
static GvPose derive(const GvPose& src,const GvPose (&eyes)[2],int a) {
    return afw::otherEye(src,eyes[a].q,eyes[a].p,eyes[1-a].q,eyes[1-a].p);
}
int main() {
    using namespace afw_ticket_pair;
    History h;
    GvPose original[2]{},live[2]{};
    float fov[2][4]={{-.94f,.71f,.78f,-.96f},{-.71f,.94f,.78f,-.96f}};
    locate(.211f,original);h.publish(91,3,original,fov);
    int oldMiss=0,reused=0;
    for(int a=0;a<2;a++)for(int rebased=0;rebased<2;rebased++) {
        const auto* p=h.find(91,3,a,original[a],fov[1-a]);assert(p);
        auto src=original[a];src.p[0]+=rebased*.08f;
        const auto wanted=derive(src,p->eye,a);
        const auto baseline=derive(original[a],original,a);
        if(rebased)assert(std::abs(wanted.p[0]-baseline.p[0]-.08f)<.00001f);
        for(int hz:{72,80,90,120,144})for(int i=0;i<hz;i++) {
            locate(i*1.7f/hz,live,i*.2f/hz);
            const auto prev=derive(src,live,a);
            oldMiss+=std::memcmp(&wanted,&prev,sizeof wanted)!=0;
            assert(subpixel(wanted,prev,p->fov[1-a],.05f,2208,2208));
            const auto target=derive(src,p->eye,a);
            assert(!std::memcmp(&wanted,&target,sizeof wanted));++reused;
        }
        auto moved=wanted;moved.p[0]+=.001f;
        assert(!subpixel(wanted,moved,p->fov[1-a],.05f,2208,2208));
        moved=wanted;for(float &v:moved.q)v=-v;
        assert(subpixel(wanted,moved,p->fov[1-a],.05f,2208,2208));
        moved.q[1]+=.001f;assert(!subpixel(wanted,moved,p->fov[1-a],.05f,2208,2208));
        assert(!subpixel(wanted,wanted,p->fov[1-a],0,2208,2208));
        assert(!h.find(91,2,a,original[a],fov[1-a]));
        assert(!h.find(91,3,a,original[1-a],fov[1-a]));
        assert(!h.find(91,3,a,original[a],fov[a]));
    }
    // The game may have rendered from the first of Turbo's two locates.
    locate(.215f,live,.001f);
    h.publish(91,3,live,fov);
    for(int a=0;a<2;++a) {
        auto* first=h.find(91,3,a,original[a],fov[1-a]);
        auto* latest=h.find(91,3,a,live[a],fov[1-a]);
        assert(first && latest && first!=latest);
        for(int w:{2064,2208,3840}) {
            const auto oldTarget=derive(original[a],first->eye,a);
            const auto newTarget=derive(original[a],latest->eye,a);
            assert(subpixel(oldTarget,newTarget,fov[1-a],.05f,w,2208));
            auto moved=newTarget;moved.p[0]+=.0005f;
            assert(!subpixel(oldTarget,moved,fov[1-a],.05f,w,2208));
        }
        assert(!h.find(91,3,a,original[a],fov[a]));
    }
    h.publish(91,4,live,fov);
    assert(!h.find(91,3,0,original[0],fov[1]));
    assert(!h.find(91,4,0,original[0],fov[1]));
    h.publish(219,4,original,fov);assert(!h.find(91,4,0,live[0],fov[1]));
    assert(!h.find(0,3,0,original[0],fov[1]));
    assert(oldMiss>reused/2);
    printf("Canted eyes, 72-144Hz, both rebases: %d/%d drifting destination keys before; zero after. IPD, origin, pose, ticket, FOV changes rejected.\n",oldMiss,reused);
}
