#pragma once
#include "first_steps.h"
#include "world_scale.h"
#include "grip_relative.h"
#include "vr_combat_difficulty.h"
#include "camera_height.h"
#include "controller_prompts.h"
#include <algorithm>
#include <string>

namespace first_steps_host {
using first_steps::Lesson;
using vrprompt::Control;
using vrprompt::Family;
static first_steps::State room;
static bool titleAllowed=false,panelVisible=false,renderFailed=false;
static GvHand tracked[2]{};
static first_steps::Sample posed{};
static first_steps::Rotation bodyOrientation{};
static XrPosef rawHead{};
static uint32_t origin=0,bodyOrigin=0;
static grip_relative::Trim bareBase{},bareNow{};static bool relativeItems=false;
static char wheelNames[8][24]={"Photo mode","Call horse","Game menu","Play flute"};
static float bodyRightX=1,bodyRightZ=0;
static bool tapPending=false;
static uint64_t replayUntil=0;
static uint32_t replayMask=0;

struct Binding {int hand=-1;Control button=Control::Primary;bool nearHead=false;};
static Binding wheel{0,Control::Primary},hud{0,Control::Trigger,true};
struct Config {bool loaded=false,enabled=true,bow=true,side=true,back=true,heaven=true,dance=true,flame=true,ghost=true,standoff=true,standoffWheel=false;} cfg;
static bool hasToken(const wchar_t *value,const wchar_t *token){
    const size_t n=wcslen(token);
    for(const wchar_t *p=value;*p;){while(*p=='+'||*p==' ')++p;const wchar_t *e=p;while(*e&&*e!='+'&&*e!=' ')++e;
        if(size_t(e-p)==n&&!_wcsnicmp(p,token,n))return true;p=e;}
    return false;
}
static void loadConfig(){
    if(cfg.loaded)return;
    cfg.loaded=true;
    wchar_t ini[MAX_PATH];swprintf(ini,MAX_PATH,L"%ls\\gotvr.ini",g_dir);
    auto flag=[&](const wchar_t* sec,const wchar_t* key){return GetPrivateProfileIntW(sec,key,1,ini)!=0;};
    auto value=[&](const wchar_t* sec,const wchar_t* key,const wchar_t* def,float lo,float hi){
        wchar_t raw[48];GetPrivateProfileStringW(sec,key,def,raw,48,ini);float v=(float)_wtof(raw);
        return std::isfinite(v)&&v>=lo&&v<=hi?v:(float)_wtof(def);};
    cfg.enabled=flag(L"controls",L"enabled");cfg.bow=flag(L"controls",L"bow");
    cfg.side=flag(L"controls",L"throw");cfg.back=cfg.side&&flag(L"controls",L"throw_gadgets");
    cfg.heaven=flag(L"gotvr",L"mythic_moves")&&flag(L"gotvr",L"heavenly_strike");
    cfg.dance=flag(L"gotvr",L"mythic_moves")&&flag(L"gotvr",L"dance_of_wrath");
    cfg.flame=flag(L"gotvr",L"flame_gesture");cfg.ghost=flag(L"gotvr",L"ghost_vr");
    room.twoHandHeavy=GetPrivateProfileIntW(L"gotvr",L"sword_heavy_two_hands",0,ini)!=0;
    room.chargeMs=(unsigned)value(L"gotvr",L"sword_heavy_charge_ms",L"450",0,6000);
    room.chargeDrift=.01f*value(L"gotvr",L"sword_heavy_charge_move_cm",L"35",0,150);
    room.wheelMs=(unsigned)value(L"controls",L"wheel_hold_ms",L"300",100,1500);
    room.headRadius=value(L"controls",L"hand_at_head_m",L"0.22",.08f,.5f);
    cfg.standoff=flag(L"gotvr",L"mythic_moves")&&flag(L"gotvr",L"standoff_vr")&&flag(L"controls",L"standoff_left_trigger");
    auto &gear=room.gear;
    auto number=[&](const wchar_t *section,const wchar_t *key,float fallback,float lo,float hi){
        wchar_t raw[64];GetPrivateProfileStringW(section,key,L"",raw,64,ini);
        const float v=world_scale::finiteProfileNumber(raw,fallback);
        return v>=lo&&v<=hi?v:fallback;
    };
    auto game=[&](const wchar_t *key,float fallback,float lo,float hi){return number(L"gotvr",key,fallback,lo,hi);};
    auto controls=[&](const wchar_t *key,float fallback,float lo,float hi){return number(L"controls",key,fallback,lo,hi);};
    wchar_t unitText[48];GetPrivateProfileStringW(L"gotvr",L"units_per_m",L"100",unitText,48,ini);
    gear.nativeUnits=world_scale::legacyUnitsPerMetre(unitText);
    gear.worldScale=game(L"world_scale",1,.5f,2);
    gear.eyeOffset=.01f*camera_height::playerOffsetCm(game(L"player_height_cm",0,0,230),gear.worldScale);
    gear.eyeForward=game(L"fp_eye_forward_cm",3,-40,60);gear.eyeLeft=game(L"fp_eye_left_cm",-3,-30,30);
    gear.eyeUp=game(L"fp_eye_up_cm",0,-60,40);
    auto trim=[&](bool baseline,const grip_relative::Trim& def){
        auto field=[&](const wchar_t* play,const wchar_t* base,float d,float lo,float hi){return game(baseline?base:play,d,lo,hi);};
        return grip_relative::Trim{field(L"fp_hand_pitch_deg",L"grip_base_pitch_deg",def.pitch,-180,180),
            field(L"fp_hand_yaw_deg",L"grip_base_yaw_deg",def.yaw,-180,180),field(L"fp_hand_roll_deg",L"grip_base_roll_deg",def.roll,-180,180),
            field(L"fp_hand_back_cm",L"grip_base_back_cm",def.back,-10,20),field(L"fp_hand_up_cm",L"grip_base_up_cm",def.up,-10,10),
            field(L"fp_hand_side_cm",L"grip_base_side_cm",def.side,-10,10)};};
    relativeItems=GetPrivateProfileIntW(L"gotvr",L"grip_relative",0,ini)!=0;
    bareNow=trim(false,{0,0,0,7,3,0});bareBase=trim(true,bareNow);
    gear.bladePitch=game(L"sword_blade_pitch_deg",0,-180,180);gear.bladeSign=game(L"sword_blade_sign",0,-1,1);
    gear.bladeForward=GetPrivateProfileIntW(L"gotvr",L"sword_blade_forward",1,ini)!=0;
    gear.capturedSword=GetPrivateProfileIntW(L"gotvr",L"sword_drawrot_ok",0,ini)!=0;
    if(gear.capturedSword){
        for(int i=0;i<9;++i){
            wchar_t key[40],raw[48];swprintf(key,40,L"sword_drawrot_%d",i);
            GetPrivateProfileStringW(L"gotvr",key,L"",raw,48,ini);wchar_t* end=nullptr;
            const float v=wcstof(raw,&end);if(end==raw||!std::isfinite(v)||std::fabs(v)>1.1f)gear.capturedSword=false;
            gear.drawnRotation[i]=v;
        }
        const auto* a=gear.drawnRotation;
        for(int r=0;r<3;r++)for(int c=0;c<3;c++){
            float v=0;for(int k=0;k<3;k++)v+=a[3*r+k]*a[3*c+k];
            if(std::fabs(v-(r==c?1.f:0.f))>.05f)gear.capturedSword=false;
        }
    }
    gear.supportGapMs=std::clamp(GetPrivateProfileIntW(L"gotvr",L"sword_two_hand_gap_ms",300,ini),0u,2000u);
    gear.strikeConfig.minSpeed=game(L"sword_hit_min_speed",1.8f,0,100);
    gear.strikeConfig.minTravelCm=game(L"sword_hit_min_travel_cm",14.f,0,300);
    gear.strikeConfig.rearmSpeed=game(L"sword_swing_rearm_speed",.8f,0,30);
    gear.strikeConfig.turnCm=std::clamp(game(L"sword_swing_turn_cm",10,-10000,10000),0.f,100.f);
    gear.strikeConfig.heavySwingMs=int(std::clamp(game(L"sword_heavy_swing_window_ms",300,-10000,10000),80.f,1500.f));
    gear.steering=std::clamp(game(L"sword_two_hand_steer",.5f,-100,100),0.f,1.f);
    gear.swingRumble=game(L"sword_swing_rumble",.35f,0,1);gear.heavyRumble=game(L"sword_swing_rumble_heavy",.7f,0,1);
    gear.heavySwingMs=(int)game(L"sword_heavy_swing_rumble_ms",220,40,600);
    gear.arrowUp=.01f*game(L"bow_arrow_up_cm",0,-10,10);gear.arrowBack=.01f*game(L"bow_arrow_hold_back_cm",1,-20,50);
    wchar_t rawVector[256];float rx=0,ry=0,rz=0;
    GetPrivateProfileStringW(L"controls",L"bow_grip_rot_deg",L"",rawVector,256,ini);
    if(swscanf(rawVector,L"%f %f %f",&rx,&ry,&rz)!=3||!std::isfinite(rx)||!std::isfinite(ry)||!std::isfinite(rz)){rx=ry=rz=0;}
    rx=std::clamp(rx,-180.f,180.f);ry=std::clamp(ry,-180.f,180.f);rz=std::clamp(rz,-180.f,180.f);
    rz+=controls(L"bow_turn_z_deg",0,-180,180);
    float a[9]{};bowprop::Ax axes{};axes.limb[1]=1;axes.shoot[0]=1;
    GetPrivateProfileStringW(L"gotvr",L"bow_axes_639",L"",rawVector,256,ini);
    if(swscanf(rawVector,L"%f %f %f %f %f %f %f %f %f",&a[0],&a[1],&a[2],&a[3],&a[4],&a[5],&a[6],&a[7],&a[8])==9&&bowprop::unit(a)&&bowprop::unit(a+3)&&std::fabs(bowprop::dot(a,a+3))<.02f){
        memcpy(axes.limb,a,12);memcpy(axes.shoot,a+3,12);
        if(std::isfinite(a[6])&&std::isfinite(a[7])&&std::isfinite(a[8]))memcpy(axes.grip,a+6,12);
    }
    gear.bowAxes(axes,rx,ry,rz);
    gear.bowWeight=controls(L"bow_weight",.03f,0,1);gear.steadyBow=flag(L"controls",L"bow_steady");
    gear.steadyS=controls(L"bow_steady_s",.14f,0,1);gear.steadySlow=controls(L"bow_steady_slow_deg_s",6,0,360);
    gear.steadyFast=controls(L"bow_steady_fast_deg_s",45,1,720);
    auto readGrip=[&](const wchar_t* key,thr::Grip& configured){
        GetPrivateProfileStringW(L"controls",key,L"",rawVector,256,ini);thr::Grip g;
        if(swscanf(rawVector,L"%f %f %f %f %f %f",&g.fwdCm,&g.leftCm,&g.upCm,&g.yawDeg,&g.pitchDeg,&g.rollDeg)==6&&
           std::fabs(g.fwdCm)<=30&&std::fabs(g.leftCm)<=30&&std::fabs(g.upCm)<=30&&std::fabs(g.yawDeg)<=180&&
           std::fabs(g.pitchDeg)<=180&&std::fabs(g.rollDeg)<=180)configured=g;
    };
    readGrip(L"throw_kunai_model_grip",gear.kunaiGrip);readGrip(L"throw_gadget_grip_smoke",gear.bombGrip);
    auto &kat=gear.katana;
    kat.hiltCm=game(L"sword_hilt_cm",25,1,100);kat.bladeCm=game(L"sword_blade_cm",72,10,160);
    kat.hiltGrabCm=game(L"sword_hilt_grab_cm",10,1,60);kat.grabCm=game(L"sword_grab_cm",12,1,60);
    kat.drawCm=game(L"sword_draw_pull_cm",40,2,150);
    kat.needSheathHand=GetPrivateProfileIntW(L"gotvr",L"sword_need_sheath_hand",0,ini)!=0;
    if(GetPrivateProfileIntW(L"gotvr",L"sword_calibrated",0,ini)){
        first_steps::Point at{game(L"sword_mouth_x",0,-120,120),game(L"sword_mouth_y",0,-120,120),game(L"sword_mouth_z",0,-120,120)};
        first_steps::Point axis=first_steps::unit({game(L"sword_axis_x",0,-1,1),game(L"sword_axis_y",0,-1,1),game(L"sword_axis_z",-1,-1,1)});
        const first_steps::Point child{0,0,-24.85f};
        if(flag(L"gotvr",L"sword_rail_from_joints")&&std::fabs(axis.z)>.819152f){
            const bool parent=first_steps::distance(at,{})<=first_steps::distance(at,child);
            at=parent?first_steps::Point{}:child;
            axis={0,0,parent?-1.f:1.f};
        }
        gear.localMouth=at;gear.localAxis=axis;
    }
    const first_steps::Point palm{game(L"sword_cap_l_9",0,-140,140),game(L"sword_cap_l_10",0,-140,140),game(L"sword_cap_l_11",0,-140,140)};
    const float captured=first_steps::dot(palm,gear.localAxis)*100.f*gear.worldScale/gear.nativeUnits+kat.handHalfCm;
    kat.guardCm=game(L"sword_guard_cm",GetPrivateProfileIntW(L"gotvr",L"sword_cap_l_ok",0,ini)?captured:16.5f,0,80);
    kat.rightCm=game(L"sword_right_hand_cm",9,0,55);kat.leftAx=kat.guardCm-game(L"sword_left_hand_cm",4.5f,0,50);
    kat.tipLenCm=std::max(10.f,game(L"sword_blade_out_cm",45,0,200)-kat.guardCm+game(L"sword_mouth_below_guard_cm",4.5f,-50,50));
    kat.releaseHome=GetPrivateProfileIntW(L"gotvr",L"sword_release_home",0,ini)!=0;
    wchar_t preset[32]{};GetPrivateProfileStringW(L"gotvr",L"vr_combat_difficulty",L"default",preset,32,ini);
    CharLowerBuffW(preset,(DWORD)wcslen(preset));
    gear.crossingDegrees=vr_difficulty::crossing(vr_difficulty::parse(preset),std::max(0.f,
        game(L"parry_enh_cross_deg",25,0,80)-game(L"parry_enh_cross_ease_deg",5,0,45)));
    gear.holdContact=.01f*game(L"parry_enh_hold_cm",20,5,60);
    gear.standoffOutCm=game(L"standoff_unsheathe_cm",25,1,100);
    auto &flame=gear.flame;
    flame.grabCm=game(L"flame_grab_cm",6,2,20);flame.dragCm=game(L"flame_drag_cm",25,8,60);
    flame.leaveCm=game(L"flame_leave_cm",10,4,30);flame.holdCm=game(L"flame_hold_cm",40,10,100);
    flame.holdMs=(int)game(L"flame_hold_ms",0,0,10000);
    auto &bow=gear.bowConfig;
    bow.grabM=controls(L"bow_grab_m",.32f,.08f,.6f);bow.arrowGrabM=controls(L"bow_arrow_grab_m",.32f,.08f,.6f);
    bow.nockM=controls(L"bow_nock_m",.20f,.05f,.5f);bow.nockSideM=controls(L"bow_nock_side_m",.09f,.02f,.3f);
    bow.nockTallM=controls(L"bow_nock_tall_m",.22f,.02f,.5f);bow.braceM=controls(L"bow_brace_m",.16f,0,.4f);
    bow.drawM=controls(L"bow_draw_m",.55f,.2f,1);bow.speed=controls(L"bow_drawback_speed",2.5f,.2f,20);
    bow.resist=controls(L"bow_draw_resistance",.55f,0,.9f);bow.fireMin=controls(L"bow_fire_min_draw",.10f,.03f,1);
    auto &t=gear.throwing;
    t.grabM=controls(L"throw_grab_m",.22f,.04f,.6f);t.hipSideM=controls(L"throw_hip_side_m",.24f,0,.5f);
    t.hipDownM=controls(L"throw_hip_down_m",.65f,.1f,1.2f);t.hipSpanM=controls(L"throw_hip_span_m",.25f,0,.6f);
    t.hipBackM=controls(L"throw_hip_back_m",.08f,-.3f,.4f);t.hipFwdMaxM=controls(L"throw_hip_fwd_max_m",.04f,-.3f,.5f);
    t.hipInMinM=controls(L"throw_hip_in_min_m",.10f,-.5f,.4f);t.pouchBackM=controls(L"throw_pouch_back_m",.20f,0,.6f);
    t.pouchDownM=controls(L"throw_pouch_down_m",.55f,.1f,1.2f);t.pouchGrabM=controls(L"throw_pouch_grab_m",.15f,.04f,.5f);
    t.pouchEnterAmp=controls(L"throw_pouch_enter_amp",.5f,0,1);t.pouchHoverAmp=controls(L"throw_pouch_hover_amp",.18f,0,1);
    t.pouchHoverS=controls(L"throw_pouch_hover_s",.35f,0,5);
    t.pouchBox=controls(L"throw_pouch_box",1,0,1)>.5f;t.pouchBackMinM=controls(L"throw_pouch_back_min_m",.15f,-.2f,.4f);
    t.pouchHalfHM=controls(L"throw_pouch_half_h_m",.25f,.05f,.6f);t.pouchHalfWM=controls(L"throw_pouch_half_w_m",.25f,.05f,.6f);
    t.pouchHipSideM=controls(L"throw_pouch_hip_side_m",.08f,-.5f,.5f);t.pouchDeepM=controls(L"throw_pouch_deep_m",.22f,0,.6f);
    t.releaseDrop=controls(L"throw_release_drop",.25f,.05f,.9f);t.minMps=controls(L"throw_min_mps",1.5f,0,20);
    t.minTravelM=.01f*controls(L"throw_min_travel_cm",15,0,100);t.arcMode=0;
    // Match the actual configurable output table, including older profiles and chords.
    const struct {const wchar_t *name,*def;int hand;Control button;bool head;} keys[]={
        {L"left_primary",L"wheel",0,Control::Primary,false},{L"left_secondary",L"x+anim_short",0,Control::Secondary,false},
        {L"right_primary",L"a",1,Control::Primary,false},{L"right_secondary",L"b",1,Control::Secondary,false},
        {L"left_menu",L"start",0,Control::Menu,false},{L"right_menu",L"none",1,Control::Menu,false},
        {L"left_trigger",L"back",0,Control::Trigger,false},{L"right_trigger",L"rt",1,Control::Trigger,false},
        {L"left_grip",L"none",0,Control::Grip,false},{L"right_grip",L"none",1,Control::Grip,false},
        {L"left_stick_click",L"l3",0,Control::StickClick,false},{L"right_stick_click",L"r3",1,Control::StickClick,false},
        {L"left_hand_at_head_trigger",L"hud+dpad_right+rs_up",0,Control::Trigger,true},
        {L"right_hand_at_head_trigger",L"dpad_right+rs_up",1,Control::Trigger,true}};
    wheel={};hud={};
    for(const auto& k:keys){wchar_t raw[128];GetPrivateProfileStringW(L"controls",k.name,k.def,raw,128,ini);
        if(k.hand==0&&k.button==Control::Trigger&&!k.head)cfg.standoffWheel=hasToken(raw,L"wheel");
        if(wheel.hand<0&&hasToken(raw,L"wheel"))wheel={k.hand,k.button,k.head};
        if(hud.hand<0&&hasToken(raw,L"hud"))hud={k.hand,k.button,k.head};}
}
static Control navigation(int hand){
    for(auto c:{Control::Secondary,Control::Menu,Control::Primary,Control::Trigger})
        if(*vrprompt::label(hand,c))return c;
    return Control::Count;
}
static uint32_t secondaryMask(int hand,const GvHand &h){
    if(vrprompt::profileFamily(hand)!=Family::Frame)return GV_BTN_SECONDARY;
    if(hand==1)return (h.buttons&(0x2000u<<16)) ? GV_BTN_SECONDARY|(0x2000u<<16) : 0;
    using vrprompt::Key;
    const auto chosen=vrprompt::current.map.hand[0].key[unsigned(Control::Secondary)];
    const uint32_t physical=chosen==Key::PadLeft?4u:chosen==Key::PadRight?8u:chosen==Key::PadUp?1u:0;
    if(physical)return (h.buttons&(physical<<16)) ? GV_BTN_SECONDARY|(physical<<16) : 0;
    return (h.buttons&(13u<<16))?0:GV_BTN_SECONDARY;
}
static uint32_t upperMask(int hand,const GvHand& h){
    switch(navigation(hand)){
        case Control::Menu:return GV_BTN_MENU;
        case Control::Primary:
            if(vrprompt::profileFamily(hand)==Family::Vive&&
               vrprompt::current.map.hand[hand].key[unsigned(Control::Primary)]==vrprompt::Key::PadCenter)
                return std::fabs(h.stick[0])<.4f&&std::fabs(h.stick[1])<.4f?GV_BTN_STICK:0;
            return GV_BTN_PRIMARY;
        case Control::Secondary:return secondaryMask(hand,h);
        case Control::Trigger:return GV_BTN_TRIGGER;
        default:return 0;
    }
}
static bool bindingDown(const Binding& b,const first_steps::Sample&s){
    if(b.hand<0||!*vrprompt::label(b.hand,b.button))return false;
    const auto& h=s.h[b.hand];const auto& raw=tracked[b.hand];
    if(b.nearHead&&(!h.valid||first_steps::distance(h.p,{0,0,0})>room.headRadius||h.grip))return false;
    switch(b.button){
        case Control::Primary:return h.primary;case Control::Secondary:return (raw.buttons&secondaryMask(b.hand,raw))!=0;case Control::Trigger:return h.trigger;
        case Control::Grip:return h.grip;case Control::StickClick:return h.stickClick;case Control::Menu:return (raw.buttons&GV_BTN_MENU)!=0;
        default:return false;
    }
}
// Hand off each control separately. A held grip (especially an emulated
// Index squeeze) or one drifting stick must not lock both menu controllers.
// Keep swallowing the exit press and any other held controls until release.
struct ExitControls {
    uint32_t buttons=0;
    bool trigger=false,grip=false,stick=false;
    void capture(const GvHand& h){
        buttons=h.buttons&(0xffff0000u|GV_BTN_PRIMARY|GV_BTN_SECONDARY|GV_BTN_MENU|GV_BTN_STICK|GV_BTN_TRIGGER|GV_BTN_GRIP);
        trigger=h.trigger>.20f;grip=h.squeeze>.40f;
        stick=std::hypot(h.stick[0],h.stick[1])>.25f;
    }
    void filter(GvHand& h){
        buttons&=h.buttons;h.buttons&=~buttons;
        if(trigger){trigger=h.trigger>.20f;h.trigger=0;h.buttons&=~GV_BTN_TRIGGER;}
        if(grip){grip=h.squeeze>.40f;h.squeeze=0;h.buttons&=~GV_BTN_GRIP;}
        if(stick){stick=std::hypot(h.stick[0],h.stick[1])>.25f;h.stick[0]=h.stick[1]=0;}
    }
};
static ExitControls exited[2]{};
static bool exitCaptured=false;
static void noFocus(){room.lost();tapPending=false;replayUntil=0;}
static void sample(GvHand (&hands)[2],uint64_t now=GetTickCount64()){
    if(room.draining){
        // A focus interruption or a lost tutorial panel can also close the
        // room between samples. Only those exits need a fresh snapshot here.
        if(!exitCaptured)for(int i=0;i<2;++i)exited[i].capture(hands[i]);
        room.draining=false;exitCaptured=false;
    }
    for(int i=0;i<2;++i)exited[i].filter(hands[i]);
    // A yes/no title receipt is published only after a real image is shown.
    // No binding or pose changes outside the short entry hold or the practice room.
    if(!titleAllowed&&!room.visible&&!room.active&&!room.draining&&!tapPending&&!replayUntil)return;
    const auto before=room.active;
    const bool available=titleAllowed&&panelVisible&&!renderFailed&&cfg.enabled&&navigation(0)!=Control::Count&&
        (now-(uint64_t)S->gameBeat<1500);
    memcpy(tracked,hands,sizeof tracked);
    first_steps::Sample s{};
    const auto& q=rawHead.orientation;
    // The shoulders and belt do not turn when the user looks for the pouch.
    // Anchor their yaw on entry, and establish it again after XR recenter.
    if(room.active&&bodyOrigin!=origin)room.page(room.lesson);
    if(!room.active||bodyOrigin!=origin){
        float rx=1.f-2.f*(q.x*q.x+q.y*q.y),rz=-2.f*(q.x*q.z+q.w*q.y);
        const float n=std::hypot(rx,rz);if(n>.05f){bodyRightX=rx/n;bodyRightZ=rz/n;}bodyOrigin=origin;
    }
    const float rx=bodyRightX,rz=bodyRightZ;
    const float halfYaw=.5f*std::atan2(-rz,rx);
    bodyOrientation={0,std::sin(halfYaw),0,std::cos(halfYaw)};
    const auto &head=rawHead.position;
    s.head={head.x*rx+head.z*rz,head.y,-head.x*rz+head.z*rx};
    uint32_t masks[2]{};
    for(int i=0;i<2;i++){auto& h=s.h[i];auto raw=hands[i];masks[i]=upperMask(i,raw);
        if(relativeItems)grip_relative::adjust(raw,i,bareBase,bareNow);
        h.valid=(raw.poseValid&1u)!=0;const float dx=raw.grip.p[0]-rawHead.position.x,dz=raw.grip.p[2]-rawHead.position.z;
        h.p={dx*rx+dz*rz,raw.grip.p[1]-rawHead.position.y,-dx*rz+dz*rx};
        const auto& aq=raw.aim.q;const float an=aq[0]*aq[0]+aq[1]*aq[1]+aq[2]*aq[2]+aq[3]*aq[3];
        h.aimValid=(raw.poseValid&2)!=0&&std::isfinite(an)&&std::fabs(an-1.f)<.02f;
        if(h.aimValid)h.aimRotation=first_steps::multiply({0,-bodyOrientation.y,0,bodyOrientation.w},{aq[0],aq[1],aq[2],aq[3]});
        const auto &rot=raw.grip.q;h.rotation=first_steps::multiply({0,-bodyOrientation.y,0,bodyOrientation.w},{rot[0],rot[1],rot[2],rot[3]});
        h.valid=h.valid&&std::isfinite(h.p.x)&&std::isfinite(h.p.y)&&std::isfinite(h.p.z)&&
            std::isfinite(rot[0])&&std::isfinite(rot[1])&&std::isfinite(rot[2])&&std::isfinite(rot[3]);
        const float norm=rot[0]*rot[0]+rot[1]*rot[1]+rot[2]*rot[2]+rot[3]*rot[3];
        h.valid=h.valid&&std::fabs(norm-1.f)<.02f;
        h.squeeze=std::isfinite(raw.squeeze)?std::clamp(raw.squeeze,0.f,1.f):0.f;
        h.upper=(raw.buttons&masks[i])!=0;h.primary=(raw.buttons&GV_BTN_PRIMARY)!=0;
        if(vrprompt::profileFamily(i)==Family::Vive && (raw.buttons&GV_BTN_STICK)&&std::fabs(raw.stick[0])<.4f&&std::fabs(raw.stick[1])<.4f)h.primary=true;
        h.grip=raw.squeeze>=.6f;h.trigger=raw.trigger>=.6f;h.stickClick=(raw.buttons&GV_BTN_STICK)!=0;
        h.stickX=raw.stick[0];h.stickY=raw.stick[1];
    }
    s.wheel=bindingDown(wheel,s);s.hud=bindingDown(hud,s);
    if(room.active&&room.lesson==Lesson::Wheel){
        room.wheelOwner=wheel.hand==1?1:0;
        int count=0;char names[8][24]{};
        if(gvRead(&S->ovSeq,[&]{count=int(S->ovWheelN);memcpy(names,S->ovWheelName,sizeof names);})&&count>=1&&count<=8){
            room.wheelCount=count;memcpy(wheelNames,names,sizeof names);
        }
    }
    const auto& exercise=room.lesson==Lesson::Wheel?wheel:hud;
    s.leftNavExercise=(room.lesson==Lesson::Wheel||room.lesson==Lesson::Hud)&&exercise.hand==0&&exercise.button==navigation(0);
    // If an owner bound the wheel/HUD to a tutorial navigation button, the
    // exercise temporarily owns that edge. A long left upper always exits.
    s.rightNavExercise=room.active&&room.lessonEnabled&&
        (room.lesson==Lesson::Wheel||room.lesson==Lesson::Hud)&&exercise.hand==1&&exercise.button==navigation(1);
    posed=s;
    const auto previous=room.generation;
    const auto result=room.tick(available,true,true,s,now);
    if(before&&!room.active){
        for(int i=0;i<2;++i)exited[i].capture(hands[i]);
        exitCaptured=room.draining;
    }
    if(room.active&&!before){
        // F1-F6 can save a new grip between two visits during the same process.
        cfg.loaded=false;loadConfig();
    }
    if(room.active&&room.generation!=previous){
        logf("VR practice: lesson %u phase %u%s, grip pose %d/%d, squeeze %.2f/%.2f, hilt distance %.1f cm",
             unsigned(room.lesson)+1,room.phase,room.success?" complete":"",int(s.h[0].valid),int(s.h[1].valid),
             double(s.h[0].squeeze),double(s.h[1].squeeze),double(room.gear.blade.dHilt));
    }
    if(!available||room.active||before){tapPending=false;replayUntil=0;}
    if(result==first_steps::Intercept::All){
        for(auto& h:hands){h.buttons&=GV_BTN_FRAME_PAD;h.trigger=h.squeeze=h.stick[0]=h.stick[1]=0;}
    }else if(result==first_steps::Intercept::EntryButton){
        tapPending=room.armed;replayMask=hands[0].buttons&masks[0];hands[0].buttons&=~masks[0];
        if(masks[0]==GV_BTN_TRIGGER)hands[0].trigger=0;
    }else if(available){
        if(tapPending){replayUntil=now+65;tapPending=false;}
        if(now<replayUntil){hands[0].buttons|=replayMask;if(replayMask==GV_BTN_TRIGGER)hands[0].trigger=1;}
        else replayUntil=0;
    }
}
}

