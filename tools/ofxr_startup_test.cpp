// Private layer discovery / -36 recovery. No session or headset required.
#define WIN32_LEAN_AND_MEAN
#define XR_NO_PROTOTYPES
#include "../launcher/src/ofxr_discovery.h"
#include "../mod/src/ofxr_startup.h"
#include <cassert>
#include <cstdio>
using namespace ofxr_startup;
static int mode=0;
static XrResult XRAPI_CALL list(uint32_t cap,uint32_t *n,XrApiLayerProperties *out) {
    if(mode==1)return XR_ERROR_RUNTIME_FAILURE;
    *n=mode==2?0:mode==3?67:2;
    if(!cap)return XR_SUCCESS;
    if(mode==4)return XR_ERROR_SIZE_INSUFFICIENT;
    assert(cap>=*n);
    for (uint32_t i=0;i<*n;++i) {
        assert(out[i].type==XR_TYPE_API_LAYER_PROPERTIES);
        strcpy(out[i].layerName,mode==3&&i==66?name:(i?"XR_APILAYER_NEURALRENDERINGVR_dlss5":"XR_APILAYER_CHEEKY_foveated_dlss"));
    }
    return XR_SUCCESS;
}
int wmain(int argc,wchar_t** argv) {
    auto visit=[](auto&,uint32_t){};
    assert(census(nullptr,visit)==Status::unknown);
    for(mode=0;mode<5;mode++)
        assert(census(list,visit)==(mode==3?Status::present:mode==1||mode==4?Status::unknown:Status::absent));
    static_assert(int(XR_ERROR_API_LAYER_NOT_PRESENT)==-36);
    XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};
    const char* other="unrelated";
    ci.enabledApiLayerCount=1; ci.enabledApiLayerNames=&other;
    assert(!dropOptional(XR_ERROR_API_LAYER_NOT_PRESENT,ci));
    ci.enabledApiLayerNames=&name;
    assert(!dropOptional(XR_ERROR_RUNTIME_UNAVAILABLE,ci));
    assert(dropOptional(XR_ERROR_API_LAYER_NOT_PRESENT,ci));
    assert(!ci.enabledApiLayerCount&&!ci.enabledApiLayerNames);
    assert(!dropOptional(XR_ERROR_API_LAYER_NOT_PRESENT,ci));
    using namespace ofxr_discovery;
    assert(!restricted(8192)&&restricted(8193)&&restricted(12288)&&!restricted(0));
    assert(!privatePath(L"")&&!privatePath(L"invalid;path"));
    const std::wstring longTail(9000,L'a');
    SetEnvironmentVariableW(L"XR_API_LAYER_PATH",longTail.c_str());
    assert(privatePath(L"C:\\Test game\\GoTVR"));
    std::wstring val(10000,0);
    val.resize(GetEnvironmentVariableW(L"XR_API_LAYER_PATH",&val[0],DWORD(val.size())));
    assert(val==L"C:\\Test game\\GoTVR\\OFXR;"+longTail);
    SetEnvironmentVariableW(L"XR_API_LAYER_PATH",nullptr);
    if(argc==2) {
        SetEnvironmentVariableW(L"XRFG_DISABLE_OFXR_BRIDGE",L"1");
        assert(privatePath(argv[1]));
        const auto loader=LoadLibraryW((std::wstring(argv[1])+L"\\openxr_loader.dll").c_str());
        assert(loader);
        auto enumerate=(PFN_xrEnumerateApiLayerProperties)GetProcAddress(loader,"xrEnumerateApiLayerProperties");
        assert(census(enumerate,visit)==Status::present);
        puts("PASS loader actually sees private layer");
    }
    puts("PASS OFXR discovery and single fallback");
}
