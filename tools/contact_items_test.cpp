#include <cassert>
#include <cstdio>
#include "../mod/src/contact_items.h"
static void checkSheathedModel(){
    using namespace contact_constraints;
    float socket[16]{},node[16]{};
    socket[0]=socket[5]=socket[10]=socket[15]=1;
    node[1]=1;node[4]=-1;node[10]=node[15]=1;
    socket[12]=15;node[12]=4000;node[13]=-2100;
    contact_runtime::Frame frame;
    assert(contact_items::sheathedModel(frame,socket,node,100));
    assert(frame.sheathedHilt && frame.sheathedGuardCount==3);
    // The pommel bends toward local +Y. The model-to-world turn sends that bend along -X.
    assert(std::fabs(frame.hilt.b.x-39.972f)<.00002f && std::fabs(frame.hilt.b.y+20.85f)<.00002f);
    assert(std::fabs(frame.hilt.b.z+.1938f)<.00002f && std::fabs(frame.hilt.radius-.014f)<.00001f);
    assert(std::fabs(frame.hilt.halfWidth.x+.0053f)<.00001f);
    const auto original=frame;
    assert(contact_items::sheathedModel(frame,socket,node,200));
    assert(std::fabs(2*frame.hilt.b.x-original.hilt.b.x)<.00002f);
    assert(std::fabs(2*frame.hilt.radius-original.hilt.radius)<.00001f);
    socket[0]=0;contact_runtime::Frame hidden;
    assert(!contact_items::sheathedModel(hidden,socket,node,100) && !hidden.sheathedHilt);
}
static void checkDrawnModel(){
    using namespace contact_items;
    using namespace contact_constraints;
    constexpr unsigned nj=655;int16_t parents[nj]{};parents[0]=-1;parents[592]=591;
    static float pose[nj*16]{};float node[16]{};
    for(unsigned j=0;j<nj;++j)for(int k=0;k<4;++k)pose[16*j+5*k]=1;
    node[0]=node[5]=node[10]=node[15]=1;node[12]=1554;node[13]=-770;
    unsigned tested=0;
    for(int j=0;j<96;++j)for(uint16_t anchor:{uint16_t(592),uint16_t(637)}){
        const float a=float(j)*.091f,c=std::cos(a),v=std::sin(a),scale=j%4==0?.8f:1.f;
        const float b=float(j)*.063f,u=std::cos(b),h=std::sin(b);
        const fing::Aff model{{c*scale,-v*u*scale,v*h*scale,v*scale,c*u*scale,-c*h*scale,0,h*scale,u*scale},
                             {40*std::sin(a),17+6*u,110+22*c}};
        // The game's alternate drawn socket uses a different local bind.
        fing::Aff home{{0,1,0,-1,0,0,0,0,1},{11,7,23}};
        float native[16]{};fing::toPose(model,native);
        fing::toPose(anchor==592?model:fing::mul(model,home),pose+16*anchor);
        Publication pub;pub.begin(true,{11,31,nj},100+j,pose,parents);assert(pub.record(1,Sword,&anchor,1));
        assert(pub.swordModel(1,anchor,model,node,100));
        contact_runtime::Frame f;f.playerBlade=true;f.swinging=j%2;assert(pub.geometry(pose,node,100,f));assert(f.hand[1].weapons==8);
        for(unsigned k=0;k<8;++k)assert(f.hand[1].weapon[k].swingForearm==(f.swinging&&k==4?2u:0u));
        contact_runtime::Frame shown;assert(sheathedModel(shown,native,node,100));
        const auto &hilt=f.hand[1].weapon[4];
        assert(length(sub(hilt.a,shown.hilt.a))<.00001f&&length(sub(hilt.b,shown.hilt.b))<.00001f);
        assert(length(sub(hilt.halfWidth,shown.hilt.halfWidth))<.00001f&&std::fabs(hilt.radius-shown.hilt.radius)<.000001f);
        for(unsigned k=0;k<3;++k){
            const auto &p=f.hand[1].weapon[5+k],&g=shown.sheathedGuard[k];
            assert(p.gripHardware&&length(sub(p.a,g.a))<.00001f&&length(sub(p.b,g.b))<.00001f);
        }
        const auto world=[&](V p){return contact_scene::worldPoint(contact_scene::worldPoint(p,native,{},1),node,{},100);};
        const auto &base=f.hand[1].weapon[0],&point=f.hand[1].weapon[3];
        assert(length(sub(base.a,world({0,-.52f,8.54f})))<.00001f);
        assert(length(sub(point.b,world({0,5.30f,84.75f})))<.00001f);
        for(unsigned k=0;k<4;++k)assert(!f.hand[1].weapon[k].gripHardware&&f.hand[1].weapon[k].radius<=.003201f);
        ++tested;
    }
    std::printf("same rendered grip and blade endpoints in %u transformed adult socket poses\n",tested);
}
static void checkTrainingGrip(){
    using namespace contact_items;
    using namespace contact_constraints;
    constexpr unsigned count=634;constexpr uint16_t socket=616;
    static float pose[count*16]{};int16_t parents[count]{};parents[0]=-1;
    for(unsigned j=0;j<count;++j)for(unsigned k=0;k<4;++k)pose[16*j+5*k]=1;
    float node[16]{};node[0]=node[5]=node[10]=node[15]=1;
    for(float units:{75.f,100.f,140.f})for(unsigned i=0;i<32;++i){
        const float angle=float(i)*.17f,c=std::cos(angle),s=std::sin(angle);
        const float scale=.8f+.1f*(i%4);
        fing::Aff held{{c*scale,0,s*scale,0,scale,0,-s*scale,0,c*scale},{12,36,-58}};
        fing::toPose(held,pose+socket*16);
        Publication pub;pub.begin(true,{11,31,count},100+i,pose,parents);
        assert(pub.record(1,TrainingSword,&socket,1)&&pub.trainingSwordModel(1,socket,node,units));
        contact_runtime::Frame f;f.playerBlade=true;f.swinging=i%2;assert(pub.geometry(pose,node,units,f));
        const auto &blade=f.hand[1].weapon[0],&hilt=f.hand[1].weapon[1];
        assert(!blade.swingForearm&&hilt.swingForearm==(f.swinging?2u:0u));
        const V axis{s,0,c},origin{12/units,36/units,-58/units};
        const float rear=dot(sub(hilt.b,origin),axis)-hilt.radius;
        const float tip=dot(sub(blade.b,origin),axis)+blade.radius;
        assert(f.hand[1].weapons==2&&hilt.gripHardware&&!blade.gripHardware);
        assert(std::fabs(rear+16.5f*scale/units)<.00001f);
        assert(std::fabs(tip-72.f*scale/units)<.00001f);
        assert(length(sub(blade.a,hilt.a))<.00001f);
    }
    std::puts("Native wooden grip envelope, rounded pommel and tip across 96 socket poses and world scales passed.");
}
int main(){
    using namespace contact_items;
    checkSheathedModel();checkDrawnModel();checkTrainingGrip();
    const auto adult=SwordDimensions::drawn(17.5f,72.f,28.9f,1);
    assert(adult.valid() && adult.tipCm==54.5f && adult.tipCm+adult.guardCm==72.f);
    const auto child=SwordDimensions::drawn(0.f,56.f,20.f,1);
    assert(child.valid() && child.tipCm==56.f);
    constexpr int count=18;
    int16_t parents[count]{-1,0,1,2,3,4,0,6,7,8,9,0,11,11,13,0,15,0};
    float pose[count*16]{};for(int j=0;j<count;++j)for(int k=0;k<4;++k)pose[j*16+k*5]=1;
    fbik::Arm arms[2]{};arms[0].sh=2;arms[0].hand=4;arms[1].sh=7;arms[1].hand=9;
    avatar_rig::Owner owner{0x100000,1,count};Publication p;
    contact_pose::Held held[2]{};uint64_t id[2]{};
    p.begin(false,{},0,nullptr,nullptr);assert(!p.subtree(1,Sword,11));
    p.begin(true,owner,10,pose,parents);
    const uint16_t sword[]{11,12,13,14},sheath[]{13,14};
    assert(p.record(1,Sword,sword,4,sheath,2));
    assert(p.held(owner,10,pose,arms,held,id)&&held[1].count==2&&id[1]&&id[0]==0);
    assert(held[1].joints[0]==11&&held[1].joints[1]==12);const auto first=id[1];
    assert(!p.held(owner,11,pose,arms,held,id));
    auto changed=owner;changed.epoch++;assert(!p.held(changed,10,pose,arms,held,id));
    float another[count*16]{};assert(!p.held(owner,10,another,arms,held,id));
    p.begin(true,owner,11,pose,parents);assert(!p.has(1,Sword)); // a failed placement cannot inherit yesterday's sword
    assert(p.record(1,Sword,sword,4,sheath,2));assert(p.held(owner,11,pose,arms,held,id)&&id[1]==first);
    p.begin(true,owner,12,pose,parents);
    assert(p.subtree(0,Bow,11)&&p.subtree(0,Bow,4)&&p.subtree(1,Arrow,15));
    assert(p.held(owner,12,pose,arms,held,id)&&held[0].count==4&&held[1].count==2);
    for(unsigned i=0;i<held[0].count;++i)assert(held[0].joints[i]>=11); // hand descendants are already carried by pose solver
    assert(!p.subtree(1,Arrow,13));assert(!p.held(owner,12,pose,arms,held,id)); // overlapping ownership rejects entire publication
    p.begin(true,owner,13,pose,parents);assert(p.subtree(0,Bow,7));
    assert(!p.held(owner,13,pose,arms,held,id)); // a mistaken item root may not claim another arm
    p.begin(true,owner,14,pose,parents);assert(!p.subtree(1,Sword,0));
    assert(!p.held(owner,14,pose,arms,held,id));
    p.begin(true,owner,15,pose,parents);const uint16_t nativeTrainingSocket=17;
    assert(p.record(1,TrainingSword,&nativeTrainingSocket,1));
    assert(p.held(owner,15,pose,arms,held,id)&&held[1].count==1&&held[1].joints[0]==17);
    float node[16]{};for(int k=0;k<4;++k)node[k*5]=1;
    SwordDimensions dims{0,72,25,1};contact_runtime::Frame f;f.hands=true;f.weapons=true;
    unsigned topology=0;float radii[64]{};
    for(int turn=0;turn<100;++turn){
        // The successful native placement can rotate/translate on every pose.
        // Numeric noise in uniform scale must not restart the sweep episode.
        const float a=turn*.01f,c=cosf(a)*(1+turn*.0000001f),s=sinf(a)*(1+turn*.0000001f);
        auto root=pose+17*16;root[0]=c;root[2]=-s;root[8]=s;root[10]=c;
        root[5]=1+turn*.0000001f;root[12]=100+turn*.1f;root[14]=80;
        p.begin(true,owner,100+turn,pose,parents);assert(p.record(1,TrainingSword,&nativeTrainingSocket,1));
        assert(p.sword(1,17,{root[12],0,80},{s,0,c},dims,node,100));
        f.hand[1].valid=true;f.hand[1].item=1;
        assert(p.geometry(pose,node,100,f)&&f.hand[1].weapons==2);
        const auto &blade=f.hand[1].weapon[0];
        assert(fabsf(blade.a.x-root[12]/100)<.00001f&&fabsf(blade.a.z-.8f)<.00001f);
        const float axisLength=std::sqrt(s*s+c*c);
        assert(fabsf(blade.b.x-blade.radius*s/axisLength-(root[12]-s*72)/100)<.00001f&&
               fabsf(blade.b.z-blade.radius*c/axisLength-(80-c*72)/100)<.00001f);
        contact_runtime::Group g;assert(g.append(f.hand[1],false,true));
        if(!turn){topology=g.count;for(unsigned k=0;k<g.count;++k)radii[k]=g.points[k].radius;}
        else {assert(g.count==topology);for(unsigned k=0;k<g.count;++k)assert(radii[k]==g.points[k].radius);}
    }
    p.begin(true,owner,201,pose,parents);assert(p.record(1,Sword,&nativeTrainingSocket,1));
    {auto root=pose+17*16;assert(p.sword(1,17,{root[12],root[13],root[14]},{0,0,1},dims,node,100));
     assert(p.geometry(pose,node,100,f)&&f.hand[1].weapons==8);
     const auto &blade=f.hand[1].weapon[0],&guard=f.hand[1].weapon[6];
     assert(blade.radius<.0033f && contact_constraints::length(blade.halfWidth)>.014f);
     assert(guard.gripHardware && guard.radius<.0045f && contact_constraints::length(guard.halfWidth)>.013f);
     contact_runtime::Group g;assert(g.append(f.hand[1],true,true)&&g.count<64);}
    // Geometry comes from the FINAL anchor, including a later allowed rigid
    // pose adjustment, rather than the earlier controller or publication point.
    pose[17*16+12]+=10;assert(p.geometry(pose,node,100,f));
    assert(fabsf(f.hand[1].weapon[0].a.x-pose[17*16+12]/100)<.00001f);
    pose[17*16]=pose[17*16+5]=pose[17*16+10]=0;
    assert(!p.geometry(pose,node,100,f)); // a hidden/collapsed item is not a solid sword
    puts("held-item publication: exact moved/restored joints, paired ownership, native single socket, no stale pose/rig/frame, no body/sheath alias PASS");
}
