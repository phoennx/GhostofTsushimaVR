#include "../mod/src/afw_grip_quiet.h"
#include <cmath>
#include <cstdio>
#include <initializer_list>
struct P {float q[4]={0,0,0,1};float p[3]{};};
int main() {
 int failed=0;
 auto check=[&](bool ok,int tag){if(!ok){++failed;printf("FAIL %d\n",tag);}};
 struct G {bool still=false; unsigned mask=3; float q[2][4]{{0,0,0,1},{0,0,0,1}},a[2][3]{},b[2][3]{};};
 for(unsigned m=0;m<5;m++)for(unsigned n=0;n<5;n++) {
   G g;
   const unsigned expected=m==n&&(m==1||m==2)?m:0;
   check(afw_quiet::paired(m,n,g)==expected,1);
   g.still=true;check(!afw_quiet::paired(m,n,g),2);
   g.still=false;g.mask=1;check(!afw_quiet::paired(m,n,g),3);
 }
 for(unsigned m:{1u,2u}) {
    G g;g.b[2-m][1]=.03f;
    check(afw_quiet::paired(m,m,g)==m,20);
    g.b[m-1][1]=.00051f;check(!afw_quiet::paired(m,m,g),21);
    g.b[m-1][1]=.00049f;check(afw_quiet::paired(m,m,g)==m,22);
    g.q[m-1][0]=.00090f;check(!afw_quiet::paired(m,m,g),23);
    g.q[m-1][0]=.00084f;check(afw_quiet::paired(m,m,g)==m,24);
    g.q[m-1][0]=NAN;check(!afw_quiet::paired(m,m,g),25);
 }
 for(int hz:{36,45,60,72,80,90,120,144})for(int still:{0,1}) {
  afw_quiet::History<P> h;P g[2];const unsigned bit=1u<<still;
  int64_t t=9000000000ll;const int64_t dt=1000000000ll/hz;
  for(int i=0;i<hz*2;i++){
    t+=dt;
    g[still].p[0]=.00008f*sinf(i*.7f);
    g[still].q[3]=(i&1)?-1.f:1.f;
    g[1-still].p[1]=.6f*i/hz;
    unsigned m=h.update(t,g,3,4,5,6);
    check(m==((i*dt>=50000000)?bit:0),4);
    check(h.update(t,g,3,4,5,6)==m,5);
  }
  t+=dt;g[still].p[2]=.02f;check(!(h.update(t,g,3,4,5,6)&bit),6);
  t+=dt;g[still].p[2]=0;check(!(h.update(t,g,3,4,5,6)&bit),7);
  for(int j=0;j<10;++j){t+=dt;h.update(t,g,3,4,5,6);}
  check(h.mask==3,8);
  t+=dt;g[still].q[0]=.015f;check(!(h.update(t,g,3,4,5,6)&bit),9);
  t+=dt;check(!h.update(t,g,3,4,5,7),10);
  t+=dt;check(!h.update(t,g,3,4,6,7),11);
  t+=dt;check(!h.update(t,g,3,5,6,7),12);
  for(int j=0;j<10;++j){t+=dt;h.update(t,g,3,5,6,7);}
  check(h.mask==3,13);
  g[still].p[0]+=.01f;check(!h.update(t,g,3,5,6,7)&&!h.count,19);
  for(int j=0;j<10;++j){t+=dt;h.update(t,g,3,5,6,7);}
  check(h.mask==3,26);
  t+=51000000;check(!h.update(t,g,3,5,6,7),14);
  check(!h.update(t-dt,g,3,5,6,7)&&h.count==1,15);
  check(!h.update(t,g,1,5,6,7)&& !h.count,16);
  check(!h.update(t,g,2,5,6,7)&& !h.count,17);
  g[still].p[0]=NAN;
  for(int j=0;j<10;++j){t+=dt;check(!(h.update(t,g,3,5,6,7)&bit),18);}
  printf("%d Hz stationary %c history cases cumulative failures %d\n",hz,still?'R':'L',failed);
 }
 return failed!=0;
}
