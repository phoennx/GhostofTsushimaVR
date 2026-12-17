"""Exercise the shipped hand, item and pose transforms, without starting the game."""
from pathlib import Path
import argparse
import re
import subprocess

root=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler',type=Path,required=True)
args=p.parse_args()
s=(root/'mod/src/gotvr.cpp').read_text(encoding='utf8')
profile=(root/'mod/gotvr.ini').read_text(encoding='utf8')
kv=dict(re.findall(r'(?m)^(\w+)=([^\n;]+)',profile))
def block(start,end):
    a=s.index(start)
    return s[a:s.index(end,a)+len(end)]
def line(start):
    return next(l.strip() for l in s.splitlines() if l.strip().startswith(start))
def arr(keys):
    return '{'+','.join(str(float(kv[key]))+'f' for key in keys)+'}'
def hand(prefix):
    return arr(prefix+x for x in ['pitch_deg','yaw_deg','roll_deg','back_cm','up_cm','side_cm'])
assert 'relativeHand(posedHand,h);' in s and 'compose(&posedHand.grip, oh);' in s
assert 'memcpy(swd::gripM[h], oh, 64)' in s
a=s.index('auto compose =',s.index('auto compose =')+1)
compose=s[a:s.index('\n            };',a)+len('\n            };')]
out=root/'build/grip_pose_pipeline'
out.mkdir(exist_ok=True,parents=True)
cpp=out/'grip_pose.cpp'
exe=out/'grip_pose.exe'
cpp.write_text(r'''
#include <cstdio>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <atomic>
#include <algorithm>
#include "grip_relative.h"
#include "fingers.h"
using namespace grip_relative;
struct GvPose { float q[4]{0,0,0,1},p[3]{}; };
struct GvHand { GvPose grip,aim; };
struct Settings { bool level=true,headPos=true; float unitsPerM=100.f; } g_cfg;
GvPose g_ref;
std::atomic<bool> m_yaw{false};
''' + block("static void quatMat(", "\n}")+'\n'+line("static const float kC[")+'\n'+
block("static void poseLocal(", "\n}")+'\n'+line("static void rotateZ(")+'\n'+
'const float drawRot[9]='+arr('sword_drawrot_'+str(i) for i in range(9))+';\n'+
'const float bladeAxF[3]='+arr('sword_axis_'+c for c in 'xyz')+';\n'+
'const Trim shipped='+hand('fp_hand_')+',base='+hand('grip_base_')+';\n'+r'''
struct Draw { float R[9],axis[3],pos[3]; };
Draw sample(const GvHand& hand,float hdSnap) {
    float gm[16]={1,0,0,0, 0,1,0,0, 0,0,1,0, 300,500,0,1};
''' +compose+r'''
    float gripM[2][16];compose(&hand.grip,gripM[1]);
''' +line("const fing::Aff C = fing::fromPose(gripM[1]); float Rk[9];")+r'''
    Draw d{};memcpy(d.R,Rk,sizeof d.R);memcpy(d.pos,C.t,sizeof d.pos);
    for(int c=0;c<3;c++)for(int j=0;j<3;j++)d.axis[c]+=Rk[c*3+j]*bladeAxF[j];
    fbik::norm3(d.axis);return d;
}
int n=0,failed=0;
void check(bool v,const char *desc){n++;if(!v && ++failed<10)printf("FAIL %s\n",desc);}
float angle(const Draw& a,const Draw& b){
    float p[3]{};fbik::cross3(a.axis,b.axis,p);
    return atan2f(fbik::len3f(p),fbik::dot3(a.axis,b.axis))*57.29578f;
}
float distance(const float*a,const float*b,int n){
    float sum=0;for(int i=0;i<n;i++)sum+=(a[i]-b[i])*(a[i]-b[i]);return sqrtf(sum);
}
bool same(const Trim& a,const Trim& b){
    return a.pitch==b.pitch&&a.yaw==b.yaw&&a.roll==b.roll&&a.back==b.back&&a.up==b.up&&a.side==b.side;
}
int main(){
    auto empty=[](const wchar_t*,float def,float,float){return def;};
    auto defaults=readCalibration(empty);
    check(same(defaults.current,shipped)&&same(defaults.base,base)&&defaults.relative,"reference vs shipped INI");
    auto read=[](const wchar_t *key,float def,float lo,float hi){
        float v=def;
        if(!wcscmp(key,L"fp_hand_pitch_deg"))v=48;
        if(!wcscmp(key,L"fp_hand_back_cm"))v=-14;
        if(!wcscmp(key,L"fp_hand_up_cm"))v=15;
        if(!wcscmp(key,L"fp_hand_side_cm"))v=-15;
        return v>=lo&&v<=hi?v:def;
    };
    const auto partial=readCalibration(read);
    check(same(partial.base,base)&&same(partial.current,{48,10,-10,-14,15,-15}),"missing base never cancels user trim");
    const auto disabled=readCalibration([](const wchar_t *key,float def,float,float){
        if(!wcscmp(key,L"grip_relative"))return 0.f;
        if(!wcscmp(key,L"grip_base_pitch_deg"))return 34.f;
        return def;
    });
    check(disabled.base.pitch==34&&!disabled.relative,"explicit reference and opt-out");
    float mean[3]{};
    for(int i=0;i<360;i+=5){
        GvHand h;Q r=mul(axis(0,1,0,float(i)),mul(axis(1,0,0,float(i*2)),axis(0,0,1,float(i*3))));
        h.grip={{r.x,r.y,r.z,r.w},{.3f,1.1f,-.3f}};
        const auto a=sample(h,float(-i/2));
        GvHand original=h;
        adjust(h,1,base,shipped);
        check(std::memcmp(&h,&original,sizeof h)==0,"original profile unchanged byte-for-byte");
        for(int j=0;j<6;j++){
            GvHand changed=h;Trim c=shipped;
            float *values[]={&c.pitch,&c.yaw,&c.roll,&c.back,&c.up,&c.side};
            *values[j]+=j<3?5.f:1.f;adjust(changed,1,base,c);
            const auto b=sample(changed,float(-i/2));
            const float delta=angle(a,b),shift=distance(a.pos,b.pos,3);
            const float rot=2.f*asinf(distance(a.R,b.R,9)/sqrtf(8.f))*57.29578f;
            if(j<3){
                mean[j]+=delta/72.f;
                check(fabsf(rot-5)<.002f,"held orientation follows F4-F6");
                check(shift<.001f,"pure rotation stays centred");
                check(j==2?delta<1.3f&&delta>.9f:delta>4.8f,"tip rotation vs roll");
            }else{
                check(delta<.001f&&rot<.001f,"translation does not affect orientation");
                check(fabsf(shift-1.f)<.001f,"position changes by one cm");
            }
        }
    }
    printf("5 degree pitch/yaw/roll, nominal tip changes %.3f %.3f %.3f degrees, %d checks, %d failures\n",mean[0],mean[1],mean[2],n,failed);
    return failed!=0;
}
''',encoding='utf8')
cxx=args.compiler/'clang++.exe' if args.compiler.is_dir() else args.compiler
subprocess.run([str(cxx),'-std=c++17','-O2','-static','-I',str(root/'mod/src'),str(cpp),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)
