// A moderate atmospheric mark requires corroboration and one signed
// RGB increment. Check SDR, PQ, interval limits and disagreement.
#include "../mod/src/afwseed.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
using namespace afwref;
static uint32_t seed=38195;
static uint32_t rnd(){seed=1664525u*seed+1013904223u;return seed;}
static float frac(){return float(rnd()>>8)/16777216.f;}
int main(){
 constexpr int size=8;
 float colors[size*size*3],fresh[size*size*3];
 Col A{size,size,fresh},B{size,size,colors};
 for(float mode:{0.f,80.f,-100.f,200.f,500.f,1000.f}){
  int failures=0,activate=0,flips=0,largest=0,eligible=0,asym=0;
  float maxDelta=0;
  for(int i=0;i<160000;i++){
   const float cap=mode==0.f?255.f:1023.f;
   float level=frac()*(mode==0.f?1.f:.78f);
   float span=std::pow(frac(),2.f)*(i%5==0?.31f:.071f)+.001f;
   float chroma=(i%4==1?.002f:i%4==2?.05f:i%4==3?.27f:0.f);
   float base[]={level+chroma*(frac()-.5f),level,level+chroma*(frac()-.5f)};
   auto code=[&](float raw){return std::round(sat(raw)*cap)/cap;};
   for(int j=0;j<size*size;j++){
    const float y=span*(frac()-.5f);
    for(int c=0;c<3;c++)colors[3*j+c]=code(base[c]+y+(c!=1 && i%2?span*(frac()-.5f):0.f));
   }
   const f2 uv{i%7==0?frac():(3.5f+frac())/size,i%9==0?frac():(3.5f+frac())/size};
   const f2 vote{frac(),frac()};
   const float w=i%13?frac():1.f;
   const float travel=i%8==0?0.f:i%8==1?.015625f:i%8==2?.0390625f:1.f;
   const int x=int(floorf(uv.x*size-.5f)),y=int(floorf(uv.y*size-.5f));
   f3 a=B.load(x,y),b=B.load(x+1,y),c=B.load(x,y+1),d=B.load(x+1,y+1);
   const f3 core=B.sample(uv);
   float pw=mode?log2f(fabsf(mode)*.005f):0.f;
   float peak=std::max({core.x,core.y,core.z});
   float scale=mode?std::clamp(exp2f(5.f*peak-(.41666667f*pw+.8254f)),1.f,4.5f):1.f;
   float width=peak-std::min({core.x,core.y,core.z});
   float alpha=w*(mode?sat(std::min((.585f+.07f*pw-peak)*20.f,(.26f-width)*12.5f)):1.f);
   float trust=sat((travel-.015625f)*(64.f/3.f));
   float amplitude=0;
   for(auto channel:{&f3::x,&f3::y,&f3::z}){
    auto lo=std::min({a.*channel,b.*channel,c.*channel,d.*channel});
    auto hi=std::max({a.*channel,b.*channel,c.*channel,d.*channel});
    amplitude=std::max(amplitude,255.f*scale*(hi-lo));
   }
   float target=core.y+(frac()-.5f)*(i%3?.032f:.20f)/scale;
   for(int j=0;j<size*size;j++){
    fresh[j*3]=frac();fresh[j*3+2]=frac();fresh[j*3+1]=code(target+(.5f-frac())*.003f/scale);
   }
   const Col* V=i%11?&A:nullptr;
   const f3 v0=core;
   const f3 v1=afwseed::surfaceDetail(B,uv,core,w,false,travel,mode,nullptr,vote,V,true);
   const float mismatch=fabsf((A.sample(vote).y-core.y)*(255.f*scale));
   float agreement=sat((8.f-mismatch)*.25f)*sat(amplitude-1.f)*sat((32.f-amplitude)*.125f);
   bool gate=V && trust>0.f && alpha>0.f && agreement>0.f;
   if(gate)eligible++;
   float hiD=-1000,loD=1000;
   for(auto channel:{&f3::x,&f3::y,&f3::z}){
    float val=v1.*channel,old=v0.*channel;
    float lo=std::min({a.*channel,b.*channel,c.*channel,d.*channel});
    float hi=std::max({a.*channel,b.*channel,c.*channel,d.*channel});
    float delta=(val-old)*255.f*scale;
    hiD=std::max(hiD,delta);loD=std::min(loD,delta);
    int packed=int(fabsf(std::round(val*cap)-std::round(old*cap)));
    if(!std::isfinite(val) || val<lo-.000002f || val>hi+.000002f || fabsf(delta)>.96875f*alpha*trust*agreement+.00015f ||
       fabsf(val-core.*channel)>.030f*alpha/scale+.000001f || (!gate && fabsf(delta)>.00015f) || (!mode && packed>1))failures++;
    maxDelta=std::max(maxDelta,fabsf(delta));largest=std::max(largest,packed);
   }
   if(hiD-loD>.00015f)flips++;
   if(hiD>.001f || loD<-.001f)activate++;
   if(!gate && (v0.x!=v1.x||v0.y!=v1.y||v0.z!=v1.z))asym++;
  }
  printf("%.0f n160000 eligible %d activated %d failed %d unequalRGB %d alteredOutsideGate %d packedMax %d maxScaledStep %.7f\n",mode,eligible,activate,failures,flips,asym,largest,maxDelta);
  if(failures||flips||asym||activate<1)return 1;
 }
 return 0;
}
