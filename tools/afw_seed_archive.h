#pragma once
#include <cstdint>
#include <cstring>
#include "../mod/src/afw_seed_row.h"

// The archived .240 indexed VS decodes three entries per column. Never
// compare it using the current two-entry buffer or the slower linear fallback.
// Non-indexed shaders are selected separately by the two replay tools.
namespace afw_seed_archive {
inline bool threePerColumn(const char* shader) {
    return std::strstr(shader,"SV_CullDistance") &&
        !std::strstr(shader,"R3_ROW_PAIR") && std::strstr(shader,"vid/3u");
}
inline void fillThree(uint16_t* out) {
    static_assert(3*afw_seed_row::maxColumns+2<65535u,"archived row");
    for(unsigned i=0;i<afw_seed_row::maxColumns;i++) {
        const unsigned k=3*i;
        *out++=uint16_t(k);   *out++=uint16_t(k+3); *out++=uint16_t(k+5);
        *out++=uint16_t(k+1); *out++=uint16_t(k+5); *out++=uint16_t(k+2);
    }
}
}
