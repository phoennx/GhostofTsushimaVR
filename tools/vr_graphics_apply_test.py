"""Exercise the shipping native graphics-apply hook, without starting the game."""
import argparse
from pathlib import Path
import subprocess

ROOT=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler',type=Path,required=True)
p.add_argument('--output',type=Path,default=ROOT/'build/vr-graphics-apply-check')
a=p.parse_args()
source=(ROOT/'mod/src/gotvr.cpp').read_text()
start=source.index('using ValidateDisplay =')
end=source.index('\n// The game can read',start)
body=source[start:end].replace('__builtin_return_address(0)', 'fixtureCaller')
native_start=source.index('static void nativeSettings(int aa,int method,const void *sharpness)')
native_end=source.index('\n}',native_start)+2
reg_start=source.index('typedef LONG (WINAPI *FnQ)')
reg_end=source.index('static void **iatSlot',reg_start)
assert 'RVA_APPLY_DISPLAY, (void *)rsz::hApply, (void **)&rsz::oApply' in source
cpp=r'''
#include "vr_graphics_policy.h"
#include "startup_graphics.h"
#include "dlss_sharpness.h"
#include <cstdio>
#include <cstdlib>
#include <cstdarg>
#include <atomic>
using u8=unsigned char;using u32=unsigned;
static struct {int xr=4;}g_cfg;
static bool g_playFlat=false,canRead=true,g_allowNativeDynamicResolution=false;
static int g_renderSize=2656;static unsigned g_vrAO=0;
static u8* g_base=nullptr;
static constexpr uintptr_t RVA_BOOT_PROFILE_RETURN=0x423667;
static uintptr_t fixtureCaller=RVA_BOOT_PROFILE_RETURN;
static std::atomic<bool> g_graphicsApplied{false};
static int g_dlssPreferredMode=1;
static bool readable(const void*,size_t){return canRead;}
static void logf(const char*,...){}
static char (*oApply)(u8*,u8*);
namespace dlss {
static void logDlssVersion() {}
static std::atomic<bool> externalSharpenSupported{false};
static std::atomic<int> sharpenAmount{0};
static std::atomic<unsigned long long> sharpenLastSuccess{0};
static const unsigned neutralSharpness=500;
static void nativeSettings(int,int,const void* = &neutralSharpness);
static std::atomic<int> gameUpMethod{-1},mode{0},resetPend[2];static std::atomic<unsigned long long> lastEval{0};
''' + source[native_start:native_end] + '\n}\nnamespace regov {\n' + source[reg_start:reg_end] + '\n}\n' + body + r'''
static unsigned calls;static u8* actualPtr;static u8* actualApp;
static char result=1;static u8 delivered[0x148];
static char native(u8* app,u8* settings){++calls;actualPtr=settings;actualApp=app;if(settings)memcpy(delivered,settings,sizeof delivered);return result;}
static void check(bool good,const char* what){if(!good){printf("FAIL %s\n",what);std::exit(1);}}
static unsigned registryWrites;
static LONG WINAPI query(HKEY,LPCSTR key,LPDWORD,LPDWORD type,LPBYTE data,LPDWORD cb){if(type)*type=REG_DWORD;if(data&&cb&&*cb>=4){DWORD v=key&&!strcmp(key,"AA")?4:2;memcpy(data,&v,4);*cb=4;}return ERROR_SUCCESS;}
static LONG WINAPI write(HKEY,LPCSTR,DWORD,DWORD,const BYTE*,DWORD){++registryWrites;return ERROR_SUCCESS;}
static int validationCalls=0;
static bool returnInput=false,rejectMode=false;
static u8* nativeValidate(u8*,u8* out,const u8* in) {
 ++validationCalls;
 if (!out || !in || returnInput) return const_cast<u8*>(in);
 memcpy(out,in,0x148);
 if(rejectMode)memset(out+0xb0,0,4);
 return out;
}
static void startupTest() {
 oValidateDisplay=nativeValidate;
 alignas(16) u8 app{},input[0x148],out[0x148],expected[0x148];
 memset(input,0x37,sizeof input);
 input[0]=input[1]=1;
 memcpy(expected,input,sizeof input);
 for(unsigned offset:{0x38u,0x60u,0x64u,0x68u,0x84u,0x13cu,0x4cu}) memset(expected+offset,0,4);
 for(unsigned offset:{0u,1u,0x71u,0x81u,0x82u}) expected[offset]=0;
 check(hValidateDisplay(&app,out,input)==out && !memcmp(out,expected,sizeof out) && validationCalls==1,
       "native validated boot output is repaired before copying; every other field including DOF survives");
 for(unsigned choice : {0u,1u,2u,3u,4u,5u,0xffffffffu}){
    g_vrAO=choice;expected[0x60]=choice==4?4:0;
    hValidateDisplay(&app,out,input);
    check(!memcmp(out,expected,sizeof out)&&!vr_graphics_policy::activeMask(out,g_vrAO),"only opt-in XeGTAO accepted at startup");
 }
 expected[0x60]=0;g_vrAO=0;
 check(input[0]==1 && input[0x4c]==0x37,"source profile is preserved");
 g_renderSize=0;g_allowNativeDynamicResolution=true;
 hValidateDisplay(&app,out,input);
 check(out[0]==1&&out[1]==1&&out[0x4c]==0x37,"native-size and dynamic-resolution opt-ins");
 g_renderSize=2656;g_allowNativeDynamicResolution=false;
 fixtureCaller++;
 hValidateDisplay(&app,out,input);check(!memcmp(out,input,sizeof out),"ordinary menu validation passes through");
 fixtureCaller--;g_playFlat=true;
 hValidateDisplay(&app,out,input);check(!memcmp(out,input,sizeof out),"flat startup passes through");
 g_playFlat=false;canRead=false;
 hValidateDisplay(&app,out,input);check(!memcmp(out,input,sizeof out),"unreadable output passes through");
 canRead=true;returnInput=true;
 check(hValidateDisplay(&app,out,input)==input && input[0]==1,"unexpected return pointer passes through");
 returnInput=false;
 int aa=4,method=0,q=1;
 memcpy(input+0x88,&aa,4);memcpy(input+0xb0,&method,4);memcpy(input+0xb4,&q,4);
 startupChoice=startup_graphics::chooseFor(1,L"balanced");
 hValidateDisplay(&app,out,input);
 check(out[0x88]==3 && out[0xb0]==1 && out[0xb4]==2 && input[0x88]==4 && !input[0xb0] && input[0xb4]==1,"restored DLAA profile does not override VR Balanced or dirty the game profile");
 rejectMode=true;hValidateDisplay(&app,out,input);rejectMode=false;
 check(!out[0xb0],"native capability fallback is final");
 returnInput=true;check(hValidateDisplay(&app,out,input)==input,"never return stack profile");returnInput=false;
 g_graphicsApplied=true;hValidateDisplay(&app,out,input);g_graphicsApplied=false;
 check(out[0x88]==4&&!out[0xb0]&&out[0xb4]==1,"no override after first display apply");
 fixtureCaller++;hValidateDisplay(&app,out,input);fixtureCaller--;
 check(!memcmp(out,input,sizeof out),"manual settings retain native validation");
 g_playFlat=true;hValidateDisplay(&app,out,input);g_playFlat=false;
 check(!memcmp(out,input,sizeof out),"flat mode retains saved DLAA");
 startupChoice=startup_graphics::chooseFor(1,L"game");hValidateDisplay(&app,out,input);
 check(out[0xb0]==1&&out[0xb4]==1,"inherited quality untouched");
 startupChoice=startup_graphics::chooseFor(1,L"dlaa");hValidateDisplay(&app,out,input);
 check(out[0x88]==4&&!out[0xb0],"explicit DLAA preserved");
 startupChoice={};
}
int main(){
 startupTest();
 oApply=native;u8 app[8]{},request[0x148],original[0x148],expected[0x148];
 for(unsigned i=0;i<sizeof request;++i)request[i]=(i*7+11)&255;
 // Medium DOF, enabled high screen-space shadows, native framegen on.
 const unsigned dof=3,shadow=3,fg=2;
 memcpy(request+0x5c,&dof,4);memcpy(request+0x98,&shadow,4);memcpy(request+0x13c,&fg,4);
 memcpy(original,request,sizeof request);memcpy(expected,request,sizeof request);
 // Independent offset oracle from the retail descriptor table. It includes
 // byte-sized toggles so a four-byte overwrite will fail the neighbor check.
 for(unsigned offset:{0x38u,0x60u,0x64u,0x68u,0x84u,0x13cu})memset(expected+offset,0,4);
 for(unsigned offset:{0x71u,0x81u,0x82u})expected[offset]=0;
 check(hApply(app,request)==1&&calls==1&&actualApp==app&&actualPtr!=request,"one synchronous native call with an owned settings copy");
 check(!memcmp(delivered,expected,sizeof expected),"all advertised off fields cleared; DOF, upscaler, quality, dimensions and neighbors preserved");
 check(!memcmp(request,original,sizeof request),"caller request never mutated");
 result=0;check(hApply(app,request)==0&&calls==2,"native failure returned without retry");
 result=1;memcpy(request,expected,sizeof request);hApply(app,request);
 check(actualPtr==request&&calls==3,"already-compatible settings passed through");
 memset(request+0x98,0,4);hApply(app,request);
 check(delivered[0x98]==1&&delivered[0x99]==0,"screen-space shadows stay enabled");
 memcpy(request,original,sizeof request);g_playFlat=true;hApply(app,request);
 check(actualPtr==request&&!memcmp(delivered,original,sizeof request),"flat graphics untouched");
 g_playFlat=false;g_cfg.xr=0;hApply(app,request);
 check(actualPtr==request&&!memcmp(delivered,original,sizeof request),"disabled VR untouched");
 g_cfg.xr=4;canRead=false;hApply(app,request);check(actualPtr==request,"unreadable input keeps native path");
 canRead=true;hApply(nullptr,request);check(actualApp==nullptr&&actualPtr==request,"null app keeps native path");
 hApply(app,nullptr);check(actualPtr==nullptr&&calls==9,"null input not dereferenced; no recursive apply");
 dlss::nativeSettings(3,0);check(dlss::mode==0,"native TAA uses original TAA path");
 dlss::nativeSettings(3,1);check(dlss::mode==1&&dlss::resetPend[0]&&dlss::resetPend[1],"live DLSS gets stereo histories before recreation");
 dlss::nativeSettings(4,0);check(dlss::mode==1,"DLAA remains stereo at native size");
 g_dlssPreferredMode=2;dlss::nativeSettings(5,0);check(dlss::mode==2,"FSR native keeps selected motion-vector policy");
 g_dlssPreferredMode=0;dlss::nativeSettings(3,1);check(dlss::mode==3,"explicit shared-history preference retains active upscaler routing");
 g_dlssPreferredMode=1;dlss::nativeSettings(3,2);check(dlss::mode==1,"live FSR gets stereo histories");
 dlss::mode=0;dlss::nativeSettings(3,2);check(dlss::mode==0,"steady native settings preserve explicit history A/B");
 dlss::nativeSettings(3,1);check(dlss::mode==1,"an actual native choice change updates stereo routing again");
 g_playFlat=true;dlss::nativeSettings(3,0);check(dlss::mode==1,"flat observer does not alter VR mode");g_playFlat=false;
 regov::oQ=query;regov::oS=write;regov::ovMethod=1;g_graphicsApplied=false;
 DWORD value=9,bytes=4,type=0;regov::hQ(nullptr,"UpscaleMethod",nullptr,&type,(BYTE*)&value,&bytes);
 check(value==1,"startup read prepares requested upscaler");
 regov::hQ(nullptr,"AA",nullptr,&type,(BYTE*)&value,&bytes);check(value==3,"old AA=4 cannot silently select DLAA on boot");
 g_graphicsApplied=true;
 regov::hQ(nullptr,"AA",nullptr,&type,(BYTE*)&value,&bytes);check(value==4,"saved AA is native after startup");
 regov::hQ(nullptr,"UpscaleMethod",nullptr,&type,(BYTE*)&value,&bytes);check(value==2,"native settings edits are not overridden on later reads");
 regov::hS(nullptr,"UpscaleMethod",0,REG_DWORD,(BYTE*)&value,4);
 regov::hS(nullptr,"UpscaleQuality",0,REG_DWORD,(BYTE*)&value,4);
 regov::hS(nullptr,"AA",0,REG_DWORD,(BYTE*)&value,4);check(registryWrites==3,"game upscaler writes persist for both launchers");
 const auto inherited=startup_graphics::chooseFor(1,L"game");check(inherited.method==1&&inherited.quality==-1,"game quality never silently leaves TAA on");
 g_vrAO=4;g_cfg.xr=4;g_playFlat=false;canRead=true;
 memcpy(request,original,sizeof request);memset(request+0x98,0,4);
 hApply(app,request);
 check(delivered[0x60]==4 && delivered[0x98]==1 && !delivered[0x84] && delivered[0x5c]==3,"in-game apply preserves requested AO and VR locks");
 g_playFlat=true;hApply(app,request);check(!memcmp(delivered,request,sizeof request),"flat ignores VR AO");
 puts("PASS actual VR graphics apply: forced-off fields, editable DOF, flat exclusion, caller preservation and native call/return");
}
'''
cpp=cpp.replace('#include <cstdarg>','#include <cstdarg>\n#include <initializer_list>')
a.output.mkdir(parents=True,exist_ok=True)
src=a.output/'check.cpp';exe=a.output/'check.exe';src.write_text(cpp)
subprocess.run([str(a.compiler),'-std=c++17','-O2','-static','-I',str(ROOT/'mod/src'),str(src),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)
