// The NPC movement listener (component 0x21D) runs after HandleHit has
// applied HP. Only intercept the matching normal nonlethal hit reaction.
// Never alter the shared message, other listeners, death or guard state.
namespace windup_response {
using Native = int (*)(u8*,u8*);
static Native original=nullptr;
struct Scope {
    static inline thread_local Scope *current=nullptr;
    Scope *previous;
    u8 *enemy,*hero,*message=nullptr;
    float before;
    unsigned depth=0;
    bool consumed=false;
    Scope(bool steady,u8 *en,u8 *jin,float hp):previous(current),enemy(en),hero(jin),before(hp){
        current=steady ? this : nullptr;
    }
    ~Scope(){current=previous;}
    Scope(const Scope&)=delete;
};
struct Message {
    Scope *s;
    u8 *previous=nullptr;
    Message(u8 *actor,u8 *m):s(Scope::current){
        if(!s)return;
        previous=s->message;
        // Keep nested reactions independent, even for the same NPC.
        s->message=(++s->depth==1 && actor==s->enemy) ? m : nullptr;
    }
    ~Message(){if(s){s->message=previous;--s->depth;}}
    Message(const Message&)=delete;
};
static bool ordinary(Scope &s,u8 *ctrl,u8 *msg){
    if(!ctrl || !msg || msg!=s.message || s.consumed ||
       !readable(ctrl,0x40) || !readable(msg,0x98) ||
       *(u8**)(ctrl+0x38)!=s.enemy || *(u8**)(msg+0x30)!=s.enemy ||
       *(u8**)(msg+0x48)!=s.hero || !s.enemy || !s.hero || s.enemy==s.hero ||
       !readable(s.enemy+0x9C0,8) || !*(u8**)(ctrl+0x28) ||
       *(u8**)(ctrl+0x28)!=*(u8**)(s.enemy+0x9C0)) return false;
    const u32 flags=*(u32*)(msg+0x90);
    const u32 response=flags&0x1F800u;
    if((flags&0x41u)!=0x41u || (response!=0x800u && response!=0x1000u) ||
       ((flags&0x02000000u) && (!readable(msg+0x1A0,4) || *(u32*)(msg+0x1A0)!=0)))return false;
    const float dmg=rdF(msg+0x94);
    if(!(dmg<0 && -dmg<s.before) || !readable(s.enemy+0x3DFC,4) ||
       *(u32*)(s.enemy+0x3DFC)>=2 || !readable(s.enemy+0x1974,4))return false;
    const float hp=rdF(s.enemy+0x1974);
    return hp>0 && hp<s.before && std::isfinite(s.before);
}
static int handler(u8 *ctrl,u8 *msg){
    auto *s=Scope::current;
    if(s && ordinary(*s,ctrl,msg)){
        s->consumed=true;
        return 0; // same result as the native no-response path
    }
    return original(ctrl,msg);
}
}
