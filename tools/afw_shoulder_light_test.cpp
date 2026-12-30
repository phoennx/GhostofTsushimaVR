// Tracked shoulders require independent projected and held-eye agreement.
#include "../mod/src/afwseed.h"
#include <cstdio>
using namespace afwseed;
using namespace afwref;
int main() {
    int total=0,fail=0,lanes=0;
    constexpr float n=.08f,z=.20f;
    auto bits=[](float depth=z,u32 tag=49u){return (asU(n/depth)&~63u)|tag;};
    for(int W:{960,1536,2880,4224})for(int scale:{6,4,3})for(int sign:{-1,1}) {
        constexpr int H=24;
        int dw=W*scale/6,dh=H*scale/6;
        std::vector<u32> da(dw*dh,bits()),db=da;
        std::vector<float> ca(W*H*3,.12f),cb(W*H*3,.81f);
        Src fresh{{W,H,ca.data()},{dw,dh,da.data()}},past{{W,H,cb.data()},{dw,dh,db.data()}};
        GripT grip{};grip.mask=3;
        SrcCam A{&fresh,CA_,dw,dh,n,true,.6f},B{&past,CB_,dw,dh,n,true,.6f};B.g=&grip;
        A.jitter={-.23f/dw,.17f/dh};B.jitter={.29f/dw,-.13f/dh};
        float data[88]{};
        for(int i=0;i<3;i++) {
            float *p=data+20*i;p[3]=n;p[4]=p[9]=p[14]=1.f;
            p[16]=-1.f;p[17]=1.f;p[18]=float(H)/W;p[19]=-p[18];
        }
        data[50]=.8f;data[49]=data[54]=.6f;data[53]=-.8f;
        data[60]=W;data[61]=H;data[62]=1.f/W;data[63]=1.f/H;
        data[64]=data[66]=dw;data[65]=data[67]=dh;
        data[70]=data[75]=data[78]=1;
        K k{data};
        for(int hz:{60,72,90,120,165,240})for(int direction:{-1,1}) {
            afw_surface::Pair p{};p.tip[3]=1;
            for(int i:{0,1,2,4,5}) {
                auto& j=p.j[i];j.f[3]=j.q[3]=1;
                j.f[0]=j.h[0]=(i%2==0?-.38f:.38f);
                j.f[2]=j.h[2]=-z;
            }
            const float dt=1000.f/hz;const float shift=sign*.00015f*dt;
            auto& chest=p.j[2];chest.f[0]=0.f;chest.h[0]=shift;
            chest.f[1]=chest.h[1]=-.16f;chest.f[2]=chest.h[2]=-z-.265f;
            p.j[0].h[3]=dt;
            auto check=[&](bool ok,const char* label) {
                if(++total && !ok && ++fail<14)printf("FAIL %s W%d scale%d side%d hz%d pol%d\n",label,W,scale,sign,hz,direction);
            };
            Cand f{},h{};f.ok=h.ok=f.fg=h.fg=true;f.sz=f.tz=h.sz=h.tz=z;
            f.err=h.err=0;f.su={.5f,.5f};h.su={.5f-shift/(2*z),.5f};
            grip.reach=1.f;
            const int hand=sign<0?0:1;
            grip.q[0][3]=grip.q[1][3]=1;
            grip.a[hand][0]=-shift;grip.b[hand][0]=0;
            grip.a[1-hand][0]=grip.b[1-hand][0]=.45f;
            bool allow=true,still=false,coat=false;f2 uv{};float w=0,turn=0;int wrist=0;
            auto active=[&]{
                return lighting(k,A,B,f,p,still,false,uv,w,false,&turn,&wrist,&coat,allow) && coat;
            };
            bool eligible=active();
            check(eligible && fabsf(w-1.f)<.001f && turn==0.f && fabsf(uv.x-(.5f+shift/(2*z)))<1.e-5f,"support");
            if(!eligible)continue;
            const int ic=A.dy(f.su.y)*dw+A.dx(f.su.x),oc=B.dy(uv.y)*dw+B.dx(uv.x),wc=B.dy(h.su.y)*dw+B.dx(h.su.x);
            allow=false;check(!active(),"unavailable");allow=true;
            still=true;check(!active(),"static");still=false;
            f.err=.36f;check(!active(),"fresh miss");f.err=0;
            for(int k0:{0,1,2}){grip.mask=k0;check(!active(),"mask");}grip.mask=3;
            for(int ticks:{0,2,3}){p.tip[3]=float(ticks);check(!active(),"frame gap");}p.tip[3]=1;
            for(float age:{0.f,51.f}){p.j[0].h[3]=age;check(!active(),"age");}p.j[0].h[3]=dt;
            for(int id:{0,1,2,4,5}){p.j[id].f[3]=0;check(!active(),"missing joint");p.j[id].f[3]=1;}
            p.j[1].h[3]=1;check(!active(),"pose");p.j[1].h[3]=0;
            for(float rate:{0.f,.000035f,.00052f}){chest.h[0]=rate*dt;check(!active(),"torso speed");}chest.h[0]=shift;
            chest.q[0]=.00021f*dt;check(!active(),"turn");chest.q[0]=0;
            chest.f[1]=chest.h[1]=.03f;check(!active(),"below torso");chest.f[1]=chest.h[1]=-.16f;
            for(int i:{0,1,2}){const int where=i==0?ic:i==1?oc:wc;
                auto& word=i==0?da[where]:db[where];
                for(u32 tag:{0u,16u,17u,32u,33u,48u,50u,63u}) {
                    word=bits(z,tag);
                    if(i!=2)check(!active(),"projected owner");
                    else check(coatGain(k,B,f,{.12f,.12f,.12f},{.81f,.81f,.81f})==0,"witness owner");
                    word=bits();
                }
            }
            for(int offset:{-1,1,-dw,dw}) {
                db[oc+offset]=bits(.19f);check(!active(),"different depth");
                db[oc+offset]=bits(z,16u);check(!active(),"crossing blade");
                db[oc+offset]=bits(z,32u);check(!active(),"stationary armor");
                db[oc+offset]=bits(z,48u);check(active(),"opaque same sheet");
                db[oc+offset]=bits();
            }
            check(active(),"before diagonal");
            const float u0=(floorf(uv.x*W-.5f)+.5f)/W,v0=(floorf(uv.y*H-.5f)+.5f)/H;
            const int x0=B.dx(u0),x1=B.dx(u0+1.f/W),y0=B.dy(v0),y1=B.dy(v0+1.f/H);
            if(x0!=x1 && y0!=y1){
                ++lanes;
                const int diag=(x0+x1-B.dx(uv.x))+dw*(y0+y1-B.dy(uv.y));
                db[diag]=bits(z,16u);check(!active(),"diagonal blade");
                db[diag]=bits(z,32u);check(!active(),"diagonal arm");
                db[diag]=bits(.19f);check(!active(),"diagonal depth");
                db[diag]=bits(z,48u);check(active(),"diagonal opaque");
                db[diag]=bits();
            }
            db[oc]=bits(.2014f);check(active() && w>0.f && w<1.f,"continuous depth loss");db[oc]=bits();
            check(active(),"restored");
            const float first=direction>0?.12f:.81f,last=.93f-first;
            const f3 firstRGB{first,first,first},lastRGB{last,last,last};
            auto paint=[&](float r,float g,float b) {
                const int x=int(h.su.x*W-.5f),y=int(h.su.y*H-.5f);
                for(int t:{0,1,W,W+1}){
                    float *v=cb.data()+3*(y*W+x+t);v[0]=r;v[1]=g;v[2]=b;
                }
            };
            auto gain=[&]{return coatGain(k,B,f,firstRGB,lastRGB);};
            paint(last,last,last);
            check(fabsf(gain()*fabsf(first-last)-36.f/255.f)<.00001f,"bounded bright and dark");
            db[wc]=bits(z-.003f);check(gain()==0,"crossing hand");db[wc]=bits();
            grip.reach=.1f;check(gain()==0,"outside grip");grip.reach=1.f;
            grip.a[1-hand][0]=-shift;grip.a[1-hand][2]=-z;
            check(gain()==0,"opposite grip");
            grip.a[1-hand][0]=.45f;grip.a[1-hand][2]=0;
            grip.a[hand][0]=.6f;grip.a[1-hand][0]=-.6f;
            check(gain()==0,"outside viewport");
            grip.a[hand][0]=-shift;grip.a[1-hand][0]=.45f;
            paint(first,first,first);check(gain()==0,"no witness");
            paint(2.f*first-last,2.f*first-last,2.f*first-last);check(gain()==0,"opposed witness");
            paint(last,last,first);check(gain()==0,"hue disagreement");
            paint(last,last,last);check(gain()>0,"restored witness");
            const float small=first+direction*9.f/255.f;
            check(coatGain(k,B,f,firstRGB,{small,small,small})==0,"small contrast");
        }
    }
    printf("Outer torso direct controls %d/%d\n",total-fail,total);
    printf("Footprints touching diagonal %d\n",lanes);return fail!=0 || lanes==0;
}
