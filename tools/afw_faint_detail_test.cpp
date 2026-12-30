// A faint atmospheric mark on a static surface can cover the whole scene.
// Exercise the real CPU resolve, including both jittered depth grids.
#include "../mod/src/afwseed.h"
#include <cstdio>

using namespace afwref;

// A subpixel impulse may already exceed all four neighbors at the same
// phase. The correction must never push it beyond their two-code margin.
static int peaks() {
    constexpr int w=12;
    std::vector<float> rgb(w*w*3);
    const Col image{w,w,rgb.data()};
    int bad=0;
    for(int sign:{-1,1})for(int channel=0;channel<3;++channel) {
        std::fill(rgb.begin(),rgb.end(),.5f);
        rgb[3*(6*w+6)+channel]+=.4f*sign;
        for(int x=-8;x<=8;++x)for(int y=-8;y<=8;++y) {
            const f2 uv{(6.5f+x/16.f)/w,(6.5f+y/16.f)/w};
            const f3 core=image.sample(uv),out=afwseed::surfaceDetail(image,uv,core);
            // Unmarked surfaces retain the original bounded cubic. At this
            // quarter phase its measured impulse already reaches the cap.
            if(x==4 && y==4) {
                const auto ch=channel==0?&f3::x:channel==1?&f3::y:&f3::z;
                const f3 clear=afwseed::surfaceDetail(image,uv,core,1.f,true);
                if(fabsf((clear.*ch-core.*ch)*sign-.030f)>1.e-5f ||
                   fabsf(out.*ch-core.*ch)>1.e-5f)++bad;
            }
            const f3 l=image.sample({uv.x-1.f/w,uv.y}),r=image.sample({uv.x+1.f/w,uv.y});
            const f3 u=image.sample({uv.x,uv.y-1.f/w}),d=image.sample({uv.x,uv.y+1.f/w});
            for(auto ch:{&f3::x,&f3::y,&f3::z}) {
                const float lo=std::min({l.*ch,r.*ch,u.*ch,d.*ch})-2.f/255.f;
                const float hi=std::max({l.*ch,r.*ch,u.*ch,d.*ch})+2.f/255.f;
                if(out.*ch<std::min(core.*ch,lo)-1.e-5f || out.*ch>std::max(core.*ch,hi)+1.e-5f)++bad;
            }
        }
    }
    std::printf("AFW bright and dark RGB impulses, %d failed channels\n",bad);
    return bad;
}

int main() {
    constexpr int w=40, c=w/2, center=c*w+c;
    std::vector<float> rgb(w*w*3);
    std::vector<u32> da(w*w),db(w*w);
    Src fresh{{w,w,rgb.data()},{w,w,da.data()}}, held{{w,w,rgb.data()},{w,w,db.data()}};
    int count=0,bad=0;
    for(int dim:{20,28,40})for(int axis=0;axis<2;++axis)for(int sign:{-1,1}) {
        for(int y=0;y<w;++y)for(int x=0;x<w;++x) {
            const float v=(axis?y:x)==c?.48f:.40f;
            const int p=3*(y*w+x);
            rgb[p]=rgb[p+1]=rgb[p+2]=v;
        }
        for(int trial=0;trial<24;++trial) {
            float k[88]{};
            for(int i=0;i<3;++i) {
                float *p=k+i*20;
                p[3]=.1f;p[4]=p[9]=p[14]=1;
                p[16]=p[19]=-1;p[17]=p[18]=1;
            }
            for(int i=60;i<68;++i)k[i]=i<62?w:dim;
            k[70]=k[75]=k[78]=1;
            k[84]=8.f/15.f;
            const float z=trial==5?8.2f:trial==6?7.9f:trial==7?1.7f:trial==8?1.9f:trial==9?4.f:12.f;
            k[20+axis]=(axis?1.f:-1.f)*sign*z/w;
            k[11]=k[35]=sign*.21f/dim;
            k[15]=k[31]=-sign*.26f/dim;
            u32 qa=1,qb=1;
            if(trial==0)qa=qb=0;
            if(trial==1)qa=0;
            if(trial==2)qb=0;
            if(trial==3 || trial==5 || trial==6)qa=2;
            if(trial==4 || trial==9)qb=3;
            if(trial==10)k[84]=.2f;
            if(trial==11)k[75]=0;
            auto depth=[](float v,u32 bits){return (asU(.1f/v)&~127u)|bits;};
            std::fill(da.begin(),da.end(),depth(trial==12?z*1.03f:z,qa));
            std::fill(db.begin(),db.end(),depth(z,qb));
            // The affected texel is off the selected ray but inside
            // the corresponding six-by-six ridge gather.
            if(trial>=13 && trial<=22) {
                u32& p=(trial%2?da:db)[(dim/2+2)*w+dim/2+1];
                if(trial<=14)p|=4u;
                else if(trial<=16)p|=16u;
                else if(trial<=18)p|=32u;
                else if(trial<=20)p=0;
                else p=depth(z*.66f,1);
            }
            afwseed::SCfg cfg;cfg.grid=3;cfg.heldMoveBit=trial!=23;
            Out base,candidate;
            afwseed::SStats st{};
            k[7]=40;afwseed::warpS(k,fresh,held,true,true,cfg,base,st);
            k[7]=0;afwseed::warpS(k,fresh,held,true,true,cfg,candidate,st);
            const bool eligible=trial<=5 || trial==8;
            const float gain=candidate.c[3*center]-base.c[3*center];
            // The depth-disagreement control selects fresh class 2.
            bool ok=base.d==candidate.d && base.src==candidate.src && base.src[center]==(trial==12?2:1);
            for(int channel=0;channel<3;++channel) {
                const int p=3*center+channel;
                ok&=fabsf(candidate.c[p]-base.c[p]-(eligible?.0075f:0.f))<2.e-5f;
            }
            ++count;
            if(!ok) {
                std::printf("trial %d depth %d axis %d sign %d gain %.7f class %u\n",trial,dim,axis,sign,gain,unsigned(base.src[center]));
                ++bad;
            }
        }
    }
    std::printf("AFW faint world detail %d cases, %d failed\n",count,bad);
    return (bad+peaks())?1:0;
}
