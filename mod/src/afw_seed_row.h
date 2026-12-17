#pragma once
#include <cstdint>

// Resolve 3 draws a row of cells per instance. Each column supplies an
// upper and a lower corner, each leading one triangle. The second face
// starts at its lower left (CAD), a cyclic rotation of ADC. Winding, row
// order, and the order in which depth ties are resolved stay unchanged.
namespace afw_seed_row {
constexpr unsigned maxColumns=8192;  // D3D texture extent 16384, minimum step 2.
constexpr unsigned indexCount=6*maxColumns;
constexpr unsigned byteSize=indexCount*sizeof(uint16_t);
constexpr unsigned linear=1u; // Seed VS only. Expand the same row without an IB.
static_assert(2*maxColumns+1<65535u,"seed row fits 16-bit indices");

inline bool fits(unsigned columns) { return columns && columns<=maxColumns; }
inline void fill(uint16_t* out) {
    for(unsigned column=0;column<maxColumns;column++) {
        const unsigned k=2*column;
        *out++=uint16_t(k);   *out++=uint16_t(k+2); *out++=uint16_t(k+3);
        *out++=uint16_t(k+1); *out++=uint16_t(k);   *out++=uint16_t(k+3);
    }
}
}
