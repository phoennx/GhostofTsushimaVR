// Compile in the host test suite. No headset, XR instance or D3D device.
#define wWinMain unusedHostEntry
#include "../mod/src/host.cpp"
#undef wWinMain
#include <cassert>
namespace {
afwm::Anc anchor(float degrees, float x, float y, float z) {
    const float r=degrees*.01745329252f,c=cosf(r)*100,s=sinf(r)*100;
    return {{x,y,z},{c,0,s, s,0,-c, 0,100,0},true};
}
GvPose reexpress(const GvPose &p,const afwm::Anc &from,const afwm::Anc &to) {
    afwm::Pose q{}; float change[3][3];
    assert(afwm::rebase(r3m::P(p),from,to,q,change));
    GvPose out;memcpy(out.p,q.p,sizeof out.p);memcpy(out.q,q.q,sizeof out.q);return out;
}
Shown source(bool fresh,const afwm::Anc& aa) {
    Shown out{}; out.ancOk=1;out.rebFrame=22;
    out.raw.q[3]=1;out.raw.p[0]=fresh?-.032f:.032f;out.raw.p[1]=1.64321f;out.raw.p[2]=.146f;
    memcpy(out.ancO,aa.o,sizeof out.ancO);memcpy(out.ancL,aa.L,sizeof out.ancL);
    out.gripOk=3;
    for(int h=0;h<2;++h) { out.grip[h].q[3]=1;out.grip[h].p[0]=(h?1:-1)*(fresh?.22f:.18f);
        out.grip[h].p[1]=1.23f;out.grip[h].p[2]=-.43f; }
    return out;
}
float delta(const float *a,const float *b){
    float v=0;for(int i=0;i<3;++i)v=fmaxf(v,fabsf(a[i]-b[i]));return v;
}
void verifyProjection() {
    const float left[]={-.94f,.70f,.77f,-.96f},right[]={-.70f,.94f,.77f,-.96f};
    const float shared[]={-1.f,1.f,.82f,-1.01f};
    auto ok=[&](const float *a,const float *b){return afw_source_view::matchedGrid(a,b,left,right);};
    assert(ok(shared,shared) && !ok(left,right) && !ok(right,right) && !ok(left,left));
    assert(afw_source_view::matchedGrid(left,left,left,left));
    for(int i=0;i<4;++i){
        float tmp[4];memcpy(tmp,shared,sizeof tmp);
        tmp[i]*=.999f;assert(!ok(tmp,shared));
        for(float v:{NAN,INFINITY,-INFINITY,0.f,.1f,-.1f}){
            tmp[i]=v;assert(!ok(tmp,tmp));
        }
        tmp[i]=shared[i]*1.2f;
        assert(!afw_source_view::matchedGrid(shared,shared,left,tmp));
    }
    Shown r;r.guideJitterValid=true;r.dFrame=r.imgFrame=10;r.dW=1520;r.dH=1624;
    r.guideJitter[0]=.372f;r.guideJitter[1]=-.201f;
    float uv[2];assert(afw_source_view::phase(r,uv));
    assert(fabsf(uv[0]*r.dW-.372f)<.00001f && fabsf(uv[1]*r.dH+.201f)<.00001f);
    ++r.dFrame;assert(!afw_source_view::phase(r,uv) && !uv[0] && !uv[1]);
    --r.dFrame;r.guideJitter[1]=NAN;assert(!afw_source_view::phase(r,uv));
    r.guideJitter[1]=.751f;assert(!afw_source_view::phase(r,uv));
}
}
int main(){
    {
        const auto aa=anchor(0,0,0,0);
        Shown a=source(true,aa),b=source(false,aa);
        afw::Grips g{};
        auto read=[&]() {r3m::grips(a,a.raw,b,b.raw,g,false);return g.quiet;};
        for(int h=0;h<2;h++) {
            b.grip[h]=a.grip[h];
            a.imgFlags=b.imgFlags=h?GV_SLOT_QUIET_RIGHT:GV_SLOT_QUIET_LEFT;
            assert(read()==(1u<<h));
            a.handsStill=true;assert(!read() && g.still);a.handsStill=false;
            b.imgFlags=0;assert(!read()); // pre-.239 partner
            b.imgFlags=h?GV_SLOT_QUIET_LEFT:GV_SLOT_QUIET_RIGHT;assert(!read());
            a.imgFlags=b.imgFlags=GV_SLOT_QUIET_LEFT|GV_SLOT_QUIET_RIGHT;assert(!read());
            a.imgFlags=b.imgFlags=h?GV_SLOT_QUIET_RIGHT:GV_SLOT_QUIET_LEFT;
            b.gripOk=1;assert(!read());b.gripOk=3;
            b.grip[h].p[0]+=.001f;assert(!read());
        }
    }
    verifyProjection();
    const float fov[4]={-.94f,.70f,.77f,-.96f};
    float worst=0;
    for(int i=0;i<360;++i) {
        auto aa=anchor(float(i),237619.f,-412840.f,16007.f);
        auto ab=anchor(float(i)-2,237623.f,-412838.f,16005.f);
        Shown a=source(true,aa),b=source(false,ab);
        GvPose other=a.raw;other.p[0]=.032f;
        const auto held=reexpress(b.raw,ab,aa);
        GvPose out{},inA{};
        for(int k=-25;k<=25;++k) {
            const auto newest=anchor(i+k*.65f,aa.o[0]+k*.125f,aa.o[1]-k*.07f,aa.o[2]);
            a.imgPose=reexpress(a.raw,aa,newest); b.imgPose=reexpress(b.raw,ab,newest);
            auto dst=reexpress(other,aa,newest);
            int why=-1;
            assert(r3m::choose(a,b,dst,true,out,&why,false,&inA) && why==afwm::kMatrix);
            assert(!memcmp(&inA,&held,sizeof held));
            worst=fmaxf(worst,delta(out.p,b.imgPose.p));
            auto issued=afw::otherEye(a.imgPose,a.raw.q,a.raw.p,other.q,other.p);
            assert(afw_ticket_pair::subpixel(issued,dst,fov,.05f,2274,2432));
            dst.p[0]+=.001f;assert(!afw_ticket_pair::subpixel(issued,dst,fov,.05f,2274,2432));
            afw::Grips grips{};
            r3m::grips(a,a.raw,b,inA,grips,false);assert(grips.mask==3);
            for(int h=0;h<2;++h){
                worst=fmaxf(worst,delta(grips.a[h],reexpress(b.grip[h],ab,aa).p));
                worst=fmaxf(worst,delta(grips.b[h],a.grip[h].p));
            }
        }
        ++b.rebFrame;assert(!r3m::choose(a,b,other,true,out,nullptr,false,&inA));--b.rebFrame;
        assert(!r3m::choose(a,b,other,false,out,nullptr,false,&inA));
        b.ancOk=0;assert(!r3m::choose(a,b,other,true,out,nullptr,false,&inA));b.ancOk=1;
        b.imgPose.p[0]+=.01f;assert(!r3m::choose(a,b,other,true,out,nullptr,false,&inA));
        b.gripOk=1;afw::Grips grips{};r3m::grips(a,a.raw,b,inA,grips,false);assert(grips.mask==1);
    }
    printf("AFW camera and grip stability over 18360 re-publications: worst %.6f mm\n",worst*1000);
    assert(worst<.000002f);
    return 0;
}
