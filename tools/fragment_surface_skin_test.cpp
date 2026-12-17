// Synthetic seam fixtures. No game files or graphics device required.
#include "../mod/src/fragment_surface.h"
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <map>

namespace {
using part_surface::Index;
using part_surface::List;
using part_surface::Sections;
unsigned checks=0;
#define CHECK(x) do { ++checks; if (!(x)) { std::fprintf(stderr,"Seam test line %d failed: %s\n",__LINE__,#x); std::exit(1); } } while (0)
struct Point { float x,y,z; };
struct Skin { std::int16_t joint[4]; std::uint8_t weight[4]; };
struct Tube {
    List indices,original;
    std::vector<float> membership;
    std::vector<Point> pos;
    std::vector<Skin> skin;
    void add(int n,bool uneven=false,float dx=0) {
        const int base=int(pos.size());
        for(int row=0;row<3;++row) for(int i=0;i<n;++i) {
            const double t=6.283185307179586*i/n;
            const double r=uneven && (i&1)?3.5:5.;
            const float wave=uneven ? float(.45*std::sin(3*t)) : 0.f;
            pos.push_back({dx+float(r*std::cos(t)),float(r*std::sin(t)),(row-1)*5.f+wave});
            membership.push_back(.5f*row);
            skin.push_back({{-2,12,-1,-1},{127,128,0,0}});
            original.push_back(Index(base+row*n+i));
        }
        for(int row=0;row<2;++row) for(int i=0;i<n;++i) {
            const int a=base+row*n+i,b=base+row*n+(i+1)%n;
            indices.insert(indices.end(),{Index(a),Index(b),Index(b+n),Index(a),Index(b+n),Index(a+n)});
        }
    }
    Index duplicate(Index i) {
        const Index id=Index(pos.size());
        pos.push_back(pos[i]);
        membership.push_back(membership[i]);
        // Same nonzero influences in a different order. Zero-weight slots
        // may contain irrelevant joint numbers.
        skin.push_back({{12,-2,100,101},{128,127,0,0}});
        original.push_back(i);
        return id;
    }
    Sections plain() const {
        Sections s;
        CHECK(part_surface::split(indices,membership,s));
        return s;
    }
    Sections run(float scale=1.f) const {
        Sections s;
        CHECK(part_surface::split(indices,membership,s,pos,scale,skin));
        return s;
    }
    void unchanged(float scale=1.f) const {
        const auto raw=plain(),out=run(scale);
        CHECK(out.body==raw.body && out.piece==raw.piece);
    }
    void closed(unsigned faces,float scale=1.f) const {
        const auto raw=plain(),out=run(scale);
        const auto cap=3u*faces;
        CHECK(out.body.size()==raw.body.size()+cap);
        CHECK(out.piece.size()==raw.piece.size()+cap);
        CHECK(std::equal(raw.body.begin(),raw.body.end(),out.body.begin()));
        CHECK(std::equal(raw.piece.begin(),raw.piece.end(),out.piece.begin()));
        for(unsigned i=0;i<cap;++i)
            CHECK(out.body[out.body.size()-1-i]==out.piece[raw.piece.size()+i]);
        for(const List* list:{&out.body,&out.piece}) {
            using Edge=std::pair<Index,Index>;
            std::map<Edge,unsigned> directed;
            const std::size_t first=list->size()-cap;
            for(std::size_t i=0;i<list->size();i+=3) for(int k=0;k<3;++k) {
                const auto x=(*list)[i+k],y=(*list)[i+(k+1)%3];
                CHECK(x<original.size() && y<original.size() && original[x]!=original[y]);
                const Edge edge{original[x],original[y]};
                CHECK(++directed[edge]==1);
            }
            for(std::size_t i=first;i<list->size();i+=3) {
                const auto& a=pos[(*list)[i]];
                const auto& b=pos[(*list)[i+1]];
                const auto& c=pos[(*list)[i+2]];
                const double z=(b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
                CHECK(list==&out.body ? z>0 : z<0);
                for(int k=0;k<3;++k) {
                    const auto x=original[(*list)[i+k]],y=original[(*list)[i+(k+1)%3]];
                    CHECK(directed.count({y,x})==1);
                }
            }
        }
    }
};
void copiedSeam() {
    Tube source;
    source.add(12,true);
    const Index dup=source.duplicate(12);
    source.indices[5]=dup;
    source.closed(10);
    auto m=source;
    for(auto& p:m.pos) { p.x=(p.x+12)/100; p.y=(p.y-22)/100; p.z=(p.z+4)/100; }
    m.closed(10,100);
    m.unchanged();
    m=source; m.skin[dup].joint[1]=-3; m.unchanged();
    m=source; m.skin[dup].joint[0]=13; m.unchanged();
    m=source; m.skin[dup].weight[0]=126; m.skin[dup].weight[1]=129; m.unchanged();
    m=source; m.membership[dup]+=.01f; m.unchanged();
    m=source; m.pos[dup].x+=.0001f; m.unchanged();
    m=source; m.pos[dup].x=std::numeric_limits<float>::infinity(); m.unchanged();
    m=source; m.skin.pop_back(); m.unchanged();
    m=source; m.pos.pop_back(); m.unchanged();
    m=source; m.unchanged(0); m.unchanged(std::numeric_limits<float>::quiet_NaN());
}
void rejectAmbiguous() {
    Tube original;
    original.add(10);
    auto m=original;
    for(int i=10;i<20;++i) {
        const Index copy=m.duplicate(Index(i));
        for(std::size_t j=60;j<m.indices.size();++j)
            if(m.indices[j]==Index(i))m.indices[j]=copy;
    }
    m.unchanged(); // Two unrelated borders coincide but shared no original edge.
    m=original; std::swap(m.pos[11],m.pos[14]); m.unchanged();
    m=original; m.pos[11]=m.pos[10]; m.unchanged();
    m=original; m.pos[11].z=12; m.unchanged();
    m=original; m.indices.erase(m.indices.begin(),m.indices.begin()+3); m.unchanged();
    m=original; m.indices.insert(m.indices.end(),{10,11,21}); m.unchanged();
    m=original; std::swap(m.indices[3],m.indices[4]); m.unchanged();
    m=original; m.add(10,true,6); m.unchanged();
    m=original; m.add(10,true,25); m.closed(16);
    m.pos[40].z=15; m.unchanged(); // No partial cap if the second loop fails.
    m={}; m.add(3); m.unchanged();
    m={}; m.add(97); m.unchanged();
    m={}; for(int i=0;i<5;++i)m.add(10,true,24.f*i); m.unchanged();
}
} // namespace
int main() {
    copiedSeam();
    rejectAmbiguous();
    for(int n:{4,6,8,12,18,32,48,64,96}) {
        Tube m;
        m.add(n,n>=8);
        m.indices[5]=m.duplicate(Index(n));
        m.closed(unsigned(n-2));
    }
    std::printf("PASS %u skinned seam checks\n",checks);
}
