// Compile the exact production AFW shaders without opening OpenXR or a GPU device.
#define wWinMain unusedHostEntry
#include "../mod/src/host.cpp"
#undef wWinMain
int main() {
    HMODULE dc=LoadLibraryW(L"d3dcompiler_47.dll");
    auto compile=dc?(afw::FnCompileA)(void*)GetProcAddress(dc,"D3DCompile"):nullptr;
    if(!compile) return 2;
    const char* entries[]={"vs","ps","clr","splat","dup","emask","ident","tclr","tsplat","tidx","hsplat","ps2","seedvs","seedps","ps3","ps3d","ps3h"};
    const char* profiles[]={"vs_5_0","ps_5_0","cs_5_0","cs_5_0","ps_5_0","cs_5_0","cs_5_0","cs_5_0","cs_5_0","cs_5_0","cs_5_0","ps_5_0","vs_5_0","ps_5_0","ps_5_0","ps_5_0","ps_5_0"};
    int failed=0;
    for(int i=0;i<17;i++) { ID3DBlob *blob=nullptr,*errors=nullptr;
        auto hr=compile(afw::kSrc,sizeof afw::kSrc-1,"afw",nullptr,nullptr,entries[i],profiles[i],(1u<<15),0,&blob,&errors);
        printf("%s: %s\n",entries[i],SUCCEEDED(hr)?"PASS":"FAIL");
        if(SUCCEEDED(hr) && (afw::shaderSourceHash()!=afw::kAfwSourceHash || blob->GetBufferSize()!=afw::kAfwShaders[i].size || memcmp(blob->GetBufferPointer(),afw::kAfwShaders[i].data,blob->GetBufferSize()))) {printf("CACHE MISMATCH\n");failed++;}
        if(FAILED(hr)) {failed++;if(errors) printf("%s\n",(const char*)errors->GetBufferPointer());}
        if(blob) blob->Release();if(errors) errors->Release();
    }
    for(int i=0;i<2;i++) {ID3DBlob *blob=nullptr,*errors=nullptr;
        auto hr=compile(afw::kLaySrc,sizeof afw::kLaySrc-1,"production-afw-layer",nullptr,nullptr,entries[i],profiles[i],(1u<<15),0,&blob,&errors);
        printf("layer %s: %s\n",entries[i],SUCCEEDED(hr)?"PASS":"FAIL");
        if(FAILED(hr)){failed++;if(errors)printf("%s\n",(const char*)errors->GetBufferPointer());}
        if(blob)blob->Release();if(errors)errors->Release();
    }
    FreeLibrary(dc);return failed?1:0;
}
