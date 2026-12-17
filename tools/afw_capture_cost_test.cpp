// Headless replay benchmark: archived source pixels, production D3D12 warp. No game/XR launch.
#define wWinMain unusedHostEntry
#include "../mod/src/host.cpp"
#undef wWinMain
#include "afw_capture_tail.h"
#include "afw_seed_archive.h"
#include <algorithm>
#include <string>
#include <vector>
static void ck(HRESULT h){if(FAILED(h)){printf("HRESULT %08lx\n",h);exit(2);}}

static void printTimingDistribution(const char *stage, int alternate, std::vector<double> &samples) {
    std::sort(samples.begin(), samples.end());
    auto percentile = [&](size_t percent) { return samples[(percent * samples.size() + 99) / 100 - 1]; };
    printf("GPU timing stage=%s alternate=%d n=%zu p50=%.5f p95=%.5f p99=%.5f max=%.5f ms\n",
           stage, alternate, samples.size(), percentile(50), percentile(95), percentile(99), samples.back());
}
struct WarpTiming { double rebuild, resolve; };
static ID3D12Resource *mkTex(u32 W, u32 H, DXGI_FORMAT f, const void *data, u32 bpp) {
    D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = W; d.Height = H; d.DepthOrArraySize = 1; d.MipLevels = 1; d.Format = f; d.SampleDesc.Count = 1;
    ID3D12Resource *t = nullptr; if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&t)))) { printf("tex fail\n"); exit(1); }
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp; UINT rows; UINT64 rb, tot; dev->GetCopyableFootprints(&d, 0, 1, 0, &fp, &rows, &rb, &tot);
    ID3D12Resource *up = afw::buffer(D3D12_HEAP_TYPE_UPLOAD, tot, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_FLAG_NONE); uint8_t *m; up->Map(0, nullptr, (void **)&m);
    for (u32 y = 0; y < H; y++) memcpy(m + (size_t)y * fp.Footprint.RowPitch, (const uint8_t *)data + (size_t)y * W * bpp, (size_t)W * bpp); up->Unmap(0, nullptr);
    auto *c = beginCl(); D3D12_TEXTURE_COPY_LOCATION dl{t, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}, sl{up, D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT, {}}; sl.PlacedFootprint = fp; c->CopyTextureRegion(&dl, 0, 0, 0, &sl, nullptr);
    D3D12_RESOURCE_BARRIER b = barrier(t, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_COMMON); c->ResourceBarrier(1, &b); submitCl(); afw::gpuIdle(); up->Release(); return t; }

static std::vector<uint32_t> readPixels(ID3D12Resource *source) {
    const auto desc=source->GetDesc();
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT layout{};
    UINT rows=0;
    UINT64 rowBytes=0,total=0;
    dev->GetCopyableFootprints(&desc,0,1,0,&layout,&rows,&rowBytes,&total);
    if(rowBytes!=desc.Width*sizeof(uint32_t))exit(11);
    auto *readback=afw::buffer(D3D12_HEAP_TYPE_READBACK,total,D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_FLAG_NONE);
    if(!readback)exit(11);
    D3D12_TEXTURE_COPY_LOCATION dst{readback,D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT,{}};
    dst.PlacedFootprint=layout;
    D3D12_TEXTURE_COPY_LOCATION src{source,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}};
    beginCl()->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
    submitCl();
    if(!afw::gpuIdle())exit(9);
    const D3D12_RANGE range{0,(SIZE_T)total}, empty{0,0};
    const uint8_t *mapped=nullptr;
    ck(readback->Map(0,&range,(void**)&mapped));
    std::vector<uint32_t> pixels(desc.Width*rows);
    for(UINT y=0;y<rows;y++)
        memcpy(pixels.data()+y*desc.Width,mapped+layout.Offset+y*size_t(layout.Footprint.RowPitch),size_t(rowBytes));
    readback->Unmap(0,&empty);
    readback->Release();
    return pixels;
}

int main(int argc,char**argv){
 const bool stalePaired=argc==3 && !strcmp(argv[2],"--stale-center-paired");
 const bool staleCenterAb=stalePaired || (argc==3 && !strcmp(argv[2],"--stale-center-ab"));
 const bool paired=stalePaired || (argc==3 && !strcmp(argv[2],"--shader-paired"));
 const bool shaderAb=(paired && !stalePaired) || (argc==3 && !strcmp(argv[2],"--shader-ab"));
 const bool ab=staleCenterAb || shaderAb;
 if(argc!=2 && !ab)return 2;setvbuf(stdout,nullptr,_IONBF,0);
 puts("loading archived capture");std::vector<unsigned char> bytes;
 if(!strcmp(argv[1],"--synthetic")) {
  constexpr unsigned W=2816,H=2816;afwcap::CapHdr h{};memcpy(h.magic,"GVAFWCAP",8);h.ver=1;h.nImg=2;h.nRef=1;h.texW=W;h.texH=H;h.texFmt=28;
  afwcap::CapImg m[2]{};for(int i=0;i<2;i++){auto&v=m[i];v.ok=1;v.cW=v.zW=v.dW=W;v.cH=v.zH=v.dH=H;v.cFmt=28;v.zFmt=41;v.dNear=.05f;v.pose.q[3]=1;v.pose.p[0]=i?.032f:-.032f;v.fov[0]=v.fov[3]=-.8f;v.fov[1]=v.fov[2]=.8f;v.flags=GV_SLOT_HEROBIT|GV_SLOT_MOVEBIT;}
  afwcap::CapRef r{};r.imgA=0;r.imgB=1;r.imgT=1;r.dstEye=1;r.W=W;r.H=H;
  auto append=[&](const void*p,size_t n){size_t a=bytes.size();bytes.resize(a+n);memcpy(bytes.data()+a,p,n);};append(&h,sizeof h);append(m,sizeof m);append(&r,sizeof r);
  std::vector<unsigned> color(size_t(W)*H,0xff608080),depth(color.size());
  for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){float z=8.f+2.f*sinf(x*.008f)+sinf(y*.01f);if(x%181<2)z=3.f;if(x>W/3&&x<W/2&&y>H*2/3)z=.4f;float d=.05f/z;unsigned bits;memcpy(&bits,&d,4);depth[y*W+x]=(bits&~63u)|(z<.6f?32u:0u);}
  for(int i=0;i<2;i++){append(color.data(),color.size()*4);append(depth.data(),depth.size()*4);}puts("SYNTHETIC stress fixture: NOT recorded gameplay");
 } else
 for(int part=0;;part++){std::string n=argv[1];if(part)n+="."+std::to_string(part);FILE*f=fopen(n.c_str(),"rb");if(!f){if(part==0)printf("capture open failed errno%d\n",errno);break;}fseek(f,0,SEEK_END);long len=ftell(f);rewind(f);size_t at=bytes.size();bytes.resize(at+len);size_t got=0;while(got<size_t(len)){size_t chunk=std::min(size_t(1<<20),size_t(len)-got);size_t nread=fread(bytes.data()+at+got,1,chunk,f);if(!nread)break;got+=nread;}if(got!=size_t(len)){printf("read failed %s bytes%zu/%ld errno%d\n",n.c_str(),got,len,errno);return 3;}fclose(f);}
 if(bytes.size()<sizeof(afwcap::CapHdr))return 3;
 afwcap::CapHdr hdr;memcpy(&hdr,bytes.data(),sizeof hdr);
 if(memcmp(hdr.magic,"GVAFWCAP",8)||hdr.nImg>32||hdr.nRef>100)return 3;
 if(sizeof hdr+size_t(hdr.nImg)*sizeof(afwcap::CapImg)+size_t(hdr.nRef)*sizeof(afwcap::CapRef)>bytes.size())return 3;
 std::vector<afwcap::CapImg> meta(hdr.nImg);std::vector<afwcap::CapRef> refs(hdr.nRef);
 size_t off=sizeof hdr;memcpy(meta.data(),bytes.data()+off,meta.size()*sizeof(meta[0]));off+=meta.size()*sizeof(meta[0]);memcpy(refs.data(),bytes.data()+off,refs.size()*sizeof(refs[0]));off+=refs.size()*sizeof(refs[0]);
 puts("creating D3D12 device");ck(D3D12CreateDevice(nullptr,D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&dev)));
 puts("device ready");D3D12_COMMAND_QUEUE_DESC qd{};qd.Type=D3D12_COMMAND_LIST_TYPE_DIRECT;ck(dev->CreateCommandQueue(&qd,IID_PPV_ARGS(&queue)));
 for(auto&a:alloc)ck(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&a)));
 ck(dev->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,alloc[0],nullptr,IID_PPV_ARGS(&cl)));cl->Close();ck(dev->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&ownFence)));ownEv=CreateEventW(nullptr,FALSE,FALSE,nullptr);ck(dev->CreateFence(100,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&gameFence)));
 static GvShared shared{};S=&shared;S->mode=4;texGen=1;texW=hdr.texW;texH=hdr.texH;texFmt=(DXGI_FORMAT)hdr.texFmt;
 std::vector<afw::Src> src(meta.size());
 for(size_t i=0;i<meta.size();i++){auto&m=meta[i];size_t cb=size_t(m.cW)*m.cH*4,zb=size_t(m.zW)*m.zH*4,mb=size_t(m.mvW)*m.mvH*m.mvBpp;if(off+cb+zb+mb>bytes.size())return 4;
 printf("image %zu valid %u color %ux%u fmt%u depth %ux%u flags%u\n",i,m.ok,m.cW,m.cH,m.cFmt,m.zW,m.zH,m.flags);
 if(m.ok&&i<GV_TEXCOUNT){if(m.cFmt!=28&&m.cFmt!=29&&m.cFmt!=87&&m.cFmt!=91)return 5;tex[i]=mkTex(m.cW,m.cH,(DXGI_FORMAT)m.cFmt,bytes.data()+off,4);dtex[i]=mkTex(m.zW,m.zH,DXGI_FORMAT_R32_FLOAT,bytes.data()+off+cb,4);auto&s=src[i];s.tex=(int)i;s.colour=tex[i];s.depth=dtex[i];memcpy(&s.cam.pose,&m.pose,sizeof m.pose);memcpy(s.cam.fov,m.fov,16);s.cam.nearM=m.dNear;s.cam.dW=m.zW;s.cam.dH=m.zH;s.cam.heroBit=(m.flags&GV_SLOT_HEROBIT)!=0;s.cam.moveBit=(m.flags&GV_SLOT_MOVEBIT)!=0;}
 // Allocation can be larger than the valid published depth viewport.
 if(!m.dW || !m.dH || m.dW>m.zW || m.dH>m.zH)return 4;
 src[i].cam.dW=m.dW;src[i].cam.dH=m.dH;
 src[i].coverBit=(m.flags&GV_SLOT_COVERBIT)!=0;
 off+=cb+zb+mb;}
 const auto tail=afwcap::readTail(bytes,off,refs);
 const auto& recorded=tail.records;
 g_afwResolve=3;g_afwNativeHands=0;g_afwR3Grid=3;g_afwR3Early=.5f;g_afwRebaseH=1;afw::r3::rebase=1;
 if(!afw::init(DXGI_FORMAT_R8G8B8A8_UNORM))return 6;afw::views(texGen,tex,dtex,texFmt,nullptr);

 auto *currentResolve=afw::psoR3, *currentSeeds=afw::psoS3;
 bool comparisonIndexed=true;
 afw::r3::SeedRows archivedRows;
 D3D12_INDEX_BUFFER_VIEW currentRows{};
 if(const char*path=getenv("AFW_BENCH_SHADER")) {
  FILE*f=fopen(path,"rb");if(!f)return 8;fseek(f,0,SEEK_END);long len=ftell(f);rewind(f);std::string code(len,'\0');fread(&code[0],1,len,f);fclose(f);
  HMODULE dc=LoadLibraryW(L"d3dcompiler_47.dll");auto compile=(afw::FnCompileA)(void*)GetProcAddress(dc,"D3DCompile");
  comparisonIndexed=code.find("SV_CullDistance")!=std::string::npos;
  afw::r3::seedRows.indexedShader=comparisonIndexed;
  if(afw_seed_archive::threePerColumn(code.c_str())) {
    if(!afw::r3::seedRows.init() || !archivedRows.init())return 8;
    D3D12_RANGE noRead{};void* data=nullptr;
    ck(archivedRows.resource->Map(0,&noRead,&data));
    afw_seed_archive::fillThree(static_cast<uint16_t*>(data));
    archivedRows.resource->Unmap(0,nullptr);
    currentRows=afw::r3::seedRows.view;
    afw::r3::seedRows.view=archivedRows.view;
  }
  // The host emits one instance per row. Let archived comparison shaders
  // reconstruct their original flat vertex index, never repeat just row 0.
  if(code.find("SV_InstanceID")==std::string::npos){
   const std::string signature="SV3 seedvs(uint vid : SV_VertexID) {";
   const auto offset=code.find(signature);
   if(offset==std::string::npos){puts("Unrecognized comparison seed vertex signature");return 8;}
   code.replace(offset,signature.size(),
     "SV3 seedvs(uint vid : SV_VertexID, uint row : SV_InstanceID) {"
     " vid += 6u * row * (uint)((r3dsz(r3src()).x + r3g() - 1) / r3g());");
   puts("Adapting archived seed vertex indices to instanced rows");
  }
  ID3DBlob*blob[4]{};const char*entry[]={"vs","ps3","seedvs","seedps"};
  for(int i=0;i<4;i++){ID3DBlob*error=nullptr;auto hr=compile(code.data(),code.size(),"comparison",nullptr,nullptr,entry[i],i==0||i==2?"vs_5_0":"ps_5_0",1u<<15,0,&blob[i],&error);if(FAILED(hr)&&error)printf("%s",(char*)error->GetBufferPointer());ck(hr);}
  D3D12_GRAPHICS_PIPELINE_STATE_DESC p{};p.pRootSignature=afw::rs;p.VS={blob[0]->GetBufferPointer(),blob[0]->GetBufferSize()};p.PS={blob[1]->GetBufferPointer(),blob[1]->GetBufferSize()};p.BlendState.RenderTarget[0].RenderTargetWriteMask=p.BlendState.RenderTarget[1].RenderTargetWriteMask=15;p.SampleMask=~0u;p.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;p.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;p.RasterizerState.DepthClipEnable=TRUE;p.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;p.NumRenderTargets=2;p.RTVFormats[0]=DXGI_FORMAT_R8G8B8A8_UNORM;p.RTVFormats[1]=DXGI_FORMAT_R32_FLOAT;p.SampleDesc.Count=1;
  if(!shaderAb)afw::psoR3->Release();ck(dev->CreateGraphicsPipelineState(&p,IID_PPV_ARGS(&afw::psoR3)));
  p.VS={blob[2]->GetBufferPointer(),blob[2]->GetBufferSize()};p.PS={blob[3]->GetBufferPointer(),blob[3]->GetBufferSize()};p.NumRenderTargets=1;p.RTVFormats[0]=DXGI_FORMAT_R32G32B32A32_FLOAT;p.RTVFormats[1]=DXGI_FORMAT_UNKNOWN;p.BlendState.RenderTarget[1].RenderTargetWriteMask=0;p.DSVFormat=DXGI_FORMAT_D32_FLOAT;p.DepthStencilState.DepthEnable=TRUE;p.DepthStencilState.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ALL;p.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_LESS;if(!shaderAb)afw::psoS3->Release();ck(dev->CreateGraphicsPipelineState(&p,IID_PPV_ARGS(&afw::psoS3)));for(auto*b:blob)b->Release();printf("comparison shader %s\n",path);
 } else if(shaderAb)return 8;
 auto *comparisonResolve=afw::psoR3, *comparisonSeeds=afw::psoS3;
 unsigned tested=0;
 for(size_t ri=0;ri<refs.size()&&tested<2;ri++){auto&r=refs[ri];if(ab && strcmp(argv[1],"--synthetic") && r.reserved[0]!=3)continue;if(r.imgA<0||r.imgB<0||r.imgT<0)continue;auto a=src.at(r.imgA),b=src.at(r.imgB);if(a.tex<0||b.tex<0)continue;auto&target=meta.at(r.imgT);GvPose dst;memcpy(&dst,&target.pose,sizeof dst);
 D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_DEFAULT;D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;d.Width=r.W;d.Height=r.H;d.DepthOrArraySize=1;d.MipLevels=1;d.Format=DXGI_FORMAT_R8G8B8A8_UNORM;d.SampleDesc.Count=1;d.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;ID3D12Resource*out=nullptr;ck(dev->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&d,D3D12_RESOURCE_STATE_RENDER_TARGET,nullptr,IID_PPV_ARGS(&out)));
 printf("capture metadata host%u ref%zu %ux%u A%d B%d target%d: source cameras, current policy, no game concurrency\n",hdr.hostVer,ri,r.W,r.H,r.imgA,r.imgB,r.imgT);
 if(r.reserved[3]==0x50335231u)g_r3Policy.disabled=r.reserved[4];
 if(r.reserved[0]==3){
   // Color stays on its camera grid. Depth, movement and coverage follow
   // their own raster offsets from this exact reference.
   a.rasterUV[0]=r.k[11];a.rasterUV[1]=r.k[15];
   b.rasterUV[0]=r.k[31];b.rasterUV[1]=r.k[35];
   g_afwTSkipMoving=(r.reserved[2]&1u)!=0;
   g_afwTrans=r.k[75]>0;
 }
 unsigned ownership=r.reserved[5]==afwcap::ownershipTag ? r.reserved[6]&15u:0u;
 if(const auto* value=getenv("AFW_BENCH_OWNERSHIP"))ownership=strtoul(value,nullptr,0)&15u;
 afw_surface::Pair material{};
 if((ownership&8u) && (!(r.reserved[2]&1u) ||
     !afwcap::restoreMaterial(tail,ri,r,getenv("AFW_BENCH_AGE_MS"),material)))ownership&=~8u;
 g_r3Policy.ownership=ownership;
 if(const char *footprint=getenv("AFW_BENCH_WORLD_FOOTPRINT"))
   g_r3Policy.set("afw_r3_world_color_footprint",atoi(footprint)!=0);
 printf("resolve disabled policy %u\n",g_r3Policy.disabled);
 afw::grips={};
 if(!recorded.empty()&&r.reserved[0]==3){
   const auto &ref=recorded[ri];
   if(ref.reason!=UINT32_MAX)memcpy(&b.cam.pose,&ref.bUsed,sizeof ref.bUsed);
   afw::grips.material=material;
   afw::grips.mask=ref.gripMask&3u;
   afw::grips.still=ref.reserved[3]!=0;
   afw::grips.quiet=afw_quiet::single(ownership&3u);
   memcpy(afw::grips.q,ref.gq,sizeof ref.gq);
   memcpy(afw::grips.a,ref.ga,sizeof ref.ga);
   memcpy(afw::grips.b,ref.gb,sizeof ref.gb);
   const float *freshGrip=ref.ga[1], *heldGrip=ref.gb[1];
   const float dx=freshGrip[0]-heldGrip[0],dy=freshGrip[1]-heldGrip[1],dz=freshGrip[2]-heldGrip[2];
   printf("recorded grips mask=%u still=%u right_delta=%.3f mm\n",
          afw::grips.mask,(unsigned)afw::grips.still,1000.0f*sqrtf(dx*dx+dy*dy+dz*dz));
 }
 if(const char* mode=getenv("AFW_BENCH_GRIPS")){
   // Synthetic poses replace the captured rig, including rotation and material.
   afw::grips={};afw::grips.mask=3;afw::grips.still=!strcmp(mode,"still");for(int h=0;h<2;h++){afw::grips.q[h][3]=1;afw::grips.a[h][0]=afw::grips.b[h][0]=h?.25f:-.1f;afw::grips.a[h][1]=afw::grips.b[h][1]=-.25f;afw::grips.a[h][2]=afw::grips.b[h][2]=-.4f;if(!afw::grips.still)afw::grips.b[h][0]+=.01f;}printf("grips %s active\n",mode);}
 const int trials=ab?12:1;
 std::vector<double> rebuildSamples[2], resolveSamples[2];
 std::vector<uint32_t> referenceColor,referenceDepth;
 auto selectVariant = [&](bool alternate) {
   if(shaderAb){
     afw::psoR3=alternate?comparisonResolve:currentResolve;
     afw::psoS3=alternate?comparisonSeeds:currentSeeds;
     afw::r3::seedRows.indexedShader=!alternate || comparisonIndexed;
     if(archivedRows.resource)afw::r3::seedRows.view=alternate?archivedRows.view:currentRows;
   }
   g_r3Policy.set("afw_r3_stale_center_early",staleCenterAb && alternate);
 };
 int drawIndex = 0;
 auto runWarp = [&](WarpTiming *timing) {
     a.fence=1000+drawIndex;b.fence=900+drawIndex;
     ++drawIndex;
     auto*c=beginCl();
     if(!afw::warp(c,0,r.dstEye,a,b,dst,target.fov,out,r.W,r.H,.03f,0))return 7;
     submitCl();
     if(!afw::gpuIdle()){puts("GPU wait incomplete; refusing timing");return 9;}
     const u64 ticksBefore = afw::gpuTicks, countBefore = afw::gpuN;
     const u64 resolveBefore = afw::phT[0][5], phaseCountBefore = afw::phN[0];
     afw::collect(0,0);
     if (timing) {
       if (!afw::tsFreq || afw::gpuN != countBefore + 1 || afw::phN[0] != phaseCountBefore + 1) {
         puts("Incomplete GPU timestamp sample; refusing timing");
         return 13;
       }
       const double msPerTick = 1000.0 / double(afw::tsFreq);
       *timing = {(afw::gpuTicks - ticksBefore) * msPerTick,
                  (afw::phT[0][5] - resolveBefore) * msPerTick};
     }
     return 0;
 };
 auto checkParity = [&](bool alternate) {
     auto color=readPixels(afw::outT[r.dstEye]),depth=readPixels(afw::outD[r.dstEye]);
     if(!alternate){
       referenceColor=std::move(color);
       referenceDepth=std::move(depth);
       return true;
     }
     const bool sameColor=color==referenceColor, sameDepth=depth==referenceDepth;
     printf("capture parity: color=%s depth=%s\n",sameColor?"identical":"different",sameDepth?"identical":"different");
     return sameColor && sameDepth;
 };
 if (paired) {
   for (int alternate = 0; alternate < 2; alternate++) {
     selectVariant(alternate);
     if (const int rc = runWarp(nullptr)) return rc;
     if (!checkParity(alternate)) return 12;
   }
   constexpr int warmupPairs = 12, measuredPairs = 144;
   std::vector<double> rebuildDelta[2], resolveDelta[2];
   for (int pair = 0; pair < warmupPairs + measuredPairs; pair++) {
     // Adjacent pairs alternate A/B and B/A, reversing which order starts
     // each group. Identical counts isolate first-vs-second timing bias.
     const bool alternateFirst = pair % 4 == 1 || pair % 4 == 2;
     const bool measure = pair >= warmupPairs;
     WarpTiming timing[2]{};
     for (bool alternate : {alternateFirst, !alternateFirst}) {
       selectVariant(alternate);
       if (const int rc = runWarp(measure ? &timing[alternate] : nullptr)) return rc;
       if (measure) {
         rebuildSamples[alternate].push_back(timing[alternate].rebuild);
         resolveSamples[alternate].push_back(timing[alternate].resolve);
       }
     }
     if (measure) {
       rebuildDelta[alternateFirst].push_back(timing[1].rebuild - timing[0].rebuild);
       resolveDelta[alternateFirst].push_back(timing[1].resolve - timing[0].resolve);
     }
   }
   puts("Paired deltas are alternate minus current, grouped by which shader ran first");
   for (int alternateFirst = 0; alternateFirst < 2; alternateFirst++) {
     printTimingDistribution("paired_rebuild_delta", alternateFirst, rebuildDelta[alternateFirst]);
     printTimingDistribution("paired_resolve_delta", alternateFirst, resolveDelta[alternateFirst]);
   }
 } else for(int trial=0;trial<trials;trial++){
   const bool alternate=trial%4==1 || trial%4==2;
   selectVariant(alternate);
   for(int run=0;run<30;run++){
     WarpTiming timing{};
     if (const int rc = runWarp(run >= 6 ? &timing : nullptr)) return rc;
     if(run==5){afw::gpuTicks=afw::gpuN=0;double discard[7];afw::phaseMs(0,discard);}
     if (run >= 6) {
       rebuildSamples[alternate].push_back(timing.rebuild);
       resolveSamples[alternate].push_back(timing.resolve);
     }
   }
   u64 t=0,n=0;double phases[7];
   printf("GPU rebuild %.4fms n%llu trial=%d stale_center=%d comparison_shader=%d",afw::gpuMsAvg(t,n),(unsigned long long)afw::gpuN,trial,staleCenterAb && alternate,shaderAb && alternate);
   afw::phaseMs(0,phases);for(int i=0;i<7;i++)printf(" phase%d=%.4f",i,phases[i]);puts("");
   if(ab && trial<2 && !checkParity(alternate)) return 12;
 }
 for (int alternate = 0; alternate < (ab ? 2 : 1); alternate++) {
   printTimingDistribution("rebuild", alternate, rebuildSamples[alternate]);
   printTimingDistribution("resolve", alternate, resolveSamples[alternate]);
 }
 ++tested;
 out->Release();}
 return tested ? 0 : 10;
}
