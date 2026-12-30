#pragma once
#include <cstdint>
#include <atomic>
#include <cmath>
#include <cstring>
namespace scripted_activity {
enum Kind { None, Cutscene, Bamboo, Haiku, Clash };
constexpr uint64_t haikuStart=0x36acf4b00df4fafcULL;
constexpr uint64_t bambooStart=0xa79e8259d4035073ULL,bambooRound=0xa0f3b03604654264ULL;
// The generic start is shared with squeezes, pushes and other uses.
// This separate root launch spans the preparation AND all retries. In the
// flat trace it covers 3045562..3064968, including all three round launches.
constexpr uint64_t bambooStand=0x82e42f4e15a62df2ULL;
constexpr uint32_t readFromRight=0x100u;
inline bool rightToLeft(uint32_t value){return value==(readFromRight|uint32_t(Bamboo));}
struct StandView {
    uintptr_t hero=0,member=0;
    int key=0;
    uint64_t since=0;
    bool shown=false;
    // Prompts sit on the individual stalks. Looking across the row from
    // the other side reverses their screen order, never the button stream.
    bool update(uintptr_t owner,uintptr_t stand,int id,uint64_t now,
                float camX,float camY,float yaw){
        const float square=camX*camX+camY*camY;
        if(!owner||!stand||!std::isfinite(yaw)||!std::isfinite(square)||square<.25f){
            *this={};return false;
        }
        if(owner!=hero||member!=stand||key!=id||now<since){
            *this={};hero=owner;member=stand;key=id;
        }
        const float angle=yaw*.01745329252f;
        const float facing=(camX*std::cos(angle)+camY*std::sin(angle))/std::sqrt(square);
        // Do not guess for a side-on view, a temporary camera orbit or
        // a gaze near vertical. Hysteresis keeps the hint stable on turns.
        if(facing>=(shown?-.12f:-.34f)){since=0;shown=false;}
        else if(!since)since=now;
        else if(now-since>=120)shown=true;
        return shown;
    }
};
constexpr uint64_t clashHero=0xa9ab2a9dfdfa1978ULL,clashEnemy=0x2102e0d22d5dca56ULL;
// 22 Nov (owner: "one of my sword clashes with Khotun got interrupted by my own attack - we cannot let this happen"; his log: Jin's action
// f415045c2b3907dd ran from 655412062 - the bind with Khotun - and the mod delivered a blow 875 ms into it, before the pairing below had seen the
// scene's membership; the clash that completed ten seconds later was recognised with that same action as its paired one). Jin's side of the
// Khotun bind is a clash from the tick it is launched, like clashHero.
constexpr uint64_t clashHeroKhan=0xf415045c2b3907ddULL;
inline bool isClashHero(uint64_t id){return id==clashHero||id==clashHeroKhan;}
// The action launch can dispatch a pose job before the next membership
// snapshot. Only the two recorded Jin binds can acquire this short bridge.
// Writers share the activity lock. Readers only need the published time.
struct ClashLead {
    std::atomic<uint64_t> started{0};
    uintptr_t owner=0,object=0;
    void clear(){started.store(0,std::memory_order_release);owner=object=0;}
    void stop(uintptr_t obj){if(obj&&object==obj)clear();}
    void launch(uintptr_t actor,uintptr_t obj,uint64_t id,uint64_t time,bool eligible){
        stop(obj);
        if(!actor||!obj||!time||!eligible||!isClashHero(id))return;
        owner=actor;object=obj;started.store(time,std::memory_order_release);
    }
    bool active(uint64_t now)const{
        const uint64_t t=started.load(std::memory_order_acquire);
        return t&&now>=t&&now-t<100;
    }
    void reconcile(uintptr_t actor,uint64_t now,bool valid,bool bound){
        if(object && (actor!=owner||!active(now)||(valid&&!bound)))clear();
    }
};
struct Member {int key=0;uintptr_t actor=0;};
struct Action {uintptr_t actor=0,object=0;uint64_t id=0;uint32_t frame=0;uint64_t time=0,serial=0;};
struct Observation {uintptr_t hero=0,scene=0;bool valid=false,alive=false;Member members[8]{};int count=0;uintptr_t combatPartner=0;uint64_t time=0;bool standoff=false;bool lowHealthDuel=false;};
struct State {
    Action actions[256]{};uintptr_t hero=0;Kind kind=None;Member held{};
    uint64_t sequence=0,evictions=0;Action pairedHero{};Member pairedMember{};
    bool live(const Action &a)const{for(const auto &x:actions)if(a.object&&x.object==a.object&&x.serial==a.serial)return true;return false;}
    void clearPair(){pairedHero={};pairedMember={};}
    void launch(uintptr_t actor,uintptr_t object,uint64_t id,uint32_t frame=0,uint64_t time=0) {
        if(!actor||!object)return;
        if(actor==hero && isClashHero(id)){kind=None;held={};}
        // Reused native object addresses must not inherit old ownership.
        for(auto &a:actions)if(a.object==object)a={};
        Action *slot=nullptr;
        for(auto &a:actions)if(!a.object){slot=&a;break;}
        if(!slot){slot=&actions[0];for(auto &a:actions)if(a.serial<slot->serial)slot=&a;++evictions;}
        *slot={actor,object,id,frame,time,++sequence};
    }
    void stop(uintptr_t object){for(auto &a:actions)if(a.object==object)a={};}
    bool standActive()const{
        return kind==Bamboo&&hero&&held.actor&&(has(hero,bambooStand)||has(hero,bambooRound));
    }
    bool has(uintptr_t actor,uint64_t id)const{for(const auto &a:actions)if(a.actor==actor&&a.id==id)return true;return false;}
    bool heroBind(uintptr_t actor)const{
        return actor && (has(actor,clashHero)||has(actor,clashHeroKhan));
    }
    // 0.22.289: Jin can fight a duel at exactly 1 HP. The unrelated
    // last-stand, cutscene and interaction policies keep their own threshold.
    bool lowBind(const Observation &o)const{
        return !o.alive && o.lowHealthDuel && !o.standoff && !o.scene &&
            o.hero && (heroBind(o.hero) ||
                (hero==o.hero && kind==Clash && pairedHero.object &&
                 isClashHero(pairedHero.id) && o.count==1 &&
                 pairedMember.actor==o.members[0].actor && pairedMember.key==o.members[0].key));
    }
    Kind observe(const Observation &o) {
        // A torn read cannot prove an exit. Publish no ownership for this tick,
        // but retain the occurrence so the next valid snapshot can resolve it.
        if(!o.valid)return None;
        if(!o.hero || o.count<0 || o.count>8 || (!o.alive && !lowBind(o))){kind=None;held={};clearPair();if(o.valid&&!o.alive)for(auto &a:actions)a={};return kind;}
        if(hero && hero!=o.hero){kind=None;held={};clearPair();for(auto &a:actions)if(a.actor==hero)a={};}
        hero=o.hero;
        bool retained=false;for(int i=0;i<o.count;i++)retained|=o.members[i].actor==held.actor && o.members[i].key==held.key;
        if((kind==Bamboo||kind==Haiku) && held.actor && retained)return kind;
        const Member priorClash=kind==Clash?held:Member{};
        kind=None;held={};
        for(int i=0;i<o.count;i++){
            const auto m=o.members[i];if(!m.actor)continue;
            // Recorded skippable scene registration belongs to this hero's
            // native scene member (embedded registration at +0x930), not bars.
            if(o.scene && o.scene>m.actor && o.scene-m.actor==0x930){clearPair();kind=Cutscene;held=m;return kind;}
        }
        // Content-independent native paired-combat ownership. Do not infer
        // hostility from proximity or from a pairing resource's address.
        bool samePair=false;
        for(int i=0;i<o.count;i++)samePair|=o.members[i].actor==pairedMember.actor&&o.members[i].key==pairedMember.key;
        if(pairedHero.object) {
            if(!o.scene&&!o.standoff && (samePair || (o.count==0&&live(pairedHero)))) {
                kind=Clash;held=pairedMember;return kind;
            }
            clearPair();
        }
        if(!o.scene&&!o.standoff&&o.count==1&&o.combatPartner&&o.members[0].actor==o.combatPartner) {
            Action newest{};
            for(const auto &h:actions)if(h.actor==hero&&h.time&&o.time>=h.time&&o.time-h.time<=1500) {
                for(const auto &e:actions)if(e.actor==o.combatPartner&&e.time&&e.frame==h.frame) {
                    const auto gap=h.time>e.time?h.time-e.time:e.time-h.time;
                    if(gap<=50&&h.serial>newest.serial)newest=h;
                }
            }
            if(newest.object){pairedHero=newest;pairedMember=o.members[0];kind=Clash;held=pairedMember;return kind;}
        }
        // Jin's recorded bind animation owns the body before membership is
        // published and through its recovery tail. Facing requires the paired
        // opponent's matching action, never an arbitrary nearby actor.
        if(!o.scene&&!o.standoff&&heroBind(hero)) {
            kind=Clash;held=priorClash;
            if(o.count==1&&has(o.members[0].actor,clashEnemy))held=o.members[0];
            return kind;
        }
        if(o.count==1 && o.members[0].actor) {
            if(has(hero,haikuStart))kind=Haiku;
            else if(has(hero,bambooStart)||has(hero,bambooRound))kind=Bamboo;
            if(kind!=None)held=o.members[0];
        }
        return kind;
    }
};
enum Profile { FaceXY, IndexAB, FramePad, VivePad, WmrPad, Simple };
inline Profile profile(const char *p){
    if(strstr(p,"/index_controller"))return IndexAB;
    if(strstr(p,"/frame_controller_valve"))return FramePad;
    if(strstr(p,"/vive_controller"))return VivePad;
    if(strstr(p,"/motion_controller"))return WmrPad;
    if(strstr(p,"/simple_controller"))return Simple;
    return FaceXY;
}
inline const char *prompt(Profile p,int button) {
    if(button==0)return p==VivePad||p==WmrPad?"A / Cross: right pad":p==Simple?"A / Cross: right select":"A / Cross: right A";
    if(button==1)return p==VivePad||p==WmrPad?"B / Circle: right menu":p==Simple?"B: bind secondary button":"B / Circle: right B";
    if(button==2)return p==FramePad?"X / Square: left D-pad down":p==VivePad||p==WmrPad?"X / Square: left pad":p==IndexAB?"X / Square: left A":p==Simple?"X / Square: left select":"X / Square: left X";
    return p==FramePad?"Y / Triangle: left D-pad up":p==VivePad||p==WmrPad?"Y / Triangle: left menu":p==IndexAB?"Y / Triangle: left B":p==Simple?"Y: bind secondary button":"Y / Triangle: left Y";
}
// Quarantine controls held across either ownership boundary until released.
// 26 Nov (Yang, a war-drum cart: "RT (hold) push the war drum" - the push started and stopped at once, 13 times): a hold-to-use the game files with
// the bamboo strikes (same start action -> Bamboo) is STARTED by the held R2, and the push runs only while R2 stays held. Latching that trigger to 0
// as the activity began released R2 for the game one tick later and it ended the push 16-63 ms in (log: SCRIPT ACTIVITY 0 -> 2, then 2 -> 0, every
// try). In flat play the R2 that starts an activity is still held as it begins and the game is made for that, so the trigger held INTO an activity
// is now passed on; buttons and the grip are held off as before, and leaving an activity still holds a pulled trigger off until it is let go.
struct InputGate {
    bool previous=false,entering=false;uint32_t blocked[2]{};bool trigger[2]{},grip[2]{};
    bool transition(bool active){bool changed=active!=previous;entering=changed&&active;previous=active;return changed;}
    void filter(int hand,bool changed,uint32_t &buttons,float &t,float &g) {
        if(changed){blocked[hand]|=buttons;trigger[hand]=!entering&&t>.15f;grip[hand]=g>.15f;}
        blocked[hand]&=buttons;buttons&=~blocked[hand];
        if(t<.15f)trigger[hand]=false;if(g<.15f)grip[hand]=false;
        if(trigger[hand])t=0;if(grip[hand])g=0;
    }
};
inline bool nativeBody(int kind){return kind==Bamboo||kind==Haiku||kind==Clash;}
inline float wrap(float a){while(a>180)a-=360;while(a<-180)a+=360;return a;}
inline float gazeAxis(float error) {
    if(!std::isfinite(error)||fabsf(error)<1.5f)return 0;
    return copysignf(fminf(.65f,fmaxf(.10f,fabsf(error)/24.f)),error);
}
// One entry tween, never continuously fighting free headset movement.
struct Facing {
    bool active=false;float remaining=0,elapsed=0,last=0,duration=.65f;
    void begin(float difference){if(!std::isfinite(difference)){active=false;return;}remaining=wrap(difference);duration=fmaxf(.65f,fabsf(remaining)*1.5f/120.f);elapsed=last=0;active=true;}
    float step(float dt){if(!active||!std::isfinite(dt)||dt<=0)return 0;
        elapsed=fminf(duration,elapsed+fminf(dt,.05f));const float t=elapsed/duration,k=t*t*(3-2*t);
        const float delta=remaining*(k-last);last=k;if(t>=1)active=false;return delta;}
};
}
