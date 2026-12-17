#pragma once
#include <cstdint>

namespace spring_prompt {
// Native question 0x07c5cef798ff95db. The renderer holds UTF-16 code units.
// These are FNV-1a signatures over the complete normalized header in all 27
// installed locales, including upper/lowercase forms outside ASCII.
inline bool knownHeader(uint64_t signature) {
    switch(signature) {
    case 0x01131691384c5411ULL: // arabic
    case 0x012513b1284f68edULL: // swedish
    case 0x05a5c97fc00f00bdULL: // german
    case 0x0b18ca61a2957420ULL: // turkish
    case 0x132cef9afc6cf13bULL: // greek
    case 0x1dafaf1ed32564ecULL: // czech
    case 0x2115566aa6ce70c1ULL: // finnish
    case 0x2c7f5a6080910d44ULL: // spanish
    case 0x3033ca8bc17f749dULL: // german
    case 0x45d8f84562e830d9ULL: // hungarian
    case 0x47687700b3ea6ff5ULL: // latino
    case 0x4c190ecaff52af0bULL: // danish
    case 0x4cbe81d48c9daf43ULL: // french
    case 0x4e78f2dc36522345ULL: // korean
    case 0x4f7238fac10326a9ULL: // japanese
    case 0x521b0a7ebfa7460bULL: // polish
    case 0x52bb35f0d054385dULL: // russian
    case 0x54a8deb0a14cbbb0ULL: // hungarian
    case 0x5cab8196f72dc7c3ULL: // british, english
    case 0x62beba26e7eebbe4ULL: // spanish
    case 0x63b03bb72517492bULL: // danish
    case 0x66cbd6763ed39f23ULL: // turkish
    case 0x78a95ab135e461d1ULL: // thai
    case 0x83f0d72a6b6c3cecULL: // polish
    case 0x8d970d3034a6cfe3ULL: // french
    case 0x9aab2fda7715a746ULL: // croatian
    case 0x9d639df31cc149dfULL: // norwegian
    case 0xa50be467eb18b08cULL: // czech
    case 0xae55270841c04e43ULL: // chinese, chinese_s
    case 0xaeee0880d1167c12ULL: // dutch
    case 0xb447a05dbe8019bcULL: // italian
    case 0xb74a51f71746e253ULL: // croatian
    case 0xc0e4db179a6484edULL: // swedish
    case 0xdfdc8d5cff8756caULL: // greek
    case 0xe757a296d6e8941bULL: // greek
    case 0xf3c211591ac7a61dULL: // russian
    case 0xfc7060cfd4b93dfdULL: // russian
    case 0xfd177db4cafca15dULL: // brazilian, portuguese
        return true;
    default: return false;
    }
}

// Call on the guarded copy of a single HUD text layout, before substitution.
// Reject mixed draws. A topic or dialogue after the heading must not qualify.
template<class Character>
inline bool header(const Character *chars,int count) {
    if(!chars || count<2 || count>64)return false;
    uint64_t hash=14695981039346656037ULL;
    bool suffix=false;
    for(int i=0;i<count;++i){
        const auto &ch=chars[i];
        uint16_t c=ch.code;
        if(ch.index!=0xffff && (ch.index&0x8000))return false;
        if(c==0 && i==count-1)break;
        // Spacing, line breaks, bidi marks and the two native font switches.
        if(c==32 || (c>=9 && c<=13) || c==0xa0 || c==0xad || c==0x061c ||
           (c>=0x2000 && c<=0x200f) || (c>=0x2028 && c<=0x202f) ||
           c==0x205f || c==0x2060 || (c>=0x2066 && c<=0x2069) ||
           c==0x3000 || c==0xfeff || c==0xf25b || c==0xf25c)continue;
        // The suffix can be dots, an ellipsis, both, or a separate draw.
        if(c=='.' || c==0x2026 || c==0x3002 || c==0xff0e || c==0x06d4){
            suffix=true;
            continue;
        }
        if(suffix || c<32 || (c>=0xe000 && c<=0xf8ff))return false;
        if(c>='A' && c<='Z')c+='a'-'A';
        hash=(hash^c)*1099511628211ULL;
    }
    return knownHeader(hash);
}
}
