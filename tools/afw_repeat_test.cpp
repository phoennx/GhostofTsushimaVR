#include "../mod/src/afw_repeat.h"
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <random>

using namespace afw::visibility;
namespace rr=afw::repeat;
struct Key {
    bool ok=true;
    int mode=0,guarded=0;
    uint64_t fa=1,fb=2;
    float agree=.02f;
    GvPose dst{};
    afw_cache::Inputs inputs{};
    Bands bands{};
};
static void keys(){
    auto k=Key{}; k.guarded=2600;
    const rr::Sections fields{210,422,470,660,804,1140};
    for(int i=0;i<1412;i++)k.inputs.add(static_cast<unsigned char>(i));
    auto f=[&](const Key& n){return rr::classify(n,k,fields,2632,Bands{});};
    Key p=k;
    assert(f(k)==rr::nasalOnly);
    p.ok=false;assert(f(p)==rr::noKey);
    p=k;p.fa++;assert(f(p)==rr::srcA);
    p=k;p.fb++;assert(f(p)==rr::srcB);
    p=k;p.mode++;assert(f(p)==rr::mode);
    p=k;p.agree+=.001f;assert(f(p)==rr::agree);
    p=k;p.dst.q[2]=.00001f;assert(f(p)==rr::dst);
    p=k;p.dst.p[0]=.000001f;assert(f(p)==rr::dst);
    p=k;p.inputs.valid=false;assert(f(p)==rr::invalid);
    p=k;p.inputs.used--;assert(f(p)==rr::policy);
    p=k;p.bands.active=true;assert(f(p)==rr::both);
    p.guarded=2690;assert(f(p)==rr::meshOnly);
    p.bands.active=false;assert(f(p)==rr::hit);
    int n=0;
    for(size_t i=0;i<k.inputs.used;i++) for(int j=0;j<8;j++){
        p=k;p.inputs.bytes[i]^=1u<<j;
        auto r=f(p);
        assert(r==(i<210?rr::cameraA:i<422?rr::cameraB:i<470?rr::output:i<660?rr::hero:
                     i<804?rr::grips:i<1140?rr::material:rr::policy));n++;
    }
    printf("PASS %d bit flips classified and refused incremental updates, individual miss categories, overflow and length\n",n);
}
static long long coverage(const Bands& b,int g,int h,int w) {
    long long a=0;
    for(int j=0;j<rows;j++) {
        int l=b.active?b.left[j]:g<0?-g:0;
        int r=b.active?b.right[j]:g>0?g:w;
        a+=(r-l)*(b.y(j+1,h)-b.y(j,h));
    }
    return a;
}
static long long proof(const rr::Patch& patch,int w,int h,int oldG,Bands old,int needG,Bands need,int& calls){
    struct Rect { int x,y,r,t; };
    Rect rect[rows*2];int n=0;
    long long pixels=0;
    patch.draw(h,[&](int x,int y,int r,int t){
        assert(x>=0 && r<=w && x<r && y>=0 && y<t && t<=h && n<2*rows);
        for(int i=0;i<n;i++)assert(rect[i].x>=r || rect[i].r<=x || rect[i].t<=y || rect[i].y>=t);
        rect[n++]={x,y,r,t};pixels+=(r-x)*(t-y);
    });
    calls=n;
    assert((n!=0)==patch.gained);
    for(int j=0;j<rows;j++){
        auto l=[&](const Bands& b,int g){return b.active?b.left[j]:g<0?-g:0;};
        auto r=[&](const Bands& b,int g){return b.active?b.right[j]:g>0?g:w;};
        int a=l(old,oldG),b=r(old,oldG),c=l(need,needG),d=r(need,needG);
        int L=std::min(a,c),R=std::max(b,d);
        assert(l(patch.merged,patch.edge)==L && r(patch.merged,patch.edge)==R);
        int seen=0,y=old.y(j,h),bottom=old.y(j+1,h);
        for(int i=0;i<n;i++){
            auto box=rect[i];
            if(box.t<=y || box.y>=bottom)continue;
            assert(box.y<=y && box.t>=bottom);
            assert(box.x>=L && box.r<=R && (box.r<=a || box.x>=b));
            seen+=box.r-box.x;
        }
        assert(seen==(R-L)-(b-a));
    }
    assert(pixels+coverage(old,oldG,h,w)==coverage(patch.merged,patch.edge,h,w));
    return pixels;
}
static void randomRows(){
    std::mt19937 rand(53413);
    rr::Patch patch;
    assert(!patch.prepare(0,{},800,{},1024,1024));
    assert(!patch.prepare(-120,{},800,{},1024,1024));
    assert(!patch.prepare(512,{},800,{},1024,191));
    assert(!patch.prepare(1024,{},800,{},1024,1024));
    assert(!patch.prepare(1000,{},-1024,{},1024,1024));
    Bands err{};err.active=true;
    assert(!patch.prepare(768,err,800,{},1024,1024));
    const int N=120000;
    for(int k=0;k<N;k++){
        const int w=256+rand()%5600,h=192+rand()%5021,s=k%2?1:-1;
        auto nasal=[&](){return s>0?int(w-1-rand()%(w/5)):-int(1+rand()%(w/5));};
        int a=nasal(),b=k%7?nasal():0;
        auto mk=[&](int g){
            Bands q{};
            q.active=g && (rand()%3)!=0;
            for(int i=0;i<rows;i++){
                q.left[i]=(g<0?-g:0)+rand()%(w/4);
                q.right[i]=(g>0?g:w)-rand()%(w/4);
            }
            return q;
        };
        auto prev=mk(a),next=mk(b);
        assert(patch.prepare(a,prev,b,next,w,h));
        int calls;
        proof(patch,w,h,a,prev,b,next,calls);
        assert(patch.edge==afw::nasalUnion(a,b));
        if(!b)assert(!patch.edge && !patch.merged.active);
    }
    printf("PASS %d random upgrades, both signs, odd widths and heights, full restoration and malformed bounds\n",N);
}
int main(){keys();randomRows();}
