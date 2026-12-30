// Direct projection and lighting checks for an opaque palm, cuff and sleeve.
// The cross samples are reversed depth. No game or OpenXR runtime is needed.
#include "../mod/src/afwseed.h"
#include <cstdio>
#include <cmath>
#include <cstdlib>
using namespace afwref;
int main(){
    constexpr int W=1024,center=(W/2)*W+W/2;
    constexpr float z=.35f,pi=3.14159265359f;
    float constants[88]{};
    for(int b=0;b<3;b++) {
        float* k=constants+20*b;
        k[3]=.10f;k[4]=k[9]=k[14]=1.f;
        k[16]=k[19]=-1.f;k[17]=k[18]=1.f;
    }
    for(int i=60;i<68;i++)constants[i]=W;
    constants[70]=constants[75]=constants[78]=1;
    K k{constants};
    auto depth=[](float d,u32 mark=48u){return (asU(.1f/d)&~63u)|mark;};
    std::vector<u32> da(W*W,depth(z)),db=da;
    Src a{{W,W,nullptr},{W,W,da.data()}},b{{W,W,nullptr},{W,W,db.data()}};
    afwseed::GripT grip{};grip.mask=3;
    afwseed::SrcCam fresh{&a,CA_,W,W,.1f,true,.60f},before{&b,CB_,W,W,.1f,true,.60f};before.g=&grip;
    afwseed::Cand c{};c.ok=c.fg=true;c.su={.5f,.5f};c.sz=z;c.err=0;
    afw_surface::Pair pair{};
    int checks=0;
    auto require=[&](bool v,const char* name,float actual=0.f,float want=0.f){
        if(!v) {
            std::fprintf(stderr,"sleeve test %d %s got %.7f want %.7f\n",checks,name,actual,want);
            std::exit(1);
        }
        ++checks;
    };
    // Contrast is symmetric. Neither eye can force the current color
    // past the measured value or change low contrast.
    for(float amount:{0.f,.25f,.5f,1.f}){
        for(int base=0;base<256;base+=5) {
            float previous=1.f;
            for(int code=base;code<256;++code) {
                const float a=base/255.f,b=code/255.f;
                const float value=afwseed::sleeveContrast({a,a,a},{b,b,b},amount);
                const float reverse=afwseed::sleeveContrast({b,b,b},{a,a,a},amount);
                require(value==reverse && value>=1.f-.20f*amount && value<=previous+1.e-6f,"contrast range");
                if(code-base<=7 || !amount)require(value==1.f,"faint modulation");
                previous=value;
            }
        }
    }
    struct Result { bool yes;float pixels,weight,amount; };
    auto read=[&](bool still=false){
        f2 uv{};float w=0,amount=-1.f;
        bool yes=afwseed::lighting(k,fresh,before,c,pair,still,false,uv,w,false,&amount);
        require(amount>=0.f && amount<=1.f,"finite sleeve response");
        require(!yes||(w>=0.f && w<=1.f && std::isfinite(uv.x) && std::abs(uv.y-.5f)<1.e-6f),"finite");
        return Result{yes,(uv.x-.5f)*W,w,amount};
    };
    for(int side:{0,1})for(float hz:{60.f,72.f,80.f,90.f,100.f,120.f,144.f,165.f,180.f,240.f})
    for(float ticks:{1.f,2.f,3.f})for(float degree:{-4.f,4.f}){
        const float angle=pi*degree/180.f;
        auto pose=[&](float along,float radius){
            pair={};grip.mask=3;
            // The previous wrist rotates around its center. Leave room
            // for its arc in the guide. A plane fixed exactly to the
            // unmoved point would correctly reject every shifted sample.
            const float prior=along<.25f ? z+radius*(1.f-std::cos(angle)) : z;
            for(int y=-5;y<=5;y++)for(int x=-8;x<=8;x++)
                db[center+y*W+x]=depth(prior);
            for(int j:{side,side+4}){
                auto& t=pair.j[j];t.f[3]=1.f;
                t.f[2]=t.h[2]=-z-radius;
                t.f[1]=t.h[1]=((j<4?0.f:1.f)-along)*.25f;
                const float half=j<4?.5f*angle:0.f;
                t.q[1]=std::sin(half);t.q[3]=std::cos(half);
            }
            pair.j[0].h[3]=ticks*1000.f/hz;
        };
        auto expect=[&](float radius,float arc,float mix){
            return W*.5f*radius*std::sin(arc)*mix/(z+radius*(1.f-std::cos(arc))*mix);
        };
        auto checkUV=[&](float actual,float desired){
            require(std::abs(actual-desired)<.002f,"projected wrist px",actual,desired);
        };
        for(float where:{.155f,.15999f,.16001f,.185f}){
            pose(where,.030f);
            auto got=read();
            require(got.yes,"visible inner cuff");
            require(got.amount==0.f,"preserve the wrist");
            checkUV(got.pixels,expect(.030f,.75f*angle,1.f));
            for(auto& q:pair.j[side].q)q=-q;
            checkUV(read().pixels,got.pixels);
            for(auto& q:pair.j[side+4].q)q=-q;
            checkUV(read().pixels,got.pixels);
        }
        // An already rigid rotation must not be twisted a second time.
        pose(.18f,.03f);
        for(int i=0;i<4;i++)pair.j[side+4].q[i]=pair.j[side].q[i];
        checkUV(read().pixels,expect(.03f,angle,1.f));
        // Keep the existing cuff interpolation at the palm and on the
        // bulky outer shell. Neither position belongs to the thin wrist.
        for(auto test:{f2{.05f,.03f},f2{.18f,.073f},f2{.5f,.08f}}){
            pose(test.x,test.y);
            const float t=std::min((test.x+.12f)/.42f,1.f);
            const float dose=1.f-t*t*(3.f-2.f*t);
            checkUV(read().pixels,expect(test.y,angle,dose));
        }
        pose(.18f,.03f);
        for(unsigned mask:{0u,1u,2u}){
            grip.mask=mask;auto r=read();
            if(r.yes)checkUV(r.pixels,0.f);
        }
        grip.mask=3;
        require(!read(true).yes,"stationary grip");
        pair.j[1].h[3]=1.f;
        auto nr=read();if(nr.yes)checkUV(nr.pixels,0.f);
        pose(.56f,.07f);
        const auto front=read();
        require(front.yes && front.weight>.99f,"smooth interior",front.weight,1.f);
        require(front.amount>.999f,"outer sleeve contrast");
        for(unsigned mask:{0u,1u,2u}){
            grip.mask=mask;
            require(read().amount==0.f,"needs both wrists");
        }
        grip.mask=3;
        require(read(true).amount==0.f,"still pose contrast");
        pair.j[1].h[3]=1.f;
        require(read().amount==0.f,"native pose contrast");
        pair.j[1].h[3]=0.f;
        for(int off:{-1,1,-W,W,0}){
            db[center+off]=depth(z,49);
            auto a=read();
            require(!a.yes || a.amount==0.f,"transparent edge");
            db[center+off]=depth(z);
        }
        for(float radius:{.03f,.044f,.141f,.149f}){
            pose(.56f,radius);
            require(read().amount==0.f,"boundary contrast");
        }
        pose(.56f,.07f);
        // A resolved slope one color pixel wide still retains the
        // ordinary depth confidence when center agreement is strong.
        for(float shift:{-.0004f,-.00025f,.00025f,.0004f}){
            db[center-1]=depth(z-shift);db[center+1]=depth(z+shift);
            const auto measured=read();
            const float a=asF(db[center-1]),b=asF(db[center+1]),d=asF(db[center]);
            const float edge=std::max(std::abs(a*z-.1f),std::abs(b*z-.1f));
            const float risk=std::max(std::abs(d*z-.1f),.5f*edge)/(d*(.001f*z+.0001f));
            const float minimum=.10f+.90f/(1.f+risk*risk*risk);
            require(measured.yes && measured.weight+.0001f>=minimum,"stable slope",measured.weight,minimum);
        }
        // The same small depth error on a grazing surface permits
        // a real highlight to move. Vary the ray spacing to isolate
        // the view cosine while keeping all five measured depths fixed.
        for(float shift:{-.0004f,.0004f}){
            db[center-1]=depth(z-shift);db[center+1]=depth(z+shift);
            for(float span:{.10f,.15f,.20f}){
                constants[36]=-span;constants[37]=span;
                const auto grazing=read();
                require(grazing.yes && grazing.weight<.52f,"grazing glint",grazing.weight,.52f);
            }
            constants[36]=-1.f;constants[37]=1.f;
            require(read().weight>.90f,"return to face");
        }
        // A strong tilt with two opposing uncertain samples gets less
        // history than the near-flat surface in the same tracked pose.
        db[center-1]=depth(z-.004f);db[center+1]=depth(z+.004f);
        const auto tilted=read();
        require(tilted.yes && tilted.weight<.15f,"grazing sheet",tilted.weight,.15f);
        // One supported neighbor per axis and agreement in the center
        // retain a highlight even though the outermost guide falls away.
        db[center-1]=depth(z-.00025f);
        const auto rim=read();
        require(rim.yes && rim.weight>.50f,"lit ridge",rim.weight,.50f);
        db[center]=depth(z-.0012f);
        const auto slipped=read();
        require(!slipped.yes || slipped.weight<.20f,"slipped ridge",slipped.weight,.20f);
        db[center]=db[center-1]=db[center+1]=depth(z);
        for(int dx:{-1,1,-W,W}){
            db[center+dx]=depth(z,0);
            require(!read().yes,"world edge");
            db[center+dx]=depth(z);
        }
        pose(.18f,.03f);
        pair.j[side].f[3]=0;
        require(!read().yes,"missing wrist");
        pose(.18f,.03f);
        pair.j[side+4].f[3]=0;
        require(!read().yes,"missing elbow");
    }
    std::printf("AFW cuff projection and oblique lighting %d checks passed\n",checks);
    return 0;
}
