#include "../mod/src/render_size_startup.h"
#include <cassert>
#include <cstdio>
#include <string>
using namespace render_size_startup;
int main(){
    const auto portrait=StepAspect::parse(L"2064x2208");
    const auto landscape=StepAspect::parse(L"3840x3552");
    auto warp=portrait;
    warp.alignAfw=true;
    assert(portrait.size(2432).width==2274 && warp.size(2432).width==2280);
    assert(portrait.size(2880).width==2692 && warp.size(2880).width==2696);
    assert(warp.size(2692,2880).width==2692 && warp.size(2692,2880).height==2880);
    assert(warp.size(2692,-1).width==2692 && warp.size(2692,-1).height==2692);
    assert(warp.size(0).width==0 && warp.size(0).height==0);
    for(auto shape : {portrait,landscape,StepAspect{},StepAspect::parse(L"2048x2047")}) {
        for(int side=512;side<=4096;side+=8) {
            const EyeSize before=shape.size(side);auto afw=shape;afw.alignAfw=true;
            const EyeSize after=afw.size(side);
            assert(after.width%8==0 && after.height%8==0);
            assert(after.width<=side && after.height<=side);
            assert(after.width>=before.width && after.width-before.width<8);
            assert(after.height>=before.height && after.height-before.height<8);
            assert(afw.size(side+1).width==shape.size(side+1).width);
            assert(afw.size(side+1).height==shape.size(side+1).height);
        }
    }
    for (const EyeSize request : {portrait.size(2208), landscape.size(3840)}) {
        const EyeSize square{request.width,request.width};
        assert(rectangleFits(request,request,request));
        assert(rectangleFits(request,request,{0,0})); // unallocated, verify once published
        assert(!rectangleFits(request,square,request));
        assert(!rectangleFits(request,request,square));
        assert(!rectangleFits(request,request,{request.width-1,request.height}));
        State verification;
        verification.arm(request.width,request.height);
        assert(verification.poll(100,true,square.width,square.width,square.height,
                true,true,true,true,square.height)==Action::None);
        assert(verification.done && !verification.attempted && !verification.waitingNative);
    }
    assert(portrait.size(2208).width==2064 && portrait.size(2208).height==2208);
    assert(landscape.size(3840).height==3552 && landscape.size(3840).width==3840);
    assert(portrait.size(0).width==0 && portrait.size(0).height==0);
    assert(portrait.size(2048,-1).width==2048);
    assert(portrait.size(2496,2688).height==2688 && portrait.size(2496,2688).width==2496);
    for(const auto* shape:{L"square",L"",L"0x0",L"3840x512",L"1024x1512junk"})
        assert(StepAspect::parse(shape).size(2048).width==2048);
    for(int side=512;side<=4096;side+=32){
        auto p=portrait.size(side), l=landscape.size(side);
        assert(p.height==side && l.width==side && p.width>=512 && l.height>=512);
        assert(!(p.width%2) && !(l.height%2));
        if(side>=576){
            assert(std::abs(p.width*2208-side*2064)<=2208);
            assert(std::abs(l.height*3840-side*3552)<=3840);
        }
    }
    const std::string prefix =
        "[100] first startup line\n[105] SAME-FRAME STEREO ON (vr_same_frame=1)\n"
        "[107] DLSS quality: startup choice = quality -> AA -1 / UpscaleMethod 1 / UpscaleQuality 3\n"
        "[112] render size: requested 2208 x 2208 per eye\n";
    const std::string size =
        "[118] render size: game output 2208x2208 (render 1472x1472, back buffer 2208x2208, aspect 1.778) <- headset size from the mod\n";
    const std::string crash =
        "[131] CRASH (first chance): code c0000005 at game+0x43c320 writing 0000000000000000 | stack: game+0x50161f game+0x4d9c08\n"
        "CRASH REGISTERS: ... r14=887a0001 r15=4f\n";
    const auto first = inspectDlssBoot((prefix+size+crash).c_str(),true);
    std::string differentStart=prefix;differentStart.replace(1,3,"300");
    const auto next = inspectDlssBoot((differentStart+size+crash).c_str(),true);
    assert(useDesktopFirst(next,2208,2208));
    const std::string updatedCrash =
        "[312] CRASH (first chance - the game may still handle it): code c0000005 thread 20764 at game+0x43c120 writing 0000000000000000 | stack: game+0x436bd8 ";
    const std::string registers="\r\nCRASH REGISTERS: rip=7ff65a76c120 r14=887a0001 r15=4f\r\n";
    const auto allocator=inspectDlssBoot((prefix+size+updatedCrash+"game+0x50141f game+0x4d9a08"+registers).c_str(),true);
    const auto worker=inspectDlssBoot((differentStart+size+updatedCrash+"game+0x4f70f0 game+0x505cc7"+registers).c_str(),true);
    assert(useDesktopFirst(worker,2208,2208));
    assert(!inspectDlssBoot((prefix+size+updatedCrash+"game+0x4f70f0"+registers).c_str(),true).allocatorLoss);
    assert(!inspectDlssBoot((prefix+size+updatedCrash+"game+0x4f70f0 game+0x505cc7\r\nother exception"+registers).c_str(),true).allocatorLoss);
    assert(smallerNativeImage(1920,1080,2208,2208));
    assert(!smallerNativeImage(2208,2208,2208,2208) && !smallerNativeImage(3840,2160,2208,2208));
    assert(!smallerNativeImage(0,0,2208,2208) && !smallerNativeImage(~0u,~0u,2208,2208));
    assert(useDesktopFirst({},1920,1920) && smallerNativeImage(1920,1080,1920,1920));
    assert(useDesktopFirst(allocator,2208,2208));
    assert(!useDesktopFirst({},0,0));
    const auto healthy=inspectDlssBoot((prefix+size+"pub: shared eye textures 2208x2208 format 28 x4\n").c_str(),true);
    assert(!useDesktopFirst(healthy,2208,2208) && useDesktopFirst(healthy,2304,2304));
    assert(!inspectDlssBoot((prefix+size+crash).c_str(),false).allocatorLoss);
    assert(!inspectDlssBoot((prefix+size+"pub: shared eye textures 2208x2208\n"+crash).c_str(),true).allocatorLoss);
    assert(!inspectDlssBoot((prefix+size+crash.substr(0,crash.find(" r14="))).c_str(),true).allocatorLoss);
    std::string unrelated=crash;unrelated.replace(unrelated.find("0x50161f"),8,"0x502222");
    assert(!inspectDlssBoot((prefix+size+unrelated).c_str(),true).allocatorLoss);
    std::string differentMode=prefix;differentMode.replace(differentMode.find("quality ->"),10,"balanced ->");
    assert(!inspectDlssBoot((differentMode+size+crash).c_str(),true).allocatorLoss);
    const std::string held = "render size: DLSS device-loss recovery using the game's initial size\n";
    const auto incomplete = inspectDlssBoot((prefix+held+size+crash).c_str(),true);
    assert(useDesktopFirst(incomplete,2208,2208));
    const auto restored = inspectDlssBoot((prefix+held+"pub: shared eye textures 1920x1080\n"
        "render size: STARTUP VERIFIED - actual eye textures 2208x2208 after recovery\n").c_str(),false);
    assert(useDesktopFirst(restored,2208,2208) && useDesktopFirst(restored,2048,2048));
    // Quality -> native-size DLAA -> DLAA retains the proven startup
    // sequence, without treating unknown/ordinary DLAA as a prior failure.
    const std::string proof =
        "pub: shared eye textures 1920x1061 format 24 x6, generation 1\n"
        "render size: STARTUP RECOVERY - requested 2208x2208, allocated 1920x1061; one main-thread display apply\n"
        "pub: shared eye textures 2208x2208 format 24 x6, generation 2\n"
        "render size: STARTUP VERIFIED - actual eye textures 2208x2208 after recovery\n";
    const std::string inherited =
        "render size: DLAA retaining verified window-first startup, then restore 2208x2208 after a successful GPU frame\n";
    std::string dlaa=prefix;
    dlaa.replace(dlaa.find("quality ->"),std::string("quality -> AA -1 / UpscaleMethod 1 / UpscaleQuality 3").size(),
                 "dlaa -> AA 4 / UpscaleMethod 0 / UpscaleQuality -1");
    const auto qualityBoot = inspectDlssBoot((prefix+held+proof).c_str(),false);
    const auto dlaaBoot = inspectDlssBoot((dlaa+inherited+proof).c_str(),false);
    for (const auto& ok : {qualityBoot,dlaaBoot}) {
        assert(ok.verifiedWindowFirst && useDesktopFirst(ok,2208,2208) && useDesktopFirst(ok,2112,2304));
        assert(!ok.nativeStartupLoss && !ok.allocatorLoss);
    }
    assert(!healthy.verifiedWindowFirst && !first.verifiedWindowFirst && !restored.verifiedWindowFirst);
    assert(!inspectDlssBoot(nullptr,true).verifiedWindowFirst);
    assert(!inspectDlssBoot((dlaa+proof).c_str(),true).verifiedWindowFirst);
    assert(!inspectDlssBoot((dlaa+held+proof).c_str(),true).verifiedWindowFirst);
    assert(!inspectDlssBoot((differentMode+inherited+proof).c_str(),true).verifiedWindowFirst);
    assert(!inspectDlssBoot((dlaa+inherited+proof.substr(0,proof.find("STARTUP VERIFIED"))).c_str(),false).verifiedWindowFirst);
    std::string wrong=proof;wrong.replace(wrong.rfind("2208x2208"),9,"1920x1061");
    assert(!inspectDlssBoot((prefix+held+wrong).c_str(),true).verifiedWindowFirst);
    std::string aer=dlaa;aer.replace(aer.find("SAME-FRAME"),10,"ALTERNATE");
    assert(!inspectDlssBoot((aer+inherited+proof).c_str(),true).verifiedWindowFirst);
    const auto lostDlaa=inspectDlssBoot((dlaa+inherited+size+crash).c_str(),true);
    assert(!lostDlaa.verifiedWindowFirst && !lostDlaa.allocatorLoss && lostDlaa.nativeStartupLoss);
    assert(needsNativeFirst(lostDlaa,false,[]{return false;}));
    puts("PASS: verified native Quality to DLAA and repeat DLAA, direct/failed/unknown startup isolation");
    State s;s.arm(4096);
    auto poll=[&](unsigned w,unsigned h,std::uint64_t t=100){return s.poll(t,true,4096,w,h,true,true,true,false);};
    assert(poll(0,0)==Action::None); // Process alive does not mean renderer ready.
    assert(poll(2880,1620)==Action::None);
    assert(poll(2880,1620,116)==Action::Apply); // The tester's missed initial setup.
    assert(poll(2880,1620,117)==Action::None); // Native re-entry cannot apply twice.
    assert(poll(0,0,118)==Action::None); // Resource replacement in progress.
    assert(poll(4096,4096,140)==Action::Confirmed);
    assert(poll(2880,1620,7000)==Action::None); // Later settings are not fought.
    s.arm(4096);assert(poll(4096,4096)==Action::Confirmed);assert(!s.attempted);
    s.arm(4096);assert(poll(2880,1620)==Action::None);assert(poll(2880,1620,116)==Action::Apply);
    assert(poll(2880,1620,5115)==Action::None);assert(poll(2880,1620,5116)==Action::Failed);
    assert(poll(2880,1620,12000)==Action::None); // No retries after rejection/failure.
    s.arm(4096);assert(s.poll(1,true,4096,2880,1620,true,false,true,false)==Action::Fullscreen);
    s.arm(4096);assert(s.poll(1,true,4096,2880,1620,true,true,false,false)==Action::None);
    assert(s.poll(2,true,4096,2880,1620,true,true,false,false)==Action::Budget);
    s.arm(4096);assert(s.poll(1,false,4096,2880,1620,true,true,true,false)==Action::None);assert(s.done);
    s.arm(0);assert(s.done);s.arm(511);assert(s.done);s.arm(4097);assert(s.done);
    // 29 Nov a width x height size: confirmed only by an image of exactly that width and height
    s.arm(3756,3894);assert(!s.done);assert(s.poll(1,true,3756,3756,3894,true,true,true,false)==Action::Confirmed);
    s.arm(3756,3894);assert(s.poll(1,true,3756,3756,3756,true,true,true,false)!=Action::Confirmed);assert(!s.done);
    s.arm(3756,400);assert(s.done);s.arm(9000,3000);assert(s.done);
    s.arm(4096);assert(s.poll(1,true,2048,2880,1620,true,true,true,false)==Action::None);assert(s.done);
    s.arm(4096);assert(s.poll(1,true,4096,2880,1620,false,true,true,false)==Action::None);
    assert(s.poll(2,true,4096,2880,1620,true,true,true,true)==Action::None); // Already rebuilding natively.
    assert(poll(4096,4096,20)==Action::Confirmed);assert(!s.attempted);
    s.arm(4096);assert(poll(2880,1620)==Action::None);assert(poll(4096,1620)==Action::None);
    assert(poll(4096,1620,120)==Action::Apply); // Both axes, not just width.
    s.arm(4096);s.cancel();assert(poll(2880,1620)==Action::None);
    s.arm(4096);assert(poll(2880,1620)==Action::None);assert(poll(2880,1620,116)==Action::Apply);
    s.applied(6000); // A slow native rebuild gets its full confirmation interval after returning.
    assert(poll(2880,1620,10999)==Action::None);assert(poll(4096,4096,11000)==Action::Confirmed);
    puts("PASS: early/late sizing, actual-image confirmation, readiness, fullscreen/flat/budget guards, no duplicate/retry, both axes, manual ownership");
}
