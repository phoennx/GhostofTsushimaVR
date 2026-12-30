"""CPU replay of horizontal lean, a retained anchor and tracked eye placement."""
import argparse
from pathlib import Path
import re
import subprocess

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument('--compiler', required=True, type=Path)
parser.add_argument('--source', type=Path, default=root/'mod/src/gotvr.cpp')
parser.add_argument('--out', type=Path, default=root/'build/camera-lean')
args = parser.parse_args()
args.out.mkdir(exist_ok=True, parents=True)
src = args.source.read_text(encoding='utf-8')
shared = args.source.with_name('gotvr_shared.h').read_text(encoding='utf-8')


def block(start, stop, pos=0):
    a = src.index(start, pos)
    return src[a:src.index(stop, a)]


if not re.search(r'g_fp\.lean = fl\(L"fp_follow_lean", 1\.0f, 0\.0f, 1\.0f\)', src):
    raise ValueError('Review the lean setting range and fallback')
anchor = src.index('static bool anchorFrom(')
early = src.index('static void prepareEarlyPose(bool nativePair) {')
compose = 'auto compose = [&](const GvPose *pose, float *o) {'
early_compose = block(compose, '\n            };', early)
render_compose = block(compose, '\n            };', src.index(compose, early)+len(compose))
if early_compose != render_compose:
    raise ValueError('Review differences between the body and render pose paths')

cpp = r'''
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include "ride_upright.h"
#include "body_eye_anchor.h"
using u64=uint64_t;
''' + shared[shared.index('struct GvPose {'):shared.index('};',shared.index('struct GvPose {'))+2] + r'''
static GvPose g_ref={{0,0,0,1},{0,0,0}};
static struct { float lean=1, eyeFwdCm=3; } g_fp;
static struct { int level=1,headPos=1; float unitsPerM=100; } g_cfg;
static std::atomic<int> m_yaw{0}, hzOk{1}, ridingNow{0};
static std::atomic<u64> rideViewAt{0}, rideFixHAt{0};
static std::atomic<float> rideFixH[2], rideViewH[2], rideViewW, hzOut[2];
static u64 GetTickCount64(){return 1000;}
static bool headRigidEnabled(){return true;}
static float len3(const float *v){return std::sqrt(body_eye_anchor::WalkingOffsets::dot(v,v));}
''' + block('static void rotateZ(float *v,', '// Recentre reference:') + \
    block('static void poseLocal(', '\n}\n') + r'''
}
// Only the root, drawn heading, filtered animation, eye trims and tracking
// sample vary. Vertical gait and the model's lateral trim are explicit inputs.
static void solve(float by,float lat,float *out,body_eye_anchor::WalkingOffsets &walking){
    const float root[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    const float U[]={0,0,1},s=g_cfg.unitsPerM*.01f,viewUp=169*s;
    float F[]={1,0,0}, relHF[3]{}, hz[3]{};
    const bool freezeAim=false;
''' + block('    if (by != 0.0f) {', '    const float hp[3]', anchor) + \
    block('    const float s0 = g_cfg.unitsPerM', '    float lat =', anchor) + \
    block('    float hw[3] = {relHF[0]', '    // 0.22.277', anchor) + \
    block('    for (int c = 0; c < 3; c++) out[c] = root[12 + c] + U[c] * viewUp', '    bool practiceEyeHeld=', anchor) + \
    block('        const float faceFwd=g_fp.eyeFwdCm', '    }\n    return true;', anchor) + r'''
}
static void view(const float *a,float angle,float forward,float side,float up,float *out){
    float gm[16]={1,0,0,0,0,1,0,0,0,0,1,0,a[0],a[1],a[2],1};
    const float hdSnap=0;
    GvPose pose={{0,sinf(angle*.5f),0,cosf(angle*.5f)},{-side,up,-forward}};
    ''' + render_compose + r'''
            };
    compose(&pose,out);
}
static int failures=0;
static void equal(float x,float y,const char *label){
    if(!std::isfinite(x)||std::fabs(x-y)>.0003f){
        if(++failures<5)std::printf("FAIL %s got %f expected %f\n",label,x,y);
    }
}
int main(){
    constexpr float rad=.01745329252f;
    int samples=0;
    for(float gain:{1.f,.375f,0.f}){
        g_fp.lean=gain;
        for(float scale:{.75f,1.f,1.3f})for(float left:{-3.f,0.f}){
            g_cfg.unitsPerM=100*scale;
            hzOut[0]=21*scale;hzOut[1]=-2*scale;
            float a[3];body_eye_anchor::WalkingOffsets walk;
            solve(0,left*scale,a,walk);
            for(int deg=-180;deg<=180;deg+=3){
                const float yaw=deg*rad, c=cosf(yaw),s=sinf(yaw);
                float p[3],retained[]={a[0],a[1],a[2]};
                body_eye_anchor::WalkingOffsets current;
                solve(yaw,left*scale,p,current);
                const float model[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
                walk.followHeading(model,yaw,1,retained);
                for(int k=0;k<3;k++)equal(p[k],retained[k],"fresh and retained anchor");
                const float forward=(3+21*gain)*scale,side=(left-2*gain)*scale;
                equal(p[0],c*forward-s*side,"forward orbit");
                equal(p[1],s*forward+c*side,"lateral orbit");
                equal(p[2],169*scale,"standing height");
                float head[16],moved[16],l[16],r[16];
                view(p,yaw,0,0,0,head);
                view(p,yaw,.11f,-.08f,.04f,moved);
                equal(head[0],c,"head yaw forward");equal(head[1],s,"head yaw left");
                equal(moved[12]-head[12],11*scale,"forward tracking");
                equal(moved[13]-head[13],-8*scale,"side tracking");
                equal(moved[14]-head[14],4*scale,"vertical tracking");
                view(p,yaw,-s*.032f,c*.032f,0,l);
                view(p,yaw,s*.032f,-c*.032f,0,r);
                equal(std::hypot(l[12]-r[12],l[13]-r[13]),6.4f*scale,"IPD");
                for(int k=12;k<15;k++)equal(.5f*(l[k]+r[k]),head[k],"eye midpoint");
                ++samples;
            }
            if(scale==1&&left==-3)std::printf("gain %.3f, radius %.3f cm, 90-degree chord %.3f cm\n",
                gain,std::hypot(a[0],a[1]),std::hypot(a[0],a[1])*std::sqrt(2.f));
        }
    }
    std::printf("%d samples, %d failures\n",samples,failures);
    return failures?1:0;
}
'''
source = args.out/'camera_lean.cpp'
exe = args.out/'camera_lean.exe'
source.write_text(cpp, encoding='utf-8')
subprocess.run([args.compiler, '-std=c++17', '-O1', '-static',
                '-I'+str(args.source.parent), source, '-o', exe], check=True)
subprocess.run([exe], check=True)
