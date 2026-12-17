#pragma once
#include <cmath>
#include <cstdint>
#include "first_steps_equipment.h"
#include "item_wheel_selection.h"

// Input for an isolated, menu-only practice room. Positions are metres in the
// upright headset-yaw frame (x right, y up, z back); no game pad is synthesized.
namespace first_steps {
enum class Lesson {Controllers,Move,Turn,Wheel,Hud,CombatHud,Draw,Swing,Heavy,Thrust,Defense,Scabbard,BloodWipe,Bow,Arrow,Ammo,SidePouch,BackPouch,Heavenly,Dance,Flame,GhostStance,Standoff,Finish};
enum class Intercept {Pass,EntryButton,All};
inline bool neutral(const Sample&s){
    for(const auto& h:s.h)if(h.primary||h.upper||h.grip||h.trigger||h.stickClick||
            std::fabs(h.stickX)>.25f||std::fabs(h.stickY)>.25f)return false;
    return true;
}
struct State {
    Equipment gear;
    Lesson lesson=Lesson::Controllers;
    bool visible=false,active=false,draining=false,success=false,armed=false,lessonEnabled=true,twoHandHeavy=false;
    unsigned phase=0,generation=0,successes=0,chargeMs=450,wheelMs=300;
    float chargeDrift=.35f,headRadius=.22f;
    bool challengeVisible=false;std::uint64_t challengeAt=0;Point foeAnchor{};
    int wheelCount=4,wheelOwner=0,wheelSelected=-1,wheelChoice=-1;
    bool wheelOpen=false;
    std::uint64_t held=0,phaseAt=0,completeAt=0,last=0,exitHeldAt=0;
    Point start{},previous{};
    Sample prev{};
    bool fresh=false;
    void page(Lesson l){
        held=exitHeldAt=0;
        const bool carryBow=(lesson==Lesson::Bow&&l==Lesson::Arrow)||(lesson==Lesson::Arrow&&l==Lesson::Ammo);
        if(!carryBow){gear.reset();}
        if(l==Lesson::Swing||l==Lesson::Heavy||l==Lesson::Thrust||l==Lesson::Defense||l==Lesson::BloodWipe||l==Lesson::Flame)gear.blade.state=sword::S_DRAWN;
        wheelOpen=false;wheelSelected=wheelChoice=-1;challengeVisible=false;challengeAt=0;lesson=l;phase=0;phaseAt=completeAt=0;success=false;fresh=false;++generation;
    }
    void close(){active=false;draining=true;armed=false;page(Lesson::Controllers);}
    void lost(){
        if(active)close();
        visible=false;held=0;armed=false;exitHeldAt=0;last=0;fresh=false;
    }
    void successAt(std::uint64_t now){
        success=true;completeAt=now;++successes;++generation;
    }
    void practice(const Sample&s,std::uint64_t now){
        const auto& l=s.h[0];const auto& r=s.h[1];
        const float dt=gear.interval(now);
        auto startPhase=[&](Point p){phase++;phaseAt=now;start=p;++generation;};
        auto resetPhase=[&](){if(phase){phase=0;phaseAt=0;++generation;}};
        auto trial=[&](bool b){if(b)successAt(now);};
        auto gripDraw=[&](bool buttons){
            if(!buttons){gear.blade.reset();gear.skipGrabs(s);resetPhase();return;}
            gear.swordTick(s,dt);
            if(gear.blade.onHilt&&!phase)startPhase(r.p);
            if(gear.blade.state==sword::S_DRAWN)successAt(now);
            else if(!gear.blade.onHilt)resetPhase();
        };
        switch(lesson){
        case Lesson::Controllers:trial(l.valid&&r.valid&&l.grip&&r.grip);break;
        case Lesson::Move:trial(std::hypot(l.stickX,l.stickY)>.65f);break;
        case Lesson::Turn:trial(std::fabs(r.stickX)>.66f&&std::fabs(r.stickY)<.52f);break;
        case Lesson::Wheel:
            if(!s.wheel){wheelOpen=false;wheelSelected=-1;resetPhase();break;}
            if(!phase&&!prev.wheel){startPhase({});break;}
            if(!phase||now-phaseAt<wheelMs)break;
            if(!wheelOpen){wheelOpen=true;gear.pulse(wheelOwner,.25f,15);}
            {
                const int selected=item_wheel_selection::highlighted(r.stickX,r.stickY,wheelCount,wheelSelected);
                if(selected!=wheelSelected){wheelSelected=selected;gear.pulse(1,.3f,15);if(phase==1){phase=2;++generation;}}
                else if(item_wheel_selection::committed(r.stickX,r.stickY,wheelSelected)){
                    wheelChoice=wheelSelected;wheelOpen=false;wheelSelected=-1;gear.pulse(1,.6f,40);successAt(now);
                }
            }
            break;
        case Lesson::Hud:trial(s.hud&&!prev.hud);break;
        case Lesson::Draw:gripDraw(true);break;
        case Lesson::Scabbard:{
            gear.carrySheathTick(s,dt,now);
            const unsigned next=gear.sheath.carried?2u:gear.blade.onSheath?1u:0u;
            if(phase!=next){phase=next;++generation;}
            trial(gear.sheath.carried&&gear.blade.state==sword::S_DRAWN);
            break;
        }
        case Lesson::Swing:case Lesson::Heavy:case Lesson::Thrust:{
            gear.strikeConfig.heavyTwoHands=twoHandHeavy;
            gear.strikeConfig.chargeMs=int(chargeMs);gear.strikeConfig.chargeMoveCm=chargeDrift*100.f;
            const int kind=gear.strikeTick(s,dt,now);
            const unsigned current=static_cast<unsigned>(gear.strike.charge);
            if(current!=phase){phase=current;++generation;}
            trial(kind==(lesson==Lesson::Swing?0:lesson==Lesson::Heavy?1:2));
            break;
        }
        case Lesson::Defense:
            if(!phase){
                if(!gear.crossesMarker(r))phaseAt=0;
                else if(!phaseAt)phaseAt=now;
                else if(now-phaseAt>=320){startPhase(r.p);gear.pulse(1,.32f,28);}
            }
            break;
        case Lesson::Bow:
            gear.bowTick(s,dt,now);trial(gear.archery.bowSt==bow::B_HELD);break;
        case Lesson::Arrow:{
            const bool fired=gear.bowTick(s,dt,now);
            if(fired){successAt(now);break;}
            const unsigned next=gear.archery.arrow==bow::A_NONE?0u:
                gear.archery.arrow==bow::A_HAND?1u:gear.archery.latched?3u:2u;
            if(next!=phase){phase=next;++generation;}
            break;
        }
        case Lesson::Ammo:
            gear.bowTick(s,dt,now);trial(gear.archery.bowSt==bow::B_HELD&&std::hypot(r.stickX,r.stickY)>.6f);break;
        case Lesson::SidePouch:case Lesson::BackPouch:
            trial(gear.throwTick(s,now,lesson==Lesson::BackPouch));break;
        case Lesson::Heavenly:gripDraw(r.trigger&&!l.trigger);break;
        case Lesson::Dance:gripDraw(r.trigger&&l.trigger);break;
        case Lesson::Flame:
            if(gear.flameTick(s,now))successAt(now);
            else if(gear.oil.st&&!phase)startPhase(l.p);
            else if(!gear.oil.st)resetPhase();
            break;
        case Lesson::GhostStance:trial(l.stickClick&&r.stickClick);break;
        case Lesson::Standoff:{
            if(!challengeAt){challengeAt=now;foeAnchor=s.head;}
            if(!phase){
                gear.skipGrabs(s);
                if(!challengeVisible&&now-challengeAt>=400){challengeVisible=true;++generation;}
                if(challengeVisible&&l.valid&&l.trigger&&!prev.h[0].trigger&&!l.grip&&distance(l.p,{})>=headRadius){
                    startPhase({});gear.pulse(0,.45f,35);
                }
                break;
            }
            gear.swordTick(s,dt);
            const bool drawn=gear.blade.state==sword::S_DRAWN||
                (gear.blade.state==sword::S_DRAWING&&gear.blade.s>gear.standoffOutCm);
            if(phase==1){if(gear.blade.onHilt&&!drawn)startPhase(r.p);break;}
            if(phase==2){
                if(drawn||!gear.blade.onHilt){
                    if(drawn){gear.pulse(0,.8f,40);gear.pulse(1,.8f,40);}
                    gear.blade.reset();phase=1;++generation;break;
                }
                if(now-phaseAt>=1200)startPhase(r.p);
            }else if(drawn){
                // Gameplay releases its held Y when the native unsheathe threshold is crossed.
                // That pulling strike is the answer to the opponent, even before the draw finishes.
                gear.pulse(1,.6f,35);successAt(now);
            }else if(!gear.blade.onHilt||now-phaseAt>1150){
                gear.blade.reset();phase=1;phaseAt=now;++generation;
            }
            break;
        }
        case Lesson::CombatHud:
        case Lesson::BloodWipe: // Reading only. Advance with the displayed Next control.
        case Lesson::Finish:break;
        }
    }
    Intercept tick(bool title,bool focused,bool ready,const Sample&s,std::uint64_t now){
        gear.motor[0]=gear.motor[1]={};
        if(!focused){lost();return draining?Intercept::All:Intercept::Pass;}
        // Multiple XR frames routinely share a GetTickCount64 tick at 90/120 Hz.
        if(last&&(now<last||now-last>300)){if(active)page(lesson);held=0;fresh=false;armed=false;}
        last=now;
        if(!title||!ready){if(active)close();visible=false;held=0;armed=false;}
        else visible=true;
        if(draining){prev=s;if(neutral(s))draining=false;return Intercept::All;}
        if(!visible){prev=s;return Intercept::Pass;}
        const bool key=s.h[0].upper;
        if(!active){
            if(!key){armed=true;held=0;}
            if(key&&armed){
                if(!held)held=now;
                if(now-held>=1000){active=true;armed=false;held=0;page(Lesson::Controllers);}
            }
            prev=s;return active?Intercept::All:(key?Intercept::EntryButton:Intercept::Pass);
        }
        // Leave must work even if another held button or stick drift keeps
        // the exercise waiting for neutral. Require a new press, so holding
        // through entry, recenter or a long tracking gap cannot dismiss it.
        if(!key)exitHeldAt=0;
        else if(!prev.h[0].upper)exitHeldAt=now;
        // A remapped wheel must have time to open before the leave hold.
        const auto wheelDelay=fresh&&lessonEnabled&&lesson==Lesson::Wheel&&s.leftNavExercise?wheelMs:0u;
        const bool finish=lesson==Lesson::Finish&&s.h[1].upper&&!prev.h[1].upper;
        if(finish||(exitHeldAt&&now-exitHeldAt>=1000u+wheelDelay)){
            close();prev=s;return Intercept::All;
        }
        if(!fresh){
            gear.skipGrabs(s);
            // No button from a completed action may answer the next instruction.
            // Gripping the katana across successive sword lessons is intentional.
            fresh=!key&&!s.h[1].upper&&!s.wheel&&!s.hud&&!s.h[0].primary&&!s.h[1].trigger&&
                !s.h[0].trigger&&!s.h[0].stickClick&&!s.h[1].stickClick &&
                std::hypot(s.h[0].stickX,s.h[0].stickY)<.28f&&std::hypot(s.h[1].stickX,s.h[1].stickY)<.28f;
            prev=s;return Intercept::All;
        }
        if((key||held)&&!(lessonEnabled&&s.leftNavExercise&&!success))gear.skipGrabs(s);
        if(key){
            if(!held)held=now;
            if(lessonEnabled&&s.leftNavExercise&&!success)practice(s,now);
        }else if(held){
            held=0;
            if(lessonEnabled&&s.leftNavExercise&&!success)practice(s,now);
            else if(!s.leftNavExercise&&lesson!=Lesson::Controllers)page(Lesson(unsigned(lesson)-1));
        }else if(!s.rightNavExercise&&s.h[1].upper&&!prev.h[1].upper){
            if(lesson==Lesson::Defense&&lessonEnabled&&phase&&!success){
                if(phase==1){++phase;++generation;}else successAt(now);
            }else page(Lesson(unsigned(lesson)+1));
        }else if(success){
            gear.skipGrabs(s);
            if(now-completeAt>=850)page(Lesson(unsigned(lesson)+1));
        }else if(lessonEnabled)practice(s,now);
        else gear.skipGrabs(s);
        prev=s;return Intercept::All;
    }
};
} // namespace first_steps

