// Synthetic geometry only. No game or archive access.
#include "../mod/src/fragment_surface.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <map>
#include <random>
#include <set>
using namespace part_surface;
namespace {
unsigned checks=0;
#define CHECK(x) do {++checks;if(!(x)){std::fprintf(stderr,"Failed line %d: %s\n",__LINE__,#x);std::exit(1);}} while(0)
struct Point {float x,y,z;};
struct Mesh {
    List ids;
    std::vector<float> weights;
    std::vector<Point> cm;
    Sections run(float scale=1) const {
        Sections out;
        CHECK(split(ids,weights,out,cm,scale));
        return out;
    }
    Sections plain() const {
        Sections out;
        CHECK(split(ids,weights,out));
        return out;
    }
    void noCaps(float scale=1) const {
        const auto a=run(scale),b=plain();
        CHECK(a.body==b.body && a.piece==b.piece);
    }
    void tube(int n,float offset=0,float r=5) {
        const int base=int(cm.size());
        for (int row=0;row<3;++row) for (int j=0;j<n;++j) {
            const double a=6.283185307179586*j/n;
            cm.push_back({offset+float(r*std::cos(a)),float(r*std::sin(a)),float(row-1)*5});
            weights.push_back(.5f*row);
        }
        for (int row=0;row<2;++row) for (int j=0;j<n;++j) {
            const int a=base+row*n+j,b=base+row*n+(j+1)%n;
            ids.insert(ids.end(),{Index(a),Index(b),Index(b+n),Index(a),Index(b+n),Index(a+n)});
        }
    }
};
void validate(const List& ids,const List& prior,int n,bool body,bool reversed=false) {
    CHECK(ids.size()==prior.size()+3*(n-2));
    CHECK(std::equal(prior.begin(),prior.end(),ids.begin()));
    std::map<std::pair<int,int>,int> directed;
    std::set<std::array<Index,3>> faces;
    for (std::size_t i=0;i<ids.size();i+=3) {
        std::array<Index,3> f{ids[i],ids[i+1],ids[i+2]};
        for (int j=0;j<3;++j) {
            if (i>=prior.size()) CHECK(f[j]>=n && f[j]<2*n);
            ++directed[std::make_pair(f[j],f[(j+1)%3])];
        }
        if(i>=prior.size()) {
            const int ab=(int(f[1])-f[0]+n)%n,ac=(int(f[2])-f[0]+n)%n;
            CHECK((ab<ac)==(body!=reversed));
        }
        std::sort(f.begin(),f.end());
        CHECK(f[0]<f[1] && f[1]<f[2] && faces.insert(f).second);
    }
    for(const auto& pair:directed) {
        const int a=pair.first.first,b=pair.first.second;
        CHECK(pair.second==1);
        const bool outer=(a<n && b<n) || (a>=2*n && b>=2*n);
        CHECK(directed.count({b,a})==std::size_t(!outer));
    }
}
void partition(){
    const float nan=std::numeric_limits<float>::quiet_NaN(),inf=std::numeric_limits<float>::infinity();
    Sections out;
    const List f{0,1,2};
    auto bad=[&](const List& ids,const std::vector<float>& w){
        out={f,f}; CHECK(!split(ids,w,out));CHECK(out.body.empty() && out.piece.empty());
    };
    bad({},{});bad({0,1},{0,1});bad(f,{1,1});bad(f,{1,1,nan});bad(f,{1,1,inf});
    bad(f,{1,1,-.001f});bad(f,{1,1,1.001f});bad(List(3*262145u),{.5f});
    bad(f,std::vector<float>(65537,.5f));
    CHECK(split(f,{1,0,.5f},out) && out.body.empty() && out.piece==f);
    CHECK(split(f,{1,0,.4999f},out) && out.body==f && out.piece.empty());
    CHECK(split(out.body,{1,0,.5f},out) && out.body.empty() && out.piece==f);
    const List bf{65533,65534,65535};
    CHECK(split(bf,std::vector<float>(65536,.5f),out) && out.piece==bf);
    const List doubled{0,1,2,2,1,0};
    CHECK(split(doubled,{0,0,.5f},out) && out.body==doubled && out.piece.empty());
}
void caps(){
    for (int n:{4,5,8,22,24,26,48}) for(int mirrored=0;mirrored<2;++mirrored) {
        Mesh m; m.tube(n);
        if (mirrored) std::reverse(m.ids.begin(),m.ids.end());
        const auto plain=m.plain();
        CHECK(plain.body.size()==std::size_t(6*n) && plain.piece.size()==std::size_t(6*n));
        const auto v=m.run();
        validate(v.body,plain.body,n,true,mirrored);
        validate(v.piece,plain.piece,n,false,mirrored);
        for (auto& p:m.cm) {
            p.x=(p.x+15)/100;p.y=(p.y-85)/100;p.z=(p.z+5)/100;
            std::swap(p.y,p.z);
        }
        const auto packed=m.run(100);
        CHECK(packed.body==v.body && packed.piece==v.piece);
        m.noCaps(); // the unscaled ring is too small
    }
    Mesh m; m.tube(8); m.tube(8,30);
    CHECK(m.run().piece.size()==m.plain().piece.size()+36);
    const auto intact=m;
    for (int i=0;i<24;++i) m.cm[24+i].x-=24;
    m.noCaps(); // overlapping shells, no partial commit
    m=intact; m.cm[32].z=7; m.noCaps(); // second invalid ring rolls both back
    m={};m.tube(8);
    const auto original=m;
    m.noCaps(-1);m.noCaps(0);m.noCaps(4);
    m.cm.pop_back();m.noCaps();
    m=original;m.cm[8].x=std::numeric_limits<float>::quiet_NaN();m.noCaps();
    m=original;m.cm[8].z=5;m.noCaps();
    m=original;m.cm[9]=m.cm[8];m.noCaps();
    m=original;m.cm[8].x=-1;m.noCaps(); // concave
    m=original;std::swap(m.cm[8],m.cm[11]);m.noCaps(); // crossing
    m=original;m.ids.erase(m.ids.begin(),m.ids.begin()+6);m.noCaps(); // open rim
    m=original;m.ids.erase(m.ids.begin(),m.ids.begin()+3);m.noCaps(); // existing opening touches rim
    m=original;m.ids.insert(m.ids.end(),{8,9,17});m.noCaps(); // non-manifold
    m=original;std::swap(m.ids[3],m.ids[4]);m.noCaps(); // inconsistent winding
    m=original;m.cm.push_back(m.cm[8]);m.weights.push_back(m.weights[8]);m.ids[5]=24;m.noCaps(); // UV seam
    // Already-used diagonals must never be duplicated by a cap. Closed
    // tetrahedra supply interior edges without introducing open borders.
    m={};m.tube(4);
    auto diagonal=[&](Index a,Index b) {
        const auto c=Index(m.cm.size()),d=Index(c+1);
        m.cm.insert(m.cm.end(),{{1,1,-3},{1,2,-1}});m.weights.insert(m.weights.end(),{0,0});
        m.ids.insert(m.ids.end(),{a,b,c,b,a,d,c,b,d,a,c,d});
    };
    diagonal(4,6);
    const auto alternate=m.run(),before=m.plain();
    CHECK(alternate.piece.size()==before.piece.size()+6);
    for(auto j=before.piece.size();j<alternate.piece.size();j+=3) {
        int count=0;
        for(int k=0;k<3;++k) count+=(alternate.piece[j+k]==4||alternate.piece[j+k]==6);
        CHECK(count<=1);
    }
    diagonal(5,7);m.noCaps();
    m={};m.tube(3);m.noCaps();m={};m.tube(49);m.noCaps();
    m={};for(int i=0;i<5;i++)m.tube(8,float(i*35));m.noCaps();
}
void randomized(){
    std::mt19937 rng(17);
    for (int t=0;t<1500;++t) {
        Mesh m;
        for (int n=0;n<32;++n) {
            m.weights.push_back(float(rng()%257)/256);
            m.cm.push_back({float(rng()%10),float(rng()%10),float(rng()%10)});
        }
        Sections expect;
        const int n=1+int(rng()%200);
        for (int f=0;f<n;++f) {
            const Index a=Index(rng()%32),b=Index(rng()%32),c=Index(rng()%32);
            m.ids.insert(m.ids.end(),{a,b,c});
            auto& list=(m.weights[a]+m.weights[b]+m.weights[c])/3.f>=.5f?expect.piece:expect.body;
            list.insert(list.end(),{a,b,c});
        }
        const auto actual=m.plain();
        CHECK(actual.body==expect.body && actual.piece==expect.piece);
        m.noCaps();
    }
}
}
int main(){
    partition();caps();randomized();
    std::printf("PASS %u checks\n",checks);
}
