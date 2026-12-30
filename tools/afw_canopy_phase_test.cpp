// A finite surface can border the sky in both coarse footprints.
// Reconstruct only a continued slope seen in both eyes. This fixture
// keeps unilateral sky gaps, occluders and moving subjects explicit.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwref;
int main(){
    constexpr int w=40,c=w/2,center=c*w+c;
    std::vector<float> a(w*w*3),b(w*w*3);
    std::vector<u32> da(w*w),db(w*w);
    Src fresh{{w,w,a.data()},{w,w,da.data()}},held{{w,w,b.data()},{w,w,db.data()}};
    int count=0,bad=0;
    for(int dim:{20,28,40})for(int axis:{0,1})for(int sign:{-1,1})for(int polarity:{-1,1}){
        for(int t=0;t<15;t++){
            float k[88]{};
            for(int i=0;i<3;i++){
                float*p=k+20*i;
                p[3]=.1f;p[4]=p[9]=p[14]=1;
                p[16]=p[19]=-1;p[17]=p[18]=1;
            }
            for(int i=60;i<68;i++)k[i]=i<62?w:dim;
            k[70]=k[75]=k[78]=1;k[84]=8.f/15.f;
            const float z=t==7?7.5f:14.f;
            const float f=t==13?0.f:sign*.5f;
            k[20+axis]=(axis?2.f:-2.f)*f*z/w;
            k[11]=k[35]=sign*.21f/dim;
            k[15]=k[31]=-sign*.26f/dim;
            const float tilt=t==6?0.f:.035f;
            auto field=[&](float x,float y){
                return .38f+polarity*(.044f*x-.008f*x*x+tilt*y);
            };
            float offset=t==5?-.03f:.03f;
            for(int y=0;y<w;y++)for(int x=0;x<w;x++)for(int channel=0;channel<3;channel++){
                int p=3*(y*w+x)+channel;
                float u=(axis?y:x)-c,v=(axis?x:y)-c;
                a[p]=sat(field(u+f,v)+polarity*offset);
                b[p]=sat(field(u,v));
            }
            auto valid=[&](float depth,u32 flag){return (asU(.1f/depth)&~127u)|flag;};
            u32 mask=t==1?0:t==2?3:1;
            std::fill(da.begin(),da.end(),valid(t==12?z*1.03f:z,mask));
            std::fill(db.begin(),db.end(),valid(z,mask));
            int p=(dim/2+2)*w+dim/2+1;
            if(t!=3)da[p]=0;
            if(t!=4)db[p]=0;
            if(t>=8 && t<11)da[p-1]|=t==8?4u:t==9?16u:32u;
            if(t==11)db[p-1]=valid(.75f*z,mask);
            afwseed::SCfg cfg;cfg.grid=3;cfg.heldMoveBit=t!=14;
            afwseed::SStats st{};Out result;
            afwseed::warpS(k,fresh,held,true,true,cfg,result,st);
            const f2 uv={(c+.5f+(axis?0.f:f))/w,(c+.5f+(axis?f:0.f))/w};
            const f3 core=held.c.sample(uv);
            // The direct fresh owner wins the disagreement control.
            bool good=result.src[center]==(t==12?2:1);
            if(t!=12){
                for(int k=0;k<3;k++){
                    const float gain=polarity*(result.c[3*center+k]-core.x);
                    good&=t<=2 ? (gain>.001f && gain<.006f) : fabsf(gain)<2.e-5f;
                }
            }
            if(!good && bad++<20)std::printf("trial %d dim %d axis %d sign %d polarity %d source %u gain %.6f\n",
                t,dim,axis,sign,polarity,(unsigned)result.src[center],polarity*(result.c[3*center]-core.x));
            count++;
        }
    }
    std::printf("AFW bilateral canopy phase %d checks, %d failed\n",count,bad);
    return bad?1:0;
}
