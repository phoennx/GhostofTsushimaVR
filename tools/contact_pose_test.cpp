#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "../mod/src/contact_pose.h"
using namespace contact_pose;
static void check(bool value,const char *name){if(!value){fprintf(stderr,"FAIL: %s\n",name);exit(1);}}
static constexpr int count=14;
struct Rig {
    float pose[count*16]{},node[16]{};
    int16_t parents[count]{-1,0,1,2,3,4,4,0,7,8,9,10,0,0};
    fbik::Arm arms[2];uint16_t item[1]{12};Held held[2]{{},{item,1}};
    Rig(){
        const float p[count][3]={{0,0,100},{0,20,140},{0,25,140},{25,40,125},{50,30,120},{56,30,120},{52,32,120},
            {0,-20,140},{0,-25,140},{25,-40,125},{50,-30,120},{56,-30,120},{52,-30,120},{0,0,160}};
        for(int j=0;j<count;++j){for(int k=0;k<4;++k)pose[j*16+k*5]=1;memcpy(pose+j*16+12,p[j],12);}
        for(int k=0;k<4;++k)node[k*5]=1;
        for(unsigned h=0;h<2;++h){
            auto &a=arms[h];a.clav=h?7:1;a.sh=h?8:2;a.el=h?9:3;a.hand=h?10:4;
            for(unsigned part=0;part<4;++part){
                const int roots[4]={a.clav,a.sh,a.el,a.hand};
                a.nSub[part]=fbik::subtree(parents,count,roots[part],a.sub[part],fbik::MAXSUB);
            }
        }
    }
};
static V p(const float *pose,int j){const auto x=fbik::P(pose,j);return {x[0],x[1],x[2]};}
static V worldDelta(const float *node,V d){return {
    (node[0]*d.x+node[4]*d.y+node[8]*d.z)/100,
    (node[1]*d.x+node[5]*d.y+node[9]*d.z)/100,
    (node[2]*d.x+node[6]*d.y+node[10]*d.z)/100};}
static contact_runtime::Output correction(V delta){
    contact_runtime::Output o;for(unsigned h=0;h<2;++h){o.valid[h]=true;o.translation[h]=delta;}return o;
}
int main(){
    Workspace work;contact_runtime::Output off;
    check(work.apply(nullptr,0,nullptr,nullptr,nullptr,nullptr,0,0,off,false).accepted,"off does not inspect a rig");
    for(float scale:{.6f,1.f,1.5f}){
        Rig rig;const Rig before=rig;
        // Rotated and uniformly scaled game node; world metres are not model cm.
        rig.node[0]=0;rig.node[1]=scale;rig.node[4]=-scale;rig.node[5]=0;rig.node[10]=scale;
        rig.node[12]=10000;rig.node[13]=20000;rig.node[14]=30000;
        auto c=correction({0,-.035f,.015f});
        const auto result=work.apply(rig.pose,count,rig.parents,rig.arms,rig.held,rig.node,100,.2f,c,true);
        check(result.accepted&&result.moved[0]&&result.moved[1],"two-hand translation applied at adult/child node scales");
        for(int j:{4,5,6,10,11,12}){
            check(!memcmp(rig.pose+j*16,before.pose+j*16,12*sizeof(float)),"hand/fingers/item retain exact basis and scale");
            check(length(sub(worldDelta(rig.node,sub(p(rig.pose,j),p(before.pose,j))),c.translation[1]))<1e-5f,"hand and item receive same world translation");
        }
        for(int j:{0,1,7,13})check(!memcmp(rig.pose+j*16,before.pose+j*16,64),"root, clavicles and head remain byte-identical");
        for(const auto &a:rig.arms){
            check(fabsf(length(sub(p(rig.pose,a.sh),p(rig.pose,a.el)))-length(sub(p(before.pose,a.sh),p(before.pose,a.el))))<.001f,"upper arm does not grow or shrink");
            check(fabsf(length(sub(p(rig.pose,a.el),p(rig.pose,a.hand)))-length(sub(p(before.pose,a.el),p(before.pose,a.hand))))<.001f,"forearm does not grow or shrink");
        }
        check(length(sub(sub(p(rig.pose,4),p(rig.pose,12)),sub(p(before.pose,4),p(before.pose,12))))<.0001f,"support grip remains fixed relative to held item");
    }
    for(unsigned failure=0;failure<7;++failure){
        Rig rig;float before[count*16];memcpy(before,rig.pose,sizeof before);
        auto c=correction({-.03f,0,.01f});
        if(failure==0)c.translation[1]={.7f,0,0}; // right fails after left solved
        if(failure==1)c.translation[1].x+=.01f; // inconsistent joined correction
        if(failure==2)--rig.arms[1].nSub[3]; // lost hand descendant
        if(failure==3)rig.item[0]=4; // held-item set aliases the other hand
        if(failure==4)rig.node[0]=2; // shear/nonuniform scale unsupported
        if(failure==5)rig.parents[4]=4; // corrupt cyclic hierarchy
        if(failure==6)c.translation[1].x=std::numeric_limits<float>::quiet_NaN();
        const auto result=work.apply(rig.pose,count,rig.parents,rig.arms,rig.held,rig.node,100,0,c,failure!=0);
        check(!result.accepted,"invalid ownership/transform or unreachable group refused");
        check(!memcmp(before,rig.pose,sizeof before),"failure rolls back whole group including earlier solved hand");
    }
    {
        Rig grip;std::vector<float> safe(grip.pose,grip.pose+count*16),heldPose;
        for(int joint:{2,3,4,5,6,8,9,10,11,12})grip.pose[joint*16+12]+=3;
        grip.pose[13*16+13]+=9; // an unrelated joint must retain its current animation
        const float angle=.5f,axis[3]={0,0,1};float pivot[3];
        memcpy(pivot,grip.pose+10*16+12,sizeof(pivot));const uint16_t driven[]={10,11,12};
        fbik::moveSet(grip.pose,driven,3,fbik::axisAngle(axis,angle),pivot);
        check(work.retainGrasp(heldPose,grip.pose,safe,count,grip.parents,grip.arms,grip.held,1,true,grip.node,100),
              "both hands can retain one verified hilt and follow their current shoulders");
        for(int joint:{4,10,12}){
            check(!memcmp(heldPose.data()+joint*16,safe.data()+joint*16,12*sizeof(float)),
                  "each held wrist and the hilt retain their basis");
            check(std::fabs(heldPose[joint*16+12]-safe[joint*16+12]-3)<.0001f,"both grips carry the same displacement");
        }
        check(!memcmp(heldPose.data()+13*16,grip.pose+13*16,64),"unrelated current animation retained");
        grip.pose[2*16+12]+=5;
        check(!work.retainGrasp(heldPose,grip.pose,safe,count,grip.parents,grip.arms,grip.held,1,true,grip.node,100),
              "incompatible shoulder changes cannot tear apart the support grip");
    }
    {
        Rig grip;std::vector<float> previous(grip.pose,grip.pose+count*16),seed;
        // A swept, shared grip can be reachable with today's link lengths
        // but lie just outside the maximum translation of the support wrist.
        // E.g. Dec 13 crossover at 45 Hz: 75.17 cm on one side, 48.13 on the other.
        for(int j:{4,5,6})previous[j*16+12]-=75.17f;
        for(int j:{10,11,12})previous[j*16+12]-=48.13f;
        const V freePlane{};
        check(!work.retainWorldGrasp(seed,grip.pose,previous,count,grip.parents,grip.arms,grip.held,1,true,grip.node,grip.node,100,0),
              "a retained world anchor cannot override the correction bound");
        check(work.retainWorldGrasp(seed,grip.pose,previous,count,grip.parents,grip.arms,grip.held,1,true,grip.node,grip.node,100,0,&freePlane),
              "rebase the intermediate grasp instead of pinning the blade");
        for(int j:{4,10})check(length(sub(p(seed.data(),j),p(grip.pose,j)))<=75.f,"correction bound still enforced");
        for(int j:{10,12})check(length(sub(sub(p(seed.data(),j),p(seed.data(),4)),sub(p(previous.data(),j),p(previous.data(),4))))<.001f,
              "the same translation is applied to both hands and the held item");
        for(int j:{4,5,6})previous[j*16+12]-=40.f;
        check(!work.retainWorldGrasp(seed,grip.pose,previous,count,grip.parents,grip.arms,grip.held,1,true,grip.node,grip.node,100,0,&freePlane),
              "tracking discontinuity beyond seed budget still rejected");
    }
    // Actual owned geometry -> continuous contact -> actual FBIK pose application.
    Rig rig;contact_runtime::Resolver resolver;
    auto scene=std::make_shared<contact_scene::Scene>();scene->epoch=1;scene->complete=true;
    scene->minimum={-3,-3,-3};scene->maximum={3,3,3};scene->time=1000000000;
    auto wall=std::make_shared<contact_scene::Surface>();wall->id=1;wall->kind=contact_constraints::Kind::World;
    const contact_scene::Triangle triangles[]={{{.54f,-2,0},{.54f,2,0},{.54f,2,3}},{{.54f,-2,0},{.54f,2,3},{.54f,-2,3}}};
    check(wall->mesh.build(triangles,2),"wall geometry");scene->surfaces.push_back(wall);
    contact_runtime::Frame f;f.epoch=1;f.tick=1;f.time=scene->time;f.hands=true;
    f.hand[1].valid=true;f.hand[1].palm=f.hand[1].wrist={.4f,-.3f,1.2f};
    check(resolver.step(f,scene).valid[1],"prime hand outside wall");
    f.tick++;f.time+=20000000;f.hand[1].palm.x=f.hand[1].wrist.x=.5f;
    const auto c=resolver.step(f,scene);check(c.valid[1]&&c.translation[1].x<0,"wall produces accepted correction");
    const auto moved=work.apply(rig.pose,count,rig.parents,rig.arms,rig.held,rig.node,100,0,c,false);
    check(moved.accepted&&moved.moved[1]&&!moved.moved[0],"resolved hand and held item move through production pose function");
    check(p(rig.pose,10).x/100+.045f<=.5401f,"drawn hand volume stops before wall");
    puts("contact pose: final hand/item coherence, actual FBIK lengths, two-hand grip, scaled node conversion, atomic refusal and scene-to-pose wall sweep PASS");
}
