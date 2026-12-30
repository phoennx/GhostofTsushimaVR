// The checked-in producer, evaluator and HLSL run against real D3D12 resources.
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <cstdint>
using u8=uint8_t;using u32=uint32_t;using u64=uint64_t;
using Microsoft::WRL::ComPtr;
static std::atomic<int> g_mvFix{1},g_mvAer{1},g_mvRigid{0},g_mvSum{1},g_mvMoveBit{0},g_afw{0},g_zPhase{-1};
static std::atomic<u32> g_renderEpoch{7};static std::atomic<u64> c_engineCuts{2};
static u32 frame=40;static u32 frameCtr(){return frame;}
static const u8* activeCamera=nullptr;static u64 camA(){return (u64)activeCamera;}
static float g_mvRangeM=10,g_mvMinPx=0;
static bool readable(const void *p,size_t){return p!=nullptr;}
static void logf(const char*fmt,...){va_list a;va_start(a,fmt);vprintf(fmt,a);va_end(a);puts("");}
namespace taa{static void bury(ID3D12Resource *r){r->Release();}}
#include <rigidmv.h>
namespace mvfix {static void warmFor(int);}
static unsigned raster[2]={64,64};
#define GV_RVA(x) 0
static u8 *g_base=(u8*)raster;
#include <mvfix.h>
static void hr(HRESULT r,const char *s){if(FAILED(r)){fprintf(stderr,"%s %08x\n",s,(unsigned)r);exit(2);}}
static void need(bool x,const char *s){if(!x){fprintf(stderr,"FAIL %s\n",s);exit(2);}}
constexpr unsigned N=64;
static ComPtr<ID3D12Device> dv;static ComPtr<ID3D12CommandQueue> queue;static ComPtr<ID3D12Fence> fence;
static ComPtr<ID3D12CommandAllocator> allocator;static ComPtr<ID3D12GraphicsCommandList> gl;
static u64 ticket=0;
static void submit(){
    hr(gl->Close(),"close");ID3D12CommandList* l[]={gl.Get()};queue->ExecuteCommandLists(1,l);
    hr(queue->Signal(fence.Get(),++ticket),"submit");HANDLE ev=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    hr(fence->SetEventOnCompletion(ticket,ev),"arm");need(WaitForSingleObject(ev,10000)==WAIT_OBJECT_0,"bounded fence");CloseHandle(ev);
    hr(dv->GetDeviceRemovedReason(),"device");hr(allocator->Reset(),"reset allocator");hr(gl->Reset(allocator.Get(),nullptr),"reset list");
}
static void init(bool hardware){
    ComPtr<IDXGIFactory4> factory;ComPtr<IDXGIAdapter1> adapter;hr(CreateDXGIFactory1(IID_PPV_ARGS(&factory)),"factory");
    if(!hardware)hr(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter)),"WARP");
    hr(D3D12CreateDevice(adapter.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&dv)),"D3D12");
    D3D12_COMMAND_QUEUE_DESC q{};hr(dv->CreateCommandQueue(&q,IID_PPV_ARGS(&queue)),"queue");
    hr(dv->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)),"fence");
    hr(dv->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&allocator)),"allocator");
    hr(dv->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator.Get(),nullptr,IID_PPV_ARGS(&gl)),"list");
}
static ComPtr<ID3D12Resource> resource(D3D12_RESOURCE_DESC desc,D3D12_HEAP_TYPE type,D3D12_RESOURCE_STATES st){
    D3D12_HEAP_PROPERTIES h{};h.Type=type;ComPtr<ID3D12Resource> p;
    hr(dv->CreateCommittedResource(&h,D3D12_HEAP_FLAG_NONE,&desc,st,nullptr,IID_PPV_ARGS(&p)),"resource");return p;
}
static ComPtr<ID3D12Resource> buffer(UINT64 size,D3D12_HEAP_TYPE type,D3D12_RESOURCE_STATES st){
    D3D12_RESOURCE_DESC desc{};desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;desc.Width=size;desc.Height=1;desc.MipLevels=desc.DepthOrArraySize=1;
    desc.SampleDesc.Count=1;desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;return resource(desc,type,st);
}
static void fillLayout(ID3D12Resource *p,D3D12_PLACED_SUBRESOURCE_FOOTPRINT &layout,UINT64 &size){
    auto desc=p->GetDesc();dv->GetCopyableFootprints(&desc,0,1,0,&layout,nullptr,nullptr,&size);
}
static bool mixed=false;
static ComPtr<ID3D12Resource> texture(DXGI_FORMAT format,u32 value,bool scratch=false,const u32 *data=nullptr){
    const u32 farValue=format==DXGI_FORMAT_R32_FLOAT?0x3ba3d70au:0u; // 20 m, stationary background
    D3D12_RESOURCE_DESC td{};td.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;td.Width=td.Height=N;td.MipLevels=td.DepthOrArraySize=1;td.SampleDesc.Count=1;td.Format=format;
    if(scratch)td.Flags=(D3D12_RESOURCE_FLAGS)(D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS|D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
    auto p=resource(td,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_COPY_DEST);D3D12_PLACED_SUBRESOURCE_FOOTPRINT lay{};UINT64 size;fillLayout(p.Get(),lay,size);
    auto up=buffer(size,D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ);u8 *m=nullptr;D3D12_RANGE zero{};hr(up->Map(0,&zero,(void**)&m),"upload");
    for(unsigned y=0;y<N;++y)for(unsigned x=0;x<N;++x)std::memcpy(m+y*lay.Footprint.RowPitch+x*4,data?data+x+N*y:mixed&&y<N/2?&farValue:&value,4);
    up->Unmap(0,nullptr);D3D12_TEXTURE_COPY_LOCATION src{},dst{};src.pResource=up.Get();src.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;src.PlacedFootprint=lay;dst.pResource=p.Get();
    gl->CopyTextureRegion(&dst,0,0,0,&src,nullptr);mvfix::barrier(gl.Get(),p.Get(),D3D12_RESOURCE_STATE_COPY_DEST,scratch?D3D12_RESOURCE_STATE_COMMON:D3D12_RESOURCE_STATE_COPY_SOURCE);submit();return p;
}
// AFW test fixture. A 4px per tick object advances eight pixels across
// both renders. Points without a past correspondence retain native motion.
static bool historyCase=false,sumExpected=false,badScale=false;
static u32 historyValue=0x2c00,protectedRows=0,protectedLeading=0,protectedTrailing=0;
static u32 historyMin=8,historyResult=0x3000;
static int getScale(void*,const char *key,float* v) {
    if(strcmp(key,"MV.Scale.X") && strcmp(key,"MV.Scale.Y"))return 0;
    *v=badScale?-1.f:-float(N);return 1;
}
static u32 read(ID3D12Resource *p,bool swapped,unsigned rows=0,u32 outside=0){
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT lay{};UINT64 size;fillLayout(p,lay,size);auto rb=buffer(size,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST);
    D3D12_TEXTURE_COPY_LOCATION dst{},src{};dst.pResource=rb.Get();dst.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;dst.PlacedFootprint=lay;src.pResource=p;
    if(swapped)mvfix::barrier(gl.Get(),p,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COPY_SOURCE);
    gl->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
    if(swapped)mvfix::barrier(gl.Get(),p,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);submit();
    u8*m=nullptr;D3D12_RANGE range{0,(size_t)size};hr(rb->Map(0,&range,(void**)&m),"read GPU");u32 expected;memcpy(&expected,m+(mixed?N/2:rows)*lay.Footprint.RowPitch,4);
    for(unsigned y=0;y<N;++y)for(unsigned x=0;x<N;++x){u32 actual;memcpy(&actual,m+y*lay.Footprint.RowPitch+x*4,4);
        if(historyCase) {
            const u32 correct=y<N/2?0u:swapped && sumExpected && x>=historyMin && y>=N/2+protectedLeading && y<N-protectedRows-protectedTrailing?historyResult:historyValue;
            // RG16F typed stores can truncate a fractional result by
            // one ULP. Require exact bits for all native and integral cases.
            const bool fractional=correct==0x207fu || correct==0x2428u ||
                correct==0x24bcu || correct==0x255eu;
            need(actual==correct || (fractional && actual+1u==correct),
                 "AFW preserves rejected motion, corrects consistent history");
        } else need(actual==(mixed&&y<N/2?0u:((y<rows||y>=N-rows)?outside:expected)),"all 4096 vectors match their row");
    }
    D3D12_RANGE zero{};rb->Unmap(0,&zero);return expected;
}
struct Par{void**vt;ID3D12Resource *mv;};
static void *vt[16]{};
static void setMv(void *p,const char *name,ID3D12Resource *mv){need(!strcmp(name,"MotionVectors"),"parameter name");((Par*)p)->mv=mv;}
static int getMv(void *p,const char *name,ID3D12Resource **mv){if(strcmp(name,"MotionVectors"))return 0;*mv=((Par*)p)->mv;return 1;}
static std::array<u8,0x800> cam{};static float kOwn[12]{},kLR[12]{};
static ComPtr<ID3D12Resource> left,right,foreign,dz;
static void capture(int eye,ID3D12Resource *mv,bool sub=false){
    cam[0x6b7]=sub;
    mvfix::atVel(gl.Get(),mv,dz.Get(),cam.data(),.1F,[](void*){},nullptr,eye,(int)frame,kOwn,kLR,frame,nullptr);
    cam[0x6b7]=0;
}
static void pair(u32 leftFrame){
    g_afw=0;frame=leftFrame;capture(0,left.Get());++frame;capture(1,right.Get());
    mvfix::gate.state=1;mvfix::warm=0;mvfix::lastBefore=GetTickCount64();
}

static void eval(const char *label,int e,ID3D12Resource *in,bool aer,bool apply,bool shouldSwap,u32 expected){
    Par p{vt,in};auto original=mvfix::before(gl.Get(),&p,e,apply,aer);
    const bool replaced=original!=nullptr;need(!replaced||original==in,"returned native resource");const u32 pixel=read(p.mv,replaced);
    printf("%s swap=%d first-half-vector=0x%04x pixels=%u\n",label,replaced,pixel,N*N);fflush(stdout);
    need(shouldSwap==replaced && pixel==expected,label);
    mvfix::after(&p,original);need(p.mv==in,"restore original parameter");
}

// Run a real D3D12 evaluation at the production sl.common boundary. Only
// the game, NVIDIA's NGX parameter object and the DLSS consumer are stubs.
#include "../deps/minhook/include/MinHook.h"
#include "../mod/src/cheeky_center.h"
using FnNgxEval=u32(*)(void*,void*,void*,void*);
static constexpr u8 kVpGuid[16]={1};
static struct {int xr=4,census=0;} g_cfg;
static struct {int phase=0;u32 frame=9,epoch=2;bool valid=false,flat=false,afwRender=false;} g_cur;
static bool g_playFlat=false,g_cheekyNative=false,g_zSF=false,history=true;
static std::atomic<int> mode{1},g_camEye{0};
static std::atomic<bool> g_flatRender{false},optsSecond{true},slCenterK{true};
static std::atomic<int> slPreset{11};
static int g_dlssPreset=11,dlssMajor=310,dlssMinor=9;
static std::atomic<u32> t_tick{0},slEpoch{5};
static std::atomic<u64> slOptionsKey{(u64(3)<<32)|(u64(N)<<16)|N};
static bool streamlineHistory(){return history;}
static int projections=0;
static unsigned guidedGrid=0;
namespace render_addons {
static std::atomic<bool> ready{true};
static struct {bool foveated=true,autoCenterMotion=true;} cfg;
static bool beginHostAfw=true,endHostAfw=true;
struct AfwEvaluationScope {
    AfwEvaluationScope(void*,void*,void*,int,u32,u32,u32,u32,bool,int,cheeky_center::View,unsigned grid=0){++projections;guidedGrid=grid;}
};
}
static bool chain=true;
static bool mvApplyOk(){return g_afw.load() && chain;}
namespace dep {
static std::atomic<u32> captureRenderFrame{},seq{};
static u32 sw=N,sh=N;
static ID3D12Resource*scratch=nullptr;
static std::atomic<ID3D12Resource*> zRes{};
}
static std::atomic<int> g_afwTrans{0};
static std::atomic<float> g_transAbs{.25f};
static const wchar_t *g_dir=L".";
static const UINT64 RVA_RES_TRANSITION=0, RVA_CTX_FLUSHBARRIERS=0;
#include <vector>
namespace taa {
static ID3D12Resource* nativeRec(u8*){return nullptr;}
static u8 *resOf(u8*){return nullptr;}
static ID3D12GraphicsCommandList *listOf(u8*){return nullptr;}
}
#undef GV_RVA
#include <trans.h>
#include <cheeky_sl_projection.h>
static int offset=0,resetFlag=0;
static bool wrongDepth=false,allowWrite=true;
static void *opaqueTable[16]{};
static unsigned opaqueGet(void *p,const char *key,void **v) {
    if(!strcmp(key,"MotionVectors"))*v=static_cast<Par*>(p)->mv;
    else if(!strcmp(key,"Depth"))*v=wrongDepth?foreign.Get():dz.Get();
    else if(!strcmp(key,"Color"))*v=foreign.Get();
    else if(!strcmp(key,"Output"))*v=foreign.Get();
    else return 0;
    return 1;
}
static void opaqueSet(void *p,const char *name,void *mv) {
    if(allowWrite)setMv(p,name,static_cast<ID3D12Resource*>(mv));
}
static int getNumber(void*,const char *name,unsigned *v) {
    if(!strcmp(name,"Reset"))*v=resetFlag;
    else if(strstr(name,"Dimensions."))*v=N;
    else if(strstr(name,".Base."))*v=offset;
    else return 0;
    return 1;
}
static u32 expectedInside,expectedOutside,skipRows,consumed,expectedStatus=1;
static ID3D12Resource *expectedSource;
static u32 consumer(void*,void*,void *p,void*) {
    auto *actual=static_cast<Par*>(p)->mv;
    const bool swapped=actual!=expectedSource;
    need(swapped==(expectedInside!=expectedOutside),"actual motion binding");
    if (swapped) {
        need(read(actual,true,skipRows,expectedOutside)==(historyCase?historyValue:expectedInside),"correct donor");
    } else need(read(actual,false)==expectedOutside,"native motion preserved");
    ++consumed;
    return expectedStatus;
}
static void evaluateOne(int e,bool swap,unsigned rows=0,bool repeat=false) {
    using namespace sl_fovea;
    g_camEye=e;
    installed=true; original=consumer;
    Header viewport{};memcpy(viewport.type,kVpGuid,16);viewport.version=1;
    Resource data{};memcpy(data.header.type,resourceType,16);data.header.version=1;data.native=foreign.Get();
    Tag tag{};memcpy(tag.header.type,tagType,16);tag.header.version=1;tag.kind=4;
    tag.width=N;tag.height=N;tag.resource=&data;
    const void *inputs[]={&viewport,&tag};
    expectedSource=e?right.Get():left.Get();
    Par p{opaqueTable,expectedSource};
    expectedOutside=e?0x3400:0x2c00;
    expectedInside=swap?0x2c00:expectedOutside;skipRows=rows;
    if(historyCase){expectedOutside=historyValue;expectedInside=swap?0x3000u:historyValue;}
    Evaluation outer(e,slEpoch,&tag,gl.Get(),inputs,2);
    auto n=consumed;
    auto test=[&] {
        need(evaluate(gl.Get(),&viewport,&p,nullptr)==expectedStatus,"original result forwarded");
        need(consumed==++n && p.mv==expectedSource,"original restored on exit");
    };
    test();
    if(repeat){expectedInside=expectedOutside;test();}
    need(read(expectedSource,false)==expectedOutside,"engine-owned texture unchanged");
}
static void slCases() {
    opaqueTable[0]=(void*)&opaqueSet;opaqueTable[8]=(void*)&opaqueGet;opaqueTable[12]=(void*)&getNumber;
    frame=200;g_afw=0;
    auto half=[&](int e,bool bars=true) {
        ++frame;
        const float rect[]={-1,-.75F,1,.75F};
        memcpy(cam.data()+0x6a4,rect,sizeof rect);
        capture(e,e?right.Get():left.Get(),bars);
        mvfix::lastBefore=GetTickCount64();
    };
    auto start=[&](bool bar=true) {half(0,bar);evaluateOne(0,false);half(1,bar);};
    start(false);evaluateOne(1,true,0,true);
    start();evaluateOne(1,true,9,true);
    need(projections==0,"Cheeky disabled");
    g_cheekyNative=true;start();evaluateOne(1,true,9);
    need(projections==2 && !guidedGrid,"Cheeky still receives both native projections");g_cheekyNative=false;
    start();offset=2;evaluateOne(1,false);offset=0;
    start();wrongDepth=true;evaluateOne(1,false);wrongDepth=false;
    start();resetFlag=1;evaluateOne(1,false);resetFlag=0;
    start();++slEpoch;evaluateOne(1,false);
    start();++c_engineCuts;evaluateOne(1,false);
    start();g_flatRender=true;evaluateOne(1,false);g_flatRender=false;
    start();g_zPhase=1;evaluateOne(1,false);g_zPhase=-1;
    start();g_afw=1;evaluateOne(1,false);g_afw=0;
    start();allowWrite=false;evaluateOne(1,false);allowWrite=true;
    start();history=false;evaluateOne(1,false);history=true;
    start();mvfix::warmFor(3);evaluateOne(1,false);mvfix::warm=0;
    start();g_mvAer=2;evaluateOne(1,false);g_mvAer=1;
    half(0);half(1);evaluateOne(1,false);
    half(0);evaluateOne(0,false);half(1,false);evaluateOne(1,false);
    start();expectedStatus=0xbad;evaluateOne(1,true,9);expectedStatus=1;
    start();evaluateOne(1,true,9);
    need(sl_fovea::motionSwaps[0]==0 && sl_fovea::motionSwaps[1]==5,"only true SL right corrections counted");
    puts("PASS Streamline motion, full and letterboxed scenes, single invocation, failures, restoration, alternate routes");
}

static void coldStart() {
    // Do not pre-approve the camera basis here. The actual production
    // compute shader must collect enough matching far pixels to qualify.
    mixed=true;
    left=texture(DXGI_FORMAT_R16G16_FLOAT,0x2c00);right=texture(DXGI_FORMAT_R16G16_FLOAT,0x3400);
    dz=texture(DXGI_FORMAT_R32_FLOAT,0x3f000000);
    mvfix::gate={};mvfix::warm=90;
    const auto before=sl_fovea::motionSwaps[1].load();
    int pairs=0;
    auto next=[&](bool bars, bool swap) {
        const float rect[]={-1,-.75F,1,.75F};memcpy(cam.data()+0x6a4,rect,sizeof rect);
        ++frame;capture(0,left.Get(),bars);evaluateOne(0,false);
        ++frame;capture(1,right.Get(),bars);evaluateOne(1,swap,bars?9:0);++pairs;
    };
    // A 64 x 64 image has eight background samples per right evaluation.
    while (mvfix::gate.state==0 && pairs<570) next(false,false);
    need(mvfix::gate.state==1 && !mvfix::warm.load() && pairs>=120,"unforced gate activates");
    need(sl_fovea::motionSwaps[1].load()==before,"zero substitutions until confidence passes");
    next(false,true); next(true,true);
    need(sl_fovea::motionSwaps[1].load()==before+2 && !sl_fovea::motionSwaps[0].load(),"cold to active right, including bars");
    printf("PASS cold start, %d pairs, %llu/%llu background samples, mixed depth and moving pixels\n",
           pairs,(unsigned long long)mvfix::gate.nOk,(unsigned long long)mvfix::gate.nFar);
}

static ComPtr<ID3D12Resource> marked;
static void checkBits(const char* label,bool write,const u32* expectedBits=nullptr,u32 cover=11u) {
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT lay{};UINT64 size;fillLayout(marked.Get(),lay,size);
    auto rb=buffer(size,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST);
    D3D12_TEXTURE_COPY_LOCATION dst{},src{};dst.pResource=rb.Get();dst.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;dst.PlacedFootprint=lay;src.pResource=marked.Get();
    mvfix::barrier(gl.Get(),marked.Get(),D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_COPY_SOURCE);
    gl->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
    mvfix::barrier(gl.Get(),marked.Get(),D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_COMMON);submit();
    u8*m=nullptr;D3D12_RANGE range{0,(size_t)size};hr(rb->Map(0,&range,(void**)&m),"read marker");
    for(unsigned y=0;y<N;++y)for(unsigned x=0;x<N;++x) {
        u32 actual;memcpy(&actual,m+y*lay.Footprint.RowPitch+x*4,4);
        // Active history owns the fine-motion bit as well. This fixture has no eligible fine-depth samples.
        u32 expected=(historyCase && write ? 0x3f000000u : 0x3f000020u)|cover|(expectedBits?expectedBits[x+N*y]:(write&&y>=N/2?16u:0u));
        if(actual!=expected){printf("marker %s pixel (%u,%u) actual %08x expected %08x\n",label,x,y,actual,expected);need(false,"marker correct");}
    }
    D3D12_RANGE zero{};rb->Unmap(0,&zero);
}
// A one-tick vector may fall between half and all of the usual dead
// band. Only same-depth, same-direction neighbors support this case.
static void coherentMarks() {
    std::array<u32,N*N> input{},output{};
    // fp16 fractions * N: .03125, .0625 or .125 depth pixels.
    constexpr u32 tiny=0x1000, small=0x1400, large=0x1800;
    auto mark=[&](u32 x,u32 y,u32 value){input[x+N*y]=value;};
    mark(1,1,large);
    mark(3,3,small);
    mark(5,5,small);mark(6,5,small);
    mark(8,8,small);mark(9,8,small|0x8000);
    mark(11,6,small<<16);mark(11,7,small<<16);
    mark(13,8,tiny);mark(14,8,tiny);
    mark(16,N/2-1,small);mark(16,N/2,small);
    mark(18,18,small);mark(19,19,small);
    auto vectors=texture(DXGI_FORMAT_R16G16_FLOAT,0,false,input.data());
    for(float minPx:{0.f,.070f,.060f}) {
        g_mvMinPx=minPx;
        ++frame;capture(0,vectors.Get());
        Par params{opaqueTable,vectors.Get()};
        mvfix::markStreamline(gl.Get(),&params,0,marked.Get(),N,N,frame,slEpoch);
        need(mvfix::moveSeq==frame && params.mv==vectors.Get(),"test marker published, vectors retained");
        for(unsigned i=0;i<input.size();++i) {
            bool support=i==5+5*N||i==6+5*N||i==11+6*N||i==11+7*N;
            bool medium=(input[i]&0x7fff)==small || (input[i]>>16)==small;
            output[i]=input[i]==large || (medium && (!minPx?support:minPx<.0625f)) ?16u:0u;
        }
        checkBits("coherence",true,output.data());
    }
    g_mvMinPx=0;
    puts("PASS subthreshold support, isolated noise, depth edges, opposite signs, explicit dead band");
}
static void markerProjection() {
    std::array<u32,N*N> mv{},depth{},out{};
    depth.fill(0x3f000000u);
    mv[0]=0x2c00;out[0]=16; // 4 px, previous x outside image, ordinary entry
    mv[1]=0x2c00;depth[1]=0; // clear sky
    mv[2]=0x3c01;mv[3]=0xbc01; // more than one frame width
    mv[4]=0x7c00;mv[5]=0x7e00; // infinity and NaN
    mv[6]=0x1400;mv[7]=0x3c01; // no subthreshold support from invalid neighbor
    mv[8]=0x3c00;out[8]=16; // exact boundary
    mv[9]=0x40000000u; // two full heights
    auto z0=dz; dz=texture(DXGI_FORMAT_R32_FLOAT,0,false,depth.data());
    auto source=texture(DXGI_FORMAT_R16G16_FLOAT,0,false,mv.data());
    auto test=[&](const char* label){
        ++frame;capture(0,source.Get());
        Par p{opaqueTable,source.Get()};
        mvfix::markStreamline(gl.Get(),&p,0,marked.Get(),N,N,frame,slEpoch);
        need(mvfix::moveSeq==frame && p.mv==source.Get(),"native movement unchanged");
        checkBits(label,true,out.data());
    };
    test("finite foreground crossing");
    float w=-1;memcpy(cam.data()+0x400+11*4,&w,sizeof w);
    out.fill(0);test("behind camera");
    memcpy(cam.data()+0x400,kOwn,sizeof kOwn);dz=z0;
    puts("PASS AFW motion marker sky, offscreen entry, rear rays, invalid vectors and support");
}
static void twoTickHistory() {
    auto unused=right;
    right=texture(DXGI_FORMAT_R16G16_FLOAT,0x2c00);
    auto back=texture(DXGI_FORMAT_R16G16_FLOAT,0xac00);
    auto d0=dz;
    auto other=texture(DXGI_FORMAT_R32_FLOAT,0x3e000000);
    historyCase=true;opaqueTable[14]=(void*)&getScale;
    int e=0;
    bool bars=false;
    const float *rasterUV=nullptr;
    auto tick=[&](const char* label,bool substitute,bool add,bool covered=false){
        printf("AFW history %s e=%d swap=%d sum=%d\n",label,e,substitute,add);fflush(stdout);
        sumExpected=add;
        ++frame;g_cur.phase=e;g_cur.frame=frame;
        cam[0x6b7]=bars;
        mvfix::atVel(gl.Get(),e?right.Get():left.Get(),dz.Get(),cam.data(),.1f,[](void*){},nullptr,e,(int)frame,kOwn,kLR,frame,nullptr,true,rasterUV);
        cam[0x6b7]=0;
        dep::zRes=dz.Get();dep::seq=frame;dep::captureRenderFrame=frame;
        if(covered)trans::coverSeq=frame;
        evaluateOne(e,substitute);
        e^=1;
    };
    tick("warm zero",false,false);tick("warm one",false,false);
    tick("left",true,true);tick("right",true,true);
    tick("measured transparency",true,false,true);
    tick("ignored stale cover",true,true);
    // The 3x3 measurement can put its weakest code on a moving solid.
    // Check both eyes and all marker bits, including rejected borders.
    auto savedMarker=marked;
    auto cover=[&](u32 code) {
        mixed=false;marked=texture(DXGI_FORMAT_R32_TYPELESS,0x3f000020u|code,true);mixed=true;
        dep::scratch=marked.Get();
    };
    cover(1);
    tick("faint left",true,true,true);checkBits("faint left",true,nullptr,1);
    tick("faint right",true,true,true);checkBits("faint right",true,nullptr,1);
    g_mvMinPx=1;tick("faint configured threshold",true,false,true);g_mvMinPx=0;
    historyValue=0x2a00;right=texture(DXGI_FORMAT_R16G16_FLOAT,historyValue); // 3 px
    tick("faint donor disagrees by one third",true,false,true);
    historyValue=0x2c00;historyMin=7;historyResult=0x2da6; // 4 + 3 * .55 px
    tick("faint donor at 25 percent error",true,true,true);
    right=texture(DXGI_FORMAT_R16G16_FLOAT,historyValue);historyMin=8;historyResult=0x3000;
    dz=texture(DXGI_FORMAT_R32_FLOAT,0x3dcccccdu); // exactly one meter
    tick("faint depth change",true,false,true);tick("faint range boundary",true,false,true);
    dz=d0;tick("faint returning foreground",true,false,true);
    auto savedLeft=left,savedRight=right;
    historyValue=0x3500;left=texture(DXGI_FORMAT_R16G16_FLOAT,historyValue); // 20 px
    tick("faint sudden speed change",true,false,true);
    historyValue=0x3600;right=texture(DXGI_FORMAT_R16G16_FLOAT,historyValue); // 24 px
    tick("faint four pixel gap despite relative agreement",true,false,true);
    historyValue=0x2400;left=right=texture(DXGI_FORMAT_R16G16_FLOAT,historyValue); // 1 px
    tick("faint slow acquisition",true,false,true);tick("faint one pixel",true,false,true);
    historyValue=0x2c00;left=savedLeft;right=savedRight;
    tick("faint speed recovery",true,false,true);tick("faint consistent again",true,true,true);
    cover(2);
    tick("stronger cover left",true,false,true);tick("stronger cover right",true,false,true);
    checkBits("stronger cover",true,nullptr,2);
    marked=savedMarker;dep::scratch=marked.Get();
    historyValue=0xac00;left=back;
    tick("opposite vector",true,false);
    left=texture(DXGI_FORMAT_R16G16_FLOAT,0x2c00);historyValue=0x2c00;
    tick("opposite previous",true,false);
    dz=other;tick("occlusion",true,false);
    dz=d0;tick("disocclusion",true,false);
    badScale=true;tick("unknown scale",false,false);badScale=false;
    tick("previous unknown scale",false,false);
    tick("valid again",true,true);
    allowWrite=false;tick("set refused",false,false);allowWrite=true;
    expectedStatus=0xbad;tick("failed evaluation restores",true,true);expectedStatus=1;
    tick("failed previous",false,false);tick("failed same eye",false,false);tick("recovery",true,true);
    resetFlag=1;tick("reset",false,false);resetFlag=0;
    tick("after reset",false,false);tick("after reset same eye",false,false);
    tick("both reset histories primed",true,true);
    g_mvSum=0;tick("sum disabled",false,false);g_mvSum=1;
    tick("previous sum disabled",false,false);
    tick("restored after disabled",true,true);
    const float tie[]={-1,-.7421875f,1,.7421875f},shift[]={-1,-.7435f,1,.7421875f};
    const unsigned grid[]={128u,128u};
    need(mvfix::aerLetterboxRows(tie,128,128,grid,true)==18u &&
         !mvfix::aerLetterboxRows(tie,128,128,grid) &&
         !mvfix::aerLetterboxRows(shift,128,128,grid,true),
         "AFW centered half-row rounds outward with strict AER and shifted projection unchanged");
    const float rect[]={-1,-.75F,1,.75F};
    memcpy(cam.data()+0x6a4,rect,sizeof rect);bars=true;protectedRows=9;
    tick("change to cinematic",true,true);
    tick("establish same letterbox",true,true);
    tick("cinematic left",true,true);
    tick("cinematic right",true,true);
    std::array<u32,N*N> bits{};
    for(unsigned y=N/2;y<N-protectedRows;++y)for(unsigned x=0;x<N;++x)bits[x+y*N]=16;
    checkBits("cinema protects outer rows and preserves lower coverage",true,bits.data());
    offset=1; tick("refuse shifted subrect",false,false);offset=0;
    need(mvfix::moveSeq!=frame,"rejected subrect cannot publish stale motion");
    tick("recover subrect",false,false);
    tick("recover subrect same eye",false,false);
    tick("recover subrect active",true,true);
    const float wrong[]={-1,-.75F,1,.66F};memcpy(cam.data()+0x6a4,wrong,sizeof wrong);
    tick("refuse off-center letterbox",false,false);
    need(mvfix::moveSeq!=frame,"asymmetric subrect cannot reuse previous tags");
    memcpy(cam.data()+0x6a4,rect,sizeof rect);
    raster[1]-=1;tick("refuse mismatched native size",false,false);raster[1]=N;
    need(mvfix::moveSeq!=frame,"mismatched native grid must stay unmodified");
    tick("new active scene",false,false);tick("new same-eye scene",false,false);
    tick("before leaving letterbox",true,true);
    bars=false;protectedRows=0;
    // Motion may continue inside the common picture. Newly uncovered
    // areas keep the engine motion until both histories contain those rows.
    protectedTrailing=9;
    tick("leaving cinematic",true,true);tick("restore full scene",true,true);
    protectedTrailing=0;
    tick("full scene left",true,true);tick("full scene right",true,true);
    checkBits("full motion restored",true);
    // Animated bars at 0, 9, 5, 2, 0 guarded rows. Only the intersection
    // participates, even if all previous depth/velocity values look valid.
    const float mid[]={-1,-.875F,1,.875F},edge[]={-1,-.96875F,1,.96875F};
    bars=true;protectedRows=9;tick("closed",true,true);
    memcpy(cam.data()+0x6a4,mid,sizeof mid);tick("partly open",true,true);
    memcpy(cam.data()+0x6a4,edge,sizeof edge);tick("nearly open",true,true);
    bars=false;protectedRows=5;tick("previous rows held",true,true);
    protectedRows=2;tick("intervening rows held",true,true);
    protectedRows=0;tick("all apertures valid",true,true);
    // Simulate a private depth copy replacement without changing the
    // negotiated resolution, Streamline options or camera-cut sequence.
    ++mvfix::afwInputGeneration;
    tick("new depth grid",false,false);
    need(mvfix::moveSeq!=frame && mvfix::markerGate.state==0 && !mvfix::cutCheck.pending,
         "new allocation always revalidates with fresh GPU samples");
    mvfix::markerGate.state=1;
    tick("prime new grid",false,false);tick("prime new grid same eye",false,false);
    tick("both eyes recovered",true,true);
    // A known shift of -0.75 source pixels takes only the upper object
    // row into the preceding sky. The reverse crosses the bottom edge.
    const float up[]={0,-.375f/N},down[]={0,.375f/N},oversize[]={0,-1.5f/N};
    rasterUV=up;tick("no prior raster",true,true);
    protectedLeading=1;rasterUV=down;tick("pair raster moved down",true,true);protectedLeading=0;
    tick("same raster after pair",true,true);
    protectedTrailing=1;rasterUV=up;tick("pair raster moved up",true,true);protectedTrailing=0;
    // A 5/8-pixel shift places the last foreground row between the
    // nearest background donor and a matching foreground tap.
    const float edgeDown[]={0,.25f/N};
    rasterUV=edgeDown;tick("foreground silhouette between texels",true,true);
    // Identical geometry except with the upper background replaced by a
    // closer surface. Its footprint must hide the matching foreground.
    std::array<u32,N*N> occluder{};
    for(unsigned i=0;i<N*N;i++)occluder[i]=i<N*N/2?0x3f400000u:0x3f000000u;
    dz=texture(DXGI_FORMAT_R32_FLOAT,0,false,occluder.data());
    protectedTrailing=1;rasterUV=up;tick("foreground touches bottom",true,true);protectedTrailing=0;
    dz=d0;protectedLeading=1;rasterUV=edgeDown;tick("unseen behind occluder",true,true);protectedLeading=0;
    rasterUV=oversize;tick("oversized raster ignored",true,true);
    rasterUV=down;tick("oversized donor ignored",true,true);rasterUV=nullptr;
    // Slow object residuals in RG16F. A .375 px step stays below the
    // gate. A .5 to .75 acceleration retains the original strength.
    // Coherent .75 px steps at .8 m return a full 1.5 px vector,
    // with the left border and rejected samples still unmodified.
    auto oldLeft=left,oldRight=right;
    dz=other;
    historyValue=0x1e00;left=right=texture(DXGI_FORMAT_R16G16_FLOAT,historyValue);
    tick("subthreshold acquisition",true,false);tick("subthreshold pair",true,false);
    historyValue=0x2000;left=right=texture(DXGI_FORMAT_R16G16_FLOAT,historyValue);
    historyMin=1;historyResult=0x207f;
    tick("slow acceleration entering",true,true);
    historyValue=0x2200;left=right=texture(DXGI_FORMAT_R16G16_FLOAT,historyValue);
    historyResult=0x2428;tick("acceleration retains native fade",true,true);
    dz=d0;tick("near depth change rejects donor",true,false);
    historyResult=0x24bc;
    tick("coherent near-clip left retains native fade",true,true);
    tick("coherent near-clip right retains native fade",true,true);
    dz=texture(DXGI_FORMAT_R32_FLOAT,0x3e2aaaab); // .1 / .6 m
    tick("partial near ramp rejects occlusion",true,false);
    historyResult=0x255e;tick("partial near ramp",true,true);
    dz=other;tick("depth change rejects donor",true,false);
    historyResult=0x2600;
    tick("coherent subpixel left",true,true);
    tick("coherent subpixel right",true,true);
    tick("coherent but transparent",true,false,true);
    g_mvRangeM=.8f*8/7;historyResult=0x255e;tick("partial range ramp",true,true);
    g_mvRangeM=.8f;historyResult=0x24bc;tick("range boundary retains native fade",true,true);
    g_mvRangeM=10;
    g_mvMinPx=.9f;tick("configured threshold",true,false);g_mvMinPx=0;
    left=oldLeft;right=oldRight;dz=d0;
    historyValue=0x2c00;historyMin=8;historyResult=0x3000;
    mvfix::cutCheck.camera^=1;
    tick("camera identity changed",false,false);
    need(mvfix::moveSeq!=frame && mvfix::markerGate.state==0 && !mvfix::cutCheck.pending,
         "replacement camera cannot inherit motion calibration");
    mvfix::markerGate.state=1;
    opaqueTable[14]=nullptr;historyCase=false;
    right=unused;
    puts("PASS AFW Streamline two-render history, occlusion, reversal, bounds, transparency, scale, reset and recovery");
}
static void testCutCheck(){
    using namespace mvfix;
    Slot shot{};shot.eye=0;shot.lr=true;shot.aerCamera=11;
    auto run=[&](int issue){
        Gate gate{};
        AfwCutCheck check{};
        check.begin(false,shot,1280,960);
        need(!check.pending,"cold check does not use short path");
        check.begin(issue!=1,shot,issue==2?960:1280,960);
        Slot a=shot;
        for(int i=0;i<12;++i){
            a.eye=i&1;a.cnt=i;
            if(i==3)switch(issue){
                case 3:a.eye=0;break;
                case 4:a.cnt+=2;break;
                case 5:a.lr=false;break;
                case 6:a.kEng[0]+=1.f;break;
                case 7:a.aerCamera=14;break;
            }
            check.tick(a,1280,960);
            need(!gate.state,"cannot approve before fourth readback");
            if(i>=8)check.sample(gate,issue==8?800:4000,issue==9?2001:issue==8?790:3500,issue!=10);
        }
        need((gate.state==1)==(issue==0),"only four alternating fresh strong passes validate early");
        for(int i=0;i<30;++i)check.sample(gate,4000,3500,true);
        need(gate.state==1,"normal 30 pass calibration still works");
    };
    for(int i=0;i<=10;++i)run(i);
}
static void markers(){
    testCutCheck();
    using namespace sl_fovea;
    mixed=false;marked=texture(DXGI_FORMAT_R32_TYPELESS,0x3f00002bu,true);mixed=true;
    dep::scratch=marked.Get();dep::zRes=dz.Get();
    t_tick=GetCurrentThreadId();g_afw=1;g_mvMoveBit=1;g_cur.valid=true;g_cur.flat=false;g_cur.afwRender=true;
    g_cur.epoch=g_renderEpoch.load();render_addons::cfg.foveated=false;
    const auto saved=mvfix::nSwap.load();
    auto prepare=[&](int e){
        ++frame;g_cur.phase=e;g_cur.frame=frame;capture(e,e?right.Get():left.Get());
        dep::seq=frame;dep::captureRenderFrame=frame;
    };
    u64 first=mvfix::markerPasses;
    for(int i=0;i<600 && !mvfix::markerWrites;i++) {
        prepare(i&1);evaluateOne(i&1,false);
        if(i==3)checkBits("calibration",false);
    }
    printf("Marker start %llu dispatches, accepted after %u checks %llu/%llu\n",mvfix::markerPasses-first,mvfix::markerGate.reads,mvfix::markerGate.nOk,mvfix::markerGate.nFar);
    need(mvfix::markerGate.state==1 && mvfix::markerWrites==1 && mvfix::moveSeq==frame,"cold marker");
    checkBits("first",true);
    int seen=projections;
    render_addons::cfg.foveated=true;
    prepare(0);evaluateOne(0,false,0,true);need(mvfix::moveSeq==frame && mvfix::markerWrites==2 && projections==seen+1 && guidedGrid==N,"Cheeky single scope");
    prepare(1);evaluateOne(1,false);need(mvfix::moveSeq==frame && mvfix::markerWrites==3,"other eye marker");
    checkBits("both eyes",true);
    coherentMarks();markerProjection();twoTickHistory();
    auto reject=[&](const char* label){
        u64 n=mvfix::markerPasses;evaluateOne(0,false);
        need(mvfix::markerPasses==n && mvfix::moveSeq!=frame,label);
    };
    prepare(0);--dep::seq;reject("depth tag");
    prepare(0);--dep::captureRenderFrame;reject("depth frame");
    prepare(0);--g_cur.frame;reject("packet frame");
    prepare(0);wrongDepth=true;reject("depth identity");wrongDepth=false;
    prepare(0);capture(0,right.Get());reject("motion identity");
    prepare(0);offset=4;reject("subrect");offset=0;
    prepare(0);resetFlag=1;reject("reset");resetFlag=0;
    prepare(0);g_flatRender=true;reject("flat");g_flatRender=false;
    prepare(0);g_zPhase=1;reject("native");g_zPhase=-1;
    prepare(0);chain=false;reject("eye chain");chain=true;
    prepare(0);history=false;reject("SL history");history=true;
    prepare(0);++c_engineCuts;reject("camera cut");
    prepare(0);++g_renderEpoch;reject("render epoch");
    need(mvfix::nSwap==saved,"no NGX writes");
    puts("PASS AFW marker both eyes, cold calibration, tag/frame/epoch/identity, projections, scoped SL motion");
}

static void hdrPair() {
    need(trans::init(dv.Get()),"init coverage");
    D3D12_RESOURCE_DESC td{};td.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;td.Width=N;td.Height=N;
    td.MipLevels=td.DepthOrArraySize=1;td.SampleDesc.Count=1;td.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
    for(int b=0;b<2;b++){
        auto p=resource(td,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_COPY_DEST);
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT lay{};UINT64 size;fillLayout(p.Get(),lay,size);
        auto up=buffer(size,D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ);u8*m=nullptr;
        D3D12_RANGE zero{};hr(up->Map(0,&zero,(void**)&m),"coverage upload");
        for(unsigned y=0;y<N;y++)for(unsigned x=0;x<N;x++) {
            const bool effect=b && x>=N/4 && x<N*3/4 && y>=N/4 && y<N*3/4;
            uint16_t rgb[4]={(uint16_t)(effect?0x4000:0x3400),0x3400,0x3400,0x3c00};
            memcpy(m+y*lay.Footprint.RowPitch+x*8,rgb,8);
        }
        up->Unmap(0,nullptr);D3D12_TEXTURE_COPY_LOCATION src{},dst{};src.pResource=up.Get();
        src.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;src.PlacedFootprint=lay;dst.pResource=p.Get();
        gl->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
        mvfix::barrier(gl.Get(),p.Get(),D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        (b?trans::post:trans::pre)=p.Detach();submit();
    }
    trans::preSt=trans::postSt=D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    trans::cw=trans::ch=N;trans::cf=td.Format;
}
static void stageCover(int e,bool valid){
    trans::invalidateCover();
    trans::havePre=trans::havePost=valid;trans::preFrame=frame;
    trans::preEye=e;trans::preEpoch=g_renderEpoch.load();trans::preCut=c_engineCuts.load();
}
static void readCover(ID3D12Resource* z,bool pair,bool moves){
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT lay{};UINT64 size;fillLayout(z,lay,size);
    auto rb=buffer(size,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST);
    D3D12_TEXTURE_COPY_LOCATION dst{},src{};dst.pResource=rb.Get();dst.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;dst.PlacedFootprint=lay;src.pResource=z;
    mvfix::barrier(gl.Get(),z,D3D12_RESOURCE_STATE_COMMON,D3D12_RESOURCE_STATE_COPY_SOURCE);
    gl->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
    mvfix::barrier(gl.Get(),z,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_COMMON);submit();
    u8*m=nullptr;D3D12_RANGE range{0,(size_t)size};hr(rb->Map(0,&range,(void**)&m),"read coverage");
    for(unsigned y=0;y<N;y++)for(unsigned x=0;x<N;x++){
        u32 val;memcpy(&val,m+y*lay.Footprint.RowPitch+x*4,4);
        bool effect=pair && x+1>=N/4 && x<=N*3/4 && y+1>=N/4 && y<=N*3/4;
        u32 expect=(moves?0x3f000000u:0x3f000020u)|(effect?15u:0u)|(moves&&y>=N/2?16u:0u);
        if(val!=expect){printf("cover pixel (%u,%u) expected 0x%08x actual 0x%08x\n",x,y,expect,val);need(false,"combined fields");}
    }
    D3D12_RANGE zero{};rb->Unmap(0,&zero);
}
static void coverage(){
    hdrPair();g_afwTrans=1;g_camEye=0;render_addons::cfg.foveated=false;
    auto prepare=[&](int e,bool valid=true){
        ++frame;g_cur.epoch=g_renderEpoch.load();g_cur.phase=e;g_cur.frame=frame;
        capture(e,e?right.Get():left.Get());
        dep::seq=frame;dep::captureRenderFrame=frame;
        stageCover(e,valid);mvfix::moveSeq=UINT64_MAX;
        mvfix::markerCut=c_engineCuts.load();mvfix::markerEpoch=g_renderEpoch.load();mvfix::markerGate.state=1;
    };
    u32 lastSamples=trans::rbP[0];
    for(int e:{0,1})for(bool bridge:{false,true}){
        g_cfg.census=bridge;
        render_addons::cfg.foveated=bridge;
        prepare(e);
        evaluateOne(e,false,0,true);
        need(trans::coverSeq==frame && mvfix::moveSeq==frame,"tagged, measured cover and movement");
        trans::SceneColour info{};
        need(trans::liveColour(nullptr,&info)==foreign.Get() && info.width==N && info.height==N,
             "current evaluation recorded the color grid");
        auto desc=trans::pre->GetDesc();
        need(trans::compatibleTarget(desc),"regular HDR target");
        desc.MipLevels=2;need(!trans::compatibleTarget(desc),"multiple mips");
        desc.MipLevels=1;desc.SampleDesc.Count=4;need(!trans::compatibleTarget(desc),"MSAA");
        desc.SampleDesc.Count=1;desc.DepthOrArraySize=2;need(!trans::compatibleTarget(desc),"array");
        readCover(marked.Get(),true,true);
        const u32 samples=trans::rbP[0];
        if(g_cfg.census) {
            if(e)need(samples-lastSamples==((N+15)/16)*((N+15)/16),"only census frames sample HDR");
            else need(samples!=lastSamples,"coverage census records diagnostics");
        } else need(samples==lastSamples,"ordinary coverage leaves diagnostics alone");
        lastSamples=samples;
        prepare(e,false);
        evaluateOne(e,false);
        need(trans::coverSeq==UINT64_MAX && mvfix::moveSeq==frame,"absent pair leaves movement available");
        readCover(marked.Get(),false,true);
        need(trans::rbP[0]==lastSamples,"a clear cannot count HDR samples");
    }
    g_cfg.census=0;
    // A new cut may reset both viewports. Each has its own spatial
    // transparency, but neither has a temporal donor for the next tick.
    auto old=marked;
    mixed=false;marked=texture(DXGI_FORMAT_R32_TYPELESS,0x3f00002bu,true);mixed=true;
    dep::scratch=marked.Get();resetFlag=1;
    const auto beforeReset=mvfix::markerPasses;
    for(int e:{1,0}) {
        prepare(e);evaluateOne(e,false);
        need(trans::coverSeq==frame && mvfix::moveSeq==UINT64_MAX &&
             mvfix::markerPasses==beforeReset && !mvfix::afwLast[0].generation,
             "reset preserves current cover only");
        readCover(marked.Get(),true,false);
    }
    need(!mvfix::afwLast[1].generation,"reset discards both temporal donors");
    prepare(1);--trans::preCut;evaluateOne(1,false);
    need(trans::coverSeq==UINT64_MAX && mvfix::moveSeq==UINT64_MAX,"reset rejects previous shot");
    readCover(marked.Get(),false,false);
    prepare(0);--trans::preEpoch;evaluateOne(0,false);
    need(trans::coverSeq==UINT64_MAX,"reset rejects old epoch");
    prepare(1);trans::preEye=0;evaluateOne(1,false);
    need(trans::coverSeq==UINT64_MAX,"reset rejects other eye");
    prepare(0);--trans::preFrame;evaluateOne(0,false);
    need(trans::coverSeq==UINT64_MAX,"reset rejects old frame");
    prepare(1);wrongDepth=true;evaluateOne(1,false);wrongDepth=false;
    need(trans::coverSeq==UINT64_MAX,"reset rejects foreign depth");
    prepare(0);expectedStatus=0xbad;evaluateOne(0,false);expectedStatus=1;
    need(trans::coverSeq==UINT64_MAX && mvfix::moveSeq==UINT64_MAX &&
         mvfix::markerPasses==beforeReset,"failed reset never publishes");
    prepare(1,false);evaluateOne(1,false);readCover(marked.Get(),false,false);
    need(trans::coverSeq==UINT64_MAX && mvfix::moveSeq==UINT64_MAX,"reset rejects absent pair");
    resetFlag=0;marked=old;dep::scratch=marked.Get();
    puts("PASS AFW reset preserves only matching current HDR coverage, never donor history");
    prepare(1);--trans::preFrame;evaluateOne(1,false);need(trans::coverSeq==UINT64_MAX,"stale HDR");
    prepare(1);trans::preEye=0;evaluateOne(1,false);need(trans::coverSeq==UINT64_MAX,"wrong HDR eye");
    prepare(1);--trans::preEpoch;evaluateOne(1,false);need(trans::coverSeq==UINT64_MAX,"old HDR epoch");
    prepare(1);--trans::preCut;evaluateOne(1,false);need(trans::coverSeq==UINT64_MAX,"old HDR cut");
    prepare(1);wrongDepth=true;evaluateOne(1,false);wrongDepth=false;
    need(trans::coverSeq==UINT64_MAX && mvfix::moveSeq==UINT64_MAX,"same-size foreign depth");
    prepare(0);expectedStatus=0xbad;evaluateOne(0,false);expectedStatus=1;
    need(trans::coverSeq==UINT64_MAX && mvfix::moveSeq==UINT64_MAX,"failed evaluation");
    frame=UINT32_MAX;
    prepare(0);evaluateOne(0,false);
    need(trans::coverSeq==0 && mvfix::moveSeq==0,"real zero sequence");
    prepare(1);g_mvMoveBit=0;evaluateOne(1,false);g_mvMoveBit=1;
    need(trans::coverSeq==frame && mvfix::moveSeq==UINT64_MAX,"movement disabled, cover available");
    prepare(1);g_afwTrans=0;evaluateOne(1,false);g_afwTrans=1;
    need(trans::coverSeq==UINT64_MAX && mvfix::moveSeq==frame,"cover disabled, movement available");
    // No GPU submit between dispatches. Replacing one descriptor table
    // in place would result in only the last image being written.
    mixed=false;
    std::array<ComPtr<ID3D12Resource>,16> images;
    for(auto& img:images)img=texture(DXGI_FORMAT_R32_TYPELESS,0x3f00002bu,true);
    for(unsigned i=0;i<images.size();++i) {
        ++frame;dep::seq=frame;dep::captureRenderFrame=frame;
        stageCover(g_camEye.load(),(i&1)==0);
        trans::fold(gl.Get(),images[i].Get(),N,N);
        need((trans::coverSeq==frame)==((i&1)==0),"only measured data labeled");
    }
    submit();
    for(unsigned i=0;i<images.size();++i)readCover(images[i].Get(),(i&1)==0,false);
    const auto legacySamples=trans::rbP[0];
    g_afw=0;
    stageCover(g_camEye.load(),true);
    trans::fold(gl.Get(),images[1].Get(),N,N);
    readCover(images[1].Get(),true,false);
    need(trans::rbP[0]-legacySamples==((N+15)/16)*((N+15)/16),"non-AFW diagnostic path preserved");
    g_afw=1;
    const auto real=trans::colour.load();
    trans::colour=(ID3D12Resource*)0x10000;
    trans::SceneColour snapshot{};
    need(!trans::liveColour(nullptr,&snapshot),"obsolete color rejected without touching remembered pointer");
    trans::colour=real;
    puts("PASS AFW sparse markers and exact 3x3 transparency dilation, 16 outstanding independent descriptor tables");
}

int main(int argc,char **argv){
    init(argc>1 && !strcmp(argv[1],"--hardware"));vt[1]=(void*)&setMv;vt[9]=(void*)&getMv;activeCamera=cam.data();
    left=texture(DXGI_FORMAT_R16G16_FLOAT,0x2c00);right=texture(DXGI_FORMAT_R16G16_FLOAT,0x3400);
    foreign=texture(DXGI_FORMAT_R16G16_FLOAT,0x3600);dz=texture(DXGI_FORMAT_R32_FLOAT,0x3f000000);
    kOwn[0]=kOwn[5]=kOwn[11]=1;memcpy(kLR,kOwn,sizeof kLR);memcpy(cam.data()+0x400,kOwn,sizeof kOwn);
    pair(40);eval("current right",1,right.Get(),true,false,true,0x2c00);
    pair(50);frame+=2;eval("skipped right evaluate, reused native image two ticks later",1,right.Get(),true,false,false,0x3400);
    pair(60);eval("different native image, identical dimensions",1,foreign.Get(),true,false,false,0x3600);
    eval("legitimate consumer after unrelated same-sized view",1,right.Get(),true,false,true,0x2c00);
    pair(70);++g_renderEpoch;eval("new render epoch with same native image",1,right.Get(),true,false,false,0x3400);
    pair(80);++c_engineCuts;eval("camera cut after capture",1,right.Get(),true,false,false,0x3400);
    std::array<u8,0x800> otherCamera=cam;
    pair(82);activeCamera=otherCamera.data();eval("main camera replaced after capture",1,right.Get(),true,false,false,0x3400);activeCamera=cam.data();
    pair(84);
    mvfix::atVel(gl.Get(),right.Get(),dz.Get(),otherCamera.data(),.1F,[](void*){},nullptr,1,(int)frame,kOwn,kLR,frame);
    eval("secondary camera cannot overwrite the pending main capture",1,right.Get(),true,false,true,0x2c00);
    pair(90);frame=92;capture(1,right.Get(),true);eval("failed replacement producer",1,right.Get(),true,false,false,0x3400);
    pair(94);capture(1,right.Get(),true);eval("failed replacement in same render",1,right.Get(),true,false,false,0x3400);
    g_afw=0;frame=100;capture(0,left.Get());++g_renderEpoch;++c_engineCuts;++frame;capture(1,right.Get());
    mvfix::lastBefore=GetTickCount64();eval("left partner from previous cut or epoch",1,right.Get(),true,false,false,0x3400);
    frame=104;*reinterpret_cast<int*>(cam.data()+0x7d8)=1;capture(0,left.Get());*reinterpret_cast<int*>(cam.data()+0x7d8)=0;
    ++frame;capture(1,right.Get());eval("left partner captured on engine cut",1,right.Get(),true,false,false,0x3400);
    frame=106;mvfix::atVel(gl.Get(),left.Get(),dz.Get(),cam.data(),.1F,[](void*){},nullptr,0,(int)frame,nullptr,nullptr,frame);
    ++frame;capture(1,right.Get());eval("left partner with no valid camera reprojection",1,right.Get(),true,false,false,0x3400);
    pair(110);eval("wrong eye",0,right.Get(),true,false,false,0x3400);
    eval("matching eye after wrong-eye evaluate",1,right.Get(),true,false,true,0x2c00);
    pair(120);eval("current pair recovered",1,right.Get(),true,false,true,0x2c00);
    eval("duplicate evaluate",1,right.Get(),true,false,false,0x3400);
    frame=126;kOwn[3]=-.125F;capture(0,left.Get());eval("current left correction",0,left.Get(),true,false,true,0x3200);kOwn[3]=0;
    g_afw=1;frame=130;capture(0,right.Get());++frame;capture(1,right.Get());mvfix::warm=0;mvfix::lastBefore=GetTickCount64();
    eval("AFW summed positive control",1,right.Get(),false,true,true,0x3800);
    slCases();coldStart();markers();coverage();puts("PASS");return 0;
}
