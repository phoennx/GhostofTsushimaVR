// Exercises the same GDI surface and controller lookup used by the two-eye XR
// composition layer. Optional image exports are useful during layout reviews.
static void practiceImage(const wchar_t* name,int height){
    wchar_t directory[MAX_PATH]{};
    if(!GetEnvironmentVariableW(L"GOTVR_PRACTICE_SHOTS",directory,MAX_PATH))return;
    std::wstring path=std::wstring(directory)+L"\\"+name+L".bmp";
    FILE *f=_wfopen(path.c_str(),L"wb");demand(f!=nullptr,"open requested practice image export");
    using namespace first_steps_panel;
    GdiFlush();
    BITMAPINFOHEADER info{};info.biSize=sizeof info;info.biWidth=width;info.biHeight=-height;
    info.biPlanes=1;info.biBitCount=32;info.biSizeImage=width*height*4;
    BITMAPFILEHEADER header{};header.bfType=0x4d42;header.bfOffBits=sizeof header+sizeof info;
    header.bfSize=header.bfOffBits+info.biSizeImage;
    demand(fwrite(&header,sizeof header,1,f)==1&&fwrite(&info,sizeof info,1,f)==1&&
           fwrite(pixels,4,size_t(width)*height,f)==size_t(width)*height,"export complete practice pixels");
    fclose(f);
}
// Emulate only the three OpenXR source-query calls. Profile identification,
// remap handling, source aliases, per-hand labels and panel logic are production.
namespace practiceBindings {
struct Device {const char *profile;const char *name;};
static const xin::Profile *profile[2]{};
static const char *hardware[2]{},*replacement[2][xin::A_N]{};
static bool opaque[2][xin::A_N]{};
static const char *sides[2]={"Left Hand","Right Hand"},*opaqueSide=nullptr,*component="custom lever";
static const char *source(int h,int act){
    if(replacement[h][act])return replacement[h][act];
    const auto *p=profile[h];if(p)for(int j=0;j<p->n;++j){
        const auto &b=p->b[j];if(b.act==act&&(b.hand==h||b.hand==2))return b.path;
    }
    return "";
}
static XrResult XRAPI_PTR enumerate(XrSession,const XrBoundSourcesForActionEnumerateInfo *info,uint32_t cap,uint32_t *n,XrPath *out){
    const auto a=static_cast<int>(reinterpret_cast<uintptr_t>(info->action))-1;*n=0;
    if(a<0||a>=xin::A_N)return XR_ERROR_HANDLE_INVALID;
    for(int h=0;h<2;++h)if(*source(h,a)){if(*n>=cap)return XR_ERROR_SIZE_INSUFFICIENT;out[(*n)++]=1+2*a+h;}
    return XR_SUCCESS;
}
static XrResult XRAPI_PTR path(XrInstance,XrPath id,uint32_t cap,uint32_t *n,char *out){
    const int h=(id-1)%2,a=(id-1)/2;
    if(opaque[h][a])return XR_ERROR_PATH_INVALID;
    std::string full=std::string(h?"/user/hand/right":"/user/hand/left")+source(h,a);
    *n=static_cast<uint32_t>(full.size()+1);if(*n>cap)return XR_ERROR_SIZE_INSUFFICIENT;
    std::memcpy(out,full.c_str(),*n);return XR_SUCCESS;
}
static XrResult XRAPI_PTR localized(XrSession,const XrInputSourceLocalizedNameGetInfo *i,uint32_t cap,uint32_t *n,char *out){
    const int h=(i->sourcePath-1)%2,a=(i->sourcePath-1)/2;
    const char *t=(i->whichComponents&XR_INPUT_SOURCE_LOCALIZED_NAME_INTERACTION_PROFILE_BIT)?hardware[h]:
        (i->whichComponents&XR_INPUT_SOURCE_LOCALIZED_NAME_USER_PATH_BIT)?(opaque[h][a]&&opaqueSide?opaqueSide:sides[h]):component;
    *n=static_cast<uint32_t>(std::strlen(t)+1);if(*n>cap)return XR_ERROR_SIZE_INSUFFICIENT;
    std::memcpy(out,t,*n);return XR_SUCCESS;
}
static void use(Device left,Device right,const char *system=""){
    const auto oldEnum=xin::promptSources;const auto oldPath=xin::sPathToStr;const auto oldLoc=xin::promptLocalized;
    XrAction actions[xin::A_N];std::memcpy(actions,xin::act,sizeof actions);
    char previous[sizeof xin::promptSystem];std::memcpy(previous,xin::promptSystem,sizeof previous);
    std::snprintf(xin::promptSystem,sizeof xin::promptSystem,"%s",system);
    char paths[2][XR_MAX_PATH_LENGTH]{};
    for(int h=0;h<2;++h){
        const auto device=h?right:left;hardware[h]=device.name;profile[h]=nullptr;
        std::snprintf(paths[h],sizeof paths[h],"%s",device.profile);
        for(const auto &p:xin::kProfiles)if(!std::strcmp(p.path,paths[h])){profile[h]=&p;break;}
    }
    for(int a=0;a<xin::A_N;++a)xin::act[a]=reinterpret_cast<XrAction>(uintptr_t(a+1));
    xin::promptSources=enumerate;xin::sPathToStr=path;xin::promptLocalized=localized;
    xin::refreshPrompts(paths);
    xin::promptSources=oldEnum;xin::sPathToStr=oldPath;xin::promptLocalized=oldLoc;
    std::memcpy(xin::act,actions,sizeof actions);std::memcpy(xin::promptSystem,previous,sizeof previous);
}
}
static void verifyPracticeCards(){
    using namespace first_steps_host;using namespace first_steps_panel;using vrprompt::Key;
    auto prevRoom=room;auto prevMap=vrprompt::current;const auto prevWheel=wheel,prevHud=hud;
    const auto prevConfig=cfg;
    wchar_t face[LF_FACESIZE]{};auto old=SelectObject(dc,card::titleFont);
    GetTextFaceW(dc,LF_FACESIZE,face);SelectObject(dc,old);
    std::printf("Tutorial display face: %ls (shipped font registered: %d)\n",face,card::privateFont!=nullptr);
    demand(!card::privateFont||std::wstring(face).find(L"Shippori Mincho")!=std::wstring::npos,
           "packaged launcher display face is selected when registered");
    unsigned count=0;
    struct Hardware{practiceBindings::Device d;Family family;const char *system;Key left,right;};
    const Hardware profiles[]={
        {{"/interaction_profiles/oculus/touch_controller","Touch"},Family::Touch,"Quest 2",Key::Y,Key::B},
        {{"/interaction_profiles/meta/touch_controller_quest_2","Touch"},Family::Touch,"Quest 2",Key::Y,Key::B},
        {{"/interaction_profiles/meta/touch_plus_controller","Touch Plus"},Family::Touch,"Quest 3",Key::Y,Key::B},
        {{"/interaction_profiles/meta/touch_pro_controller","Touch Pro"},Family::Touch,"Quest Pro",Key::Y,Key::B},
        {{"/interaction_profiles/meta/touch_controller_plus","Touch Plus"},Family::Touch,"",Key::Y,Key::B},
        {{"/interaction_profiles/facebook/touch_controller_pro","Touch Pro"},Family::Touch,"",Key::Y,Key::B},
        {{"/interaction_profiles/valve/index_controller","Index"},Family::Index,"Bigscreen Beyond 2",Key::B,Key::B},
        {{"/interaction_profiles/oculus/touch_controller","Touch"},Family::Sense,"SteamVR/OpenXR : playstation_vr2",Key::Triangle,Key::Circle},
        {{"/interaction_profiles/valve/frame_controller_valve","Frame"},Family::Frame,"",Key::PadUp,Key::B},
        {{"/interaction_profiles/htc/vive_controller","Vive"},Family::Vive,"",Key::Menu,Key::Menu},
        {{"/interaction_profiles/microsoft/motion_controller","Motion Controller"},Family::Wmr,"",Key::Menu,Key::Menu},
        {{"/interaction_profiles/hp/mixed_reality_controller","HP"},Family::Reverb,"",Key::Y,Key::B},
        {{"/interaction_profiles/bytedance/pico4_controller","Pico"},Family::Pico,"",Key::Y,Key::B},
        {{"/interaction_profiles/khr/simple_controller","Simple"},Family::Simple,"",Key::Menu,Key::Menu},
        {{"/interaction_profiles/valve/index_controller","Pimax Crystal Controller"},Family::Pimax,"",Key::Y,Key::B}};
    for(const auto &hardware:profiles){
        const auto family=hardware.family;
        practiceBindings::use(hardware.d,hardware.d,hardware.system);
        demand(vrprompt::profileFamily(0)==family&&vrprompt::profileFamily(1)==family,"runtime-derived per-hand family");
        demand(prompt(0,navigation(0)).key==hardware.left&&prompt(1,navigation(1)).key==hardware.right,"runtime profile physical menu buttons");
        room={};first_steps_panel::Page p=content();demand(!p.title.empty()&&card::paint(p),"bound title invitation");
        if(family==Family::Touch)practiceImage(L"01-invitation",inviteHeight);
        if(family==Family::Sense)practiceImage(L"02-psvr2-invitation",inviteHeight);
        room.active=true;
        for(unsigned lesson=0;lesson<=unsigned(Lesson::Finish);++lesson){
            room.page(Lesson(lesson));
            for(unsigned phase=0;phase<6;++phase){
                room.phase=phase;room.gear.archery.bowSt=phase%2?bow::B_HELD:bow::B_AWAY;
                room.gear.katana.needSheathHand=phase%2;room.twoHandHeavy=phase%2;
                auto page=content();const bool readable=card::paint(page);
                if(!readable)std::printf("Oversized instruction: lesson %u phase %u, profile %u\n",lesson,phase,unsigned(family));
                demand(!page.title.empty()&&!page.description.empty()&&readable,"all lessons fit at primary reading size");
                ++count;
                if(room.lesson==Lesson::CombatHud){
                    demand(page.informational&&page.back&&page.skip&&!page.disabled&&page.navigation[1].key==hardware.right,
                           "forearm HUD uses this controller's Back and Next bindings");
                    demand(page.description.find(L"left forearm")!=std::wstring::npos&&page.description.find(L"health")!=std::wstring::npos&&
                           page.description.find(L"Resolve")!=std::wstring::npos&&card::measure(card::noteFont,page.note)<=width-98,
                           "combat HUD panel identifies both resources and fits the card");
                }
                if(family==Family::Touch&&room.lesson==Lesson::Draw&&phase==0)practiceImage(L"03-katana",height);
                if(family==Family::Sense&&room.lesson==Lesson::Standoff&&phase==3)practiceImage(L"04-standoff-cue",height);
                if(family==Family::Index&&room.lesson==Lesson::Arrow&&phase==3)practiceImage(L"05-index-arrow",height);
                if(family==Family::Simple&&room.lesson==Lesson::Draw&&phase==0){
                    demand(page.disabled&&page.skip&&prompt(0,Control::Grip).label.empty(),"unbound grip never manufactures a button");practiceImage(L"06-unbound",height);
                }
                if((room.lesson==Lesson::Scabbard||room.lesson==Lesson::BloodWipe)&&!page.disabled&&!page.note.empty())
                    demand(card::measure(card::noteFont,page.note)<=width-98,"katana tips fit without ellipsis");
                if(family==Family::Touch&&room.lesson==Lesson::Scabbard&&phase==2)
                    demand(page.note.find(L"very quick up-and-down flick")!=std::wstring::npos&&!page.informational,"sheath flick stays a note on the carried draw step");
                if(room.lesson==Lesson::BloodWipe&&!page.disabled)
                    demand(page.informational&&page.skip&&page.description.find(L"left sleeve")!=std::wstring::npos&&
                           page.description.find(L"elbow")!=std::wstring::npos&&
                           (page.description+page.note).find(L"flick")==std::wstring::npos,
                           "wipe page describes sleeve contact only and allows Next");
                if(room.lesson==Lesson::Scabbard&&phase==1){
                    const auto leftGrip=prompt(0,Control::Grip),leftTrigger=prompt(0,Control::Trigger);
                    if(!leftGrip.label.empty()&&!leftTrigger.label.empty())
                        demand(page.hands[0].key==leftGrip.key&&page.additional[0].key==leftTrigger.key,
                               "scabbard pickup shows the current controller's left grip and trigger");
                    else demand(page.disabled,"do not advertise an unavailable scabbard control");
                }
                if(family==Family::Sense&&room.lesson==Lesson::Defense&&phase<3){
                    if(!phase)demand(page.hands[1].key==Key::R1&&!page.informational,"block requires the held katana without a button for defense");
                    else demand(page.informational&&page.skip&&page.navigation[1].key==Key::Circle,"parry explanation advances using current right binding");
                    if(!phase)practiceImage(L"09-block",height);if(phase==1)practiceImage(L"10-parry",height);if(phase==2)practiceImage(L"11-perfect-parry",height);
                }
                if(family==Family::Vive&&room.lesson==Lesson::Move&&phase==0){
                    demand(page.hands[0].key==Key::Pad&&page.description.find(L"stick")==std::wstring::npos,"trackpad motion has accurate prompts");
                    practiceImage(L"07-trackpad",height);
                }
            }
            if(family==Family::Touch&&room.lesson==Lesson::Draw){
                room.success=true;auto page=content();demand(page.success&&card::paint(page),"accepted action appears");practiceImage(L"08-complete",height);
            }
        }
        if(family==Family::Sense){
            demand(prompt(0,Control::Secondary).key==Key::Triangle&&prompt(1,Control::Secondary).key==Key::Circle,"left and right PSVR2 face glyphs");
        }
        if(family==Family::Touch){
            room.page(Lesson::Wheel);wheel={0,Control::Secondary,false};auto page=content();
            demand(!page.back&&page.skip,"left navigation reserved for current custom bound exercise");
            wheel={1,Control::Secondary,false};page=content();demand(page.back&&!page.skip,"right navigation reserved for current custom bound exercise");
            wheel=prevWheel;room.page(Lesson::Standoff);cfg.standoff=false;page=content();
            demand(page.disabled&&!page.cue&&card::paint(page),"disabled standoff explains how to continue");
            cfg.standoff=true;cfg.standoffWheel=true;page=content();
            demand(page.disabled&&!page.cue&&page.description.find(L"weapon wheel")!=std::wstring::npos&&card::paint(page),
                   "a remapped left trigger explains why it cannot challenge");
            cfg=prevConfig;
        }
    }
    // Both hands can report the same compatibility profile on a mixed SteamVR setup.
    const auto touchAlias=profiles[0].d.profile;
    room.active=true;room.page(Lesson::Defense);room.phase=1;
    practiceBindings::use({touchAlias,"Meta Quest Touch Plus Controller"},{touchAlias,"PlayStation VR2 Sense Controller"},profiles[7].system);
    auto questSense=content();
    demand(questSense.navigation[0].key==Key::Y&&questSense.navigation[1].key==Key::Circle&&
           first_steps_controller_model::choose(touchAlias,xin::promptController[0],vrprompt::profileFamily(0),profiles[7].system)==first_steps_controller_model::TouchPlus,
           "named Touch Plus and Sense each show their own physical buttons and hardware");
    practiceBindings::use({touchAlias,"Valve Index Controller"},{touchAlias,"PlayStation VR2 Sense Controller"},profiles[7].system);
    room.active=true;room.page(Lesson::Defense);room.phase=1;
    auto split=content();
    demand(split.navigation[0].label==L"Left B"&&split.navigation[1].key==Key::Circle,
           "mixed controllers keep their physical legends behind the same Touch alias");
    using namespace first_steps_controller_model;
    demand(driver(touchAlias,xin::promptController[0],vrprompt::profileFamily(0))==Driver::None&&
           choose(touchAlias,xin::promptController[0],vrprompt::profileFamily(0),profiles[7].system)==Index&&
           driver(touchAlias,xin::promptController[1],vrprompt::profileFamily(1))==Driver::Sense,
           "controller models agree with the bound physical hand even on a PSVR2 headset");
    const auto pressed=[](int h,uint32_t btns,float trigger=0.f,float grip=0.f){
        GvHand sample{};sample.buttons=btns;sample.trigger=trigger;sample.squeeze=grip;
        return first_steps_controller_parts::pressed(h,sample,secondaryMask(h,sample));
    };
    practiceBindings::use(profiles[9].d,profiles[9].d);
    demand(meshPart(0,Control::Secondary)==6&&pressed(0,GV_BTN_SECONDARY)==(1u<<6),
           "pressing the Vive upper action lights its real menu button");
    practiceBindings::replacement[1][xin::A_PRIMARY]="/input/trigger/value";
    practiceBindings::use(profiles[0].d,profiles[0].d);
    demand(meshPart(1,Control::Primary)==2&&pressed(1,GV_BTN_PRIMARY)==(1u<<2),
           "custom face action bound to the trigger lights that trigger only");
    practiceBindings::replacement[1][xin::A_PRIMARY]="/input/custom_lever/click";
    practiceBindings::use(profiles[0].d,profiles[0].d);
    demand(meshPart(1,Control::Primary)==-1&&!pressed(1,GV_BTN_PRIMARY),
           "a named custom input without model geometry never lights an unrelated face button");
    practiceBindings::replacement[1][xin::A_PRIMARY]=nullptr;
    practiceBindings::use(profiles[8].d,profiles[8].d);
    demand(meshPart(0,Control::Primary)==5&&pressed(0,GV_BTN_FRAME_PAD|GV_BTN_PRIMARY|(2u<<16))==(1u<<5)&&
           pressed(0,GV_BTN_FRAME_PAD|GV_BTN_SECONDARY|(4u<<16))==(1u<<5),
           "all physical Frame directions highlight the one left d-pad mesh");
    demand(pressed(1,GV_BTN_FRAME_PAD|GV_BTN_SECONDARY|(0x4000u<<16))==(1u<<7)&&
           pressed(1,GV_BTN_FRAME_PAD|GV_BTN_SECONDARY|(0x8000u<<16))==(1u<<8)&&
           pressed(1,GV_BTN_FRAME_PAD|GV_BTN_SECONDARY|(0x2000u<<16))==(1u<<5)&&
           pressed(1,GV_BTN_FRAME_PAD|(0x200u<<16))==(1u<<9),
           "Frame X Y B and bumper light separate physical meshes without a ghost B press");
    practiceBindings::use(profiles[7].d,profiles[6].d,profiles[7].system);
    room.active=true;room.page(Lesson::Defense);room.phase=1;
    auto mixed=content();demand(mixed.navigation[0].key==Key::Triangle&&mixed.navigation[1].label==L"Right B","mixed Sense and Index use independent symbols and hands");
    practiceBindings::replacement[1][xin::A_TRIGGER]="/input/extra_lever/click";
    practiceBindings::use(profiles[0].d,profiles[0].d);room.page(Lesson::Heavy);auto custom=content();
    demand(!custom.disabled&&custom.hands[1].label==L"Right custom lever"&&custom.part[1]==-1&&custom.description.find(L"trigger")==std::wstring::npos,
           "localized custom binding uses its real name without suggesting the wrong physical control");
    practiceBindings::replacement[1][xin::A_TRIGGER]=nullptr;
    room.page(Lesson::Wheel);room.phase=1;wheel={1,Control::Secondary,false};auto combined=content();
    demand(combined.hands[1].key==Key::B&&combined.additional[1].key==Key::Stick&&!combined.skip,"remapped same-hand wheel shows both required controls");
    practiceBindings::use({"",""},{"",""});room={};demand(content().title.empty(),"unbound controllers do not advertise an imaginary invitation");
    practiceBindings::sides[0]="main gauche";practiceBindings::sides[1]="main droite";
    practiceBindings::opaque[1][xin::A_TRIGGER]=true;
    practiceBindings::use(profiles[0].d,profiles[0].d);room.active=true;room.page(Lesson::Heavy);
    auto opaque=content();demand(!opaque.disabled&&opaque.hands[1].label==L"Right custom lever"&&opaque.part[1]==-1,"opaque localized source resolves its hand using the runtime language");
    practiceBindings::opaque[0][xin::A_SECONDARY]=true;practiceBindings::component="Y button";
    practiceBindings::use(profiles[7].d,profiles[7].d,profiles[7].system);
    demand(prompt(0,Control::Secondary).key==Key::Triangle,"recognized localized face label recovers PSVR2 art from the opaque Touch binding");
    practiceBindings::opaqueSide="unidentified controller";
    practiceBindings::use(profiles[0].d,profiles[0].d);auto unknown=content();
    demand(unknown.disabled&&prompt(1,Control::Trigger).label.empty(),"unassignable bound source cannot fabricate a suggested trigger");
    practiceBindings::opaque[0][xin::A_SECONDARY]=practiceBindings::opaque[1][xin::A_TRIGGER]=false;
    practiceBindings::opaqueSide=nullptr;practiceBindings::component="custom lever";practiceBindings::sides[0]="Left Hand";practiceBindings::sides[1]="Right Hand";
    char fallback[2][XR_MAX_PATH_LENGTH]{};for(int h=0;h<2;++h)std::snprintf(fallback[h],sizeof fallback[h],"%s",profiles[0].d.profile);
    auto enumBefore=xin::promptSources;xin::promptSources=nullptr;xin::refreshPrompts(fallback);xin::promptSources=enumBefore;
    demand(prompt(0,Control::Secondary).key==Key::Y&&prompt(1,Control::Trigger).key==Key::Trigger,"suggested profile still works if enumeration is unavailable");
    room=prevRoom;vrprompt::current=prevMap;wheel=prevWheel;hud=prevHud;cfg=prevConfig;
    std::printf("Tutorial cards PASS: %u lesson/profile/phase combinations; fallback and registered title font; physical symbols, custom navigation and readable instructions.\n",count);
}
struct TutorialPanelReadback{
    ID3D12Resource *buffer=nullptr;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
    int rows=0;
    void copy(const first_steps_panel::Frame &f){
        using namespace first_steps_panel;
        rows=f.page.active?height:inviteHeight;
        auto *image=sc.img[f.index];const auto d=image->GetDesc();UINT64 bytes=0;
        dev->GetCopyableFootprints(&d,0,1,0,&footprint,nullptr,nullptr,&bytes);
        D3D12_RESOURCE_DESC buf{};buf.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;buf.Width=bytes;
        buf.Height=buf.DepthOrArraySize=buf.MipLevels=1;buf.SampleDesc.Count=1;buf.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_READBACK;
        demand(SUCCEEDED(dev->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&buf,D3D12_RESOURCE_STATE_COPY_DEST,nullptr,
            IID_PPV_ARGS(&buffer))),"readback for independent prompt image");
        auto br=barrier(image,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_SOURCE);cl->ResourceBarrier(1,&br);
        D3D12_TEXTURE_COPY_LOCATION source{image,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,{}},
                 dest{buffer,D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT,{}};dest.PlacedFootprint=footprint;
        D3D12_BOX box{0,0,0,width,UINT(rows),1};cl->CopyTextureRegion(&dest,0,0,0,&source,&box);
        std::swap(br.Transition.StateBefore,br.Transition.StateAfter);cl->ResourceBarrier(1,&br);
    }
    void verify(){
        using namespace first_steps_panel;
        unsigned char *bytes=nullptr;demand(SUCCEEDED(buffer->Map(0,nullptr,(void**)&bytes)),"map prompt image");
        const bool swap=typeless(sc.fmt)!=DXGI_FORMAT_B8G8R8A8_TYPELESS;
        for(int y=0;y<rows;y++){
            const unsigned *row=(const unsigned*)(bytes+footprint.Offset+y*footprint.Footprint.RowPitch);
            for(int x=0;x<width;x++){
                unsigned p=pixels[y*width+x];if(swap)p=((p&255)<<16)|(p&0xff00)|((p>>16)&255);
                demand(row[x]==(p|0xff000000u),"GPU prompt pixels and headset format agree");
            }
        }
        buffer->Unmap(0,nullptr);buffer->Release();buffer=nullptr;
    }
};
