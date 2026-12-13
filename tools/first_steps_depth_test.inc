// Compare the actual rendered pixels with just the card, just the controllers,
// and both in either depth order. Each eye is checked independently.
static void verifyDepthAndWheel(ID3D12Resource* readback,const D3D12_PLACED_SUBRESOURCE_FOOTPRINT& fp,
                                const first_steps_panel::Frame& page,const XrView (&views)[2]){
    using namespace first_steps_host;
    const unsigned w=first_steps_gpu::eyeWidth,h=first_steps_gpu::eyeHeight;
    const int parts[2]={3,3};auto card=first_steps_panel::sceneCard(page);
    demand(card.texture!=nullptr,"room has a sampleable, current instruction card");
    card.pose.orientation={0,0,0,1};card.size={1.6f,.72f};card.pose.position={0,0,-1.65f};
    const GvHand saved[2]={tracked[0],tracked[1]};
    auto draw=[&](bool hands,first_steps_gpu::Card viewCard){
        for(int side=0;side<2;++side){tracked[side]=saved[side];tracked[side].poseValid=hands?1:0;
            tracked[side].grip.p[0]=side?.13f:-.13f;tracked[side].grip.p[1]=0;tracked[side].grip.p[2]=-.70f;}
        demand(SUCCEEDED(alloc[0]->Reset())&&SUCCEEDED(cl->Reset(alloc[0],nullptr)),"reset depth fixture");
        const auto frame=first_steps_gpu::record(cl,views,true,parts,viewCard);demand(frame.drawn,"draw room depth fixture");
        auto image=first_steps_gpu::eyes.img[frame.index];auto br=barrier(image,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_SOURCE);
        cl->ResourceBarrier(1,&br);D3D12_TEXTURE_COPY_LOCATION from{image,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}},to{readback,D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT,{}};
        to.PlacedFootprint=fp;cl->CopyTextureRegion(&to,0,0,0,&from,nullptr);
        std::swap(br.Transition.StateBefore,br.Transition.StateAfter);cl->ResourceBarrier(1,&br);syncTest();::release(first_steps_gpu::eyes);
        std::vector<uint32_t> pixels(2*w*h);unsigned char* mapped=nullptr;demand(SUCCEEDED(readback->Map(0,nullptr,(void**)&mapped)),"read depth fixture");
        for(unsigned y=0;y<h;y++)memcpy(pixels.data()+2*w*y,mapped+fp.Offset+y*fp.Footprint.RowPitch,2*w*4);
        readback->Unmap(0,nullptr);return pixels;
    };
    auto distant=draw(false,card),controllers=draw(true,{}),nearControllers=draw(true,card);
    card.pose.position.z=-.35f;auto nearby=draw(false,card),hiddenControllers=draw(true,card);
    for(int eye=0;eye<2;++eye){
        unsigned overlap=0,front=0,hidden=0;
        for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++){
            const unsigned k=y*w*2+x+eye*w;
            if((controllers[k]&0xffffff)==0||(distant[k]&0xffffff)==0||controllers[k]==distant[k])continue;
            ++overlap;front+=nearControllers[k]==controllers[k];hidden+=hiddenControllers[k]==nearby[k];
        }
        std::printf("Room depth eye %d: %u overlap pixels, %u near controller, %u behind card, %ux%u, %u samples\n",eye,overlap,front,hidden,w,h,first_steps_gpu::samples);
        demand(overlap>250&&front*100>overlap*90&&hidden*100>overlap*99,"per-eye card correctly occludes only behind it");
    }
    for(int side=0;side<2;++side)tracked[side]=saved[side];
    if(const wchar_t* where=_wgetenv(L"GOTVR_TUTORIAL_SCREEN_DIR")){
        std::filesystem::create_directories(where);const auto output=std::filesystem::path(where)/L"stereo-depth-controllers.ppm";
        if(FILE* f=_wfopen(output.c_str(),L"wb")){
            fprintf(f,"P6\n%u %u\n255\n",2*w,h);
            for(auto rgba:nearControllers){unsigned char rgb[3]={(unsigned char)rgba,(unsigned char)(rgba>>8),(unsigned char)(rgba>>16)};fwrite(rgb,1,3,f);}
            fclose(f);
        }
    }
    ov::St practice{};practice.wheelOpen=1;practice.hand=0;practice.n=4;practice.sel=2;
    strcpy(practice.names[0],"Photo mode");strcpy(practice.names[1],"Call horse");strcpy(practice.names[2],"Game menu");strcpy(practice.names[3],"Play flute");
    demand(ov::wantDraw(10000,&practice)&&ov::cur.wheelOpen&&ov::cur.sel==2,"real gameplay wheel accepts the game menu sector in tutorial");ov::draw(10000);GdiFlush();
    std::vector<uint32_t> wheelPixels(ov::HALF*ov::H);
    for(unsigned y=0;y<ov::H;y++)memcpy(wheelPixels.data()+y*ov::HALF,ov::px+y*ov::W,ov::HALF*4);
    S->ovWheelOpen=1;S->ovWheelN=4;S->ovWheelSel=2;S->ovWheelHand=0;memcpy(S->ovWheelName,practice.names,sizeof practice.names);
    ov::wantDraw(10000);ov::draw(10000);GdiFlush();unsigned visible=0;
    for(unsigned y=0;y<ov::H;y++)for(unsigned x=0;x<ov::HALF;x++){
        const auto pixel=ov::px[y*ov::W+x];demand(pixel==wheelPixels[y*ov::HALF+x],"tutorial wheel matches gameplay image exactly");visible+=(pixel&0xffffff)!=0;
    }
    demand(visible>1000,"real wheel art and item labels are visible");S->ovWheelOpen=0;
    printf("Wheel matches gameplay across %u pixels, %u visible\n",ov::HALF*ov::H,visible);
}

namespace practice_haptic_driver {
static bool held=false;static unsigned delivered=0,stops=0;static float amp=0;static XrDuration duration=0;
static XrResult XRAPI_CALL sync(XrSession,const XrActionsSyncInfo*){return XR_SUCCESS;}
static XrResult XRAPI_CALL boolean(XrSession,const XrActionStateGetInfo*,XrActionStateBoolean* out){out->isActive=0;return XR_SUCCESS;}
static XrResult XRAPI_CALL scalar(XrSession,const XrActionStateGetInfo* action,XrActionStateFloat* out){
    // Touch exposes squeeze/value. The Index-only force action is unbound.
    out->isActive=action->action!=xin::act[xin::A_SQZFORCE];out->currentState=held&&action->action==xin::act[xin::A_SQUEEZE]&&action->subactionPath==2?1.f:0.f;return XR_SUCCESS;
}
static XrResult XRAPI_CALL stick(XrSession,const XrActionStateGetInfo*,XrActionStateVector2f* out){out->isActive=1;return XR_SUCCESS;}
static XrResult XRAPI_CALL pose(XrSession,const XrActionStateGetInfo*,XrActionStatePose* out){out->isActive=1;return XR_SUCCESS;}
static XrResult XRAPI_CALL locate(XrSpace space,XrSpace,XrTime,XrSpaceLocation* loc){
    const auto p=space==xin::gripSp[1]||space==xin::aimSp[1]?first_steps_host::room.gear.alongRail(.11f):first_steps::Point{-.5f,-.6f,.4f};
    loc->pose.position={p.x,p.y,p.z};loc->pose.orientation={0,0,0,1};loc->locationFlags=15;return XR_SUCCESS;
}
static XrResult XRAPI_CALL apply(XrSession,const XrHapticActionInfo* hand,const XrHapticBaseHeader* feedback){
    demand(hand->subactionPath==2&&hand->action==xin::act[xin::A_HAPTIC],"hilt event delivered only to physical right output");
    auto* pulse=(const XrHapticVibration*)feedback;++delivered;amp=pulse->amplitude;duration=pulse->duration;return XR_SUCCESS;
}
static XrResult XRAPI_CALL stop(XrSession,const XrHapticActionInfo*){++stops;return XR_SUCCESS;}
static void check(){
    using namespace first_steps_host;
    xin::ready=true;xin::profDirty=false;xin::sCurProf=nullptr;xin::set=(XrActionSet)(uintptr_t)4;
    xin::handPath[0]=1;xin::handPath[1]=2;for(int n=0;n<xin::A_N;n++)xin::act[n]=(XrAction)(uintptr_t)(100+n);
    for(int h=0;h<2;h++){xin::gripSp[h]=(XrSpace)(uintptr_t)(10+h);xin::aimSp[h]=(XrSpace)(uintptr_t)(20+h);}
    xin::sSync=sync;xin::sBool=boolean;xin::sFloat=scalar;xin::sVec2=stick;xin::sPose=pose;xrLocateSpace_=locate;
    xin::sHapOn=apply;xin::sHapOff=stop;xin::hapMult=1;xin::hapSuspended=false;
    room={};room.active=true;room.page(first_steps::Lesson::Draw);titleAllowed=panelVisible=cfg.enabled=true;renderFailed=false;
    rawHead={};rawHead.orientation.w=1;bodyOrigin=origin;bodyRightX=1;bodyRightZ=0;relativeItems=false;
    vrprompt::current={};for(int h=0;h<2;h++){vrprompt::current.map.hand[h].family=Family::Touch;vrprompt::current.bind(h,Control::Secondary,h?vrprompt::Key::B:vrprompt::Key::Y);}
    auto frame=[](bool focused=true){S->gameBeat=S->padPollMs=GetTickCount64();xin::frame(100000,focused,[](auto commit){commit();});};
    S->hapLevel[0]=S->hapLevel[1]=1;held=false;frame();demand(!delivered,"regular title/menu rumble does not leak into the VR lesson");
    held=true;frame();
    if(delivered!=1||amp!=1.f||duration!=120000000)
        std::fprintf(stderr,"Haptic routing: events=%u, amplitude=%.2f, ms=%lld; room=%d neutral=%d hilt=%d, squeeze=%.2f pose=%d suspend=%d, offset=%.2f cm\n",
            delivered,amp,(long long)(duration/1000000),room.active,room.fresh,room.gear.blade.onHilt,tracked[1].squeeze,tracked[1].poseValid,xin::hapSuspended,room.gear.blade.dHilt);
    demand(delivered==1&&amp==1.f&&duration==120000000,"tracked hilt grip reaches xrApplyHapticFeedback at native duration and amplitude");
    frame();demand(delivered==1,"holding hilt never reissues physical pulse");frame(false);frame();demand(stops>0,"focus loss stops the active haptic");
    xin::ready=false;S->hapLevel[0]=S->hapLevel[1]=0;
    printf("OpenXR production dispatch PASS: right hilt grab %.2f, %lld ms; title rumble isolated, held input not replayed, focus loss stops output\n",amp,(long long)(duration/1000000));
}
}
