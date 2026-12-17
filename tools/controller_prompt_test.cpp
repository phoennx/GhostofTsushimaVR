#include "../mod/src/native_prompt_draw.h"
#include "../mod/src/chain_prompt.h"
#include "../mod/src/spring_prompt.h"
#include <array>
#include <cstdio>
#include <cstdlib>
using namespace native_prompt;
using namespace vrprompt;
static void check(bool value,const char* message){if(!value){std::fprintf(stderr,"FAIL %s\n",message);std::exit(1);}}
#include <atomic>
#include <cstring>
// Exercise the same native draw adapter used on both eyes, even before the
// optional controller icon table has arrived.
namespace fixture {
using u8=uint8_t; using LONG=long;
struct GvShared{int inActive=1;LONG promptSeq=0;vrprompt::Map controllerPrompts{};vrprompt::Localized controllerPromptNames{};};
static GvShared fs,*S=&fs;
static std::atomic<int>g_jinMode{1},g_flatRender{0};
static std::atomic<uint64_t> c_present{7};
static bool g_playFlat=false, act=false;
bool activityBody(){return act;}
static void logf(const char*,...){}
uint64_t GetTickCount64(){return 10;}
static const void *blockedCopy=nullptr;
bool safeCopy(void* d,const void*s,size_t n){
    if(!d || !s || d==blockedCopy)return false;
    std::memcpy(d,s,n);return true;
}
bool readable(const void*p,size_t){return p;}
template<class A,class F> bool gvRead(A*,F f){f();return true;}
namespace ui{
int fpBlockReason(){return 0;}
bool watch=false;
unsigned springDraws=0;
bool watchSpring(){return watch;}
void springSeen(){++springDraws;}
}
namespace vrin{
struct {bool enabled=true;}cfg;
bool third=false,cine=false;
std::atomic<bool>assnOn{true};
bool vrOwnsPrompts(){check(cfg.enabled && S->inActive,"no controller routing while inactive");return true;}
bool manualThird(){return third;}
bool cinematicInput(){return cine;}
bool padFlatCtx(bool a,int b){return a||b;}
bool ordinarySeen=false,chainSeen=false;
void observeActions(uint64_t,uint64_t,int,bool o,bool c){ordinarySeen=o;chainSeen=c;}
native_prompt::Route currentPromptRoute(const vrprompt::Map&){return native_prompt::ordinary();}
}
#include "../mod/src/native_prompt_game.inc"
static void draws(){
    auto draw=[](const char16_t *text,bool hidden=false,bool x=false,bool y=false,bool spring=false){
        vrin::ordinarySeen=vrin::chainSeen=false;
        Character chars[96]{};Line ln{};Layout layout{};
        for(;*text;++text)chars[layout.count++]={uint16_t(*text),uint16_t(*text>=0xf000?0x8000:1)};
        layout.chars=chars;layout.lines=&ln;layout.lineCount=1;ln.end=layout.count;
        const auto orig=layout;Character copy[96];std::memcpy(copy,chars,sizeof chars);
        void* renderer[3]{};auto *native=reinterpret_cast<u8*>(&layout);
        for(int eye=0;eye<2;++eye){
            bool skip=!hidden;
            const unsigned before=ui::springDraws;
            auto* out=game_prompts::build(reinterpret_cast<u8*>(renderer),native,skip);
            check(ui::springDraws==before+unsigned(spring),"stamp only the watched spring heading on each draw");
            check(out==native && skip==hidden,"suppress only complete crawler prompt in gameplay");
            check(vrin::ordinarySeen==x && vrin::chainSeen==y,"live labels reach input");
            check(!std::memcmp(&layout,&orig,sizeof layout)&&!std::memcmp(chars,copy,sizeof chars),"input remains native for second eye");
        }
    };
    for(int seq:{0,2}){
        fs.promptSeq=seq;
        const auto* end=u"\uf30a END SUFFERING";
        const auto* question=u"Reflect on\u2026.";
        draw(question);
        ui::watch=true;
        for(bool enabled:{false,true})for(int active:{0,1}){
            vrin::cfg.enabled=enabled;fs.inActive=active;
            const bool controllers=enabled && active;
            draw(question,false,false,false,true);
            draw(u"Reflect on serenity");
            draw(u"Reflect on\u2026.\nMy father");
            draw(end,controllers);
            draw(u"Assassinate\uf30bChain Assassinate",false,controllers,controllers);
        }
        vrin::cfg.enabled=true;fs.inActive=1;
        vrin::third=true;draw(question,false,false,false,true);vrin::third=false;
        blockedCopy=game_prompts::scratch.originalChars;draw(question);blockedCopy=nullptr;
        game_prompts::scratch.busy=true;draw(question);game_prompts::scratch.busy=false;
        ui::watch=false;
        draw(end,true);draw(u"END\nSUFFERING",true);
        draw(u"Assassinate\uf30bChain Assassinate",false,true,true);
        draw(u"Assassinate\r\nChain Assassinate",false,true,true);
        draw(u"Press to continue\nChain Assassinate");
        draw(u"X Assassinate later");draw(u"\uf30a");draw(u"End Suffering\uf30a Supplies");
        draw(u"Chain\nAssassinate",false,false,true);
        draw(u"\uf30a Critical Strike",false,true);
        for(auto b:{&g_playFlat,&vrin::third,&vrin::cine,&act}){
            *b=true;draw(end);draw(u"Assassinate");*b=false;
        }
        fs.inActive=0;draw(end);fs.inActive=1;
        g_flatRender=1;draw(end);g_flatRender=0;
        vrin::cfg.enabled=false;draw(end);vrin::cfg.enabled=true;
        vrin::assnOn=false;draw(u"Chain Assassinate");draw(end,true);vrin::assnOn=true;
    }
}
}
int main(){
    fixture::draws();
    auto prompts=[](const char16_t* p){
        Character chars[96]{};int n=0;
        for(;*p;++p){check(n<96,"test input");chars[n++]={uint16_t(*p),uint16_t(*p>=0xf000?0x8000:1)};}
        return chain_prompt::inspect(chars,n);
    };
    check(prompts(u"\uf30a END SUFFERING").onlyFinish(),"button plus crawler text");
    check(prompts(u"End Their Suffering\uf238").onlyFinish(),"crawler text plus button");
    check(prompts(u"\u7d50\u675f\u75db\u82e6").onlyFinish(),"localized exact label");
    check(prompts(u"Assassinate\uf30bChain Assassinate").chain,"chain persists");
    check(prompts(u"Assassinate\uf30bChain Assassinate").ordinary,"opener persists");
    check(!prompts(u"\uf30a").onlyFinish(),"button alone");
    check(!prompts(u"End Suffering\uf30a Supplies").onlyFinish(),"unrelated loot in mixed draw");
    check(!prompts(u"End Suffering\uf30a Assassinate").onlyFinish(),"separate actions");
    check(!prompts(u"Press X to End Suffering").onlyFinish(),"sentence");
    check(!prompts(u"Kunai Assassinate").ordinary && !prompts(u"Assassinate").chain,"no substring grants");
    check(!prompts(u"Critical Strike").chain && prompts(u"Critical Strike").ordinary,"ordinary critical");
    const char* touch="/interaction_profiles/oculus/touch_controller";
    const char* index="/interaction_profiles/valve/index_controller";
    check(identify(touch,"Oculus Touch Controller","SteamVR/OpenXR : playstation_vr2")==Family::Sense,"PSVR2 Touch emulation");
    check(identify(index,"Valve Index Controller","Bigscreen Beyond 2")==Family::Index,"Beyond uses real controllers");
    check(identify(index,"Valve Index Controller","SteamVR/OpenXR : playstation_vr2")==Family::Index,"Index paired to Sony headset");
    check(identify(touch,"Touch","Oculus Quest 2")==Family::Touch,"Quest 2");
    check(identify(touch,"Meta Quest Touch Plus Controller","PlayStation VR2")==Family::Touch,"named Quest controller on a Sony headset");
    check(identify(touch,"PICO 4 Controller","PlayStation VR2")==Family::Pico,"named PICO controller on a Sony headset");
    check(identify("/interaction_profiles/meta/touch_plus_controller","","PlayStation VR2")==Family::Touch,"device-specific Meta profile takes priority over the headset name");
    check(identify("/interaction_profiles/htc/vive_controller","","")==Family::Vive,"Vive wand");
    check(identify("/interaction_profiles/htc/vive_cosmos_controller","","")==Family::Touch,"Vive Cosmos face buttons");
    check(identify("/interaction_profiles/htc/vive_focus3_controller","","")==Family::Touch,"Vive Focus 3 face buttons");
    check(identify("/interaction_profiles/microsoft/motion_controller","","")==Family::Wmr,"WMR");
    check(identify("/interaction_profiles/hp/mixed_reality_controller","","")==Family::Reverb,"Reverb");
    check(identify("/interaction_profiles/valve/frame_controller","","")==Family::Frame,"Frame");
    check(identify("/interaction_profiles/bytedance/pico4_controller","","")==Family::Pico,"Pico");
    check(identify("/interaction_profiles/khr/simple_controller","","")==Family::Simple,"simple");
    check(physicalKey(Family::Sense,0,"/user/hand/left/input/y/click")==Key::Triangle,"Sense physical upper button");
    check(physicalKey(Family::Index,0,"/user/hand/left/input/b/click")==Key::B,"left Index B");
    check(physicalKey(Family::Pimax,0,"/user/hand/left/input/a/click")==Key::X,"Pimax left A alias");
    vrprompt::Map map{};vrprompt::Localized localized{};Route route=ordinary();
    for(auto &hand:map.hand)hand.family=Family::Sense;
    map.hand[0].key[unsigned(Control::Secondary)]=Key::Triangle;
    map.hand[1].key[unsigned(Control::Primary)]=Key::Cross;
    check(button(0xf312)==Button::Unknown&&button('A')==Button::Unknown,"unrelated keyboard, action token or text");
    Glyph art[5]{},latin[95]{};
    const uint16_t code[]={0xf082,0xf083,0xf236,0xf239,0xf2ec};
    for(int i=0;i<5;i++){art[i].code=code[i];art[i].advance=64;}
    for(int i=0;i<95;i++){latin[i].code=uint16_t(32+i);latin[i].advance=24;}
    Font fonts[3]={{latin,95,1},{art,5,1},{latin,95,1}};
    Character chars[]={{0xf310,0x8002,32,{1,2}},{'a',65,12,{}},{0xf324,0x8003,32,{}},{0xf2ec,0x8004,32,{}}};
    auto original=std::array<Character,4>{chars[0],chars[1],chars[2],chars[3]};
    Line lines[2]={{44,{},0,2,{}},{64,{},2,4,{}}};
    Layout src{};src.chars=chars;src.count=4;src.lines=lines;src.lineCount=2;src.width=64;
    DrawCopy first{},second{};
    check(substitute(src,fonts,route,map,localized,first),"rewrite genuine atlas buttons");
    check(substitute(src,fonts,route,map,localized,second),"same cached input for other eye");
    check(first.chars[0].index==0x8001&&first.chars[2].index==0x8000&&first.chars[3].index==0x8004&&first.chars[1].code=='a',"native symbols from resolved font indices");
    check(first.chars[0].extra[0]==1&&first.chars[0].extra[1]==2&&!std::memcmp(first.chars,second.chars,sizeof chars)&&!std::memcmp(chars,original.data(),sizeof chars),"retain stereo and cached UI");
    map.hand[0].family=Family::Index;map.hand[0].key[unsigned(Control::Secondary)]=Key::B;
    const auto indexLegend=legend(0xf239,route,map,localized);check(indexLegend.side==0&&indexLegend.symbol==0xf237,"Index left B is side-labelled");
    map.hand[0].key[unsigned(Control::Secondary)]=Key::Other;std::strcpy(localized.other[0][unsigned(Control::Secondary)],"lever");
    check(substitute(src,fonts,route,map,localized,first)&&first.lines[1].end==10&&first.chars[2].code=='L'&&first.chars[4].code=='l'&&first.layout.width>src.width,"runtime-remapped physical label and extents");
    map.hand[0].key[unsigned(Control::Secondary)]=Key::None;
    check(!std::strcmp(legend(0xf239,route,map,localized).text,"Unbound"),"truly unbound action");
    src.chars=original.data();src.count=1;src.lineCount=1;
    Line broken{32,{},0,17,{}};src.lines=&broken;
    check(!substitute(src,fonts,route,map,localized,first),"reject partial load layout");
    check(legend(0xf2ec,route,map,localized).keep,"inventory art unaffected");
    const uint16_t triggers[][2]={{0xf085,0xf087},{0xf0e1,0xf0e3},{0xf23b,0xf23d},
                                  {0xf264,0xf266},{0xf273,0xf275}};
    for(auto family:{Family::Touch,Family::Index,Family::Pico,Family::Frame,Family::Vive,
                     Family::Wmr,Family::Reverb,Family::Pimax,Family::Simple}) {
        for(unsigned h=0;h<2;++h){
            map.hand[h].family=family;
            map.hand[h].key[unsigned(Control::Trigger)]=physicalKey(family,h,"/input/trigger/value");
        }
        for(const auto &style:triggers)for(unsigned h=0;h<2;++h){
            auto same=legend(style[h],ordinary(),map,localized);
            check(same.keep&&same.symbol==style[h]&&!same.text&&same.side<0,"authored trigger stays a single native icon");
            auto swap=ordinary();swap.slots[unsigned(h?Button::RT:Button::LT)].hand=1-int(h);
            auto other=legend(style[h],swap,map,localized);
            check(!other.keep&&other.symbol==style[1-h]&&!other.text,"swapped trigger uses opposite side from same atlas");
        }
    }
    check(localizedShoulder(Family::Touch,1,"R2 Trigger")==Key::R2 &&
          localizedShoulder(Family::Sense,0,"Left Trigger")==Key::L2 &&
          localizedShoulder(Family::Index,1,"Right Trigger")==Key::Trigger &&
          localizedShoulder(Family::Touch,0,"R2 Trigger")==Key::Other &&
          localizedShoulder(Family::Touch,1,"Trigger lock")==Key::Other,"exact effective component and correct side");
    const uint16_t grips[][2]={{0xf084,0xf086},{0xf0e0,0xf0e2},{0xf23a,0xf23c},
                               {0xf263,0xf265},{0xf272,0xf274}};
    for(unsigned h=0;h<2;++h) {
        map.hand[h].family=Family::Touch;
        map.hand[h].key[unsigned(Control::Grip)]=physicalKey(Family::Touch,h,"/input/squeeze/value");
    }
    for(unsigned h=0;h<2;++h) {
        for(const auto &style:grips) {
            auto same=legend(style[h],ordinary(),map,localized);
            check(same.keep&&same.symbol==style[h]&&!same.text&&same.side<0,"use authored grip icon");
            auto swapped=ordinary();swapped.slots[unsigned(h?Button::RB:Button::LB)].hand=1-int(h);
            check(legend(style[h],swapped,map,localized).symbol==style[1-h],"swapped grip stays in the same atlas style");
        }
    }
    check(localizedShoulder(Family::Touch,1,"Right Grip")==Key::Grip &&
          localizedShoulder(Family::Sense,1,"Squeeze")==Key::R1 &&
          localizedShoulder(Family::Touch,0,"R1 Grip")==Key::Other &&
          localizedShoulder(Family::Index,1,"Grip sensor override")==Key::Other,"recognize an opaque grip without claiming a remap");
    Glyph triggerArt[2]{};triggerArt[0].code=0xf23b;triggerArt[1].code=0xf23d;
    for(auto &g:triggerArt)g.advance=64;
    Font triggerFonts[3]={{latin,95,1},{triggerArt,2,1},{latin,95,1}};
    Character indirect{0xf310,0x8001,32,{7,9}};
    Line single{32,{},0,1,{}};Layout rt{};rt.chars=&indirect;rt.lines=&single;rt.count=rt.lineCount=1;rt.width=32;
    check(!substitute(rt,triggerFonts,ordinary(),map,localized,first),"unmodified native layout for the reported trigger");
    route=ordinary();route.slots[unsigned(Button::RT)].hand=0;
    for(int eye=0;eye<2;++eye){
        check(substitute(rt,triggerFonts,route,map,localized,first)&&first.layout.count==1&&
              first.chars[0].index==0x8000&&first.chars[0].code==0xf23b&&first.chars[0].extra[1]==9 &&
              first.lines[0].width==32&&indirect.index==0x8001,"renderer uses button atlas, preserves source and extents for both eyes");
    }
    std::puts("Controller prompts: resolved native art, PSVR2 / Index / Quest / Pimax / Frame / Pico / wand / WMR / Simple, remaps and both eyes PASS");
}

