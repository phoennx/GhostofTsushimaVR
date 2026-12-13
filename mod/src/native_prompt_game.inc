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
static u8* build(u8* renderer,u8* native) {
    if(!native || !renderer || !S || !vrin::cfg.enabled || !S->inActive || scratch.busy)return native;
    const bool replaceIcons=S->promptSeq && vrin::vrOwnsPrompts();
    const bool observeChain=vrin::assnOn.load(std::memory_order_relaxed) && !g_playFlat && !vrin::manualThird();
    if(!replaceIcons && !observeChain)return native;
    Layout l{};
    if(!safeCopy(&l,native,sizeof l)||!inputBounds(l))return native;
    // Copy through the existing guarded reader. Loose text layouts may have
    // incomplete vector metadata while the game replaces its font resources.
    if(!safeCopy(scratch.originalChars,l.chars,size_t(l.count)*sizeof(Character)))return native;
    l.chars=scratch.originalChars;
    // The label and button can be separate draws. Read the guarded original
    // text before glyph substitution. Menus, practice and pad-only input
    // must never arm an in-world action.
    if(observeChain && chain_prompt::displayed(l.chars,l.count) &&
       !vrin::cinematicInput() && !activityBody() &&
       !vrin::padFlatCtx(g_flatRender.load(),ui::fpBlockReason())) {
        vrin::observeChainPrompt(GetTickCount64(),c_present.load(std::memory_order_relaxed),
                                g_jinMode.load(std::memory_order_relaxed));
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

