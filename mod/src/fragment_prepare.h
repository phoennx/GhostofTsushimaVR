#pragma once
// Prepare candidate skin data on the game thread. The asset worker gets
// only private copies of weights, IDs and bounds. It never walks game memory.
#include "fragment_families.h"
#include "fragment_archive.h"
#include "fragment_surface.h"
#include <memory>

namespace part_view {
using namespace death_fx;
using part_assets::Skin;

constexpr unsigned maxRig=1024, maxParticles=2048, maxGroups=160, maxRows=32768;
constexpr unsigned maxDraws=2304, maxIndices=196608, maxIndicesPerActor=2621440;
constexpr unsigned maxActors=8;
struct Bones {
    unsigned n=0;
    int joint=-1;
    uint8_t child[maxRig]{};
    bool build(const Rig& rig,const int16_t* parent,Part part) {
        if(!mask(part)||!parent||rig.count<1||rig.count>int(maxRig)||parent[0]!=-1||
           rig.hashes[0]!=name("c_root"))return false;
        n=unsigned(rig.count);
        joint=rig.find(jointName(part));
        if(joint<1 || joint>=rig.count)return false;
        child[0]=0;
        unsigned size=0;
        for(int i=1;i<rig.count;++i) {
            if(parent[i]<0||parent[i]>=i||(i!=joint&&rig.hashes[i]==rig.hashes[joint]))return false;
            child[i]=uint8_t(i==joint||child[parent[i]]);
            size+=child[i];
        }
        // The face hierarchy can hold more than half the named joints.
        return size>0 && size<n;
    }
};

// A virtual row is the transform of one simulated cloth particle. The
// original garment still uses the live simulation. Only the released part
// uses the frozen bind influences, including nested cloth groups.
struct Layer {
    int parent=-1;
    Address source=0;
    std::vector<Skin> skin;
};
struct WeightTree {
    Bones bones{};
    std::vector<Layer> layers;
    unsigned particles=0;
    static bool unpack(Skin& s) {
        const int v=255-s.weight[0]-s.weight[1]-s.weight[2];
        if(v<0)return false;
        s.weight[3]=s.weight[2];s.weight[2]=s.weight[1];s.weight[1]=s.weight[0];s.weight[0]=uint8_t(v);
        return true;
    }
    // Match the retail shader: -1 means unused, -2 is the first virtual row.
    template<class F>
    static bool influences(const Skin& s,F fn) {
        int sum=0;
        for(int i=0;i<4;i++)if(s.weight[i]){
            if(s.joint[i]==-1 || !fn(int(s.joint[i]),s.weight[i]*(1.f/255.f)))return false;
            sum+=s.weight[i];
        }
        return sum==255;
    }
    bool load(const Memory& m,Address groups,int index,unsigned depth=0) {
        if(index<0||unsigned(index)>=layers.size()||depth>=4||!groups)return false;
        Layer& layer=layers[index];
        if(layer.source)return true;
        const Address entry=groups+uintptr_t(index)*0xd0;
        const Address sim=m.pointer(entry+0x10);
        const int count=sim?m.number(sim):0;
        if(count<1||count>int(maxParticles)||particles+unsigned(count)>maxRows-bones.n||
           !layer.skin.empty())return false;
        const Address j=m.pointer(sim+0xb8,2),w=m.pointer(sim+0xc0,1);
        if(!j||!w)return false;
        struct Joint { int16_t id[4]; };
        struct Weight { uint8_t value[4]; };
        std::vector<Joint> indices(count);
        std::vector<Weight> weights(count);
        if(!m.read(j,indices.data(),count*sizeof(Joint))||!m.read(w,weights.data(),count*sizeof(Weight)))return false;
        particles+=unsigned(count);
        layer.skin.resize(count);
        int negative=-1;
        for(int k=0;k<count;++k) {
            Skin& a=layer.skin[k];
            memcpy(a.joint,indices[k].id,sizeof a.joint);
            memcpy(a.weight,weights[k].value,sizeof a.weight);
            if(!unpack(a)||!influences(a,[&](int id,float){
                if(id<-1)negative=(std::max)(negative,-2-id);
                return id<int(bones.n);
            }))return false;
        }
        if(negative>=0) {
            layer.parent=m.number(m.pointer(entry+8)+12);
            if(!load(m,groups,layer.parent,depth+1) ||
               unsigned(negative)>=layers[layer.parent].skin.size())return false;
        }
        layer.source=sim;
        return true;
    }
    bool fraction(const Skin& s,int index,float& result,unsigned depth=0)const{
        if(depth>4)return false;
        result=0.f;
        if(!influences(s,[&](int id,float w){
            if(id>=0){
                if(unsigned(id)>=bones.n)return false;
                if(bones.child[id])result+=w;
                return true;
            }
            if(index<0||unsigned(index)>=layers.size()||id>-2)return false;
            const auto& layer=layers[index];
            const size_t row=size_t(-2-id);
            float x;
            if(row>=layer.skin.size()||!fraction(layer.skin[row],layer.parent,x,depth+1))return false;
            result+=w*x;
            return true;
        }))return false;
        result=(std::min)(result,1.f);
        return true;
    }
};
struct MeshRef {
    Hash key=0;
    unsigned indexCount=0;
    int layer=-1;
    float scale=0;
    bool matches(Hash h,unsigned n,int cloth)const{return key==h&&indexCount==n&&layer==cloth;}
};
struct Batch {
    std::vector<MeshRef> models;
    WeightTree tree;
    // Use resolved runtime parts. Switching costumes, imported meshes and
    // high group counts invalidate assumptions about definition order.
    bool collect(const Memory& m,Address model,Address binding,Address definition,const Rig& rig,Part part) {
        int16_t parent[maxRig];
        const Address skeleton=m.pointer(definition+0x190),parts=m.pointer(binding+0x70);
        const int n=m.number(m.pointer(binding+0x48)+8);
        if(!skeleton||!parts||n<=0||n>4096||rig.count<1||rig.count>int(maxRig)||
            m.get<uint16_t>(skeleton+0xea)!=rig.count ||
            m.get<uint16_t>(binding+0x90)!=rig.count ||
            !m.read(m.pointer(skeleton+0x48,2),parent,size_t(rig.count)*2)||
            !tree.bones.build(rig,parent,part))return false;
        const Address groupSet=m.pointer(m.pointer(model+0x2f8)+0x6a0);
        const Address groups=m.pointer(binding+0x78);
        if(groups && groupSet && groups==m.pointer(groupSet+8)){
            const int count=m.number(m.pointer(groupSet)+8);
            if(count<0||count>int(maxGroups))return false;
            tree.layers.resize(count);
        }
        struct Record { Address mesh,material; uint8_t flags[6]; int16_t selector; uint64_t rest; };
        static_assert(sizeof(Record)==32 && offsetof(Record,selector)==0x16);
        std::vector<Record> records(n);
        if(!m.read(parts,records.data(),records.size()*sizeof(Record)))return false;
        models.reserve(48);
        for(const auto& r:records){
            if((r.flags[0]&1)||!Memory::address(r.mesh))continue;
            const Hash key=m.get<Hash>(r.mesh+0x50);
            const int count=m.number(r.mesh+0x98);
            if(!key || count<3 || count%3 || count>int(maxIndices))continue;
            bool known=false;
            for(auto& z:models)if(z.matches(key,unsigned(count),r.selector)){known=true;break;}
            if(known)continue;
            if(models.size()>=maxDraws)return false;
            if(r.selector>=0 && !tree.load(m,groups,r.selector))continue;
            models.push_back({key,unsigned(count),r.selector,m.get<float>(r.mesh+0x44)});
        }
        return !models.empty() && m.pointer(binding+0x70)==parts && m.pointer(model+0x2e8)==binding;
    }
};

struct Surface {
    MeshRef ref{};
    part_surface::Sections triangles;
    bool whole=false,cloth=false;
    unsigned rows=0;
};
struct Product {
    WeightTree tree;
    std::vector<Surface> sections;
    size_t vertices=0,indices=0;
    unsigned read=0,unsupported=0,sealed=0;
    const Surface* find(Hash key,unsigned n,int layer)const{
        for(const auto& surface:sections)if(surface.ref.matches(key,n,layer))return &surface;
        return nullptr;
    }
    bool append(const MeshRef& ref,const part_assets::Mesh& mesh) {
        if(mesh.key!=ref.key||mesh.indices.size()!=ref.indexCount||mesh.vertices.empty())return false;
        ++read;
        std::vector<float> membership(mesh.vertices.size());
        unsigned rows=0;
        for(size_t i=0;i<mesh.vertices.size();++i){
            const Skin& skin=mesh.vertices[i];
            if(!tree.fraction(skin,ref.layer,membership[i]))return false;
            for(int j=0;j<4;++j)if(skin.joint[j]<-1)rows=(std::max)(rows,unsigned(-1-skin.joint[j]));
        }
        if(rows && (ref.layer<0 || unsigned(ref.layer)>=tree.layers.size() ||
                    rows>tree.layers[ref.layer].skin.size()))return false;
        Surface item;item.ref=ref;item.cloth=rows>0;item.rows=rows;
        auto& t=item.triangles;
        const float scale=mesh.packed?ref.scale:1.f;
        if(!part_surface::split(mesh.indices,membership,t,mesh.positions,scale,mesh.vertices))return false;
        if(t.piece.empty())return true;
        if(t.body.empty()){item.whole=true;t.piece.clear();}
        else {
            if(t.body.size()>maxIndices||t.piece.size()>maxIndices)return false;
            if(t.piece.size()+t.body.size()>mesh.indices.size())++sealed;
        }
        indices+=t.body.size()+t.piece.size();
        vertices+=mesh.vertices.size();
        sections.push_back(std::move(item));
        return true;
    }
    template<class Reader,class Valid>
    bool build(Batch&& batch,Reader& source,const Valid& live) {
        tree=std::move(batch.tree);
        part_assets::Mesh mesh;
        for(const auto& ref:batch.models){
            if(!live() || indices>maxIndicesPerActor)return false;
            if(!source.read(ref.key,mesh)||!append(ref,mesh))++unsupported;
        }
        return !sections.empty() && indices<=maxIndicesPerActor && live();
    }
};
} // namespace part_view
