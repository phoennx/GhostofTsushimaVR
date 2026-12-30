// Game side of the optional display overlays: the settings, the tail of the shared block
// and where the drawn blade was for each game frame. Included in gotvr.cpp after afwanc.
// With every overlay off, tail stays null and each call returns at once.
#pragma once
namespace display_tail {
static display_v2::Settings cfg;
static GvDisplayTail *tail=nullptr;

// Read only, once, before the host starts. The host accepts the tail by its header, so
// the header is written last and only when something is going to be published.
static void open(GvSharedBlock *block) {
    wchar_t ini[MAX_PATH];swprintf(ini,MAX_PATH,L"%ls\\gotvr.ini",g_dir);
    cfg=display_v2::readSettings([&](const wchar_t *key,int fallback){return (int)GetPrivateProfileIntW(L"gotvr",key,fallback,ini);});
    memset(&block->display,0,sizeof block->display);
    if(!cfg.any())return;
    GvDisplayTail &t=block->display;
    t.version=GV_DISPLAY_VERSION;t.bytes=sizeof t;t.status.stance=-1;
    for(auto &i:t.status.item)i={-1,-1,-1};
    MemoryBarrier();t.magic=GV_DISPLAY_MAGIC;
    tail=&t;
    logf("DISPLAY: optional overlays - blade %d, ranged %d, sight %d (drop marks %d)",(int)cfg.katana,(int)cfg.ranged,(int)cfg.sight,(int)cfg.drop);
}

// The drawn blade in the world, by game frame: the pose job writes it, Present reads it
// back for the image of the same frame.
struct BladeAt { u32 frame=0,epoch=0;float guard[3]{},tip[3]{}; };
static BladeAt blades[32];static SRWLOCK bladeLock=SRWLOCK_INIT;
// The steel's ends from the final joint matrices, after contact, recoil and weight.
template<class Steel> static void blade(const u8 *nd,int count,u32 frame,u32 epoch,const Steel &steel) {
    if(!tail||!cfg.katana)return;
    const float *world=*(const float *const *)(nd+0x278);
    BladeAt b;b.frame=frame;b.epoch=epoch;
    if(!world||!steel.sample(world,count,g_nativeUnitsPerM,b.guard,b.tip))return;
    AcquireSRWLockExclusive(&bladeLock);blades[frame&31]=b;ReleaseSRWLockExclusive(&bladeLock);
}
static bool bladeAt(u32 frame,u32 epoch,BladeAt &out) {
    AcquireSRWLockShared(&bladeLock);const BladeAt b=blades[frame&31];ReleaseSRWLockShared(&bladeLock);
    if(!b.epoch||b.frame!=frame||b.epoch!=epoch)return false;
    out=b;return true;
}
static void tick();                                          // hud_ranged_v2.h, game thread
static void image(const FramePkt &pk,u32 frame,u64 fence);   // hud_ranged_v2.h, Present
}
