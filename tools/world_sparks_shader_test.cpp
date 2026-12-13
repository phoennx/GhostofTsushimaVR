// Offline only: generate or verify the exact bytecode used by xrworldsparks.h.
#include <windows.h>
#include <d3dcompiler.h>
#include <cstdio>
#include <fstream>
#include <string>
#include <iterator>
#include <filesystem>
int main(int argc,char **argv){
 namespace fs=std::filesystem;
 fs::path source=argc>1?argv[1]:"mod/src/world_sparks.hlsl";
 // Preserve the old check command accepting the production header's path.
 if(source.extension()==".h")source=source.parent_path()/"world_sparks.hlsl";
 const fs::path target=argc>2?fs::path(argv[2]):source.parent_path()/"world_sparks_shader_cache.inc";
 const bool write=argc>3&&std::string(argv[3])=="--write";
 std::ifstream file(source,std::ios::binary);if(!file)return 2;
 std::string shader((std::istreambuf_iterator<char>(file)),{});
 HMODULE dll=LoadLibraryW(L"d3dcompiler_47.dll");
 using F=HRESULT(WINAPI*)(LPCVOID,SIZE_T,LPCSTR,const D3D_SHADER_MACRO*,ID3DInclude*,LPCSTR,LPCSTR,UINT,UINT,ID3DBlob**,ID3DBlob**);
 auto compile=dll?(F)(void*)GetProcAddress(dll,"D3DCompile"):nullptr;if(!compile)return 3;
 std::string output="// Generated from world_sparks.hlsl by tools/build_world_sparks_shaders.py.\n// D3DCompile shader model 5.0, optimization level 3; no runtime compiler needed.\n#pragma once\n";
 int result=0;
 for(int stage=0;stage<2;++stage){
   ID3DBlob *blob=nullptr,*error=nullptr;
   HRESULT hr=compile(shader.data(),shader.size(),"world_sparks.hlsl",nullptr,nullptr,stage?"ps":"vs",stage?"ps_5_0":"vs_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&blob,&error);
   if(error){fprintf(stderr,"%s",(const char*)error->GetBufferPointer());error->Release();}
   if(FAILED(hr)){fprintf(stderr,"shader failed %lx\n",hr);if(blob)blob->Release();result=4;break;}
   output+=stage?"static constexpr unsigned char worldSparksPS[] = {\n":"static constexpr unsigned char worldSparksVS[] = {\n";
   auto bytes=(const unsigned char*)blob->GetBufferPointer();
   for(size_t i=0;i<blob->GetBufferSize();++i){if(!(i%16))output+="    ";char b[8];snprintf(b,sizeof(b),"0x%02x,",bytes[i]);output+=b;if(i%16==15)output+="\n";else if(i+1<blob->GetBufferSize())output+=" ";}
   output+="\n};\n";printf("%s bytecode: %zu bytes\n",stage?"PS":"VS",blob->GetBufferSize());blob->Release();
 }
 FreeLibrary(dll);if(result)return result;
 if(write){std::ofstream f(target,std::ios::binary);f<<output;if(!f)return 5;puts("world-sparks shader cache regenerated");}
 else {std::ifstream f(target,std::ios::binary);std::string old((std::istreambuf_iterator<char>(f)),{});// Git may check out the generated C++ array with CRLF on Windows.
    // Normalize only that text delimiter, never the actual bytecode values.
    for(size_t pos=0;(pos=old.find("\r\n",pos))!=std::string::npos;)old.erase(pos,1);
    if(old!=output){fprintf(stderr,"world-sparks cache stale/missing; regenerate with tools/build_world_sparks_shaders.py\n");return 6;}puts("actual world-sparks VS/PS bytecode matches canonical HLSL PASS");}
 return 0;
}
