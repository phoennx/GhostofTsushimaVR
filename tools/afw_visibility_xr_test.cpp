// No runtime required. Exercise session rollover, both eyes and mask loss.
#include "../mod/src/afw_visibility_xr.h"
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace afw::visibility;
static auto session=reinterpret_cast<XrSession>(uintptr_t(1));
static int fault=0,requests=0,loads=0;
static XRAPI_ATTR XrResult XRAPI_CALL mask(XrSession s,XrViewConfigurationType cfg,
    uint32_t i,XrVisibilityMaskTypeKHR type,XrVisibilityMaskKHR* out) {
    ++requests;
    assert(s==session && cfg==Provider::stereo && i<2 && type==Provider::visible);
    assert(out->type==XR_TYPE_VISIBILITY_MASK_KHR && !out->next);
    if(!out->vertexCapacityInput){
        assert(!out->vertices && !out->indices && !out->indexCapacityInput);
        out->vertexCountOutput=fault==1?0:fault==2?4097:4;
        out->indexCountOutput=fault==3?24577:6;
        return fault==4?XR_ERROR_RUNTIME_FAILURE:XR_SUCCESS;
    }
    assert(out->vertexCapacityInput==4 && out->indexCapacityInput==6);
    const float left=-1.0f-.2f*i;
    const XrVector2f v[]={{left,-1},{1,-1},{1,1},{left,1}};
    const uint32_t ix[]={0,1,2,2,3,0};
    std::memcpy(out->vertices,v,sizeof v);
    std::memcpy(out->indices,ix,sizeof ix);
    if(fault==5)out->indexCountOutput=3;
    if(fault==6)out->indices[3]=4;
    if(fault==7)out->vertexCountOutput=5;
    if(fault==8)return XR_ERROR_SIZE_INSUFFICIENT;
    return XR_SUCCESS;
}
static XRAPI_ATTR XrResult XRAPI_CALL loadProc(XrInstance,const char* name,PFN_xrVoidFunction *fn){
    ++loads;
    assert(!std::strcmp(name,"xrGetVisibilityMaskKHR"));
    *fn=reinterpret_cast<PFN_xrVoidFunction>(mask);
    return fault==9?XR_ERROR_FUNCTION_UNSUPPORTED:XR_SUCCESS;
}
int main(){
    Provider p;
    const auto inst=reinterpret_cast<XrInstance>(uintptr_t(4));
    p.bind(inst,loadProc);
    assert(!p.get && !p.refresh(session,0) && loads==0);
    p.requested=true;
    fault=9;p.bind(inst,loadProc);
    assert(!p.get && loads==1);
    fault=0;p.bind(inst,loadProc);
    assert(p.get && loads==2 && !p.refresh(session,2));
    assert(p.refresh(session,0) && p.refresh(session,1));
    assert(p.eye[0].xmin>p.eye[1].xmin && requests==4);
    XrEventDataVisibilityMaskChangedKHR e{XR_TYPE_EVENT_DATA_VISIBILITY_MASK_CHANGED_KHR};
    e.viewConfigurationType=Provider::stereo;
    e.viewIndex=1;
    p.changed(session,e);
    e.session=session;e.viewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_MONO;
    p.changed(session,e);
    e.viewConfigurationType=Provider::stereo;
    assert(requests==4 && p.eye[0].valid && p.eye[1].valid);
    for(int k=1;k<=8;k++){
        fault=k;p.changed(session,e);
        assert(p.eye[0].valid && !p.eye[1].valid);
        fault=0;p.changed(session,e);
        assert(p.eye[1].valid);
    }
    p.bind(inst,nullptr);
    assert(!p.get && !p.eye[0].valid && !p.eye[1].valid);
    puts("AFW session rollover, mask events and failure fallback passed");
}
