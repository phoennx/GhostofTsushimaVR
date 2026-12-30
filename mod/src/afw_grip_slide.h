#pragma once
#include <cmath>
#include "afw_material.h"

// Resolve-only metadata for moving AFW grip transfers. The live
// material, capture pair and shared image layout do not contain this lane.
namespace afw_grip_slide {
struct Shift {
    float pivot[3],valid; // 0 off, 1 near clip, 2 visible handle or guard
    float axis[4];
    float bounds[4];
    float held[3][4],fresh[3][4];
};
static_assert(sizeof(Shift)==9*4*sizeof(float),"nine private GPU constants");
inline void rotate(const float* q,const float* v,float* out) {
    const float u[3]={2.f*(q[1]*v[2]-q[2]*v[1]),2.f*(q[2]*v[0]-q[0]*v[2]),2.f*(q[0]*v[1]-q[1]*v[0])};
    out[0]=v[0]+q[3]*u[0]+q[1]*u[2]-q[2]*u[1];
    out[1]=v[1]+q[3]*u[1]+q[2]*u[0]-q[0]*u[2];
    out[2]=v[2]+q[3]*u[2]+q[0]*u[1]-q[1]*u[0];
}
inline float column(const float* k,int c,const float* v) {
    return k[4+c]*v[0]+k[8+c]*v[1]+k[12+c]*v[2];
}
// Clip the finite grip to its visible interval. The same conservative bound
// applies before the solve, independent of which source owns its colour.
inline bool projectedBounds(Shift& d,const float* T,float lever,bool outer) {
    const float left=T[16],right=T[17],top=T[18],bottom=T[19];
    if(!(right>left && top>bottom && T[3]>0 && T[3]<.16f))return false;
    float lo[2]={1,1},hi[2]={0,0};
    const float fix=.00004f;
    float extent[3];
    float axis2=0;
    for(int i=0;i<3;++i)axis2+=d.axis[i]*d.axis[i];
    if(!(axis2>0 && fabsf(axis2-lever)<.00002f*lever))return false;
    for(int i=0;i<3;++i)
        extent[i]=sqrtf(fmaxf(0.f,lever*(1.f-d.axis[i]*d.axis[i]/axis2)));
    // The guard has a physical radius. Divide by the measured blade
    // length before applying the per-axis support of its projected disk.
    const float guard=outer?.060f/sqrtf(lever):0.f;
    for(int j=0;j<8;++j) {
        const bool atGuard=outer && j==0;
        const float step=outer?(.38f-.06f)/7.f:.0325f;
        const float start=atGuard?-.036f:outer?.06f+step*(j-1):.12f+step*j;
        const float end=atGuard?.036f:start+step;
        const float wide=atGuard?guard:.035f+.190f*end;
        const float za=d.pivot[2]+start*d.axis[2],zb=d.pivot[2]+end*d.axis[2];
        const float zlo=fmaxf(outer?fmaxf(T[3],.12f):T[3],fminf(za,zb)-wide*extent[2]-fix);
        const float zhi=fminf(outer?.5f:.16f,fmaxf(za,zb)+wide*extent[2]+fix);
        if(!(zlo<=zhi))continue;
        for(int i=0;i<2;++i) {
            const float sign=i==0?1.f:-1.f;
            const float a=-sign*(d.pivot[i]+start*d.axis[i]),b=-sign*(d.pivot[i]+end*d.axis[i]);
            const float v0=fminf(a,b)-wide*extent[i]-fix,v1=fmaxf(a,b)+wide*extent[i]+fix;
            const float l=i==0?left:-top,r=i==0?right:-bottom;
            lo[i]=fminf(lo[i],(v0/(v0>0?zhi:zlo)-l)/(r-l));
            hi[i]=fmaxf(hi[i],(v1/(v1>0?zlo:zhi)-l)/(r-l));
        }
    }
    for(int i=0;i<2;++i) {
        d.bounds[i]=fmaxf(0.f,lo[i]);
        d.bounds[i+2]=fminf(1.f,hi[i]);
        if(!(d.bounds[i+2]>d.bounds[i]))return false;
    }
    return true;
}
// A turning torso need not translate with the two controllers.
// Confirm both forearms independently before allowing an outer grip
// solve. The close-range transfer still requires uniform body motion.
inline bool pairedForearms(const afw_surface::Pair& p,float travel) {
    const auto& chest=p.j[2];
    float progress=0,turn=0;
    for(int i=0;i<3;++i) {
        progress+=(chest.h[i]-chest.f[i])*(p.j[3].h[i]-p.j[3].f[i]);
        turn+=chest.q[i]*chest.q[i];
    }
    if(!(progress>.125f*travel && turn<.01f*.01f))return false;
    for(int side=0;side<2;++side) {
        const auto& e=p.j[4+side];const auto& w=p.j[side];
        if(!(e.f[3]>0 && fabsf(e.q[3])>.9999f && fabsf(e.q[3])<=1.0001f))return false;
        float error=0,rotation=0,span=0;
        for(int i=0;i<3;++i) {
            const float diff=(e.h[i]-e.f[i])-(w.h[i]-w.f[i]);
            const float bone=e.f[i]-w.f[i];
            error+=diff*diff;rotation+=e.q[i]*e.q[i];span+=bone*bone;
        }
        if(!(span>.10f*.10f && span<.52f*.52f && error<.001f*.001f &&
             error<.05f*travel && rotation<.005f*.005f))return false;
    }
    return true;
}

inline Shift estimate(const afw_surface::Pair& pair,const float* k) {
    const auto& L=pair.j[0];const auto& R=pair.j[1];
    const auto& chest=pair.j[2];const auto& S=pair.j[3];
    const float age=L.h[3];
    if(!(age>0 && age<=24 && R.h[3]==0 && S.h[3]==0 && pair.tip[3]==1 &&
         fabsf(S.q[3])>.9999f && fabsf(S.q[3])<1.0001f &&
         L.f[3]>0 && R.f[3]>0 && chest.f[3]>0 && S.f[3]>0 &&
         k[47]==0 && k[51]==0))return {};
    float agreement=0,offset=0,gap=0,lever=0,travel=0,camera=0,align=0,torso=0;
    float turnL=0,turnR=0,turnS=0;
    for(int i=0;i<3;++i) {
        const float l=L.h[i]-L.f[i],r=R.h[i]-R.f[i],body=chest.h[i]-chest.f[i];
        const float s=S.h[i]-S.f[i],c=k[20+i]-k[40+i];
        const float axis=pair.tip[i]-S.f[i],miss=c-.5f*(l+r);
        torso+=(body-l)*(body-l);
        agreement+=(l-r)*(l-r);
        offset+=(l-s)*(l-s);
        gap+=miss*miss;
        travel+=s*s;camera+=c*c;align+=s*c;
        turnL+=L.q[i]*L.q[i];turnR+=R.q[i]*R.q[i];turnS+=S.q[i]*S.q[i];
        lever+=axis*axis;
    }
    // The target is A's stereo companion. Only one held-to-A interval applies.
    // Reject a stopped camera, reversal or wrist separation.
    const float limit=.0002f*age,outerLimit=.00036f*age;
    if(!(travel>.0005f*.0005f && travel<.006f*.006f && travel<outerLimit*outerLimit &&
         camera>.0005f*.0005f && camera<.010f*.010f && align>.25f*(camera>travel?camera:travel) &&
         gap<.00055f*.00055f && gap<.13f*travel && agreement<.0009f*.0009f &&
         offset<.0011f*.0011f &&
         turnL<=1e-6f && turnR<=1e-6f && turnS<1e-6f && lever>.09f && lever<4.f))return {};
    if(!(torso<.0008f*.0008f ||
         (torso<.004f*.004f && travel>.003f*.003f && gap<.00035f*.00035f &&
          agreement<.00035f*.00035f && offset<.00055f*.00055f &&
          pairedForearms(pair,travel))))return {};
    Shift shift{};
    const float* A=k;
    const float* B=k+20;
    const float* T=k+40;
    float toTip[3],base[3],rot[3],a0[3],b0[3];
    for(int i=0;i<3;++i) {
        toTip[i]=pair.tip[i]-S.f[i];
        base[i]=T[i]-S.f[i];
        a0[i]=T[i]-A[i];
    }
    rotate(S.q,base,rot);
    for(int i=0;i<3;++i)b0[i]=S.h[i]-B[i]+rot[i];
    for(int c=0;c<3;++c) {
        shift.axis[c]=column(T,c,toTip);
        shift.pivot[c]=column(T,c,base);
        shift.fresh[c][3]=column(A,c,a0);
        shift.held[c][3]=column(B,c,b0);
        const float ray[3]={T[4+c],T[8+c],T[12+c]};
        rotate(S.q,ray,rot);
        for(int row=0;row<3;++row) {
            shift.fresh[row][c]=column(A,row,ray);
            shift.held[row][c]=column(B,row,rot);
        }
    }
    // Use the signed inverse squared length to select the inward
    // neighbor in each eye. XY rows produce homogeneous UV.
    shift.axis[3]=(shift.fresh[0][3]<0?-1.f:1.f)/lever;
    auto raster=[](float (&matrix)[3][4],const float* camera) {
        for(int i=0;i<2;++i) {
            const float start=camera[16+2*i];
            const float size=camera[17+2*i]-start;
            if(!(fabsf(size)>.0001f))return false;
            for(int j=0;j<4;++j)
                matrix[i][j]=(matrix[i][j]+start*matrix[2][j])/size;
        }
        return true;
    };
    if(!raster(shift.held,B)||!raster(shift.fresh,A))return {};
    const bool close=k[50]<.42f && travel<.003f*.003f && travel<limit*limit &&
        gap<.00045f*.00045f && agreement<.00040f*.00040f &&
        torso<.00040f*.00040f && offset<.00065f*.00065f;
    if(close && projectedBounds(shift,T,lever,false))shift.valid=1;
    else if(projectedBounds(shift,T,lever,true))shift.valid=2;
    else return {};
    return shift;
}
} // namespace afw_grip_slide
