// Independent destination-ray oracle for chest depth and occlusion.
// Shared D3D11 harness and actual shader are in afw_edge_gpu_test.cpp.
// Distances are metres. All three camera poses are built independently
// of the warp. Pixel motion comes from pose, elapsed time and occlusion.
namespace ownership_test {
struct V {float x,y,z;};
constexpr float pitch0=-1.09f;
static V pitch(V a,float rad) {
  float c=cosf(rad),s=sinf(rad);return {a.x,c*a.y-s*a.z,s*a.y+c*a.z};
}
static V yaw(V a,float rad) {
  float c=cosf(rad),s=sinf(rad);return {c*a.x+s*a.z,a.y,-s*a.x+c*a.z};
}
struct View {
  V offset;float tilt,turn,fx,fy,bx,by;
  V dir(float u,float v)const {return yaw(pitch({(u-.5f)*fx+bx,(.5f-v)*fy+by,-1},tilt),turn);}
  void fill(float* k)const {
    V o=pitch(offset,pitch0);k[0]=o.x;k[1]=o.y;k[2]=o.z;k[3]=.08f;
    for(int col=0;col<3;col++) {
      V e{};if(col==0)e.x=1;if(col==1)e.y=1;if(col==2)e.z=1;
      V t=pitch(yaw(pitch(e,tilt),turn),pitch0);
      k[4+col]=t.x;k[8+col]=t.y;k[12+col]=t.z;
    }
    k[16]=bx-fx*.5f;k[17]=bx+fx*.5f;k[18]=by+fy*.5f;k[19]=by-fy*.5f;
  }
};
struct Surface {int label;float z,r,g,b;};
struct Armor {
 int mode,hz,side,step;float angle,pos,move,drift;View v[3];float phase[4];
 Armor(Pass& p,int mode_,int hz_,int side_,int st):mode(mode_),hz(hz_),side(side_),step(st) {
   float dt=1.f/hz;
   angle=(float(step)-4.5f)*.036f;
   pos=.056f+.089f*sinf(step*.74f);move=(mode>=6?0.f:1.77f)*dt;
   drift=mode==3 || mode==7 || mode==8 || mode==9?.6f*dt:0.f;
   if(mode==1||mode>=6)pos=.265f;
   for(int i=0;i<3;i++){
     float offset=i==0?.064f*side:0.f;
     bool h=i==1;
     v[i]={{offset+(h&&mode!=7&&mode!=6?.14f*dt:0),h&&mode!=7&&mode!=6?-.04f*dt:0,0},angle+(h?.97f*dt:0),h?.26f*dt:0,
           i==0?1.56f:1.52f,1.07f,.014f*(i==0?side:-side),-.021f};
   }
   int prev=step==1?8:step-1;
   phase[0]=phaseOffset(step,2)/p.dw;phase[1]=phaseOffset(step,3)/p.dh;
   phase[2]=phaseOffset(prev,2)/p.dw;phase[3]=phaseOffset(prev,3)/p.dh;
 }
 Surface hit(int view,float u,float l)const {
   auto &cam=v[view];V e=cam.offset,d=cam.dir(u,l);
   const bool b=view==1;
   auto eval=[&](float z,float slope=0.f){return (-z-e.z+slope*e.x)/(d.z-slope*d.x);};
   float f=eval(.215f);float x=e.x+f*d.x-pos+(b?move:0),y=e.y+f*d.y-.03f;
   if(f>0 && fabsf(x-.14f*y)<.034f && fabsf(y)<.074f)
    return {3,f,.93f,.3f+.18f*sinf(410*x),.04f};
   // A raised panel in front of a slanted torso. Thin seams and high
   // frequency pattern expose held copies even with correct geometry.
   f=eval(.302f,.08f);x=e.x+f*d.x+(b?drift:0.f);y=e.y+f*d.y;
   if(f>0 && fabsf(x+.08f*y)<.073f && fabsf(y)<.098f)
    return {2,f,.13f,.69f+.21f*cosf(183*x-47*y),.14f};
   f=eval(.415f,-.15f);x=e.x+f*d.x+(b?drift:0.f);y=e.y+f*d.y;
   if(f>0 && fabsf(x)<.157f && fabsf(y)<.187f)
    return {1,f,.1f,.46f+.17f*sinf(242*x+33*y),.31f};
   return {0,eval(5.6f),.03f,.035f,.87f};
 }
 void prepare(Pass& p,float *k) const {
   for(int i=0;i<3;i++)v[i].fill(k+i*20);
   k[60]=p.w;k[61]=p.h;for(int j=62;j<68;j++)k[j]=(j&1)?p.dh:p.dw;
   k[68]=.03f;k[70]=1;k[71]=128;k[75]=1;k[78]=1;k[83]=1;k[84]=.53f;k[95]=1;k[99]=.5f;
   k[103]=1;k[115]=1;k[107]=1.2f;k[111]=3;
   k[11]=phase[0];k[15]=phase[1];k[31]=phase[2];k[35]=phase[3];
   if(mode==5)k[95]=0;
   if(mode>=6)k[123]=-1;
   for(int j=0;j<4;j++){
     bool right=j>=2,prior=(j&1)==0;
     V gr=pitch({right?pos-(prior?move:0):-.18f,right?.03f:-.025f,right?-.215f:-.287f},pitch0);
     int i=j==0?104:j==1?108:j==2?116:124;k[i]=gr.x;k[i+1]=gr.y;k[i+2]=gr.z;
   }
   // A shared change of both hand bases during a camera turn, with
   // and without a panel sliding independently of the grips.
   if(mode>=9) {
     k[123]=0;
     float angle=.97f/hz;
     for(int i:{100,112}) {
       k[i]=-sinf(.5f*angle);k[i+3]=cosf(.5f*angle);
       auto at=i+4; V start=pitch({k[at],k[at+1],k[at+2]},angle);
       k[at]=start.x;k[at+1]=start.y;k[at+2]=start.z;
     }
   }
   for(int b=0;b<2;b++) {
     std::vector<float> color(p.w*p.h*4);
     std::vector<u32> dep(p.pitch*(p.dh+3),0x3f700020u);
     for(int y=0;y<p.h;y++)for(int x=0;x<p.w;x++){
       auto z=hit(b,(x+.5f)/p.w,(y+.5f)/p.h);
       auto c=&color[(x+p.w*y)*4];c[0]=z.r;c[1]=z.g;c[2]=z.b;c[3]=1;
     }
     for(int y=0;y<p.dh;y++)for(int x=0;x<p.dw;x++){
       auto z=hit(b,(x+.5f)/p.dw-phase[2*b],(y+.5f)/p.dh-phase[2*b+1]);float rz=.08f/z.z;
       u32 raw;memcpy(&raw,&rz,4);bool hero=z.label!=0;
       bool moving=(z.label==3&&mode!=6&&!(mode==2&&b)) || ((z.label==1||z.label==2)&&(mode==3||mode==4||mode==7||mode>=8));
       dep[x+p.pitch*y]=(raw&~63u)|(hero?32u:0u)|(moving?16u:0u);
     }
     p.g.c->UpdateSubresource(p.color[b].t.Get(),0,nullptr,color.data(),p.w*16,0);
     p.g.c->UpdateSubresource(p.depth[b].t.Get(),0,nullptr,dep.data(),p.pitch*4,0);
   }
 }
};
struct Err {
 long long n=0,changed=0,zChanged=0,inner=0,zErr=0,added=0,missing=0,handLost=0,torsoLost=0,innerHue=0;
 double absErr=0,innerErr=0;
 void score(const Pass& p,const std::vector<float>& col,const std::vector<float>& z,
                          const std::vector<float>& base,const std::vector<float>& bz,const std::vector<Surface>& ref) {
   for(int y=10;y<p.h-10;y++)for(int x=10;x<p.w-10;x++){
     int i=x+p.w*y;auto t=ref[i];float zz=z[i]>0?.08f/z[i]:1e7f;
     bool rim=false;
     for(int d:{-2,2,-2*p.w,2*p.w})if(ref[i+d].label!=t.label)rim=true;
     const float* c=&col[4*i];float e=(fabsf(c[0]-t.r)+fabsf(c[1]-t.g)+fabsf(c[2]-t.b))/3;
     n++;changed+=memcmp(c,&base[i*4],12)!=0;zChanged+=memcmp(&z[i],&bz[i],4)!=0;absErr+=e;
     if(rim)continue;
     inner++;innerErr+=e;innerHue+=e>.09f;
     if(fabsf(zz-t.z)>t.z*.075f+.003f) {
       zErr++;added+=t.label==0&&zz<1.f;missing+=t.label!=0&&zz>1.f;
       handLost+=t.label==3;torsoLost+=t.label==1||t.label==2;
     }
   }
 }
 void print(int j,int m)const {
   printf("scene %d shader %d n %lld c%lld z%lld MAE %.5f inner %.5f badColor %lld zErr %lld added %lld missing %lld hand %lld torso %lld\n",m,j,n,changed,zChanged,absErr/n*255,innerErr/inner*255,innerHue,zErr,added,missing,handLost,torsoLost);
 }
};
// Control and candidate use identical draws. Only k[127] changes.
// Modes 0..2 arm crossing / to one side / missing historical motion.
// 3..5 sliding, conflicting motion and invalid motion metadata.
// 6..8 stationary hands with stationary cloth, sliding, then walking.
// 9..10 coherent rig rotation with independently moving or fixed cloth.
static int armorChecks(GPU& g,Shader& ps,u32 flags,bool full){
  int failed=0;
  for(int mode=0;mode<11;mode++){
    Err e[2];
    for(int upscale:{0,1}) {
      Pass p(g,480,336,upscale?320:480,upscale?224:336);
      for(int hz:{72,90,120})for(int side:{-1,1})for(int step=1;step<=8;step++){
        if(!full && (hz!=90 || !upscale))continue;
        Armor scene(p,mode,hz,side,step);float k[128]{};scene.prepare(p,k);
        std::vector<Surface> ref(p.w*p.h);
        for(int y=0;y<p.h;y++)for(int x=0;x<p.w;x++)
            ref[x+p.w*y]=scene.hit(2,(x+.5f)/p.w,(y+.5f)/p.h);
        std::vector<float> ca,za;
        for(int j=0;j<2;j++) {
          k[127]=float(4*j);
          p.run(ps,k,flags);auto col=p.read(0),z=p.read(1);
          if(!j){ca=col;za=z;}
          e[j].score(p,col,z,ca,za,ref);
        }
      }
    }
    const auto& a=e[0];const auto& b=e[1];
    a.print(0,mode);b.print(1,mode);
    const bool strict=mode<3 || mode==6;
    const bool unchanged=mode==3||mode==4||mode==5||mode==7||mode==8;
    if(!a.n || a.n!=b.n || !std::isfinite(b.absErr) ||
       b.handLost>a.handLost || b.zErr>a.zErr || b.innerHue>a.innerHue ||
       (strict && (b.absErr>.97*a.absErr || b.zErr>=a.zErr)) ||
       (unchanged && (b.changed || b.zChanged)) ||
       (mode>=9 && b.absErr>a.absErr))failed++;
  }
  return failed;
}
// Give each source a different green channel. A quiet grip can carry
// the held eye's own lighting. Moving arms must keep the new color.
// Controls include missing masks, coverage, motion, crossed hands,
// incompatible depth, and a grip that moves relative to the camera.
static int gripChecks(GPU& g,Shader& ps,u32 flags,bool full,bool noQuiet) {
  int failed=0;
  for(int test=0;test<=17;test++) {
    int n=0,improved=0,worse=0,changed=0,depth=0,unsafe=0,fg=0;
    for(int native:{0,1}) {
      Pass p(g,576,168,native?576:385,native?168:112);
      for(int rate:{72,90,120})for(int side:{-1,1})for(int ph=0;ph<4;ph++) {
        if(!full && rate!=90)continue;
        int step=1+ph*2+(side>0?1:0);
        Scene s=fixture(p,test==13?4:5,rate,side,ph,step,ph%2);
        s.gripCase=test;
        float k[128]{};s.prepare(p,k);s.set(k,1.f);
        k[123]=0;k[111]=3;
        k[115]=1;k[116]=.31f;k[118]=-.52f;k[124]=.33f;k[126]=-.52f;
        if(test==1) {
          for(int j=0;j<3;j++){std::swap(k[104+j],k[116+j]);std::swap(k[108+j],k[124+j]);}
        }
        if(test==2)k[111]=1;
        if(test==6)k[95]=0;
        if(test==7)k[78]=0;
        if(test==8)k[124]=k[116];
        if(test==9)k[108]=.002f;
        if(test==10){k[100]=.002f;k[103]=sqrtf(1.f-k[100]*k[100]);}
        if(test==13)k[124]=k[116];
        if(test==14){k[104]=-.1f;k[108]=-.1f;k[116]=.12f;k[124]=.1f;}
        if(test==15)k[123]=-1;
        struct Grips {unsigned mask;bool still;float q[2][4],a[2][3],b[2][3];};
        Grips g0{};g0.mask=(unsigned)k[111];g0.still=k[123]<0;
        for(int h=0;h<2;h++){
           memcpy(g0.q[h],k+(h?112:100),16);
           memcpy(g0.a[h],k+(h?116:104),12);
           memcpy(g0.b[h],k+(h?124:108),12);
        }
        const unsigned hint=test==8?0u:test==1?2u:1u;
        k[127]=0;
        p.run(ps,k,flags);auto ca=p.read(0),za=p.read(1);
        k[127]=noQuiet?4.f:float(afw_quiet::paired(hint,hint,g0));
        p.run(ps,k,flags);auto cb=p.read(0),zb=p.read(1);
        for(int y=3;y<p.h-3;y++)for(int x=3;x<p.w-3;x++){
          int i=x+y*p.w; ++n;
          depth+=memcmp(&za[i],&zb[i],4)!=0;
          bool diff=memcmp(&ca[i*4],&cb[i*4],12)!=0;
          changed+=diff;
          float zz,tx;float dist=s.sample(k+40,(x+.5f)/p.w,(y+.5f)/p.h,false,zz,tx);
          if(dist<-4) {
            ++fg; bool aa=ca[i*4+1]>.7f, bb=cb[i*4+1]>.7f;
            improved+=!aa&&bb;worse+=aa&&!bb;
            if(test==14&&x>p.w/2+16&&diff)unsafe++;
          }
          if(dist>3&&diff)unsafe++;
        }
      }
    }
    printf("test %d N %d inner %d improved %d worse %d changed %d wrong-world %d depth %d\n",test,n,fg,improved,worse,changed,unsafe,depth);
    bool quiet=!noQuiet && (test==0 || test==1 || test==14);
    if(depth||unsafe||worse||(!quiet&&changed)||(quiet&&!improved)||(!noQuiet&&(test==0||test==1)&&improved!=fg))failed++;
  }
  return failed;
}
} // namespace ownership_test
