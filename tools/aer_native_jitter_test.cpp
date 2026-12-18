#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include "../mod/src/aer_jitter.h"
#include "../mod/src/aer_camera_cut.h"
#include "aer_pair_reprojection_fixture.h"

// The recorded left NGX evaluate at counter 1832 supplies row zero. Counter
// 1831 supplies row seven although its frozen right raster still has row six.
static constexpr float ngxX[8]={-.4375f,.0625f,-.1875f,.3125f,-.3125f,.1875f,-.0625f,.4375f};
static constexpr float ngxY[8]={.4375f,.0625f,-.3125f,.3125f,-.0625f,-.4375f,.1875f,-.1875f};
using Rows=aer_jitter::NativePairs::Rows;

static void nativeTable(Rows& rows) {
    for(unsigned i=0;i<8;i++){
        rows[i][0]=ngxX[i];
        rows[i][1]=-ngxY[i]; // the retail upscaler reads this with a negation
        rows[i][2]=float(100+i);
        rows[i][3]=float(200+i);
    }
}

static double fineDetail(double x,double y) {
    return .5+.22*std::sin(2.71*x+.86*y)+.18*std::cos(.53*x-2.39*y);
}

static bool cutsceneSequence(unsigned rasterRowOffset) {
    Rows rows{},original{};
    nativeTable(rows);
    std::memcpy(original,rows,sizeof rows);
    aer_jitter::NativePairs jitter;
    unsigned sample[2][8]{},mask[2]{},fallbackMask[2]{},disagreement[2]{};
    float rasterX=0,rasterY=0;
    bool recordedPair=true;
    for(unsigned f=0;f<112;f++) {
        const unsigned eye=f&1u,before=1829+f,counter=before+1;
        jitter.begin(rows,before,eye,11);
        if(eye==0){
            const auto& projected=rows[(counter+rasterRowOffset)&7u];
            rasterX=projected[0];rasterY=projected[1];
            jitter.observe(rows,counter,rasterX,rasterY);
        }
        const auto& evaluated=rows[counter&7u];
        // Keep the camera and independent retail NGX request in their own spaces.
        const float requestX=evaluated[0],requestY=-evaluated[1];
        if(rasterRowOffset==0 && counter==1831)
            recordedPair &= rasterX==-.0625f && -rasterY==.1875f && requestX==.4375f && requestY==-.1875f;
        if(rasterRowOffset==0 && counter==1832)
            recordedPair &= rasterX==-.4375f && -rasterY==.4375f && requestX==rasterX && requestY==-rasterY;
        if(f<16 || (f>=64 && f<80)){
            for(unsigned i=0;i<8;i++)if(rasterX==ngxX[i] && -rasterY==ngxY[i]){
                if(f<16)fallbackMask[eye]|=1u<<i;
                else { mask[eye]|=1u<<i;sample[eye][(f-64)/2]=i; }
            }
        }
        if(f>=64 && (requestX!=rasterX || requestY!=-rasterY))++disagreement[eye];
    }
    double error[2]{},legacyError[2]{};
    constexpr unsigned count=192*72;
    for(int eye=0;eye<2;eye++)for(unsigned y=0;y<72;y++)for(unsigned x=0;x<192;x++) {
        const double wx=x+eye*.73, wy=y-eye*.13;
        double reconstructed=0,reference=0,legacy=0;
        for(unsigned f=0;f<8;f++){
            const unsigned actual=sample[eye][f],old=(1830+rasterRowOffset+2*f)&7u;
            reconstructed+=fineDetail(wx+ngxX[actual],wy+ngxY[actual]);
            reference+=fineDetail(wx+ngxX[f],wy+ngxY[f]);
            legacy+=fineDetail(wx+ngxX[old],wy+ngxY[old]);
        }
        error[eye]+=std::fabs(reconstructed-reference)/8;
        legacyError[eye]+=std::fabs(legacy-reference)/8;
    }
    std::printf("native raster offset %u, unpaired L/R masks %02x/%02x, calibrated %02x/%02x, "
                "wrong native L/R offsets %u/%u, detail error L/R %.9f/%.9f (unpaired %.6f/%.6f)\n",
                rasterRowOffset,fallbackMask[0],fallbackMask[1],mask[0],mask[1],disagreement[0],disagreement[1],
                error[0]/count,error[1]/count,legacyError[0]/count,legacyError[1]/count);
    const unsigned parity=(rasterRowOffset&1u)?0xaa:0x55;
    bool ok=recordedPair && jitter.active();
    for(int e=0;e<2;e++)
        ok &= fallbackMask[e]==parity && mask[e]==255 && disagreement[e]==0 &&
              error[e]/count<1e-8 && legacyError[e]/count>.01;
    // A flat movie publishes one shared eye image. Release ownership of the
    // jitter table on that transition and require fresh observations on return.
    jitter.leave(rows);
    ok &= !std::memcmp(rows,original,sizeof rows) && !jitter.active();
    for(unsigned f=0;f<20;f++){
        jitter.begin(rows,2000+f,f&1,12);
        if(!(f&1))jitter.observe(rows,2001+f,original[(2001+f)&7][0],original[(2001+f)&7][1]);
    }
    return ok && !jitter.active() && !std::memcmp(rows,original,sizeof rows);
}

static bool cutBeforeNativeEffects() {
    aer_camera_cut::Pair cuts;
    constexpr std::uintptr_t camera = 0x2000;
    int lostLeft = 0, staleRight = 0, carried = 0;
    // The game clears the main camera's cut at each frame end. Its signed
    // temporal-lighting pattern comes from one of two very different shots.
    // DLSS resets separately, after this pre-upscale temporal input is drawn.
    unsigned previous[2]{}, stockPrevious[2]{}, expectedPrevious[2]{};
    double stockError[2]{}, fixedError[2]{};
    for (unsigned pair = 0; pair < 241; ++pair) {
        const bool cut = pair == 0 || pair%30 == 1;
        for (int eye=0; eye<2; ++eye) {
            const unsigned f = 401u+pair*2u+unsigned(eye);
            const int native = cut && !eye ? 0x101 : 0;
            const int missing = cuts.missing(true,eye==1,eye,camera,f,5,native);
            const int effective = native ? native : missing;
            lostLeft += !eye && native!=effective;
            staleRight += eye && !cut && effective!=0;
            carried += missing!=0;
            const unsigned scene = (pair/30u+eye)%2u ? 237u:11u;
            auto draw = [scene](unsigned history, bool reset) {
                return reset ? scene : (history*7u+scene)/8u;
            };
            expectedPrevious[eye]=draw(expectedPrevious[eye],cut);
            previous[eye]=draw(previous[eye],effective!=0);
            stockPrevious[eye]=draw(stockPrevious[eye],native!=0);
            fixedError[eye]+=std::fabs(double(previous[eye])-expectedPrevious[eye]);
            stockError[eye]+=std::fabs(double(stockPrevious[eye])-expectedPrevious[eye]);
        }
    }
    bool ok = !lostLeft && !staleRight && carried==9 && !fixedError[0] && !fixedError[1] &&
              !stockError[0] && stockError[1]>100;
    std::printf("native pre-upscale post-cut scene error L/R %.0f/%.0f -> %.0f/%.0f, %d paired cuts\n",
                stockError[0],stockError[1],fixedError[0],fixedError[1],carried);
    for(int why=0;why<8;++why) {
        cuts.missing(true,false,0,camera,100u,7u,0x101);
        const bool active=why!=0, frozen=why!=1;
        const int phase=why==2?0:1;
        const unsigned f=why==3?102u:101u, epoch=why==4?8u:7u;
        const auto cam=why==5?camera+16:camera;
        const int native=why==6?0x44:0;
        const int out=cuts.missing(active,frozen,phase,cam,f,epoch,native);
        ok &= out==(why==7?0x101:0);
        ok &= !cuts.missing(true,true,1,camera,101u,7u,0);
    }
    cuts.missing(true,false,0,camera,UINT32_MAX,5,0x44);
    ok &= cuts.missing(true,true,1,camera,0,5,0)==0x44;
    cuts.missing(true,false,0,camera,100,5,1);
    cuts.missing(true,false,0,camera,102,5,0);
    ok &= !cuts.missing(true,true,1,camera,103,5,0);
    return ok;
}

static bool cutBankParity() {
    using Stamp=aer_jitter::ViewSample;
    bool ok=true;
    for (unsigned frame : {40u,UINT32_MAX}) {
        const Stamp first{0x2000,frame,9,12,0};
        const Stamp second{0x2000,frame+1u,9,12,1};
        for (int mismatch=0;mismatch<=6;++mismatch) {
            aer_camera_cut::CutBank fog,shadow;
            Stamp right=second;
            if (mismatch==1) right.camera+=16;
            if (mismatch==2) ++right.frame;
            if (mismatch==3) ++right.epoch;
            if (mismatch==4) ++right.cut;
            if (mismatch==5) right.eye=0;
            if (mismatch!=6) {fog.record(first);shadow.record(first);}
            ok &= !fog.keepLeft(first) && !shadow.keepLeft(first);
            // Fog saves immediately after integration. Pass 25 must copy
            // the left result before the right pass replaces the live mask.
            const int leftVolume=fog.keepLeft(right)?11:-1;
            const int leftMask=shadow.keepLeft(right)?11:-1;
            ok &= leftVolume==leftMask && leftMask==(mismatch==0?11:-1);
            fog.record(second);shadow.record(second);
            ok &= !fog.keepLeft(second) && !shadow.keepLeft(second);
        }
    }
    std::printf("%s cut fog/shadow parity including frame wrap and stale identity rejection\n",ok?"PASS":"FAIL");
    return ok;
}

static bool balancedPair(unsigned shift, bool sameFrame=false) {
    Rows rows{},original{};
    nativeTable(rows);std::memcpy(original,rows,sizeof rows);
    aer_jitter::NativePairs jit;
    float x=0,y=0;unsigned mask=0;
    for(unsigned i=0;i<192;++i){
        unsigned eye=sameFrame?0:i&1u,c=i+1;
        // Change the request on the right eye to verify latching.
        jit.begin(rows,i,eye,1,!eye && i<120);
        if(!eye){
            x=rows[(c+shift)&7][0];y=rows[(c+shift)&7][1];
            jit.observe(rows,c,x,y);
        }
        if(i<48)continue;
        if(!jit.active()||rows[c&7][0]!=x||rows[c&7][1]!=y)return false;
        const float radius=i<120?.85f:1.f;
        bool match=false;
        for(unsigned j=0;j<8;++j)if(x==radius*original[j][0]&&y==radius*original[j][1]){
            match=true;if(i<120)mask|=1u<<j;
        }
        if(!match)return false;
    }
    jit.leave(rows);
    return mask==255 && !std::memcmp(original,rows,sizeof rows);
}
static bool haltonQualityPair(unsigned shift, bool compact) {
    Rows rows{},original{};
    nativeTable(rows);std::memcpy(original,rows,sizeof rows);
    aer_jitter::NativePairs jit;
    const float radius=compact?.85f:1.f;
    uint32_t seen[2]{};
    float rasterX=0,rasterY=0;
    for(unsigned f=0;f<120;++f) {
        const unsigned eye=f&1u, before=500u+f, c=before+1u;
        jit.begin(rows,before,eye,9,compact,18u);
        if(!eye) {
            rasterX=rows[(c+shift)&7u][0]; rasterY=rows[(c+shift)&7u][1];
            jit.observe(rows,c,rasterX,rasterY);
        } else {
            rasterX=rows[(c+shift)&7u][0]; rasterY=rows[(c+shift)&7u][1];
        }
        if(f<48)continue;
        if(!jit.active() || jit.activePhases()!=18u)return false;
        const auto& evaluated=rows[c&7u];
        if(evaluated[0]!=rasterX || evaluated[1]!=rasterY)return false;
        bool matched=false;
        for(unsigned k=0;k<18u;++k) {
            const float hx=radius*(aer_jitter::NativePairs::halton(k+1u,2u)-.5f);
            const float hy=radius*(aer_jitter::NativePairs::halton(k+1u,3u)-.5f);
            if(std::fabs(rasterX-hx)<1e-6f && std::fabs(rasterY-hy)<1e-6f) {
                seen[eye]|=1u<<k; matched=true; break;
            }
        }
        if(!matched)return false;
    }
    if(seen[0]!=((1u<<18u)-1u) || seen[1]!=((1u<<18u)-1u))return false;
    // Live switch back to 8 native rows restores original table offsets.
    jit.begin(rows,620u,0,9,compact,0u);
    if(jit.activePhases()!=8u)return false;
    jit.leave(rows);
    return !jit.active() && !std::memcmp(original,rows,sizeof rows);
}
static bool theatreMenu() {
    using aer_jitter::menuRaster;
    if(!menuRaster(true,false,false,false,false) || !menuRaster(false,true,false,false,false) ||
        menuRaster(true,false,true,false,false) || menuRaster(true,false,false,true,false) ||
        menuRaster(false,true,false,false,true) || menuRaster(false,false,false,false,false))return false;
    for(unsigned offset : {0u,7u}){
        Rows rows{},original{}; nativeTable(rows); std::memcpy(original,rows,sizeof rows);
        aer_jitter::NativePairs mono,stereo;
        for(unsigned frame=0;frame<100;++frame){
            const unsigned c=frame+1u, p=(c+offset)&7u;
            mono.begin(rows,frame,0,4,true);
            mono.observe(rows,c,rows[p][0],rows[p][1]);
            if(frame<12) {
                if(mono.active() || std::memcmp(rows,original,sizeof rows))return false;
            } else {
                if(!mono.active())return false;
                for(int i=0;i<2;++i)
                    if(rows[p][i]!=.85f*original[p][i] || rows[c&7u][i]!=rows[p][i])return false;
            }
        }
        mono.leave(rows);
        stereo.begin(rows,100,0,4,true);
        if(!stereo.measuring() || std::memcmp(rows,original,sizeof rows))return false;
    }
    std::puts("PASS menu raster calibration, single-tick phase and restoration before gameplay");
    return true;
}
int main() {
    if(!theatreMenu())return 3;
    if(!balancedPair(0)||!balancedPair(7)||!balancedPair(0,true)||!balancedPair(7,true))return 2;
    if(!haltonQualityPair(0,true)||!haltonQualityPair(7,true)||!haltonQualityPair(0,false)||!haltonQualityPair(7,false))return 4;
    bool ok=cutBeforeNativeEffects() && cutBankParity() && cutsceneSequence(0);
    {
        // Both synchronized producers must reach the same startup and filter
        // policy. Partial transitions decline the warp instead of filtering
        // whichever eye happened to have valid metadata first.
        constexpr unsigned native=1,flat=2,theatre=4;
        struct Image { bool valid=true; unsigned epoch=8,frame=42,localOrigin=3,flags=0; };
        for (unsigned producer : {0u,native}) {
            Image eyes[2]{};
            eyes[0].flags=eyes[1].flags=producer;
            auto policy=[&](bool paired=true, bool afw=false, bool fg=false) {
                return aer_pair_reprojection::policy(paired,afw,fg,eyes,8,native,flat|theatre);
            };
            ok &= policy().synchronized && policy().complete;
            for (const auto p:{policy(false),policy(true,true),policy(true,false,true)})
                ok &= !p.synchronized && !p.complete;
            for (int which=0;which<2;++which) {
                auto& e=eyes[which];const auto original=e;
                e.valid=false;ok &= policy().synchronized && !policy().complete;e=original;
                ++e.epoch;ok &= !policy().complete;e=original;
                ++e.frame;ok &= !policy().complete;e=original;
                ++e.localOrigin;ok &= !policy().complete;e=original;
                e.flags^=native;ok &= !policy().complete;e=original;
                e.flags|=flat;ok &= !policy().complete;e=original;
                e.flags|=theatre;ok &= !policy().complete;e=original;
            }
            eyes[0].epoch=eyes[1].epoch=7;
            ok &= !policy().complete;
        }
    }
    {
        aer_pair_reprojection::Motion m[2]{};
        bool old[2]{};
        ok &= pair_case::choose(-1.97,.14,false,true,true,m,old) &&
              !old[0] && old[1] && !m[0].warp;
        std::printf("complete fresh pair near threshold: %.4f/%.4f mm, old filters %d/%d, paired filters %d/%d\n",
                    m[0].mm,m[1].mm,old[0],old[1],m[0].warp,m[1].warp);
        ok &= pair_case::choose(2.2,.14,false,true,true,m,old) && m[0].warp;
        ok &= pair_case::choose(0,.22,false,true,true,m,old) && m[0].warp;
        ok &= pair_case::choose(0,.0049,true,true,true,m,old) && !m[0].warp;
        ok &= pair_case::choose(0,.0051,true,true,true,m,old) && m[0].warp;
        ok &= pair_case::choose(3,.4,false,false,true,m,old) && !m[0].warp;
        ok &= pair_case::choose(3,.4,false,true,false,m,old) && !m[0].warp;
        m[0].warp=true;m[1].warp=false;
        aer_pair_reprojection::select(m,false,false,2.,.2);
        ok &= m[0].warp && !m[1].warp;
        const int32_t partial[4]={0,328,2432,1776}, full[4]={0,0,2432,2432}, unset[4]{};
        ok &= !aer_pair_reprojection::fullImage(partial,2432,2432) &&
              aer_pair_reprojection::fullImage(full,2432,2432) && aer_pair_reprojection::fullImage(unset,2432,2432);
        struct Depth { unsigned dW,dH; };
        for (const auto size : {Depth{2496,2688},Depth{2688,2496},Depth{2432,2432}}) {
            Depth eyes[2]={size,size};
            int32_t rect[4]={0,0,int(size.dW),int(size.dH)};
            auto compatible=[&]{return aer_pair_reprojection::compatible(rect,size.dW,size.dH,eyes,m);};
            m[0].available=m[1].available=true;
            ok &= compatible();
            --rect[3];ok &= !compatible();
            rect[3]=0;ok &= !compatible();
            rect[3]=int(size.dH);
            --eyes[1].dH;ok &= !compatible();
            ++eyes[1].dH;
            --eyes[0].dW;ok &= !compatible();
            m[0].available=false;ok &= compatible(); // Independent eye has no first draw to retire.
            --rect[2];ok &= !compatible();
        }
    }
    ok=cutsceneSequence(7) && ok;
    for(int badSample=0;badSample<3;badSample++){
        Rows rows{},original{};nativeTable(rows);std::memcpy(original,rows,sizeof rows);
        aer_jitter::NativePairs jitter;
        for(unsigned f=0;f<500;f++){
            jitter.begin(rows,1000+f,f&1,13);
            if(!(f&1)){
                const auto& r=rows[(1001+f)&7u];
                const float rejected[][2]={{.2145f,.1234f},{-r[0],r[1]},{r[0],-r[1]}};
                jitter.observe(rows,1001+f,rejected[badSample][0],rejected[badSample][1]);
            }
        }
        ok &= !jitter.active() && !std::memcmp(rows,original,sizeof rows);
        jitter.leave(rows);
    }
    ok &= aer_jitter::historyStride(true,-1)==1 && aer_jitter::historyStride(false,0)==1 &&
          aer_jitter::historyStride(false,-1)==2 && aer_jitter::historyStride(false,-1,true)==1;
    return ok?0:1;
}

