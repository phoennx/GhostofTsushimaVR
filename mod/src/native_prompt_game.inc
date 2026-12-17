// Native text renderer 0x5AD240: high bit on a glyph index chooses the button
// atlas. The original codepoint can instead be an indirect F3xx action token.
namespace game_prompts {
using namespace native_prompt;
static bool font(void* object,Font& out){
    if(!object)return false;
    struct Fields { uint8_t pre[0x24];float scale;uint8_t pad[0x18];const Glyph* glyphs;int count; };
    static_assert(offsetof(Fields,glyphs)==0x40 && offsetof(Fields,count)==0x48);
    Fields raw{};
    if(!safeCopy(&raw,object,sizeof raw)||!raw.glyphs||raw.count<=0||raw.count>0x7fff ||
       !std::isfinite(raw.scale)||raw.scale<=0.f)return false;
    if(!readable(raw.glyphs,size_t(raw.count)*sizeof(Glyph)))return false;
    out={raw.glyphs,raw.count,raw.scale};return true;
}
struct Scratch {
    DrawCopy copy;
    Character originalChars[sourceLimit];
    Line originalLines[lineLimit];
    GvShared *shared=nullptr;
    LONG generation=-1;
    vrprompt::Map bindings{};
    vrprompt::Localized names{};
    bool busy=false;
};
static thread_local Scratch scratch;
static u8* build(u8* renderer,u8* native,bool& suppress) {
    suppress=false;
    if(!native || !renderer || !S || scratch.busy)return native;
    const bool controllers=vrin::cfg.enabled && S->inActive;
    const bool replaceIcons=controllers && S->promptSeq && vrin::vrOwnsPrompts();
    const bool firstPerson=controllers && !g_playFlat && !vrin::manualThird();
    const bool watchSpring=ui::watchSpring();
    if(!replaceIcons && !firstPerson && !watchSpring)return native;
    Layout l{};
    if(!safeCopy(&l,native,sizeof l)||!inputBounds(l))return native;
    // Copy through the existing guarded reader. Loose text layouts may have
    // incomplete vector metadata while the game replaces its font resources.
    if(!safeCopy(scratch.originalChars,l.chars,size_t(l.count)*sizeof(Character)))return native;
    l.chars=scratch.originalChars;
    // The question can be visible while a physical pad owns the controls.
    if(watchSpring && spring_prompt::header(l.chars,l.count))ui::springSeen();
    // Inspect original text before icon substitution. Don't modify the game's
    // layout, text, action state or reused font tables, even on the second eye.
    if(firstPerson){
        const auto actions=chain_prompt::inspect(l.chars,l.count);
        if((actions.onlyFinish() || actions.chain || actions.ordinary) &&
           !vrin::cinematicInput() && !activityBody() &&
           !vrin::padFlatCtx(g_flatRender.load(),ui::fpBlockReason())){
            if(actions.onlyFinish()){
                suppress=true;
                static std::atomic<bool> reported{false};
                if(!reported.exchange(true))logf("CRAWL: suppressed native End Suffering draw in first person");
                return native;
            }
            if(vrin::assnOn.load(std::memory_order_relaxed))
                vrin::observeActions(GetTickCount64(),c_present.load(std::memory_order_relaxed),
                                     g_jinMode.load(std::memory_order_relaxed),actions.ordinary,actions.chain);
        }
    }
    if(!replaceIcons)return native;
    bool icons=false;
    for(int i=0;i<l.count;++i)if((l.chars[i].index&0x8000u)&&l.chars[i].index!=0xffffu){icons=true;break;}
    if(!icons || !safeCopy(scratch.originalLines,l.lines,size_t(l.lineCount)*sizeof(Line)))return native;
    l.lines=scratch.originalLines;
    if(scratch.shared!=S||scratch.generation!=S->promptSeq){
        if(!gvRead(&S->promptSeq,[&]{
            scratch.bindings=S->controllerPrompts;scratch.names=S->controllerPromptNames;
            scratch.generation=S->promptSeq;
        })){scratch.generation=-1;return native;}
        scratch.shared=S;
    }
    void* objects[3]{};if(!safeCopy(objects,renderer,sizeof objects))return native;
    Font fonts[3]{};
    if(!font(objects[1],fonts[1]))return native;
    font(objects[0],fonts[0]);font(objects[2],fonts[2]);
    if(!substitute(l,fonts,vrin::currentPromptRoute(scratch.bindings),scratch.bindings,scratch.names,scratch.copy))return native;
    return reinterpret_cast<u8*>(&scratch.copy.layout);
}
}

