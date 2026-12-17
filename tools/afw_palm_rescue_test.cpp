// Independent ray/plane oracle for valid-but-wrong-background edge recovery.
// This checks a specific recovery, not complete hand reconstruction or headset acceptance.
#include "afwseed.h"
#include <cstdio>
using namespace afwref;
int main(){
 const int W=256,H=128;int failures=0,recovered=0,missing=0;
 for(float slope:{-2.f,-1.f,0.f,1.f,2.f})for(float distance:{.18f,.3f,.5f})for(int side:{-1,1}){
 float k[128]{};for(int c=0;c<3;c++){float*p=k+20*c;p[3]=.1f;p[4]=p[9]=p[14]=1;p[16]=-1;p[17]=1;p[18]=1;p[19]=-1;}
 k[0]=-.032f*side;k[20]=k[40]=.032f*side;for(int i=60;i<68;i++)k[i]=(i%2)?H:W;
 std::vector<u32>d[2];std::vector<float>rgb[2];Src src[2];
 auto hit=[&](float ox,int x,int y,float margin,float &z){float rx=2*(x+.5f)/W-1,ry=1-2*(y+.5f)/H;z=(distance+slope*ox)/(1-slope*rx);float wx=ox+rx*z,wy=ry*z;return z>.05f&&fabsf(wx)<.075f-margin&&fabsf(wy)<.09f-margin;};
 for(int c=0;c<2;c++){d[c].resize(W*H);rgb[c].resize(W*H*3);for(int y=0;y<H;y++)for(int x=0;x<W;x++){float z;bool h=hit(k[c*20],x,y,0,z);d[c][y*W+x]=(asU(.1f/(h?z:6.f))&~63u)|(h?32u:0u);rgb[c][3*(y*W+x)]=h?1.f:0.f;}src[c].d={W,H,d[c].data()};src[c].c={W,H,rgb[c].data()};}
 afwseed::SCfg cfg;cfg.grid=3;cfg.early=.5f;cfg.disabled=afw_live::ColumnFill|afw_live::DiagonalFill|afw_live::MovingOwn|afw_live::ForegroundLastResort;
 Out old,o;afwseed::SStats st;afwseed::warpS(k,src[0],src[1],true,true,cfg,old,st);
 cfg.disabled|=afw_live::RescueMissOnly;afwseed::warpS(k,src[0],src[1],true,true,cfg,o,st);
 int eligible=0,holes=0;for(int y=0;y<H;y++)for(int x=0;x<W;x++){float z;if(!hit(k[40],x,y,.012f,z))continue; // exclude true silhouette disocclusions
  f3 w=pos(K{k},CD_)+ray(K{k},CD_,{(x+.5f)/W,(y+.5f)/H})*z;f2 uv=proj(K{k},CA_,w-pos(K{k},CA_));if(uv.x<.02f||uv.x>.98f||uv.y<.02f||uv.y>.98f)continue;
  eligible++;const auto i=3*(y*W+x);bool before=old.c[i]>=.9f,after=o.c[i]>=.9f;failures+=before&&!after;recovered+=!before&&after;holes+=!after;}
 missing+=holes;
 printf("slope %.1f distance %.2f side %d interior %d holes %d\n",slope,distance,side,eligible,holes);
 }
 printf("Guide edge rescue recovered %d interior pixels, %d regressions, %d holes remaining.\n",recovered,failures,missing);
 return failures||missing||recovered!=10?1:0;
}
