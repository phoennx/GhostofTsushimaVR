#pragma once
#include <cstdint>
namespace death_fx {
// Both reviewed retail versions. Each signature covers the first 32 bytes
// of a worker plus independent call-site checks in the game adapter.
struct NativeTarget { uint32_t offset,signature; };
struct Layout {
    uint32_t worker,clock,ticks,fragmentVt,expiryVt,preference,preferenceRead,bloodManager;
    NativeTarget spawn, root, groups, removeGroup, addGroup, joint, attach, detach, simulate, linear, angular, destroy, update, material, visualState, bloodMake, bloodStart, decals, indexedPaint;
    uint32_t animationEvent, animationFactories;
    NativeTarget spawnAttached, particleRoot;
};
inline constexpr Layout june{
    0x68f2d0,0x1489df4,0x1115f78,0x1160ba8,0x1160f28,0x1ce064a,0x5547e1,0x1497e68,
    {0x5a39b0,0xda85172du},   // spawn
    {0x9d4810,0x20976a2cu},   // root
    {0x58a040,0x02080ee1u},   // groups
    {0x58ee90,0x335afbcfu},   // removeGroup
    {0x587440,0x335afbcfu},   // addGroup
    {0x58ac00,0x9ee81dc2u},   // joint
    {0x93dec0,0x163bf3aau},   // attach
    {0x8493c0,0x935aa02eu},   // detach
    {0x9e4280,0x58c6a089u},   // simulate
    {0x591df0,0x8ae55ae0u},   // linear
    {0x591e20,0x7fb253c5u},   // angular
    {0x8499c0,0xab966326u},   // destroy
    {0x76d310,0x108fb760u},   // update
    {0x9da890,0x799c17cdu},   // material
    {0x9d6f60,0x99168f67u},   // visualState
    {0x5a3600,0xc4525e08u},   // bloodMake
    {0x74d630,0x2f5b5f57u},   // bloodStart
    {0x5870f0,0x12503290u},   // decals
    {0x586df0,0xaa08d487u},   // decal by pose index (rigid pieces have only the root)
    0x9ea467,0x1804098,           // animation particle event and factory directory
    {0x5a41d0,0xea3b3257u},       // spawn already attached to a joint
    {0x5a3840,0x137171e2u},       // take a typed root from that assembly
};
inline constexpr Layout november{
    0x68f3d0,0x149edf4,0x1127ef8,0x1172778,0x1172ad0,0x1cf535b,0x5548e1,0x14ace68,
    {0x5a3b10,0x9e53c2b0u},   // spawn
    {0x9d4d00,0x20976a2cu},   // root
    {0x58a1a0,0x95c4b522u},   // groups
    {0x58eff0,0x335afbcfu},   // removeGroup
    {0x5875a0,0x335afbcfu},   // addGroup
    {0x58ad60,0xe76f6f07u},   // joint
    {0x93e340,0x163bf3aau},   // attach
    {0x849830,0x935aa02eu},   // detach
    {0x9e4770,0x58c6a089u},   // simulate
    {0x591f50,0x46d923e7u},   // linear
    {0x591f80,0x6d0744f4u},   // angular
    {0x849e30,0xab966326u},   // destroy
    {0x76d410,0x3be5583du},   // update
    {0x9dad80,0x799c17cdu},   // material
    {0x9d7450,0xe1731548u},   // visualState
    {0x5a3760,0xc4525e08u},   // bloodMake
    {0x74d730,0x2f5b5f57u},   // bloodStart
    {0x587250,0x12503290u},   // decals
    {0x586f50,0xaa08d487u},   // decal by pose index (rigid pieces have only the root)
    0x9ea957,0x1819108,           // animation particle event and factory directory
    {0x5a4330,0xea3b3257u},       // spawn already attached to a joint
    {0x5a39a0,0x137171e2u},       // take a typed root from that assembly
};

inline uint32_t signature32(const unsigned char* data) {
    uint32_t h=2166136261u;
    for(int i=0;i<32;++i)h=(h^data[i])*16777619u;
    return h;
}
}
