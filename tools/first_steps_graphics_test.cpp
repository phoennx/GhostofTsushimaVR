// Real WARP rendering from the host's production tutorial path, with XR image
// acquisition backed by D3D12 textures. Does not load a game or OpenXR runtime.
#include "../mod/src/host.cpp"
#include <cstdlib>
#include <filesystem>
struct TestImage {ID3D12Resource* image;};
static void demand(bool value,const char* msg){if(!value){fprintf(stderr,"FAIL %s\n",msg);std::exit(1);}}
static XrResult XRAPI_CALL formats(XrSession,uint32_t cap,uint32_t* n,int64_t* f){
    *n=2;if(cap){f[0]=DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;f[1]=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;}return XR_SUCCESS;
}
static XrResult XRAPI_CALL createFake(XrSession,const XrSwapchainCreateInfo* i,XrSwapchain* sc){
    D3D12_HEAP_PROPERTIES h{};h.Type=D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;d.Width=i->width;d.Height=i->height;d.DepthOrArraySize=d.MipLevels=1;
    d.SampleDesc.Count=1;d.Format=(DXGI_FORMAT)i->format;d.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    auto* im=new TestImage{};
    if(FAILED(dev->CreateCommittedResource(&h,D3D12_HEAP_FLAG_NONE,&d,D3D12_RESOURCE_STATE_RENDER_TARGET,nullptr,IID_PPV_ARGS(&im->image)))){
        delete im;return XR_ERROR_RUNTIME_FAILURE;}
    *sc=(XrSwapchain)im;return XR_SUCCESS;
}
static XrResult XRAPI_CALL fakeImages(XrSwapchain c,uint32_t cap,uint32_t* n,XrSwapchainImageBaseHeader* im){
    *n=1;if(cap)((XrSwapchainImageD3D12KHR*)im)->texture=((TestImage*)c)->image;return XR_SUCCESS;}
static XrResult XRAPI_CALL fakeAcquire(XrSwapchain,const XrSwapchainImageAcquireInfo*,uint32_t* id){*id=0;return XR_SUCCESS;}
static XrResult XRAPI_CALL fakeWait(XrSwapchain,const XrSwapchainImageWaitInfo*){return XR_SUCCESS;}
static XrResult XRAPI_CALL fakeRelease(XrSwapchain,const XrSwapchainImageReleaseInfo*){return XR_SUCCESS;}
static XrResult XRAPI_CALL fakeDestroy(XrSwapchain sc){auto* im=(TestImage*)sc;im->image->Release();delete im;return XR_SUCCESS;}
static XrResult XRAPI_CALL fn(XrInstance,const char* name,PFN_xrVoidFunction* f){*f=strcmp(name,"xrDestroySwapchain")==0?(PFN_xrVoidFunction)&fakeDestroy:nullptr;return *f?XR_SUCCESS:XR_ERROR_FUNCTION_UNSUPPORTED;}
static void syncTest(){
    static uint64_t next=1;demand(SUCCEEDED(cl->Close()),"close");ID3D12CommandList* work[]={cl};queue->ExecuteCommandLists(1,work);
    demand(SUCCEEDED(queue->Signal(ownFence,next)),"signal");ownFence->SetEventOnCompletion(next++,ownEv);demand(WaitForSingleObject(ownEv,5000)==WAIT_OBJECT_0,"GPU timeout");
}
#include "first_steps_props_gpu_test.inc"
#include "first_steps_card_test.inc"
#include "first_steps_depth_test.inc"
#include "first_steps_controller_art_test.inc"
int main(int argc,char** argv){
    using namespace first_steps_host;
    static GvShared shared{};S=&shared;S->head.q[3]=1;gipa=fn;
    if(argc==2&&strcmp(argv[1],"--tutorial-haptics")==0){practice_haptic_driver::check();return 0;}
    {
        GvShared::Wui e[GV_WUI_N]{}; const float eye[3]={}; u32 idx[GV_WUI_N]{},cut=0;
        for (auto &m : e) { m.size[0]=m.size[1]=0.05f; m.kind=14; }
        demand(!wuiLook(e,GV_WUI_N),"custom marker 14 is not investigation mode");
        e[GV_WUI_N-1].kind=GV_WUI_INVESTIGATE;
        demand(wuiLook(e,GV_WUI_N),"detect the actual scouting prompt");
        demand(wuiBudget(8,4,true)==1 && wuiBudget(8,4,false)==0 && wuiBudget(5,4,true)==0 && wuiBudget(16,4,true)==8,"only borrow a layer when safe");
        for (u32 avail=0;avail<=GV_WUI_N;avail++) {
            auto n=gvWuiPick(e,GV_WUI_N,eye,avail,idx,&cut);
            demand(n==avail && cut==GV_WUI_N-avail && (!n || idx[n-1]==GV_WUI_N-1),"keep scouting under layer pressure");
        }
    }
    xrEnumerateSwapchainFormats_=formats;xrCreateSwapchain_=createFake;xrEnumerateSwapchainImages_=fakeImages;xrAcquireSwapchainImage_=fakeAcquire;
    xrWaitSwapchainImage_=fakeWait;xrReleaseSwapchainImage_=fakeRelease;g_log=stderr;
    IDXGIFactory4* factory=nullptr;IDXGIAdapter1* adapter=nullptr;
    demand(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))&&SUCCEEDED(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter))),"WARP");
    demand(SUCCEEDED(D3D12CreateDevice(adapter,D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&dev))),"device");D3D12_COMMAND_QUEUE_DESC q{};
    demand(SUCCEEDED(dev->CreateCommandQueue(&q,IID_PPV_ARGS(&queue))),"queue");
    demand(SUCCEEDED(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&alloc[0]))),"allocator");
    demand(SUCCEEDED(dev->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,alloc[0],nullptr,IID_PPV_ARGS(&cl))),"command list");
    demand(SUCCEEDED(dev->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&ownFence))),"fence");ownEv=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    vcv[0].recommendedImageRectWidth=1152;vcv[0].recommendedImageRectHeight=896;
    vcv[1]=vcv[0];cfg.loaded=true;for(int h=0;h<2;h++){
        vrprompt::current.map.hand[h].family=vrprompt::Family::Touch;
        vrprompt::current.bind(h,Control::Secondary,h?vrprompt::Key::B:vrprompt::Key::Y);
        vrprompt::current.bind(h,Control::Grip,vrprompt::Key::Grip);
        auto& hand=tracked[h];hand.poseValid=1;hand.grip.q[3]=1;hand.grip.p[0]=h?.17f:-.17f;hand.grip.p[1]=-.12f;hand.grip.p[2]=-.52f;
    }
    XrView v[2]{};for(int e=0;e<2;e++){v[e].pose.orientation.w=1;v[e].pose.position.x=e?.032f:-.032f;v[e].fov={-.8f,.83f,.76f,-.75f};}
    auto idle=first_steps_panel::prepare(false);const int hint[2]={3,3};
    first_steps_gpu::record(cl,v,false,hint);demand(!idle.upload&&!first_steps_panel::tried&&!first_steps_gpu::tried,"zero startup allocation");
    // Use the distribution font on standard project runs; standalone test
    // exports without a source layout also cover the system-font fallback.
    const auto tutorialResources=std::filesystem::path(__FILE__).parent_path().parent_path()/L"mod/install/GoTVR";
    if(std::filesystem::is_regular_file(tutorialResources/L"fonts/ShipporiMincho-SemiBold-sub.ttf"))
        wcsncpy_s(g_dir,tutorialResources.c_str(),_TRUNCATE);
    auto invite=first_steps_panel::prepare(true);demand(invite.upload,"title invite");first_steps_panel::record(invite,cl,0);
    // OBS Mirror beta.15 recreates the shared surface if any overlay changes
    // channel order. This mock runtime advertises BGRA first, just as a runtime
    // can expose both despite the projection using RGBA.
    const auto rgba=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    demand(first_steps_panel::sc.fmt==rgba,"title prompt matches placeholder projection");
    eyeSc[0].fmt=rgba;
    demand(fx::init() && fx::sc.fmt==rgba && fx::swapRB,"combat flash matches projection");
    demand(ov::init() && ov::sc.fmt==rgba && ov::swapRB,"wheel matches projection");
    demand(gauge::init() && gauge::sc.fmt==rgba && gauge::swapRB,"wrist gauge matches projection");
    eyeSc[0].fmt=DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    Chain testBgra;
    demand(makeOverlayChain(testBgra,256,256) && testBgra.fmt==eyeSc[0].fmt,"BGRA projection retains BGRA overlays");
    killChain(testBgra);
    warmWorldSparks=true;
    prepareSparkProjection(eyeSc[0].fmt);
    demand(world_sparks_host::ready && world_sparks_host::chains[0].fmt==eyeSc[0].fmt &&
           world_sparks_host::chains[1].fmt==eyeSc[0].fmt,"both spark targets follow BGRA projection");
    prepareSparkProjection(rgba);
    demand(world_sparks_host::ready && world_sparks_host::chains[0].fmt==rgba &&
           world_sparks_host::chains[1].fmt==rgba,"both spark targets follow changed projection");
    world_sparks_host::stop();warmWorldSparks=false;
    eyeSc[0].fmt=DXGI_FORMAT_UNKNOWN;
    TutorialPanelReadback invitePixels;invitePixels.copy(invite);syncTest();invitePixels.verify();first_steps_panel::release(invite);
    int glyphPixels=0;for(int k=0;k<first_steps_panel::width*first_steps_panel::inviteHeight;k++)if((first_steps_panel::pixels[k]&255)>170)++glyphPixels;
    demand(glyphPixels>200,"visible invitation glyphs");demand(!first_steps_gpu::tried,"no model work at title before entry");
    alloc[0]->Reset();cl->Reset(alloc[0],nullptr);room.active=true;room.page(Lesson::Controllers);
    auto lesson=first_steps_panel::prepare(true);demand(lesson.upload,"lesson image");first_steps_panel::record(lesson,cl,0);
    auto frame=first_steps_gpu::record(cl,v,true,hint);demand(frame.drawn,"both eyes drawn");
    const auto& target=first_steps_gpu::eyes;auto* image=target.img[0];auto td=image->GetDesc();D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};UINT64 bytes=0;
    dev->GetCopyableFootprints(&td,0,1,0,&fp,nullptr,nullptr,&bytes);D3D12_RESOURCE_DESC bd{};bd.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;bd.Width=bytes;bd.Height=1;
    bd.DepthOrArraySize=bd.MipLevels=1;bd.SampleDesc.Count=1;bd.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ID3D12Resource* rb=nullptr;D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_READBACK;
    demand(SUCCEEDED(dev->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&bd,D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&rb))),"readback");
    auto br=barrier(image,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_SOURCE);cl->ResourceBarrier(1,&br);
    D3D12_TEXTURE_COPY_LOCATION from{image,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}},to{rb,D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT,{}};to.PlacedFootprint=fp;
    cl->CopyTextureRegion(&to,0,0,0,&from,nullptr);std::swap(br.Transition.StateBefore,br.Transition.StateAfter);cl->ResourceBarrier(1,&br);
    TutorialPanelReadback lessonPixels;lessonPixels.copy(lesson);
    syncTest();lessonPixels.verify();first_steps_panel::release(lesson);::release(first_steps_gpu::eyes);
    unsigned char* px=nullptr;demand(SUCCEEDED(rb->Map(0,nullptr,(void**)&px)),"map");int lit[2]{},gold[2]{};double meanX[2]{};const int size=first_steps_gpu::eyeWidth,height=first_steps_gpu::eyeHeight;
    for(int e=0;e<2;e++)for(int y=0;y<height;y++)for(int x=0;x<size;x++){
        auto* c=px+fp.Offset+y*fp.Footprint.RowPitch+4*(x+e*size);
        if(c[0]||c[1]||c[2]){++lit[e];meanX[e]+=x;if(c[0]>c[2]*1.3)++gold[e];}}
    for(int e=0;e<2;e++){demand(lit[e]>250&&lit[e]<size*height/5,"real visible model against black");demand(gold[e]>1,"visible grip highlight");meanX[e]/=lit[e];}
    demand(meanX[0]>meanX[1]+8,"near controllers correct stereo disparity");
    const XrCompositionLayerBaseHeader* layers[16]{};u32 n=6;XrCompositionLayerProjection pl{};XrCompositionLayerQuad panel{};
    demand(first_steps_panel::compose(lesson,true,v[0].pose,nullptr,frame,layers,n,16,panel,pl)&&n==1,"controllers and card share one depth-tested projection");
    demand(layers[0]==(void*)&pl&&pl.views[1].subImage.imageRect.offset.x==size&&size==1152&&height==896,"headset-recommended rectangular eye images");
    auto anchor=first_steps_panel::sceneCard(lesson).pose;auto turned=v[0].pose;turned.position.x+=.35f;turned.orientation={0,.7071068f,0,.7071068f};
    demand(first_steps_panel::compose(lesson,true,turned,nullptr,frame,layers,n,16,panel,pl)&&
           first_steps_panel::sceneCard(lesson).pose.position.z==anchor.position.z,"practice panel stays in the room when the player turns");
    auto pending=lesson;pending.signature+=L"new action";
    demand(first_steps_panel::compose(pending,true,turned,nullptr,frame,layers,n,16,panel,pl)&&n==1&&layers[0]==(void*)&pl,
           "a delayed cue texture cannot show stale instructions or close practice");
    demand(!first_steps_panel::compose(lesson,false,v[0].pose,nullptr,frame,layers,n,16,panel,pl),"never replace gameplay");
    printf("WARP PASS: invitation %d glyph pixels, controller L/R %d/%d lit, highlighted grip %d/%d, stereo displacement %.1f px\n",glyphPixels,lit[0],lit[1],gold[0],gold[1],meanX[0]-meanX[1]);
    verifyDepthAndWheel(rb,fp,lesson,v);
    verifyPracticeCards();
    // Use the same pre-publication filter called by xrSyncActions. Real title
    // samples can share their millisecond counter. Taps must still reach menus.
    for(auto family:{Family::Touch,Family::Index,Family::Sense,Family::Frame,Family::Vive,Family::Wmr,Family::Reverb,Family::Pico,Family::Simple,Family::Pimax}){
        vrprompt::current={};for(int h=0;h<2;h++) {vrprompt::current.map.hand[h].family=family;
            if(family==Family::Simple)vrprompt::current.bind(h,Control::Menu,vrprompt::Key::Menu);
            else vrprompt::current.bind(h,Control::Secondary,family==Family::Frame?(h?vrprompt::Key::B:vrprompt::Key::PadUp):family==Family::Sense?vrprompt::Key::Triangle:family==Family::Index?vrprompt::Key::B:vrprompt::Key::Y);}
        room={};titleAllowed=panelVisible=true;tapPending=false;replayUntil=0;
        uint64_t clock=1000;const unsigned activation=family==Family::Simple?GV_BTN_MENU:family==Family::Frame?GV_BTN_SECONDARY|(1u<<16):GV_BTN_SECONDARY;
        auto sync=[&](unsigned left,unsigned right,float trigger=0,unsigned delta=16){
            GvHand hands[2]{};hands[0].poseValid=hands[1].poseValid=1;hands[0].buttons=left;hands[1].buttons=right;
            hands[1].trigger=trigger;S->gameBeat=clock+=delta;sample(hands,clock);return std::pair<unsigned,float>{hands[0].buttons,hands[1].trigger};};
        sync(0,0);demand(sync(activation,0).first==0,"entry button held back only on proven title");
        demand((sync(0,0).first&activation)!=0,"short tap restored to game");for(int i=0;i<8;i++)sync(0,0);
        if(family==Family::Frame){for(int i=0;i<75;i++)sync(GV_BTN_SECONDARY|(4u<<16),0);
            demand(!room.active,"Frame left/right on its d-pad do not open tutorial");sync(0,0);}
        for(int i=0;i<68;i++){sync(activation,0);sync(activation,0,0,0);}
        demand(room.active,"all supported profiles enter");sync(0,0);
        demand(sync(0,GV_BTN_PRIMARY,1.f).second==0,"practice trigger cannot leak to native menu");
        for(int i=0;i<68&&room.active;i++)sync(activation,GV_BTN_PRIMARY,1.f);
        demand(!room.active&&room.draining,"all supported profiles exit");
        auto freshPress=sync(GV_BTN_PRIMARY,GV_BTN_PRIMARY,1.f);
        demand(freshPress.second==0,"held exit/trigger stays consumed");
        demand((freshPress.first&GV_BTN_PRIMARY)!=0,
               "other hand can immediately navigate without both controllers returning to neutral");
        sync(0,0);sync(0,0);demand(sync(0,GV_BTN_PRIMARY,1.f).second==1.f,"native menu input resumes");
        room.close();
        GvHand squeeze[2]{};squeeze[1].squeeze=1;squeeze[1].buttons=GV_BTN_GRIP|GV_BTN_SECONDARY;
        squeeze[0].stick[0]=.45f;S->gameBeat=clock+=16;sample(squeeze,clock);
        demand(!squeeze[1].buttons && !squeeze[1].squeeze && !squeeze[0].stick[0],"entry quarantine");
        squeeze[1].buttons=GV_BTN_GRIP|GV_BTN_PRIMARY;squeeze[1].squeeze=1;
        squeeze[1].stick[1]=.8f;squeeze[0].stick[0]=.5f;S->gameBeat=clock+=16;sample(squeeze,clock);
        demand(squeeze[1].buttons==GV_BTN_PRIMARY && !squeeze[1].squeeze && !squeeze[0].stick[0] &&
               squeeze[1].stick[1]==.8f,"fresh confirm and stick survive a held grip and a drifting other stick");
        sync(0,0);
    }
    puts("Production input filter PASS for 10 controller families, short taps, isolated practice, and held-input exit");
    rb->Unmap(0,nullptr);verifyPracticeProps(rb,fp);verifyTexturedControllers(rb,fp);verifyRemappedPracticeNavigation();practice_haptic_driver::check();
    first_steps_gpu::lastDrawAt=1000;first_steps_gpu::lastDrawFence=ownFence->GetCompletedValue()+1;
    demand(!first_steps_gpu::releaseIfIdle(4000),"active GPU fence protects room targets on exit");
    first_steps_gpu::lastDrawFence=ownFence->GetCompletedValue();demand(!first_steps_gpu::releaseIfIdle(1500),"brief tracking gap retains scene");
    demand(first_steps_gpu::releaseIfIdle(4000)&&!first_steps_gpu::eyes.sc&&!first_steps_gpu::depth&&!first_steps_gpu::tried,"completed lesson releases its large buffers and can be entered again");
    rb->Release();first_steps_panel::stop();first_steps_gpu::stop();CloseHandle(ownEv);
    cl->Release();alloc[0]->Release();ownFence->Release();queue->Release();dev->Release();adapter->Release();factory->Release();
}

