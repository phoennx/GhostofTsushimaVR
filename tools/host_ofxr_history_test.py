"""Exercise the actual host's OFXR space selection without a runtime or game."""
import argparse, subprocess
from pathlib import Path
root=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler',type=Path,required=True)
p.add_argument('--output',type=Path,default=root/'build/host-ofxr-history-check')
a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True)
s=(root/'mod/src/host.cpp').read_text()
begin=s.index('    bool fgProjection = false;',s.index('static void frame()'))
end=s.index('    noteLayerOrder(',begin)
selection=s[begin:end]
assert s.index('submitCl();',s.index('static void frame()')) < begin
released=s.index('for (int e = 0; e < 2; e++) if (acq[e]) eyeReleased[e]=release(*ch[e]);',s.index('static void frame()'))
assert s.index('const bool headsetListQueued=submitCl();',s.index('static void frame()')) < released < begin
assert released < s.index('if(headsetListQueued && eyeReleased[0] && eyeReleased[1] && recordedMenu.fence)',released) < begin
assert s.index('xrEndFrame_(sess,&fe)',end) < s.index('historyRestart.submitted(fgHistoryPlan, XR_SUCCEEDED(endResult))',end)
creation=s[s.index('    fgHistorySpace = XR_NULL_HANDLE;'):s.index('    rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;')]
cpp=r'''
#include <openxr/openxr.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "ofxr_history_restart.h"
using u32=uint32_t;
namespace render_bridge {
 static bool requested=true,active=true;
 struct Config{int frameGen=3;bool guided()const{return frameGen==2||frameGen==3;}}cfg;
 static ofxr_history_restart::State historyRestart;
}
static XrSpace local=(XrSpace)1,fgHistorySpace=(XrSpace)2;
static XrSession sess=(XrSession)1;
static bool failCreate=false;
static void check(bool ok,const char* what){if(!ok){printf("FAIL: %s\n",what);exit(1);}}
static bool ok(XrResult r,const char*){return XR_SUCCEEDED(r);}
static XrResult xrCreateReferenceSpace_(XrSession,const XrReferenceSpaceCreateInfo* info,XrSpace* sp){
 check(info->referenceSpaceType==XR_REFERENCE_SPACE_TYPE_LOCAL,"same LOCAL reference type");
 const XrPosef identity={{0,0,0,1},{0,0,0}};
 check(!memcmp(&info->poseInReferenceSpace,&identity,sizeof(identity)),"alias has no spatial offset");
 *sp=failCreate?XR_NULL_HANDLE:(XrSpace)2;return failCreate?XR_ERROR_RUNTIME_FAILURE:XR_SUCCESS;
}
static void create(){XrReferenceSpaceCreateInfo rs{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
 rs.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_LOCAL;rs.poseInReferenceSpace.orientation.w=1;
''' + creation + r'''
}
struct Shared {int afwOn=0;}storage,*S=&storage;
struct Shown {bool valid=true;u32 frame=100;}shown[2];
static bool theatre=false,fgNative=true,fgFlat=false,projection=true;
static XrCompositionLayerProjectionView pv[2]={{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW},{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW}};
static XrSpace select(bool success=true){
 XrCompositionLayerProjection pl{XR_TYPE_COMPOSITION_LAYER_PROJECTION};pl.space=local;pl.viewCount=2;pl.views=pv;
 const XrCompositionLayerBaseHeader* layers[1]={(XrCompositionLayerBaseHeader*)&pl};u32 nLayers=projection?1:0;
 auto before=pv[0];auto other=pv[1];
''' + selection + r'''
 check(!memcmp(&before,&pv[0],sizeof(before))&&!memcmp(&other,&pv[1],sizeof(other)),"eye pose/FOV/rectangle unchanged");
 render_bridge::historyRestart.submitted(fgHistoryPlan,success);return pl.space;
}
static void pair(u32 f,bool reset){shown[0].frame=shown[1].frame=f;for(int e=0;e<2;++e)render_bridge::historyRestart.published(e,f,reset);}
int main(){
 pv[0].pose={{.1f,.2f,.3f,.9f},{-.032f,1.6f,.1f}};pv[1].pose=pv[0].pose;pv[1].pose.position.x=.032f;
 create();check(fgHistorySpace==(XrSpace)2,"alias created");pair(100,true);check(select()==local,"first frame original");
 pair(106,true);check(select(false)==fgHistorySpace,"reset proposes alias");check(render_bridge::historyRestart.presented==100,"failed end not committed");
 check(select()==fgHistorySpace,"successful retry keeps alias");check(select()==fgHistorySpace,"repeats keep alias");
 pair(108,false);check(select()==fgHistorySpace,"next fresh pair retains alias");
 theatre=true;check(select(false)==local,"failed theatre submit proposes original space");
 check(render_bridge::historyRestart.space==1,"failed theatre submit cannot commit space");
 check(select()==local,"successful theatre submit uses original space");
 theatre=false;render_bridge::historyRestart.clearInputs();pair(112,true);
 check(select()==fgHistorySpace,"return reset differs from theatre space, not old guided space");
 for(int i=0;i<10;++i){
  theatre=i==0;fgNative=i!=1;fgFlat=i==2;S->afwOn=i==3;shown[0].valid=i!=4;projection=i!=5;render_bridge::active=i!=6;render_bridge::cfg.frameGen=i==7?1:i==9?2:3;fgHistorySpace=i==8?XR_NULL_HANDLE:(XrSpace)2;
  check(select()==local,"excluded route uses original space");
 }
 theatre=fgFlat=false;fgNative=projection=render_bridge::active=shown[0].valid=true;S->afwOn=0;render_bridge::cfg.frameGen=3;
 failCreate=true;create();check(!fgHistorySpace,"optional space failure leaves original path");
 failCreate=false;render_bridge::cfg.frameGen=1;create();check(!fgHistorySpace,"optical never creates history alias");
 render_bridge::cfg.frameGen=2;create();check(!fgHistorySpace,"native DLSS-G never creates history alias");
 puts("PASS: production host stereo selection, unchanged eye coordinates, submission ownership and route exclusions");
}
'''
src=a.output/'test.cpp';exe=a.output/'test.exe';src.write_text(cpp)
subprocess.run([str(a.compiler),'-std=c++17','-O2','-static','-I'+str(root/'mod/src'),'-I'+str(root/'deps/openxr/include'),str(src),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)
