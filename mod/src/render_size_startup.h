#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>

// Main-thread startup controller. A configured size is not proof of an allocated
// image. The observer supplies the real shared color texture's dimensions.
namespace render_size_startup {
struct EyeSize { int width, height; };

// Compare the game's picture and its *computed* swapchain back buffer. The
// desktop client, UI canvas and DLSS input may all legitimately differ. Some
// startup calls have no buffer size yet. The actual-texture verifier owns those.
inline bool rectangleFits(EyeSize requested, EyeSize picture, EyeSize buffer) {
    const bool known=buffer.width>0 && buffer.height>0;
    return picture.width==requested.width && picture.height==requested.height &&
           (!known || (buffer.width==requested.width && buffer.height==requested.height));
}

// Presets and adaptive steps specify the longer side. Round the other
// dimension to even pixels, just as the launcher does.
struct StepAspect {
    int width = 0, height = 0;
    bool alignAfw = false;
    static StepAspect parse(const wchar_t* value) {
        int w = 0, h = 0;
        wchar_t extra = 0;
        if (!value || std::swscanf(value, L"%4dx%4d%lc", &w, &h, &extra) != 2 ||
            w < 512 || h < 512 || w > 8192 || h > 8192 || w > 2*h || h > 2*w)
            return {};
        return {w, h};
    }
    EyeSize size(int side, int explicitHeight = 0) const {
        if (side <= 0) return {0, 0};
        if (explicitHeight > 0) return {side, explicitHeight};
        if (explicitHeight < 0 || width == height) return {side, side};
        const int longer = width > height ? width : height;
        const int shorter = width > height ? height : width;
        const int even = 2 * ((side * shorter + longer) / (2 * longer));
        // The engine aligns its final color, DLSS output and UI to 8.
        // Publishing a narrower buffer adds a second fractional resample
        // before AFW sees either eye. Preserve exact custom sizes above.
        const int aligned = alignAfw && side % 8 == 0 ? (even + 7) & ~7 : even;
        const int other = aligned < 512 ? 512 : aligned;
        return width > height ? EyeSize{side, other} : EyeSize{other, side};
    }
};

// A new installation has no local crash history. Initialize native stereo
// DLSS at the game's window size before requesting a larger headset image.
struct DlssBoot {
    int width = 0, height = 0;
    unsigned long long start = 0;
    bool allocatorLoss = false, recovered = false, initialSizeSucceeded = false, nativeBootPassed = false;
    bool nativeStartupLoss = false, gamePresented = false, flatBootPassed = false;
    bool repeatedNativeLoss = false;
    bool verifiedWindowFirst = false; // evidence for carrying the working boot sequence into DLAA
};
inline bool onLine(const char* line, const char* token) {
    if (!line) return false;
    const char* hit = std::strstr(line, token);
    const char* end = std::strchr(line, '\n');
    return hit && (!end || hit < end);
}
inline bool startupWorkerFatal(const char* text) {
    for (const char *fault=text; (fault=std::strstr(fault,"CRASH (first chance")); ++fault) {
        const char *end=std::strchr(fault,'\n');
        if (!end || std::strncmp(end+1,"CRASH REGISTERS:",16)!=0 ||
            !onLine(end+1," r14=887a0001 ") || !onLine(fault,"code c0000005")) continue;
        const bool oldAllocator=onLine(fault,"at game+0x43c320 writing 0000000000000000") &&
            onLine(fault,"game+0x50161f") && onLine(fault,"game+0x4d9c08");
        const bool newTerminal=onLine(fault,"at game+0x43c120 writing 0000000000000000") &&
            onLine(fault,"game+0x436bd8");
        const bool allocator=onLine(fault,"game+0x50141f") && onLine(fault,"game+0x4d9a08");
        const bool pipeline=onLine(fault,"game+0x4f70f0") && onLine(fault,"game+0x505cc7");
        if (oldAllocator || (newTerminal && (allocator || pipeline))) return true;
    }
    return false;
}
inline DlssBoot inspectDlssBoot(const char* text, bool complete) {
    DlssBoot boot;
    if(!text)return boot;
    boot.nativeBootPassed=std::strstr(text,"GPU BOOT: native presentation and GPU fence confirmed")!=nullptr;
    boot.flatBootPassed=std::strstr(text,"GPU BOOT: flat native presentation confirmed; enabling flat controls")!=nullptr;
    const bool hadImage=std::strstr(text,"pub: shared eye textures ")!=nullptr;
    boot.gamePresented=hadImage||boot.nativeBootPassed||boot.flatBootPassed||std::strstr(text,"GPU BOOT: native desktop presentation confirmed")||
                       std::strstr(text,"pub: swapchain ");
    boot.nativeStartupLoss=complete&&!boot.gamePresented&&startupWorkerFatal(text);
    boot.repeatedNativeLoss=boot.nativeStartupLoss &&
        (std::strstr(text,"GPU BOOT: prior startup device loss; entering the unmodified native renderer") ||
         std::strstr(text,"GPU BOOT: previous graphics startup loss; waiting for native flat display"));

    const bool quality = std::strstr(text, "DLSS quality: startup choice = quality ->") != nullptr;
    const bool inheritedDlaa = !quality && std::strstr(text, "DLSS quality: startup choice = dlaa ->") &&
        std::strstr(text, "render size: DLAA retaining verified window-first startup");
    if ((!quality && !inheritedDlaa) ||
        !std::strstr(text, "SAME-FRAME STEREO ON (vr_same_frame=1)") ||
        std::sscanf(text, "[%llu]", &boot.start) != 1) return boot;
    const char* requested = std::strstr(text, "render size: requested ");
    if (!requested || std::sscanf(requested, "render size: requested %d x %d per eye",
        &boot.width, &boot.height) != 2 || boot.width < 512 || boot.height < 512 ||
        boot.width > 8192 || boot.height > 8192) {boot.width=boot.height=0;return boot;}
    char observed[80];
    std::snprintf(observed,sizeof observed,"pub: shared eye textures %dx%d ",boot.width,boot.height);
    boot.initialSizeSucceeded=std::strstr(text,observed)!=nullptr;
    const bool desktop = std::strstr(text, "render size: DLSS device-loss recovery using the game's initial size") != nullptr;
    if (desktop || inheritedDlaa) {
        char wanted[112];
        std::snprintf(wanted, sizeof wanted, "STARTUP VERIFIED - actual eye textures %dx%d after recovery", boot.width, boot.height);
        boot.recovered = hadImage && std::strstr(text, wanted);
        boot.verifiedWindowFirst = boot.recovered && boot.initialSizeSucceeded;
        if (inheritedDlaa) {
            // A DLAA log supplies only the previous successful route. Do not
            // classify its failure as a Quality allocator loss or change what
            // a subsequent Quality launch would infer from a non-Quality run.
            boot.width = boot.height = 0;
            boot.start = 0;
            boot.recovered = boot.initialSizeSucceeded = false;
            return boot;
        }
    }
    if (!complete || hadImage) return boot;
    const char* size = std::strstr(text, "render size: game output ");
    int w=0,h=0,rw=0,rh=0,bw=0,bh=0;
    if (std::sscanf(size ? size : "", "render size: game output %dx%d (render %dx%d, back buffer %dx%d",
                    &w,&h,&rw,&rh,&bw,&bh) != 6 || bw != w || bh != h || rw <= 0 || rh <= 0 || rw >= w || rh >= h ||
        !((desktop && onLine(size,"(the game's own size)")) ||
          (onLine(size,"<- headset size from the mod") && w==boot.width && h==boot.height))) return boot;
    boot.allocatorLoss=boot.nativeStartupLoss;
    return boot;
}
template<class NativeLoss>
inline bool needsNativeFirst(const DlssBoot& last,bool flat,NativeLoss nativeLoss){
    return (flat?last.flatBootPassed:last.nativeBootPassed)||last.nativeStartupLoss||
           (!last.gamePresented&&nativeLoss());
}
// The launcher can replace the mod's log directory. The native renderer log
// is independent. Require this exact startup sequence, before any second boot.
inline bool nativePipelineLoss(const char* log) {
    if(!log)return false;
    const char* a=std::strstr(log,"[SwapChain] Successfully created.");
    const char* b=a?std::strstr(a,"[Render] Pipeline cache default.pso read succes"):nullptr;
    const char* d=b?std::strstr(b,"[D3D] ERROR! Device removed detected (0x887A0001: DXGI_ERROR_INVALID_CALL)"):nullptr;
    if(!d)return false;
    const char* pipeline=std::strstr(b,"[Render] CreateComputePipelineState failed.");
    const char* allocator=std::strstr(b,"CreateCommandAllocator(ToD3D12");
    const char* next=std::strstr(a,"[Startup] Build:");
    const char* running=std::strstr(b,"[Render] Working set:");
    const char* closed=std::strstr(b,"[SwapChain] Destroyed.");
    const char* op=(allocator&&allocator<d)?allocator:pipeline;
    return op&&op<d&&(!next||d<next)&&(!running||op<running)&&(!closed||op<closed);
}
inline bool smallerNativeImage(unsigned w, unsigned h, int requestedW, int requestedH) {
    return w >= 256 && h >= 256 && requestedW > 0 && requestedH > 0 &&
        std::uint64_t(w) * h < std::uint64_t(requestedW) * unsigned(requestedH);
}
inline bool useDesktopFirst(const DlssBoot& last, int width, int height) {
    if(width<512||height<512||width>8192||height>8192)return false;
    if(width!=last.width||height!=last.height)return true;
    return last.recovered || !last.initialSizeSucceeded;
}
enum class Action { None, Apply, Confirmed, Fullscreen, Budget, Failed };
struct State {
    int requested=0,requestedH=0;   // 29 Nov requestedH: the height of a width x height size (render_width / render_height); a square size has both equal
    unsigned observedW=0,observedH=0,stable=0;
    bool done=true,attempted=false,waitingNative=false;
    std::uint64_t verifyAt=0;
    void arm(int size){*this=State{};requested=requestedH=size;done=size<512||size>4096;}
    void arm(int width,int height){*this=State{};requested=width;requestedH=height;done=width<512||width>8192||height<512||height>8192;}
    void cancel(){done=true;}
    void applied(std::uint64_t now){if(!done&&attempted)verifyAt=now+5000;}
    Action poll(std::uint64_t now,bool vr,int wanted,unsigned width,unsigned height,
                bool settingsReady,bool windowed,bool budget,bool nativeSized,int wantedH=0){
        if(done)return Action::None;
        if(!vr||wanted!=requested||(wantedH>0 && wantedH!=requestedH)){done=true;return Action::None;}
        if(width==unsigned(requested)&&height==unsigned(requestedH)){
            done=true;return Action::Confirmed;
        }
        if(attempted||waitingNative){
            if(now>=verifyAt){done=true;return Action::Failed;}
            return Action::None;
        }
        // A native computation is already rebuilding the desired size. Do not
        // queue a second rebuild while its old image is still being retired.
        if(nativeSized){waitingNative=true;verifyAt=now+5000;return Action::None;}
        if(!width||!height||!settingsReady){stable=0;return Action::None;}
        if(!windowed){done=true;return Action::Fullscreen;}
        if(width!=observedW||height!=observedH){observedW=width;observedH=height;stable=1;return Action::None;}
        if(++stable<2)return Action::None;
        if(!budget){done=true;return Action::Budget;}
        // Latch BEFORE the native call: re-entry and failed application cannot
        // schedule another resize. Confirmation requires an actual new image.
        attempted=true;verifyAt=now+5000;return Action::Apply;
    }
};
}
