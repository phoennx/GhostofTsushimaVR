#include "../mod/src/afw_crop_grid.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <limits>
#ifdef WITH_COMPANION
#include "foveation.hpp"
#include "gaze_projection.hpp"
#endif
using namespace afw_crop_grid;
namespace {
CheekyHostAfwV1 camera(unsigned output, float a,float b,int sign=1) {
    CheekyHostAfwV1 v{};v.frame=2;v.epoch=1;v.width=output;v.height=2880;v.eye=0;
    const float l=std::tan(a*.01745329252f),r=std::tan(b*.01745329252f);
    for (int e=0;e<2;++e) {
        auto* m=v.projection[e];m[0]=2/(l+r);m[5]=.94f;m[10]=.00001f;
        m[11]=float(sign);m[14]=.1f;m[8]=sign*(e?-1.f:1.f)*(l-r)/(l+r);
        m[9]=sign*.055f;
    }
    return v;
}
struct Offset {int origin; int scaled; int size; double error;};
Offset actual(const CheekyHostAfwV1& v, unsigned in,float region, int e) {
    const auto* m=v.projection[e];
    const float l=(-1.f-m[8]*m[11])/m[0],r=(1.f-m[8]*m[11])/m[0];
    const float u=-l/(r-l);
    const int w=int(std::lround(double(in)*region));
    const int x=int(std::llround(double(u)*in-.5*w));
    const int start=x*int(v.width)/int(in);
    const int extent=(w*v.width+in-1)/in;
#ifdef WITH_COMPANION
    using namespace cheeky::foveated_dlss;
    float cu,cv; assert(projection_forward_center(gaze_projection_from_matrix(m),cu,cv));
    FoveationParameters p{};p.width=region;
    FoveationGeometry crop{};
    assert(calculate_foveation_geometry_at_center(p,{cu,cv,1},in,1920,v.width,v.height,0,0,crop));
    assert(unsigned(x)==crop.input_base_x && unsigned(start)==crop.output_base_x &&
           unsigned(w)==crop.input_width && unsigned(extent)==crop.output_width);
#endif
    return {x,start,extent,(x+.5*w)*double(v.width)/in-start-.5*extent};
}
void unchanged(const CheekyHostAfwV1& v,unsigned in=1800,float w=.55f) {
    auto t=v;Fit res;
    assert(!align(t,in,w,res));
    assert(!std::memcmp(&v,&t,sizeof(v)));
}
int layer(unsigned out,unsigned in,float w,float a,float b,int sign) {
    auto v=camera(out,a,b,sign); Fit fit;
    auto t=v;
    const bool ok=align(t,in,w,fit);
    if(!ok) { assert(!std::memcmp(&v,&t,sizeof(t)));return 0; }
    const auto l=actual(v,in,w,0),r=actual(v,in,w,1);
    const auto nl=actual(t,in,w,0),nr=actual(t,in,w,1);
    assert(l.size==nl.size && r.size==nr.size && l.size==r.size);
    assert(std::abs(l.origin-nl.origin)<=1 && std::abs(r.origin-nr.origin)<=1);
    const double d0=std::abs(l.error-r.error),d1=std::abs(nl.error-nr.error);
    assert(std::abs(d0-fit.before)<1e-9 && std::abs(d1-fit.after)<1e-9);
    assert(d1<=.5*d0+1e-9 && std::abs(nl.error)+std::abs(nr.error)<=std::abs(l.error)+std::abs(r.error)+1e-9);
    for(int eye=0;eye<2;++eye)t.projection[eye][8]=v.projection[eye][8];
    assert(!std::memcmp(&v,&t,sizeof(v)));
    v.eye=1;
    Fit alt;
    assert(align(v,in,w,alt) && fit.x[0]==alt.x[0] && fit.x[1]==alt.x[1]);
    return 1;
}
}
int main() {
    auto v=camera(2696,57.f,50.75f);
    auto sample=v;
    Fit fit;
    assert(align(sample,1800,.55f,fit));
    assert(actual(v,1800,.55f,0).scaled==760 && actual(v,1800,.55f,1).scaled==452);
    assert(actual(sample,1800,.55f,0).scaled==762 && actual(sample,1800,.55f,1).scaled==452);
    assert(std::abs(fit.before-.5422222222)<1e-6 && std::abs(fit.after-.04)<1e-6);
    unchanged(v,0);unchanged(v,2696);unchanged(v,3840);unchanged(v,8);
    unchanged(v,1800,1.f);unchanged(v,1800,-.55f);unchanged(v,1800,std::numeric_limits<float>::infinity());
    auto p=v;p.eye=2;unchanged(p);p=v;p.epoch=0;unchanged(p);p=v;p.flags=1;unchanged(p);
    p=v;p.projection[0][8]=NAN;unchanged(p);p=v;p.projection[0][9]+=.1f;unchanged(p);
    p=v;p.projection[1][0]*=1.1f;unchanged(p);p=v;p.projection[0][11]=-1;unchanged(p);
    unchanged(camera(2696,57,43));unchanged(camera(2696,57,57));
    std::string s=R"({"host_afw_extension_version":3,"AfwAutomaticCoverage":false,"AfwManualCoverage":false,"NrEnabled":false,"FixMotionBlur":false,"Enabled":true,"AutoStereoAlignment":true,"CenterMode":0,"CenterSupersampling":1,"AlignmentBorder":false,"ManualStereoMapping":false,"IndependentOpenXRGaze":false,"Width":0.55,"Height":0.45})";
    assert(parse(s.c_str())==.55f && !parse(nullptr) && !parse("{}"));
    for (auto key:{"host_afw_extension_version","AfwAutomaticCoverage","AfwManualCoverage","NrEnabled","FixMotionBlur","Enabled","AutoStereoAlignment","CenterMode","CenterSupersampling","AlignmentBorder","ManualStereoMapping","IndependentOpenXRGaze","Width"}) {
        auto t=s;auto k=t.find(std::string("\"")+key+"\":");
        assert(k!=std::string::npos);
        t[k+std::strlen(key)+3]='?'; assert(!parse(t.c_str()));
    }
    unsigned tested=0,changed=0;
    for(int sign:{1,-1})for(float a:{42.f,45.f,50.f,53.f,54.f,57.f,58.f,61.5f,64.f,66.f,70.f})
    for(float trim:{0.f,.75f,1.f,2.f,3.f,4.f,5.f,6.f,6.25f})
    for(unsigned out:{1024,1220,1536,1792,1824,2064,2274,2400,2592,2692,2696,2880,3200,3584,3840,4096,4512,6144,8192})
    for(float ratio:{.33333333f,.5f,.58f,.606f,.66666667f,.72f,.75f,.8f,.85f,1.f})
    for(float w:{.10f,.25f,.4f,.45f,.51f,.55f,.60f,.66667f,.7f,.79f,.80f,.875f,.95f})
    for(unsigned step:{1u,4u,8u,16u}) {
        const unsigned in=step*unsigned(std::ceil(out*ratio/step));
        changed+=layer(out,in,w,a,a-trim,sign);++tested;
    }
    assert(changed>50000u);std::printf("AFW fixed-center crop phase %.6f -> %.6f. %u / %u adjusted.\n",fit.before,fit.after,changed,tested);
}