// Included inside vrin, after its configuration and gamepad translation are defined.
static std::atomic<u64> promptPadAct{0};
static void promptPhysicalPad(const XINPUT_GAMEPAD& p) {
    static std::atomic<u32> lastBits{0};
    const u32 bits=p.wButtons | (p.bLeftTrigger>96?1u<<16:0) | (p.bRightTrigger>96?1u<<17:0) |
        (promptAxes(p.sThumbLX/32768.f,p.sThumbLY/32768.f)<<18) | (promptAxes(p.sThumbRX/32768.f,p.sThumbRY/32768.f)<<22);
    if(bits&~lastBits.exchange(bits,std::memory_order_relaxed))promptPadAct.store(nowMs(),std::memory_order_relaxed);
}
static bool vrOwnsPrompts() {
    const u64 physical=promptPadAct.load(std::memory_order_relaxed);
    return !physical || promptVrAct.load(std::memory_order_relaxed)>physical;
}
static native_prompt::Route currentPromptRoute(const vrprompt::Map& map) {
    using native_prompt::Button;using vrprompt::Control;
    auto route=native_prompt::ordinary();
    auto put=[&](Button b,int h,Control c){route.slots[unsigned(b)]={h,c};};
    if(manualThird()){
        if(map.hand[0].family==vrprompt::Family::Frame && map.hand[1].family==vrprompt::Family::Frame){
            put(Button::X,1,Control::PadX);put(Button::Y,1,Control::PadY);put(Button::View,0,Control::Menu);
            put(Button::Menu,1,Control::PadMenu);put(Button::Down,0,Control::Primary);
            put(Button::Up,0,Control::PadUp);put(Button::Left,0,Control::PadLeft);put(Button::Right,0,Control::PadRight);
            if(map.hand[0].key[unsigned(Control::Shoulder)]!=vrprompt::Key::None)put(Button::LB,0,Control::Shoulder);
            if(map.hand[1].key[unsigned(Control::Shoulder)]!=vrprompt::Key::None)put(Button::RB,1,Control::Shoulder);
        }
        return route;
    }
    const bool menu=padFlatCtx(g_flatRender.load(),ui::fpBlockReason());
    if(ChoicePad::current()!=ChoicePad::Other || (!menu && activityBody())){
        // Prefer the actual right-hand face keys when bound. Keep the
        // left D-pad shortcuts available when a controller is remapped.
        const auto& r=map.hand[1];
        if(r.family==vrprompt::Family::Frame){
            if(r.key[unsigned(Control::PadX)]!=vrprompt::Key::None)put(Button::X,1,Control::PadX);
            if(r.key[unsigned(Control::PadY)]!=vrprompt::Key::None)put(Button::Y,1,Control::PadY);
            if(r.key[unsigned(Control::PadMenu)]!=vrprompt::Key::None)put(Button::Menu,1,Control::PadMenu);
        }
        return route;
    }
    if(!menu && cinematicInput())return route;
    const u32 masks[]={XB_A,XB_B,XB_X,XB_Y,XB_LB,OX_LT,XB_RB,OX_RT,XB_START,XB_BACK,0,XB_L3,0,XB_R3,XB_UP,XB_DOWN,XB_LEFT,XB_RIGHT};
    static_assert(sizeof(masks)/sizeof(*masks)==native_prompt::buttonCount);
    struct Entry{Ctl input;int h;Control control;};
    const Entry entries[]={{C_RPRIMARY,1,Control::Primary},{C_RSECONDARY,1,Control::Secondary},
        {C_LPRIMARY,0,Control::Primary},{C_LSECONDARY,0,Control::Secondary},
        {C_LMENU,0,Control::Menu},{C_RMENU,1,Control::Menu},{C_LSTICKCLICK,0,Control::StickClick},{C_RSTICKCLICK,1,Control::StickClick},
        {C_LGRIP,0,Control::Grip},{C_RGRIP,1,Control::Grip},{C_LTRIGGER,0,Control::Trigger},{C_RTRIGGER,1,Control::Trigger}};
    for(unsigned b=0;b<native_prompt::buttonCount;++b){
        if(!masks[b])continue;
        // During gameplay the blade, bow and gestures can own a native button
        // without a corresponding digital binding. Preserve authored cues there.
        route.slots[b].hand=-1;
        for(const auto &item:entries){
            u32 outputs=cfg.out[item.input].m;
            if(menu && item.input==C_LPRIMARY)outputs=cfg.menuLPrimary.m;
            if(menu && item.input==C_LSECONDARY)outputs=cfg.menuLSecondary.m;
            if(outputs&masks[b]){route.slots[b]={item.h,item.control};break;}
        }
    }
    if(menu){
        put(Button::LB,0,Control::Grip);put(Button::RB,1,Control::Grip);
        put(Button::LT,0,Control::Trigger);put(Button::RT,1,Control::Trigger);
    }else{
        const u64 now=nowMs();
        const auto offer=readAssnOffers(now);
        const bool contextual=useAnimNow(false);
        if(contextual || (assnOn.load()&&assnX.load()&&offer.first&&!offer.selecting))put(Button::X,0,Control::Primary);
        if(contextual || (assnOn.load()&&(offer.chain||offer.selecting)))put(Button::Y,0,Control::Secondary);
    }
    return route;
}

