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
static const u8 *g_base=(const u8*)raster;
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
static ComPtr<ID3D12Resource> texture(DXGI_FORMAT format,u32 value){
    const u32 farValue=format==DXGI_FORMAT_R32_FLOAT?0x3ba3d70au:0u; // 20 m, stationary background
    D3D12_RESOURCE_DESC td{};td.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;td.Width=td.Height=N;td.MipLevels=td.DepthOrArraySize=1;td.SampleDesc.Count=1;td.Format=format;
    auto p=resource(td,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_COPY_DEST);D3D12_PLACED_SUBRESOURCE_FOOTPRINT lay{};UINT64 size;fillLayout(p.Get(),lay,size);
    auto up=buffer(size,D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ);u8 *m=nullptr;D3D12_RANGE zero{};hr(up->Map(0,&zero,(void**)&m),"upload");
    for(unsigned y=0;y<N;++y)for(unsigned x=0;x<N;++x)std::memcpy(m+y*lay.Footprint.RowPitch+x*4,mixed&&y<N/2?&farValue:&value,4);
    up->Unmap(0,nullptr);D3D12_TEXTURE_COPY_LOCATION src{},dst{};src.pResource=up.Get();src.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;src.PlacedFootprint=lay;dst.pResource=p.Get();
    gl->CopyTextureRegion(&dst,0,0,0,&src,nullptr);mvfix::barrier(gl.Get(),p.Get(),D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_COPY_SOURCE);submit();return p;
}
static u32 read(ID3D12Resource *p,bool swapped,unsigned rows=0,u32 outside=0){
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT lay{};UINT64 size;fillLayout(p,lay,size);auto rb=buffer(size,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST);
    D3D12_TEXTURE_COPY_LOCATION dst{},src{};dst.pResource=rb.Get();dst.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;dst.PlacedFootprint=lay;src.pResource=p;
    if(swapped)mvfix::barrier(gl.Get(),p,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COPY_SOURCE);
    gl->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
    if(swapped)mvfix::barrier(gl.Get(),p,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);submit();
    u8*m=nullptr;D3D12_RANGE range{0,(size_t)size};hr(rb->Map(0,&range,(void**)&m),"read GPU");u32 expected;memcpy(&expected,m+(mixed?N/2:rows)*lay.Footprint.RowPitch,4);
    for(unsigned y=0;y<N;++y)for(unsigned x=0;x<N;++x){u32 actual;memcpy(&actual,m+y*lay.Footprint.RowPitch+x*4,4);need(actual==(mixed&&y<N/2?0u:((y<rows||y>=N-rows)?outside:expected)),"all 4096 vectors match their row");}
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
using FnNgxEval=u32(*)(void*,void*,void*,void*);
static constexpr u8 kVpGuid[16]={1};
static struct {int xr=4;} g_cfg;
static struct {int phase=0;u32 frame=9,epoch=2;bool valid=false,flat=false,afwRender=false;} g_cur;
static bool g_playFlat=false,g_cheekyNative=false,g_zSF=false,history=true;
static std::atomic<int> mode{1},g_camEye{0};
static std::atomic<bool> g_flatRender{false},optsSecond{true},slCenterK{true};
static std::atomic<u32> t_tick{0},slEpoch{5};
static std::atomic<u64> slOptionsKey{(u64(3)<<32)|(u64(N)<<16)|N};
static bool streamlineHistory(){return history;}
static int projections=0;
namespace render_addons {
static std::atomic<bool> ready{true};
static struct {bool foveated=true,autoCenterMotion=true;} cfg;
static bool beginHostAfw=true,endHostAfw=true;
struct AfwEvaluationScope {
    AfwEvaluationScope(void*,void*,void*,int,u32,u32,u32,u32,bool,int,bool){++projections;}
};
}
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
        need(read(actual,true,skipRows,expectedOutside)==expectedInside,"right samples correct donor");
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
    need(projections==2,"Cheeky still receives both native projections");g_cheekyNative=false;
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
    slCases();coldStart();puts("PASS");return 0;
}
