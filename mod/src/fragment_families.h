#pragma once
#include "fragment_data.h"

// Actor names and joint counts, not an enemy list. The same model can
// appear on either side. Eligibility is determined at the original hit.
namespace death_fx {
struct Family {
    Hash hash;
    unsigned joints;
    const char* label;
    unsigned groups,draws;
    Hash names;
};
inline constexpr Family families[]={
    {name("adachi"),460,"adachi",110,862,0x3df035aedf1cbd05ull},
    {name("bandit"),637,"bandit",250,1056,0x6c66b92660e49381ull},
    {name("disciple"),643,"disciple",134,873,0xda9f64c853408d4full},
    {name("eagle"),630,"eagle",74,884,0x1a53f32a06146bdeull},
    {name("fune"),620,"fune",43,242,0x2540e0dcd02770b3ull},
    {name("heroine"),658,"heroine",190,1365,0x067784706623a048ull},
    {name("ishikawa"),627,"ishikawa",80,542,0x47dfcd7ca7766a3dull},
    {name("iyo"),613,"iyo",28,338,0x04da80a88bcd11baull},
    {name("kazumasa"),654,"kazumasa",43,457,0xf65dd95af0c7d0bdull},
    {name("kenji"),632,"kenji",38,412,0x186fd75f4249d213ull},
    {name("khan"),672,"khan",39,764,0x5411da7efece4756ull},
    {name("masako"),538,"masako",44,341,0x5724e6e0b5994433ull},
    {name("mongols_heavy_tribe_01"),656,"mongols_heavy_tribe_01",105,390,0x071a3e497a49a2f7ull},
    {name("mongols_heavy_tribe_02"),654,"mongols_heavy_tribe_02",109,465,0x6e70bcf4cd2b180bull},
    {name("mongols_heavy_tribe_03"),654,"mongols_heavy_tribe_03",111,471,0xbcf5cfdbc82d9893ull},
    {name("mongols_heavy_tribe_04"),654,"mongols_heavy_tribe_04",111,543,0xb90b6116d8c52b1bull},
    {name("mongols_heavy_tribe_05"),652,"mongols_heavy_tribe_05",115,562,0x654d3ad7d8530799ull},
    {name("mongols_heavy_tribe_06"),652,"mongols_heavy_tribe_06",133,581,0x654d3ad7d8530799ull},
    {name("mongols_melee_tribe_01"),650,"mongols_melee_tribe_01",137,659,0x362f7d1cc86b9337ull},
    {name("mongols_melee_tribe_02"),653,"mongols_melee_tribe_02",149,672,0xf52616855fb98337ull},
    {name("mongols_melee_tribe_03"),653,"mongols_melee_tribe_03",147,759,0x5b747e5f0a7e1427ull},
    {name("mongols_melee_tribe_04"),652,"mongols_melee_tribe_04",139,736,0x134c022bd037cfefull},
    {name("mongols_melee_tribe_05"),656,"mongols_melee_tribe_05",145,786,0xfaaeae47f2b7c451ull},
    {name("mongols_melee_tribe_06"),652,"mongols_melee_tribe_06",149,688,0x134c022bd037cfefull},
    {name("mongols_ranged_tribe_01"),650,"mongols_ranged_tribe_01",135,589,0x362f7d1cc86b9337ull},
    {name("mongols_ranged_tribe_02"),651,"mongols_ranged_tribe_02",141,659,0xa9d84add3ef3f9b0ull},
    {name("mongols_ranged_tribe_03"),653,"mongols_ranged_tribe_03",145,693,0x1e80dc0986d2260eull},
    {name("mongols_ranged_tribe_04"),654,"mongols_ranged_tribe_04",139,664,0x8d44aa640b2bd673ull},
    {name("mongols_ranged_tribe_05"),654,"mongols_ranged_tribe_05",147,720,0x195f252d0ec94303ull},
    {name("monk"),637,"monk",231,1120,0x6c66b92660e49381ull},
    {name("norio"),430,"norio",11,169,0xb9360c56fea52462ull},
    {name("ped_female"),635,"ped_female",309,1885,0xc2db267753acd261ull},
    {name("ped_male"),641,"ped_male",422,2243,0xf49d32d95ce8619cull},
    {name("pirate_female"),641,"pirate_female",148,785,0x2898604093de0e45ull},
    {name("pirate_male"),643,"pirate_male",320,1425,0x662b45e95403e5bbull},
    {name("reiko"),602,"reiko",36,416,0xda1d1bef5abf2521ull},
    {name("riku"),692,"riku",47,402,0x3726d8ad1ece85caull},
    {name("ronin"),655,"ronin",207,931,0x7caeb6d5d0ac3a27ull},
    {name("ryuzo"),614,"ryuzo",46,391,0x5a053af95a8b5243ull},
    {name("samurai"),637,"samurai",336,1291,0x6c66b92660e49381ull},
    {name("samurai_guardian"),643,"samurai_guardian",115,785,0x662b45e95403e5bbull},
    {name("shimura"),638,"shimura",105,951,0xc0e6e7cefbd1b063ull},
    {name("storyteller"),649,"storyteller",47,356,0x4a86f23ffa6bb419ull},
    {name("taka"),617,"taka",29,266,0x36a7b98c687347baull},
    {name("tenzo"),620,"tenzo",17,232,0x2540e0dcd02770b3ull},
    {name("yuriko"),656,"yuriko",35,209,0x71cee1b5b173d3a4ull},
};
inline const Family* family(Hash label,int count) {
    for(const auto& f:families)if(f.hash==label && int(f.joints)==count)return &f;
    return nullptr;
}
inline const Family* identify(const Memory& m,Address def,int count) {
    if(m.get<Hash>(def+0x18)!=name("c_root"))return nullptr;
    const Address owner=m.pointer(def+0x30);
    if(!owner || m.pointer(owner+8)!=def)return nullptr;
    return family(m.get<Hash>(m.pointer(owner)+0x18),count);
}
// An outfit can use a resolved draw definition without the package owner
// link. In that case match the complete ordered joint-name stream and both
// draw counts. A joint count alone is ambiguous, even among common enemies.
// The rendering path still needs the same live binding and exact mesh keys.
inline Hash rigKey(const Rig& rig) {
    Hash h=14695981039346656037ull;
    for(int i=0;i<rig.count;++i)h=(h^rig.hashes[i])*1099511628211ull;
    return h;
}
inline const Family* identify(const Memory& m,Address def,const Rig& rig) {
    if(const auto* f=identify(m,def,rig.count))return f;
    if(rig.count<64 || rig.count>1024 || rig.hashes[0]!=name("c_root") ||
       m.get<Hash>(def+0x18)!=name("c_root"))return nullptr;
    const auto owner=m.pointer(def+0x30);
    // A positive, incompatible family identity is never a fallback case.
    if(owner && m.pointer(owner+8)==def && m.get<Hash>(m.pointer(owner)+0x18))return nullptr;
    const unsigned groups=m.get<unsigned>(def+0x98), draws=m.get<unsigned>(def+0xa8);
    if(!groups || !draws)return nullptr;
    const auto names=rigKey(rig);
    const Family* match=nullptr;
    for(const auto& f:families) {
        if(f.joints!=unsigned(rig.count) || f.groups!=groups || f.draws!=draws || f.names!=names)continue;
        if(match)return nullptr;
        match=&f;
    }
    return match;
}
}
