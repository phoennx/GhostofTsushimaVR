#pragma once
#include <cstring>
#include <vector>
#include <openxr/openxr.h>
namespace ofxr_startup {
constexpr const char *name = "XR_APILAYER_OFXRBridge";
enum class Status { unknown, absent, present };
template<class Visit>
inline Status census(PFN_xrEnumerateApiLayerProperties enumerate,Visit visit) {
    if (!enumerate) return Status::unknown;
    uint32_t n = 0;
    if (XR_FAILED(enumerate(0,&n,nullptr)) || n > 1024) return Status::unknown;
    if (!n) return Status::absent;
    std::vector<XrApiLayerProperties> layers(n,{XR_TYPE_API_LAYER_PROPERTIES});
    if (XR_FAILED(enumerate(n,&n,layers.data())) || n>layers.size()) return Status::unknown;
    bool found = false;
    for (uint32_t i=0;i<n;++i) {
        visit(layers[i],n);
        if (!strcmp(layers[i].layerName,name)) found=true;
    }
    return found ? Status::present : Status::absent;
}
// Only recover the single optional layer we requested. A second -36 is
// external to this request and must not turn into a headset wait loop.
inline bool dropOptional(XrResult result,XrInstanceCreateInfo &ci) {
    if (result != XR_ERROR_API_LAYER_NOT_PRESENT || ci.enabledApiLayerCount!=1 ||
        !ci.enabledApiLayerNames || !ci.enabledApiLayerNames[0] || strcmp(ci.enabledApiLayerNames[0],name)) return false;
    ci.enabledApiLayerCount=0; ci.enabledApiLayerNames=nullptr;
    return true;
}
}
