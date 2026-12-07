#include "../mod/src/dlss_model.h"
#include "host_afw_context.hpp"
#include <cmath>
#include <cstdio>

using namespace cheeky::foveated_dlss;

int main() {
    int command, handle, parameters, other;
    CheekyHostAfwV1 v;
    v.width = 2688; v.height = 2880; v.epoch = 1; v.eye = 0;
    v.command = &command; v.handle = &handle; v.parameters = &parameters;
    for (auto &m : v.projection) { m[0] = m[5] = 1; m[11] = -1; m[14] = .1f; }
    v.projection[0][8] = .15f; v.projection[1][8] = -.15f;
    auto selected = [](unsigned origin, unsigned preset=0, unsigned hint=0) {
        return host_pack_center_motion(1, true, preset, hint, origin, 338, 986, 864, 1792, 1920);
    };
    int failures = 0;
    auto check = [&](bool ok, const char* what) {
        if (!ok && ++failures <= 5) std::printf("FAIL %s\n", what);
    };
    constexpr int hintKeys[]={11,10,9,12,13,8};
    for(int quality=-1;quality<=6;++quality) {
        const bool valid=quality>=0&&quality<6;
        check(dlss_model::ngxHintIndex(quality)==(valid?hintKeys[quality]:-1),"NGX creation key");
        for(unsigned preset=0;preset<=14;++preset) {
            bool inferred=!preset&&(quality==1||quality==2||quality==5);
            check(dlss_model::ngxCenterK(quality,11,preset,310,9)==(valid && (inferred||preset==11)),"310.9 NGX preset and quality");
            check(!dlss_model::ngxCenterK(quality,11,preset,3,7),"3.7 unchanged");
            check(!dlss_model::ngxCenterK(quality,9,preset,310,9),"output resolution motion");
        }
    }
    check(dlss_model::ngxCenterK(1,43,0,310,9),"observed Balanced NGX 1288 to 2208, sharpening flag still set");
    for (unsigned flags : {0u, 1u, 2u, 4u, 5u, 7u}) {
        v.flags = flags;
        const auto t = begin_host_afw(&v, 7, 1000);
        check(bool(t) == (flags < 2), "unsupported flags must fail closed");
        { HostAfwEvaluationScope s(&command, &handle, &parameters, 1001);
          check(!selected(622), "native without opt-in or AFW"); }
        end_host_afw(t);
    }
    v.flags = CHEEKY_HOST_AFW_NATIVE_STEREO | CHEEKY_HOST_AFW_PACK_CENTER_MOTION;
    constexpr unsigned hz[] = {30, 36, 45, 60, 72, 75, 80, 90, 100, 120, 144, 165};
    double clock_ms = 1200;
    unsigned calls = 0;
    for (unsigned series = 0; series <= 12; ++series) {
        for (unsigned frame = 0; frame < 180; ++frame) {
            clock_ms += 1000.0 / hz[series == 12 ? (frame * 5) % 12 : series];
            const auto now = static_cast<uint64_t>(std::llround(clock_ms));
            ++v.frame;
            for (unsigned eye : {0u, 1u}) {
                v.eye = eye;
                const unsigned x = eye ? 182 : 622;
                const auto t = begin_host_afw(&v, 7, now);
                check(t != 0, "valid eye accepted");
                {
                    HostAfwEvaluationScope s(&command, &handle, &parameters, now+1);
                    check(selected(x) && selected(x, 11) && selected(x, 0, 11), "inherited or K");
                    check(!selected(x, 10) && !selected(x, 0, 10), "conflicting preset or hint");
                    check(host_pack_center_motion(1,true,0,0,448,227,708,580,1288,1288),"observed cropped Balanced view");
                    check(!host_pack_center_motion(13, true, 0, 0, x, 338, 986, 864, 1792, 1920), "RR");
                    check(!host_pack_center_motion(1, false, 0, 0, x, 338, 986, 864, 1792, 1920), "high-res vectors");
                    check(!host_pack_center_motion(1, true, 0, 0, 0, 0, 986, 864, 1792, 1920), "zero origin");
                    check(!host_pack_center_motion(1, true, 0, 0, x, 338, 1792, 1920, 1792, 1920), "uncropped");
                    { HostAfwEvaluationScope nested(&command, &other, &parameters, now+1);
                      check(!selected(x), "nested unrelated feature"); }
                    check(selected(x) && !host_afw_warping(), "restore outer native eye");
                }
                check(!selected(x), "scope ended");
                { HostAfwEvaluationScope stale(&command, &handle, &parameters, now+251);
                  check(!selected(x), "expired metadata"); }
                end_host_afw(t);
                ++calls;
            }
        }
    }
    std::printf("Cheeky center motion at 30-165 Hz and mixed intervals: %u evaluations, %d failures\n", calls, failures);
    return failures != 0;
}
