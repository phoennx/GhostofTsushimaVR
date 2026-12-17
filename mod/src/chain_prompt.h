#pragma once
#include <cstdint>

namespace chain_prompt {
// Native UI string 0x609a32bd1db8d69d (Chain Assassinate). The renderer
// receives UTF-16, not the resource ID. Hash only the complete action label
// in each shipped locale, including the uppercase variants. Do not match a
// word inside a sentence, the ordinary action, or a Triangle icon by itself.
inline bool label(uint64_t signature) {
    switch(signature) {
    case 0x14563d2650641e3bULL: // turkish
    case 0x16f472e3743a13f8ULL: // czech
    case 0x1c8358696b2ff033ULL: // swedish
    case 0x3895d34dfaf46c42ULL: // hungarian
    case 0x3a1c963524c25b35ULL: // croatian
    case 0x41ea58d73cb2ed61ULL: // russian
    case 0x4555eba7546f1126ULL: // polish
    case 0x4e7b3591e8309471ULL: // british, english
    case 0x502d003a20b90662ULL: // hungarian
    case 0x5682ae538f6f8d41ULL: // greek
    case 0x5fee6b3667b6803eULL: // danish
    case 0x6557386e3345089eULL: // danish
    case 0x73841c08733a2193ULL: // french
    case 0x7e071d66dc089cbfULL: // finnish
    case 0x855de6046d8d5c53ULL: // french
    case 0x85960440e259bec6ULL: // polish
    case 0x8f2d809c7d9cf381ULL: // russian
    case 0x92ac3be54ab4e6abULL: // german
    case 0x93e57564a4346073ULL: // swedish
    case 0x97aece13370a7781ULL: // chinese
    case 0x9cdfa865dd2bc46fULL: // chinese_s
    case 0xa13c927edc7dc181ULL: // thai
    case 0xa21d6404443d7aa3ULL: // greek
    case 0xb9022e8ce6de2b86ULL: // korean
    case 0xbaebabbb3ae46a2bULL: // arabic
    case 0xcc5774b9a7118464ULL: // italian
    case 0xd0116246535886b3ULL: // dutch
    case 0xd46d6a241f0e7d11ULL: // norwegian
    case 0xe2c14429ccb50248ULL: // latino, spanish
    case 0xe8bdbcf9b7b86870ULL: // brazilian, portuguese
    case 0xef47d3354541826fULL: // czech
    case 0xf14e840954986f18ULL: // japanese
        return true;
    default: return false;
    }
}
// The same native layout can contain several actions separated by button
// tokens. Only discard an isolated End Suffering draw (0xda7a66c5c0b829bd),
// including any controller glyphs in that draw. Retain every mixed layout.
enum class Action { Unknown, Finish, Ordinary, Chain };
inline Action actionFor(uint64_t signature) {
    if(label(signature))return Action::Chain;
    switch(signature) {
    case 0x09724b5a4da25fa5ULL: // german
    case 0x10a1a058a7a0b4b0ULL: // japanese
    case 0x132b3941ead60b78ULL: // greek
    case 0x18c4466625e587b3ULL: // italian
    case 0x20ff391aff937927ULL: // arabic
    case 0x24302191835537a3ULL: // english
    case 0x2a194f6ba0714d14ULL: // portuguese
    case 0x324449bfccd72c84ULL: // swedish
    case 0x3343cc3f0f3eee66ULL: // finnish
    case 0x378d2663ca648347ULL: // turkish
    case 0x38b8943c80e29f0aULL: // russian
    case 0x4580cdd9381ef847ULL: // polish
    case 0x479bd4ba1fa95292ULL: // latino
    case 0x48ab158e56481743ULL: // french
    case 0x4cd2cbedab28fc27ULL: // croatian
    case 0x507c2e7a16c0cbe8ULL: // danish
    case 0x5e683d3801257f2fULL: // turkish
    case 0x64afe57665243e23ULL: // french
    case 0x6c104697c4898ceaULL: // russian
    case 0x719724fac884a89cULL: // dutch
    case 0x71e5f19c177c2d2eULL: // norwegian
    case 0x7306f935e7274a28ULL: // danish
    case 0x7a26414dbc106704ULL: // swedish
    case 0x81211c1cdea44e86ULL: // czech
    case 0x95b3d96d6256f00fULL: // english
    case 0x99f60a0318b86fb8ULL: // greek
    case 0x9d18073ff1e3340cULL: // spanish
    case 0xad11c9efd8c9be75ULL: // chinese
    case 0xb7fa986e05bad913ULL: // korean
    case 0xb9c9207da6b138caULL: // russian
    case 0xbae08321cd6616eeULL: // brazilian
    case 0xbe9288f55e094097ULL: // greek
    case 0xc17fbc2444b7d81bULL: // polish
    case 0xc289c851b73bf41aULL: // hungarian
    case 0xc355ac28d276572dULL: // thai
    case 0xc60f7ac34ca7d9aeULL: // norwegian
    case 0xcbc5fc4558bb5dafULL: // british, english
    case 0xe61fe4db5e63db5dULL: // czech
    case 0xe65965ee0eef7d86ULL: // finnish
    case 0xecaac95db84f961aULL: // hungarian
    case 0xfd3ec28e0d436ef6ULL: // chinese_s
        return Action::Finish;
    // Assassinate (0x2b030321c92f9fab) or Critical Strike (0xf94babe341ff3d48).
    // Both are the game's ordinary action. Neither ever authorizes Triangle.
    case 0x0467531e207963f1ULL: // greek
    case 0x0bbe7ae826763835ULL: // swedish
    case 0x17a5de60747cf710ULL: // finnish
    case 0x2348cdbaa7f471d1ULL: // greek
    case 0x32464d915df795bdULL: // russian
    case 0x391146bb510c5387ULL: // polish
    case 0x44f63b15fa8003bcULL: // british, english
    case 0x49bdd9bf3135c85dULL: // russian
    case 0x520294406d8009a1ULL: // latino, spanish
    case 0x5ffc98b507cd0f1dULL: // russian
    case 0x6c220569cf450954ULL: // german
    case 0x7296ef51dbdd5667ULL: // polish
    case 0x74883411f0b2b1baULL: // arabic
    case 0x79f38d2c07a209ffULL: // italian
    case 0x7d370c0817ff8ca4ULL: // chinese
    case 0x7d3a7608180559c2ULL: // chinese_s
    case 0x995b332f5f329013ULL: // turkish
    case 0x9b648fd8eb52ec99ULL: // czech
    case 0x9da4fe1d53eb23f5ULL: // swedish
    case 0x9fa78409e8638cf5ULL: // korean
    case 0xa518be8df709a96aULL: // czech
    case 0xdad556d0f84b8773ULL: // french
    case 0xdae26ed0f8563a97ULL: // brazilian, portuguese
    case 0xdc55e8676201371fULL: // dutch
    case 0xe0829c4ba137122aULL: // greek
    case 0xeaa37e1cdb219aebULL: // thai
    case 0xfa6650a61d8acf4dULL: // hungarian
    case 0xfca712529951b548ULL: // norwegian
    case 0xfdccd8095eae6598ULL: // japanese
    case 0xff69e1e44cd428c5ULL: // croatian
    case 0xffa5ead8feb8b8b4ULL: // danish
    case 0x0895a95bd0299602ULL: // arabic
    case 0x0a200f3f679de60eULL: // polish
    case 0x0f804b579db6c371ULL: // danish
    case 0x24d3a0dbbca7c725ULL: // italian
    case 0x2787e42177f346c2ULL: // british, english
    case 0x27b32a62ef2db0d1ULL: // danish
    case 0x285d5da9dd591ffaULL: // hungarian
    case 0x28ca5da9ddb5f1daULL: // hungarian
    case 0x2b4e20fe4381311aULL: // swedish
    case 0x415640fee1388a7aULL: // swedish
    case 0x4ddfacbf03b75323ULL: // french
    case 0x518108de27322b8cULL: // dutch
    case 0x5193b36720132a3bULL: // thai
    case 0x55f1d1a1a186b4d1ULL: // croatian
    case 0x5b402e1f4b388e54ULL: // russian
    case 0x5db41ff8271e9972ULL: // korean
    case 0x5e3469834b5d93b8ULL: // greek
    case 0x62a1625caa394238ULL: // greek
    case 0x67ecaeca3333eba1ULL: // spanish
    case 0x7acb962bba676a01ULL: // spanish
    case 0x7f254b7e0b09d882ULL: // finnish
    case 0x81f4736556984cccULL: // czech
    case 0x937243019c982ba3ULL: // german
    case 0x9681338b5f07faa9ULL: // chinese
    case 0xa159fd0836f317bbULL: // japanese
    case 0xb05d4364007f2e34ULL: // russian
    case 0xb68881f41b57e212ULL: // norwegian
    case 0xb80c5c667bacfc9dULL: // turkish
    case 0xd0c610bb6b851b7fULL: // chinese_s
    case 0xd93d2295ca6ab1bfULL: // brazilian, latino, portuguese
    case 0xe39965b36100cfa6ULL: // greek
    case 0xe80a47804762528cULL: // czech
    case 0xef8209f75481591fULL: // brazilian, latino, portuguese
    case 0xf2c92c62a5b2877dULL: // turkish
    case 0xf30b5c5b1c6e4374ULL: // russian
        return Action::Ordinary;
    default: return Action::Unknown;
    }
}
struct Actions {
    bool chain=false, ordinary=false, finish=false, other=false;
    bool onlyFinish()const{return finish && !ordinary && !chain && !other;}
};
template<class Character>
inline Actions readRuns(const Character *chars,int count,bool separateLines) {
    Actions out{};
    if(!chars || count<2 || count>96)return out;
    constexpr uint64_t seed=14695981039346656037ULL;
    uint64_t hash=seed;
    auto endWord=[&]{
        if(hash==seed)return;
        switch(actionFor(hash)){
        case Action::Finish:out.finish=true;break;
        case Action::Chain:out.chain=true;break;
        case Action::Ordinary:out.ordinary=true;break;
        default:out.other=true;break;
        }
        hash=seed;
    };
    for(int i=0;i<count;++i){
        const auto &ch=chars[i];
        uint16_t c=ch.code;
        if((separateLines && (c==10 || c==13)) || (c>=0xf000 && c<=0xf8ff) || (ch.index!=0xffff && (ch.index&0x8000))){
            endWord();continue;
        }
        if(c<=32 || c==0xa0 || c==0xad || c=='-' || (c>=0x2000 && c<=0x200f) ||
           (c>=0x202a && c<=0x202f) || (c>=0x2066 && c<=0x2069) || c==0xfeff)continue;
        if(c>='A' && c<='Z')c+='a'-'A';
        hash=(hash^c)*1099511628211ULL;
    }
    endWord();return out;
}
template<class Character>
inline Actions inspect(const Character *chars,int count) {
    // A single wrapped action keeps its full localized label. With icons in
    // another draw, X and Y can instead share a layout on separate lines.
    // Never accept a partial sentence or lose unrelated text in a mixed draw.
    auto a=readRuns(chars,count,false);
    if(a.other && !a.finish && !a.ordinary && !a.chain){
        for(int i=1;i+1<count;++i)if(chars[i].code==10 || chars[i].code==13){
            auto lines=readRuns(chars,count,true);
            if(!lines.other && !lines.finish && lines.chain && lines.ordinary)return lines;
            break;
        }
    }
    return a;
}
template<class Character>
inline bool displayed(const Character *chars,int count){return inspect(chars,count).chain;}

// An isolated enemy marker is not proof of an action. It supplies the
// owner of a *drawn* elevated offer only, never a standalone button.
inline bool belowPlayer(float dz,float distance, int attitude) {
    return attitude==2 && dz<=-100.f && distance>=-dz && distance<=2500.f;
}

// Observed on two different label -> native hero launch -> kill sequences.
// Other actions also use mode 16. The IDs after choosing the second/third
// targets are not openers (one also occurs in ordinary locomotion).
inline bool openerAction(uint64_t id) {
    return id==0x9d4803325e4956beULL || id==0xe13223d55f00779aULL;
}

// The opener has a text label. The choice AFTER the kill does not. In the
// Dec 13 trace the native opener killed its target, then Jin stayed in mode
// 16 with clock reason 22 at 0.1 for 6.5 seconds. Other moves also use that
// clock. Require the labelled press, the game's kill and the same action
// sequence. The clock by itself, a new marker or a timeout never grants Y.
struct Selection {
    uint64_t opener=0, target=0, victim=0, entered=0, sampled=0, accepted=0;
    float previous=1.f;
    bool live=false,ending=false;
    void begin(uint64_t who,uint64_t when) {
        *this={};
        if(who && when){opener=when;target=who;}
    }
    bool killed(uint64_t who,uint64_t now,int mode,uint64_t action,uint64_t launched) {
        if(!opener || !who || mode!=16 || now<opener || who==victim) return false;
        // The camera can name a different candidate from the game's choice.
        // Accept the observed native chain opener in that case ONLY when
        // launched by this press. Never identify generic kills by mode alone.
        if(!victim) {
            if(who!=target && !(openerAction(action) && launched>=opener && launched<=now)) return false;
        } else if(!accepted || now<accepted) return false;
        victim=who; accepted=0; sampled=0; live=false; ending=false; previous=1.f;
        return true;
    }
    void tick(uint64_t now,int mode,uint64_t modeSince,float scale,bool hidden,bool reset) {
        if(!opener)return;
        if(reset || (entered && (mode!=16 || modeSince!=entered))) {*this={};return;}
        if(mode!=16) {
            // The pad poll can precede entry into the action by a tick.
            if(now>=opener && now-opener>500)*this={};
            return;
        }
        if(!entered)entered=modeSince;
        if(!victim || hidden){live=false;return;}
        // Stop on the FIRST rising sample, before the game returns to full
        // speed. Pausing neither accepts Y nor ends the native sequence.
        if(scale>previous && previous<1.f) ending=true;
        previous=scale;
        live=!ending && scale>0.f && scale<1.f;
        sampled=now;
    }
    bool current(uint64_t now,int mode) const {
        return live && mode==16 && now>=sampled && now-sampled<150;
    }
};

// Use both a presentation count and a wall-clock limit. At high rates a
// stale prompt should vanish within two presents. At low rates a stopped
// renderer must not leave Triangle armed. The target is scanned separately.
struct Cue {
    uint64_t at=0,frame=0;
    int mode=-1;
    bool current(uint64_t now,uint64_t present,int playerMode) const {
        return at && now>=at && now-at<100 && present>=frame && present-frame<=2 &&
               playerMode==mode && mode>=0 && mode!=7;
    }
};
}
