#pragma once
// Included inside first_steps_panel after the controller model mapping.
struct Prompt {
    vrprompt::Key key=vrprompt::Key::None;
    std::wstring label;
};
struct Page {
    std::wstring title,description,note,section;
    Prompt hands[2],additional[2],navigation[2];
    int part[2]={-1,-1};
    unsigned number=0,total=unsigned(Lesson::Finish);
    bool active=false,disabled=false,success=false,cue=false,back=false,skip=false,finish=false,informational=false;
};
static Prompt prompt(int hand,Control control){
    Prompt p;
    if(hand<0||hand>1||unsigned(control)>=vrprompt::controlCount)return p;
    p.key=vrprompt::current.map.hand[hand].key[unsigned(control)];
    p.label=buttonName(hand,control);
    return p;
}
static Page content(){
    using namespace first_steps_host;
    Page p;
    p.active=room.active;
    for(int h=0;h<2;++h)p.navigation[h]=prompt(h,navigation(h));
    if(!p.active){
        if(p.navigation[0].label.empty()){p.disabled=true;return p;}
        p.title=L"VR practice";p.description=L"Hold for one second";return p;
    }
    const auto lesson=room.lesson;
    p.number=unsigned(lesson)+1;p.finish=lesson==Lesson::Finish;
    const auto &navAction=lesson==Lesson::Wheel?wheel:hud;
    const bool bindingExercise=lesson==Lesson::Wheel||lesson==Lesson::Hud;
    auto navUsed=[&](int h){return bindingExercise&&navAction.hand==h&&navAction.button==navigation(h);};
    p.back=lesson!=Lesson::Controllers&&!p.navigation[0].label.empty()&&!navUsed(0);
    p.skip=!p.navigation[1].label.empty()&&(!navUsed(1)||room.success);
    auto mark=[&](int h,Control c){
        const auto next=prompt(h,c);
        if(next.label.empty()){p.disabled=true;return;}
        if(p.hands[h].label.empty())p.hands[h]=next;
        else if(p.hands[h].key!=next.key||p.hands[h].label!=next.label)p.additional[h]=next;
        p.part[h]=meshPart(h,c);
    };
    auto bind=[&](Binding b){if(b.hand<0){p.disabled=true;return;}mark(b.hand,b.button);};
    auto both=[&](Control c){mark(0,c);mark(1,c);};
    const bool customHilt=room.gear.katana.hiltZone.enabled();
    const auto bowGrab=room.gear.bowConfig.zone[0].enabled()
        ? L"Press your left grip at the bow's custom location."
        : L"Reach behind your left shoulder and grip the bow.";
    auto drawHands=[&](){mark(1,Control::Grip);if(room.gear.katana.needSheathHand)mark(0,Control::Grip);};
    p.section=lesson<=Lesson::CombatHud?L"Movement & controls":lesson<=Lesson::BloodWipe?L"Katana":
        lesson<=Lesson::Ammo?L"Archery":lesson<=Lesson::BackPouch?L"Equipment":
        lesson<=Lesson::GhostStance?L"Techniques":L"Combat";
    bool off=false;
    switch(lesson){
    case Lesson::Controllers:
        p.title=L"Meet your controllers";p.description=L"Raise both hands and squeeze both grips together.";both(Control::Grip);break;
    case Lesson::Move:
        p.title=L"Move";p.description=L"Move your left thumb away from the center to walk.";mark(0,Control::Stick);break;
    case Lesson::Turn:
        p.title=L"Turn";p.description=L"Move your right thumb left or right to turn.";mark(1,Control::Stick);break;
    case Lesson::Wheel:
        p.title=L"Item wheel";
        if(room.phase==0){p.description=wheel.nearHead?L"Raise the highlighted hand beside your head and hold the wheel control.":L"Press and hold the highlighted wheel control.";bind(wheel);}
        else if(room.phase==1){p.description=L"Keep the wheel open. Use your right thumb to point toward an item.";bind(wheel);mark(1,Control::Stick);}
        else{p.description=L"Keep the wheel open and let your right stick return to centre to choose the highlighted item.";bind(wheel);mark(1,Control::Stick);}break;
    case Lesson::Hud:
        p.title=L"Show your objectives";p.description=hud.nearHead?(hud.hand?L"Raise your right hand beside your head, open the grip and press the HUD control.":L"Raise your left hand beside your head, open the grip and press the HUD control."):L"Press the highlighted HUD control.";bind(hud);break;
    case Lesson::CombatHud:
        p.title=L"Health and Resolve";
        p.description=L"During combat, your health bar and Resolve meter stay on your left forearm.";
        p.note=L"Raise your left arm and look down to check them.";
        p.informational=true;break;
    case Lesson::Draw:
        p.title=L"Draw your katana";drawHands();
        p.description=room.phase?L"Keep holding the hilt and draw forward along the sheath.":L"With your right hand, grip the hilt at your left hip.";
        if(!room.phase&&customHilt){
            p.description=L"Press your right grip at the cross marking your custom grab location.";
            p.note=L"The sheath stays at your left hip.";
        }
        if(!room.phase&&room.gear.katana.needSheathHand)p.note=customHilt?
            L"Hold the sheath at your left hip with your left hand.":L"Hold the sheath with your left hand.";break;
    case Lesson::Scabbard:
        p.title=L"Grab the sheath";mark(0,Control::Grip);
        if(room.phase==0){
            p.description=L"As adult Jin, use your left grip to grab the sheath below the hilt at your left hip.";
            p.note=L"You can still draw for mythical moves while holding it.";
        }else if(room.phase==1){
            p.description=L"Keep holding the left grip and double-tap the left trigger to lift the sheath off your belt.";
            mark(0,Control::Trigger);
        }else{
            p.description=L"Hold the sheath in your left hand. Grip the hilt with your right hand and draw.";
            p.note=L"In game, a very quick up-and-down flick of the sheath pops the hilt out.";mark(1,Control::Grip);
        }
        break;
    case Lesson::BloodWipe:
        p.title=L"Wipe off blood";p.informational=true;mark(1,Control::Grip);
        p.description=L"Hold the katana in your right hand and draw the blade across your left sleeve near the elbow.";
        p.note=L"Keep your left forearm raised as you wipe.";
        break;
    case Lesson::Swing:
        p.title=L"Light cut";p.description=L"Hold the katana and make one deliberate cut across your body.";mark(1,Control::Grip);break;
    case Lesson::Heavy:case Lesson::Thrust:{
        const bool stab=lesson==Lesson::Thrust;
        p.title=stab?L"Charged thrust":L"Heavy cut";mark(1,Control::Trigger);
        if(room.phase<2){p.description=L"Steady your sword and hold the highlighted control to charge.";
            if(room.twoHandHeavy){mark(0,Control::Grip);p.note=L"Keep both hands on the hilt.";}}
        else{p.cue=true;p.description=stab?L"Point the tip where you want to strike, then thrust along the blade.":L"Cut across or down now.";p.note=L"One charged strike uses the charge."; }
        break;}
    case Lesson::Bow:
        p.title=L"Take the bow";p.description=bowGrab;mark(0,Control::Grip);off=!cfg.bow;break;
    case Lesson::Defense:
        if(room.phase==0){
            p.title=L"Block";p.description=L"Hold your katana across the upright practice marker.";
            p.note=L"Face the attacker and meet the incoming strike across your blade.";mark(1,Control::Grip);
        }else if(room.phase==1){
            p.title=L"Parry";p.description=L"Just before impact, cross their blade at an angle. Parallel blades slide past.";
            p.note=L"Parry or dodge attacks with a blue glint.";p.informational=true;
        }else{
            p.title=L"Perfect parry";p.description=L"Keep that crossing angle and meet their blade at the last instant.";
            p.note=L"Dodge attacks with a red glint.";p.informational=true;
        }break;
    case Lesson::Arrow:case Lesson::Ammo:
        p.title=lesson==Lesson::Arrow?L"Nock and shoot":L"Change ammunition";off=!cfg.bow;
        if(room.gear.archery.bowSt!=bow::B_HELD){p.description=bowGrab;p.note=L"Keep the bow in your left hand.";mark(0,Control::Grip);break;}
        if(lesson==Lesson::Ammo){p.description=L"Use your right thumb to select the ammunition you want.";mark(1,Control::Stick);break;}
        mark(1,Control::Grip);
        if(!room.phase)p.description=room.gear.bowConfig.zone[1].enabled()?
            L"Press your right grip at the arrow's custom location.":L"Reach behind your right shoulder and grip an arrow.";
        else if(room.phase==1)p.description=L"Bring the nock of the arrow to your bow hand.";
        else if(room.phase==2)p.description=L"Extend the bow and pull the string back.";
        else{p.cue=true;p.description=L"Release the highlighted control to loose the arrow.";}break;
    case Lesson::SidePouch:case Lesson::BackPouch:{
        const bool side=lesson==Lesson::SidePouch;p.title=side?L"Quick-fire weapons":L"Back pouch";off=side?!cfg.side:!cfg.back;
        const bool left=room.gear.pouch.h[0].held!=thr::NONE,right=room.gear.pouch.h[1].held!=thr::NONE;
        if(left||right){p.description=L"Swing forward and release your grip to throw.";mark(right?1:0,Control::Grip);}
        else{p.description=side?L"Reach to your right hip and grip the quick-fire weapon.":L"Reach behind your lower back and grip the throwable.";
            if((side?room.gear.throwing.hipZone:room.gear.throwing.pouchZone).enabled())
                p.description=L"Reach your custom location and press grip to take the item.";
            p.note=L"Either free hand can reach the pouch.";both(Control::Grip);}break;}
    case Lesson::Heavenly:case Lesson::Dance:{
        const bool dance=lesson==Lesson::Dance;p.title=dance?L"Dance of Wrath":L"Heavenly Strike";off=dance?!cfg.dance:!cfg.heaven;
        mark(1,Control::Trigger);if(dance)mark(0,Control::Trigger);
        p.description=room.phase?L"Keep it held as you draw the katana.":L"Hold the highlighted control and grip the hilt at your left hip.";
        if(dance)p.description=room.phase?L"Keep both controls held as you draw the katana.":L"Hold both highlighted controls and grip the hilt at your left hip.";
        if(customHilt&&!room.phase)p.description=dance?
            L"Hold both controls and press your right grip at the cross.":
            L"Hold the highlighted control and press your right grip at the cross.";
        p.note=dance?L"In the game, this technique uses three Resolve.":L"In the game, this technique uses one Resolve.";break;}
    case Lesson::Flame:
        p.title=L"Way of the Flame";off=!cfg.flame;mark(0,Control::Grip);
        p.description=room.phase?L"Keeping both grips closed, slide your left hand toward the tip.":L"Hold the katana and grip the blade just above the guard with your left hand.";
        p.note=room.phase?L"The left grip vibrates when it catches the blade.":L"Close your left grip on the steel, beyond the guard.";break;
    case Lesson::GhostStance:
        p.title=L"Ghost Stance";p.description=L"Press both highlighted controls together.";p.note=L"In the game, the Ghost meter must be full.";both(Control::StickClick);off=!cfg.ghost;break;
    case Lesson::Standoff:
        p.title=L"Standoff";off=!cfg.standoff||cfg.standoffWheel;
        switch(room.phase){
        case 0:
            if(!room.challengeVisible){p.description=L"Keep your left hand empty. Wait for the Standoff prompt.";break;}
            p.cue=true;p.description=L"The Standoff prompt is up. Tap the left trigger with your empty left hand.";mark(0,Control::Trigger);break;
        case 1:p.description=customHilt?L"Press and hold your right grip at the cross.":
            L"Hold the katana hilt at your left hip with your right grip.";
            p.note=room.gear.katana.needSheathHand?L"Hold the sheath with your left hand.":L"Keep your katana sheathed.";drawHands();break;
        case 2:p.description=L"Keep holding the hilt. Watch the opponent's sword.";p.note=L"Wait through the feint.";mark(1,Control::Grip);break;
        default:p.cue=true;p.description=L"The opponent is attacking. Draw and strike now!";
            p.note=L"Keep gripping as you pull your sword free.";mark(1,Control::Grip);break;}break;
    case Lesson::Finish:
        p.section=L"VR practice";p.title=L"Ready to play";p.description=L"Return to the main menu to start or continue your game.";break;
    }
    if(off||p.disabled){
        p.description=off?L"This action is turned off in your settings.":L"A control needed for this action is unbound.";
        if(lesson==Lesson::Standoff&&cfg.standoff&&cfg.standoffWheel)p.description=L"Your left trigger is assigned to the weapon wheel.";
        p.note=p.skip?L"Skip this lesson to keep practicing.":L"Hold the exit control to return to the main menu.";
        p.disabled=true;p.cue=false;
    }
    p.success=room.success&&!p.disabled&&!p.finish;
    if(p.success){p.description=L"Complete";p.note.clear();p.cue=false;
        if(lesson==Lesson::Wheel&&room.wheelChoice>=0&&room.wheelChoice<room.wheelCount)p.description=L"Selected "+wide(wheelNames[room.wheelChoice]);}
    return p;
}
