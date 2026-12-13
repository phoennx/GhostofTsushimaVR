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
template<class Character>
inline bool displayed(const Character *chars, int count) {
    if(!chars || count<2 || count>96) return false;
    constexpr uint64_t seed=14695981039346656037ULL;
    uint64_t hash=seed;
    for(int i=0;i<count;++i) {
        const auto &ch=chars[i];
        uint16_t c=ch.code;
        // A native button token can separate two actions in the same layout.
        // Do not turn an arbitrary substring or line wrap into an action.
        if((c>=0xf000 && c<=0xf8ff) || (ch.index!=0xffff && (ch.index&0x8000))) {
            if(hash!=seed && label(hash)) return true;
            hash=seed;
            continue;
        }
        if(c<=32 || c==0xa0 || c==0xad || c=='-' || (c>=0x2000 && c<=0x200f) ||
           (c>=0x202a && c<=0x202f) || (c>=0x2066 && c<=0x2069) || c==0xfeff) continue;
        if(c>='A' && c<='Z') c+='a'-'A';
        hash=(hash^c)*1099511628211ULL;
    }
    return label(hash);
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
            if(who!=target && !(action==0x9d4803325e4956beULL && launched>=opener)) return false;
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
