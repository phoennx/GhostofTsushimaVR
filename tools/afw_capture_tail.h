#pragma once
#include "../mod/src/afwcapfmt.h"
#include "../mod/src/afw_material.h"
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace afwcap {
struct CaptureTail {
    std::vector<CapRefX> records;
    std::vector<afw_surface::Pair> material;
};

// Start immediately after the source images. Walking the reference outputs
// preserves RC2 when later optional sections or future data follow it.
inline CaptureTail readTail(const std::vector<uint8_t>& bytes, size_t at,
                            const std::vector<CapRef>& refs) {
    CaptureTail out;
    if(at>bytes.size() || refs.empty())return out;
    for(const auto& r:refs) {
        const size_t bpp=(r.fmt>=9 && r.fmt<=22)?8u:4u;
        if(!r.W || !r.H || (bytes.size()-at)/bpp/r.W<r.H)return out;
        at+=size_t(r.W)*r.H*bpp;
    }
    CapTrailer rc{};
    if(bytes.size()-at<sizeof rc)return out;
    std::memcpy(&rc,bytes.data()+at,sizeof rc);
    at+=sizeof rc;
    if(std::memcmp(rc.magic,"GVCAPRC2",8) || rc.ver!=1 || rc.nRef!=refs.size() ||
       (bytes.size()-at)/sizeof(CapRefX)<refs.size())return out;
    out.records.resize(refs.size());
    std::memcpy(out.records.data(),bytes.data()+at,refs.size()*sizeof(CapRefX));
    at+=refs.size()*sizeof(CapRefX);

    CapMaterial mat{};
    if(bytes.size()-at<sizeof mat)return out;
    std::memcpy(&mat,bytes.data()+at,sizeof mat);
    at+=sizeof mat;
    if(std::memcmp(mat.magic,"GVAFWS01",8) || mat.nRef!=refs.size() ||
       mat.pairBytes!=sizeof(afw_surface::Pair) || (bytes.size()-at)/mat.pairBytes<refs.size())return out;
    out.material.resize(refs.size());
    std::memcpy(out.material.data(),bytes.data()+at,refs.size()*mat.pairBytes);
    return out;
}

// Legacy trials recorded valid rig poses without clocks. An explicit age
// override is diagnostic only. Never supply missing joints or infer a clock.
inline bool restoreMaterial(const CaptureTail& tail, size_t i, const CapRef& r,
                            const char* ageOverride, afw_surface::Pair& result) {
    result={};
    if(i>=tail.material.size() || i>=tail.records.size() || r.reserved[0]!=3 ||
       r.reserved[1] || !r.hasB || tail.records[i].gripMask!=3u)return false;
    auto p=tail.material[i];
    if(ageOverride) {
        char* end=nullptr;
        const float age=std::strtof(ageOverride,&end);
        if(end==ageOverride || *end)return false;
        p.j[0].h[3]=age;
    }
    if(!afw_surface::ready(p) || p.tip[3]!=std::floor(p.tip[3]))return false;
    bool any=false;
    for(const auto& j:p.j) {
        if(j.f[3]==0.f)continue;
        if(j.f[3]!=1.f)return false;
        float q2=0.f,d2=0.f;
        for(float x:j.q)q2+=x*x;
        for(int k=0;k<3;++k) {
            const float d=j.f[k]-j.h[k];
            d2+=d*d;
        }
        if(!(q2>.95f && q2<1.05f && std::fabs(j.q[3])>.995f && d2<.25f*.25f))return false;
        any=true;
    }
    if(!any)return false;
    if(p.j[3].f[3]) {
        float d2=0.f;
        for(int k=0;k<3;++k) {
            const float d=p.tip[k]-p.j[3].f[k];
            d2+=d*d;
        }
        if(!(d2>.01f && d2<4.f))return false;
    }
    result=p;
    return true;
}
} // namespace afwcap
