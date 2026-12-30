#pragma once
#include <openxr/openxr.h>
#include "afw_visibility.h"
#include <vector>

namespace afw::visibility {
// No persistent GPU resources. Query only at session start or a mask
// change. The runtime may supply different sizes and shapes to each eye.
struct Provider {
    bool requested=false;
    PFN_xrGetVisibilityMaskKHR get=nullptr;
    Mask eye[2]{};
    static constexpr auto stereo=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    static constexpr auto visible=XR_VISIBILITY_MASK_TYPE_VISIBLE_TRIANGLE_MESH_KHR;
    void bind(XrInstance inst,PFN_xrGetInstanceProcAddr gpa) {
        get=nullptr; eye[0]=eye[1]={};
        PFN_xrVoidFunction fn=nullptr;
        if(requested && gpa && gpa(inst,"xrGetVisibilityMaskKHR",&fn)==XR_SUCCESS)
            get=reinterpret_cast<PFN_xrGetVisibilityMaskKHR>(fn);
    }
    bool refresh(XrSession session,unsigned i) {
        if(i>=2)return false;
        eye[i]={};
        if(!session || !get)return false;
        XrVisibilityMaskKHR m{XR_TYPE_VISIBILITY_MASK_KHR};
        if(get(session,stereo,i,visible,&m)!=XR_SUCCESS ||
           m.vertexCountOutput<3 || m.vertexCountOutput>4096 ||
           m.indexCountOutput<3 || m.indexCountOutput>24576)return false;
        std::vector<XrVector2f> v(m.vertexCountOutput);
        std::vector<uint32_t> index(m.indexCountOutput);
        m.vertices=v.data();m.vertexCapacityInput=m.vertexCountOutput;
        m.indices=index.data();m.indexCapacityInput=m.indexCountOutput;
        if(get(session,stereo,i,visible,&m)!=XR_SUCCESS ||
           m.vertexCountOutput!=v.size() || m.indexCountOutput!=index.size())return false;
        return eye[i].build(v.data(),m.vertexCountOutput,index.data(),m.indexCountOutput);
    }
    void changed(XrSession session,const XrEventDataVisibilityMaskChangedKHR &evt){
        if(get && evt.session==session && evt.viewConfigurationType==stereo)
            refresh(session,evt.viewIndex);
    }
};
}
