// CPU oracle for the R3 triangle-list topology and independent cull planes.
// The GPU comparisons also check every interpolated word against the old rows.
#include "afw_seed_row.h"
#include "afw_seed_archive.h"
#include <array>
#include <cassert>
#include <cstdio>
#include <algorithm>

namespace {
constexpr unsigned corners[2][3][2]={
    {{0,0},{1,0},{1,1}}, {{0,1},{0,0},{1,1}}
};
unsigned linearId(unsigned id) {
    const unsigned i=id%6;
    return 2*(id/6)+(i==0?0:i==1?2:i==2?3:i==3?1:i==4?0:3);
}
struct Vertex { unsigned positive,flags; };
Vertex vertex(unsigned id,unsigned first,unsigned second) {
    // Four positive half-spaces are needed per triangle, one or more
    // vertices per plane. Only the leading vertex contributes flat flags.
    const bool odd=((id/2)&1)!=0;
    if((id&1)==0)return {unsigned(odd?2:8)|(first?(odd?4u:1u):0u),first};
    return {unsigned(odd?4:1)|(second?(odd?8u:2u):0u),second};
}
}
int main() {
    std::array<uint16_t,afw_seed_row::indexCount+1> row{};
    row.back()=0xffffu;
    afw_seed_row::fill(row.data());
    assert(row.back()==0xffffu);
    assert(!afw_seed_row::fits(0) && !afw_seed_row::fits(afw_seed_row::maxColumns+1));
    for(unsigned i=0;i<afw_seed_row::indexCount;i++) {
        const auto id=row[i];
        assert(id<65535 && id==linearId(i));
        const unsigned* p=corners[(i/3)%2][i%3];
        assert(id/2==i/6+p[0] && unsigned(id%2==1)==p[1]);
    }
    // The rightmost, partially covered cell can clamp to the same texel.
    for(unsigned size=1;size<=16384;size++)for(unsigned step:{2,4}) {
        const unsigned columns=(size+step-1)/step;
        assert(afw_seed_row::fits(columns));
        for(unsigned i=0;i<6;i++) {
            const unsigned id=row[(columns-1)*6+i];
            assert(std::min((id/2)*step,size-1)==
                   std::min((columns-1+corners[i/3][i%3][0])*step,size-1));
        }
    }
    unsigned cases=0;
    for(unsigned x=0;x<2;x++)for(unsigned a=0;a<64;a++)for(unsigned b=0;b<64;b++)
    for(unsigned adjacent=0;adjacent<4;adjacent++)for(unsigned triangle=0;triangle<2;triangle++) {
        unsigned planes=0,flags=0;
        for(unsigned i=0;i<3;i++) {
            const unsigned id=row[x*6+triangle*3+i];
            const auto v=id/2==x?vertex(id,a,b):vertex(id,adjacent&1,adjacent&2);
            planes|=v.positive;
            if(!i)flags=v.flags;
        }
        assert(flags==(triangle?b:a) && ((planes==15)==(flags!=0)));
        cases++;
    }
    // Both mesh steps and partial rows. Force each possible preceding and
    // current classification, then independently drop either face. For the
    // lower leader, classification belongs to its top cell on this row.
    for(unsigned stride:{2u,4u})for(unsigned w=1;w<=20;w++)for(unsigned h=1;h<=12;h++) {
        unsigned cols=(w+stride-1)/stride,rows=(h+stride-1)/stride;
        for(unsigned y=0;y<rows;y++)for(unsigned x=0;x<cols;x++)
        for(unsigned labels=0;labels<27;labels++)for(unsigned valid=0;valid<16;valid++) {
            // Three repeating columns exercise every adjacent pair, including
            // shared fine cells. Two alternating rows must disagree on purpose.
            auto cls=[&](unsigned col,unsigned r) {
                const unsigned sx=(col*stride/4)%3,sy=(r*stride/4)%2;
                return ((labels/(sx==0?1u:sx==1?3u:9u))+sy)%3;
            };
            auto expected=[&](unsigned col,unsigned face) {
                if(col>=cols || !(valid&(1u<<(2*(col&1u)+face))))return 0u;
                const unsigned label=cls(col,y);
                const bool on=stride==2?label!=0:label!=1;
                return on?1u|(stride==2 && label==2?16u:0u):0u;
            };
            for(unsigned f=0;f<2;f++){
                unsigned positive=0,tag=0;
                for(unsigned k=0;k<3;k++){
                    unsigned id=row[x*6+3*f+k],col=id/2,role=id%2;
                    assert(std::min((y+role)*stride,h-1)==
                           std::min((y+corners[f][k][1])*stride,h-1));
                    auto vert=vertex(id,expected(col,0),expected(col,1));
                    positive|=vert.positive;
                    if(k==0)tag=vert.flags;
                }
                assert(tag==expected(x,f) && (positive==15)==bool(tag));
                ++cases;
            }
        }
    }
    assert(afw_seed_archive::threePerColumn("SV_CullDistance vid/3u"));
    assert(!afw_seed_archive::threePerColumn("SV_CullDistance R3_ROW_PAIR vid/2u"));
    assert(!afw_seed_archive::threePerColumn("SV_InstanceID"));
    afw_seed_archive::fillThree(row.data());
    assert(row.back()==0xffffu);
    for(unsigned i=0;i<afw_seed_row::indexCount;i++) {
        constexpr unsigned offsets[]={0,3,5,1,5,2};
        assert(row[i]==3*(i/6)+offsets[i%6]);
    }

    // Compare the packed face rule with the previous foreground/infinity counts.
    for(unsigned k=0;k<4096;k++)for(unsigned wide=0;wide<2;wide++) {
        unsigned m[3],inf=0,fg=0,nearBody=0;
        bool valid=true;
        for(unsigned i=0;i<3;i++) {
            const unsigned f=k>>(4*i);
            m[i]=(f&1?4:0)|(f&2?8:0)|(f&4?64:0)|(f&8?32:0);
            fg+=bool(f&1);nearBody+=bool(f&8);inf+=bool(f&2);valid=valid && !(f&4);
        }
        const unsigned any=m[0]|m[1]|m[2],all=m[0]&m[1]&m[2];
        assert(((any&64)==0)==valid);
        assert((wide || (inf!=0 && inf!=3))==(wide || ((any&8)!=0 && (all&8)==0)));
        assert((fg>=2)==((((m[0]&m[1])|(m[0]&m[2])|(m[1]&m[2]))&4)!=0));
        assert((nearBody>=2)==((((m[0]&m[1])|(m[0]&m[2])|(m[1]&m[2]))&32)!=0));
    }
    std::printf("PASS indexed AFW rows, exact fallback, widths 1..16384, %u cull cases\n",cases);
}
