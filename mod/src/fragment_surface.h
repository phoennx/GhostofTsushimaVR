#pragma once
// Offline / worker-only triangle partition. Original vertex streams are never copied.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace part_surface {
using Index = std::uint16_t;
using List = std::vector<Index>;
struct Sections { List body, piece; };

// Each original face retains order and winding, including authored two-sided faces.
// A successful split can assign an entire draw to just one output.
inline bool split(const List& indices, const std::vector<float>& membership, Sections& out) {
    const auto n=indices.size(), vertices=membership.size();
    auto fail=[&](){out={};return false;};
    if (!n || n%3 || n>3*262144u || !vertices || vertices>65536u) return fail();
    for (float w:membership) if (!(w>=0.f && w<=1.f)) return fail();
    auto detached=[&](std::size_t i) {
        return membership[indices[i]]+membership[indices[i+1]]+membership[indices[i+2]]>=1.5f;
    };
    std::size_t count=0;
    for (std::size_t i=0;i<n;i+=3) {
        if (indices[i]>=vertices || indices[i+1]>=vertices || indices[i+2]>=vertices) return fail();
        if (detached(i)) count+=3;
    }
    Sections dst;
    dst.body.reserve(n-count);
    dst.piece.reserve(count);
    for (std::size_t i=0;i<n;i+=3) {
        auto& side=detached(i)?dst.piece:dst.body;
        side.push_back(indices[i]);side.push_back(indices[i+1]);side.push_back(indices[i+2]);
    }
    out=std::move(dst);
    return true;
}

namespace detail {
struct Vec {
    double x,y,z;
    Vec operator+(Vec b) const {return {x+b.x,y+b.y,z+b.z};}
    Vec operator-(Vec b) const {return {x-b.x,y-b.y,z-b.z};}
    Vec operator*(double k) const {return {x*k,y*k,z*k};}
    double dot(Vec b) const {return x*b.x+y*b.y+z*b.z;}
    Vec cross(Vec b) const {return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x};}
    double norm2() const {return dot(*this);}
};
struct Edge {
    Index a,b; bool piece; Index originalA=0,originalB=0;
    std::uint32_t key() const {
        return a<b ? (std::uint32_t(a)<<16)|b : (std::uint32_t(b)<<16)|a;
    }
    bool operator<(Edge e) const {return key()<e.key();}
};
struct Vertex { int next=-1; unsigned char mask=0; bool incoming=false, seen=false, original=false; };
constexpr int maxRings=4, maxRim=96;
struct Bound {Vec center; double radius;};

// Only accept small, simple, strictly convex rings near a plane. An existing
// diagonal would give a non-manifold edge or reproduce a source triangle.
template<class Point>
inline bool fan(const Index* loop,int n,const std::vector<Point>& positions,double cm,
                const std::vector<Edge>& edges,Bound& bound,List& fill) {
    if (n<4 || n>maxRim) return false;
    Vec v[maxRim], center{}, normal{};
    for (int i=0;i<n;++i) {
        const auto& p=positions[loop[i]];
        v[i]=Vec{double(p.x),double(p.y),double(p.z)}*cm;
        center=center+v[i];
    }
    center=center*(1./n);
    double r2=0;
    for (int i=0;i<n;++i) {
        const Vec a=v[i]-center,b=v[(i+1)%n]-center;
        if (!(a.norm2()<=14.*14.)) return false;
        if (a.norm2()>r2) r2=a.norm2();
        normal=normal+a.cross(b);
    }
    const double area2=std::sqrt(normal.norm2());
    if (!(r2>=.75*.75 && area2>r2)) return false;
    normal=normal*(1./area2);
    bound={center,std::sqrt(r2)};
    for (int i=0;i<n;++i) {
        const int j=(i+1)%n;
        const double gap=std::abs((v[i]-center).dot(normal));
        if (gap>.75 || gap>.12*bound.radius) return false;
        const Vec edge=v[j]-v[i];
        for (int k=0;k<n;++k) if (k!=i && k!=j) {
            if (!(edge.cross(v[k]-v[i]).dot(normal)>1.e-4*r2)) return false;
        }
    }
    for (int root=0;root<n;++root) {
        int k=2;
        for (;k<n-1;++k)
            if (std::binary_search(edges.begin(),edges.end(),Edge{loop[root],loop[(root+k)%n],false})) break;
        if (k<n-1) continue;
        for (int i=1;i<n-1;++i) {
            fill.push_back(loop[root]);fill.push_back(loop[(root+i)%n]);fill.push_back(loop[(root+i+1)%n]);
        }
        return true;
    }
    return false;
}

// A cut can be uneven or concave. Require a simple projected contour with
// consistent triangle winding, using only its original vertices.
template<class Point>
inline bool triangulate(const Index* loop,int n,const std::vector<Point>& positions,
                        double cm,const std::vector<Edge>& edges,Bound& bound,List& fill) {
    if (n<4 || n>maxRim) return false;
    Vec v[maxRim], center{}, normal{};
    for (int i=0;i<n;++i) {
        const auto& p=positions[loop[i]];
        v[i]=Vec{double(p.x),double(p.y),double(p.z)}*cm;
        center=center+v[i];
    }
    center=center*(1./n);
    double r2=0;
    for (int i=0;i<n;++i) {
        v[i]=v[i]-center;
        if (!(v[i].norm2()<=14.*14.)) return false;
        r2=(std::max)(r2,v[i].norm2());
    }
    for (int i=0;i<n;++i) normal=normal+v[i].cross(v[(i+1)%n]);
    double area=std::sqrt(normal.norm2());
    if (!(r2>=.75*.75 && area>r2)) return false;
    normal=normal*(1./area);
    bound={center,std::sqrt(r2)};
    const Vec reference=normal;
    auto attemptFill=[&](Vec normal) {
        const double eps=1.e-6*r2;
        auto side=[&](int a,int b,int c) {
            return (v[b]-v[a]).cross(v[c]-v[a]).dot(normal);
        };
        auto across=[&](int a,int b,int c,int d) {
            const double x=side(a,b,c),y=side(a,b,d);
            return (x<=eps || y<=eps) && (x>=-eps || y>=-eps);
        };
        for (int i=0;i<n;++i) {
            const int j=(i+1)%n;
            const double gap=std::abs(v[i].dot(normal));
            if (gap>3. || gap>.42*bound.radius || (v[j]-v[i]).norm2()<eps)
                return false;
            for (int k=i+2;k<n;++k) {
                int l=(k+1)%n;
                if (l!=i && across(i,j,k,l) && across(k,l,i,j)) return false;
            }
        }
        auto score=[&](int a,int b,int c) {
            Vec x=v[b]-v[a],y=v[c]-v[a],z=x.cross(y);
            const double projected=z.dot(normal);
            if (!(projected>eps && projected*projected>.04*z.norm2() && z.dot(reference)>eps)) return 0.;
            return projected/(x.norm2()+y.norm2()+(x-y).norm2());
        };
        // Keep the best of all valid splits of each sub-polygon. Greedy ear
        // choices can leave only a diagonal already present in the garment.
        struct Cell { double quality=0; int pivot=0; };
        std::vector<Cell> table(std::size_t(n)*n);
        auto cell=[&](int a,int b)->Cell& {return table[std::size_t(a)*n+b];};
        for (int i=0;i+1<n;++i) cell(i,i+1).quality=1.;
        for (int span=2;span<n;++span) for (int i=0;i+span<n;++i) {
            int j=i+span;
            if (span!=n-1 && std::binary_search(edges.begin(),edges.end(),Edge{loop[i],loop[j],false}))
                continue;
            auto& best=cell(i,j);
            for (int k=i+1;k<j;++k) {
                double value=(std::min)(cell(i,k).quality,cell(k,j).quality);
                if (value<=best.quality) continue;
                value=(std::min)(value,score(i,k,j));
                if (value>best.quality) best={value,k};
            }
        }
        if (!cell(0,n-1).pivot) return false;
        struct Span {int i,j;};
        Span stack[maxRim]{{0,n-1}};
        int count=1;
        while (count) {
            const Span span=stack[--count];
            const int i=span.i,j=span.j,k=cell(i,j).pivot;
            fill.push_back(loop[i]);fill.push_back(loop[k]);fill.push_back(loop[j]);
            if (k-i>1) stack[count++]={i,k};
            if (j-k>1) stack[count++]={k,j};
        }
        return true;
    };
    if (attemptFill(reference)) return true;
    // A mildly tilted projection can keep an uneven cut from projecting an
    // otherwise usable triangle edge-on. No accepted triangle may invert
    // relative to the original area normal.
    Vec u=reference.cross(std::abs(reference.x)<.8 ? Vec{1,0,0} : Vec{0,1,0});
    u=u*(1./std::sqrt(u.norm2()));
    const Vec w=reference.cross(u);
    for (int i=-1;i<=1;++i) for (int j=-1;j<=1;++j) if (i || j) {
        const auto tilted=reference+(u*i+w*j)*.16;
        if (attemptFill(tilted*(1./std::sqrt(tilted.norm2())))) return true;
    }
    return false;
}

// A UV seam can split a geometric vertex into multiple index values. Only
// identify exact copies with the same nonzero signed joint/weight pairs, so
// the two points continue to coincide after skinning and cloth simulation.
template<class Skin>
inline bool sameSkin(const Skin& a,const Skin& b) {
    unsigned used=0;
    for (int i=0;i<4;++i) if (a.weight[i]) {
        int j=0;
        while (j<4 && ((used&(1u<<j)) || a.joint[i]!=b.joint[j] || a.weight[i]!=b.weight[j])) ++j;
        if (j==4) return false;
        used|=1u<<j;
    }
    for (int j=0;j<4;++j) if (b.weight[j] && !(used&(1u<<j))) return false;
    return true;
}
template<class Point,class Skin>
inline bool aliases(const std::vector<Point>& pos,const std::vector<Skin>& skin,
                    const std::vector<float>& membership,List& ids) {
    List order(pos.size());
    ids.resize(pos.size());
    for (std::size_t i=0;i<pos.size();++i) {
        if (!std::isfinite(pos[i].x)||!std::isfinite(pos[i].y)||!std::isfinite(pos[i].z)) return false;
        ids[i]=order[i]=Index(i);
    }
    std::sort(order.begin(),order.end(),[&](Index i,Index j) {
        auto& a=pos[i]; auto& b=pos[j];
        if (a.x!=b.x) return a.x<b.x;
        if (a.y!=b.y) return a.y<b.y;
        if (a.z!=b.z) return a.z<b.z;
        return i<j;
    });
    for (std::size_t i=0;i<order.size();) {
        const Index a=order[i];
        std::size_t end=i+1;
        bool same=true;
        while (end<order.size()) {
            Index b=order[end];
            if (pos[a].x!=pos[b].x || pos[a].y!=pos[b].y || pos[a].z!=pos[b].z) break;
            if (std::abs(membership[a]-membership[b])>1.e-6f || !sameSkin(skin[a],skin[b]))
                same=false;
            ++end;
        }
        if (same) for (std::size_t k=i+1;k<end;++k) ids[order[k]]=a;
        i=end;
    }
    return true;
}

template<class Point>
inline void cap(Sections& out,const std::vector<Point>& positions,double cm,const List* canonical=nullptr) {
    auto id=[&](Index i) { return canonical ? (*canonical)[i] : i; };
    const int limit=canonical ? maxRim : 48;
    std::vector<Vertex> v(positions.size());
    for (auto i:out.body) v[id(i)].mask|=1;
    for (auto i:out.piece) v[id(i)].mask|=2;
    int shared=0;
    for (const auto& p:v) if (p.mask==3) ++shared;
    if (shared<4 || shared>maxRings*limit) return;

    // Include all incident edges. Any unresolved opening or non-manifold
    // edge touching the cut vetoes every cap for this draw.
    std::vector<Edge> edges;
    edges.reserve(12u*shared);
    for (const auto* stream:{&out.body,&out.piece}) {
        const auto& ids=*stream;
        for (std::size_t i=0;i<ids.size();i+=3) for (int e=0;e<3;++e) {
            const Index rawA=ids[i+e],rawB=ids[i+(e+1)%3];
            const Index a=id(rawA),b=id(rawB);
            if (v[a].mask!=3 && v[b].mask!=3) continue;
            if (a==b || edges.size()>=4096) return;
            edges.push_back({a,b,stream==&out.piece,rawA,rawB});
        }
    }
    std::sort(edges.begin(),edges.end());
    for (std::size_t i=0;i<edges.size();i+=2) {
        if (i+1>=edges.size()) return;
        const Edge x=edges[i],y=edges[i+1];
        if (x.a!=y.b || x.b!=y.a || (i+2<edges.size() && x.key()==edges[i+2].key())) return;
        if (x.piece==y.piece) continue;
        const Edge b=x.piece?y:x;
        if (v[b.a].next!=-1 || v[b.b].incoming) return;
        v[b.a].original=x.originalA==y.originalB && x.originalB==y.originalA;
        v[b.a].next=b.b;
        v[b.b].incoming=true;
    }
    List fill;
    Bound bounds[maxRings]{};
    int rings=0;
    for (int i=0;i<int(v.size());++i) {
        if (v[i].mask!=3 || v[i].seen) continue;
        if (rings==maxRings) return;
        Index loop[maxRim];
        int j=i,n=0;
        bool cut=false;
        do {
            if (j<0 || v[j].seen || !v[j].incoming || n==limit) return;
            cut|=v[j].original;
            loop[n++]=Index(j);v[j].seen=true;j=v[j].next;
        } while (j!=i);
        auto& b=bounds[rings];
        // Require a shared edge before stitching to exclude separate pieces
        // that already meet along an authored border.
        if (!cut) return;
        if (!fan(loop,n,positions,cm,edges,b,fill) &&
            (!canonical || !triangulate(loop,n,positions,cm,edges,b,fill))) return;
        for (int k=0;k<rings;++k) {
            const double size=b.radius+bounds[k].radius;
            if ((b.center-bounds[k].center).norm2()<=size*size) return;
        }
        ++rings;
    }
    // Edges were oriented by the retained face. Close the opposing halves
    // with opposite winding, committing only after every ring passed.
    out.piece.insert(out.piece.end(),fill.begin(),fill.end());
    out.body.insert(out.body.end(),fill.rbegin(),fill.rend());
}
} // namespace detail

// XYZ positions are in rest space, scaled to cm. Common translation cancels.
// Missing/ambiguous geometry disables caps without invalidating the partition.
template<class Point>
inline bool split(const List& indices,const std::vector<float>& membership,Sections& out,
                  const std::vector<Point>& positions,float cmPerUnit=1.f) {
    if (!split(indices,membership,out)) return false;
    if (!out.body.empty() && !out.piece.empty() && positions.size()==membership.size() &&
        std::isfinite(cmPerUnit) && cmPerUnit>0)
        detail::cap(out,positions,cmPerUnit);
    return true;
}

// Stitch duplicate indices for cap detection only. All source faces retain
// their original material, UVs, skinning and winding.
template<class Point,class Skin>
inline bool split(const List& indices,const std::vector<float>& membership,Sections& out,
                  const std::vector<Point>& positions,float cmPerUnit,const std::vector<Skin>& skin) {
    if (!split(indices,membership,out)) return false;
    if (!out.body.empty() && !out.piece.empty() && positions.size()==membership.size() &&
        skin.size()==positions.size() && std::isfinite(cmPerUnit) && cmPerUnit>0) {
        List ids;
        if (detail::aliases(positions,skin,membership,ids))
            detail::cap(out,positions,cmPerUnit,&ids);
    }
    return true;
}
} // namespace part_surface
