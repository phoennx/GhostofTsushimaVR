#include "../mod/src/cheeky_afw_api.h"
#include <cassert>
#include <cstdio>
static int calls, seen[2], mode;
static uint64_t accept(const CheekyHostAfwV1 *v) {
    assert(calls<2);
    seen[calls++]=v->flags;
    return (mode==0 || (mode==1 && v->flags==3)) ? 0 : 77;
}
int main(){
    using namespace cheeky_motion;
    assert(eligible(true,true,11,310));
    assert(!eligible(true,false,11,310) && !eligible(false,true,11,310) &&
           !eligible(true,true,11,3) && !eligible(true,true,10,310) && !eligible(true,true,0,310));
    for(mode=0;mode<3;++mode)for(unsigned native=0;native<2;++native)for(int asked=0;asked<=1;++asked){
        CheekyHostAfwV1 v;v.flags=native;
        calls=0;bool packed=true;
        const bool want=native && asked;
        const auto tok=begin(accept,v,asked,packed);
        assert(v.flags==native && tok==(mode?77:0) && packed==(mode==2&&want));
        assert(seen[0]==(want?3:native));
        assert(calls==1+(want&&mode<2));
        if(calls==2)assert(seen[1]==1);
    }
    const char* status=R"({"host_afw_extension_version":3,"AfwAutomaticCoverage":false,"AfwManualCoverage":false,"NrEnabled":false,"FixMotionBlur":false,"Enabled":true})";
    assert(perViewAfw(status) && !perViewAfw(nullptr) && !perViewAfw("{}"));
    for(const char* s=status;(s=std::strstr(s,"false"));++s){
        char copy[256]; std::strcpy(copy,status); std::memcpy(copy+(s-status),"true ",5);
        assert(!perViewAfw(copy));
    }
    for(mode=0;mode<3;++mode){
        CheekyHostAfwV1 v; v.eye=1; v.frame=102; v.epoch=3;
        calls=0; bool packed=false;
        const auto token=begin(accept,v,true,packed,perViewAfw(status));
        assert(!v.flags && v.eye==1 && v.frame==102 && v.epoch==3);
        assert(token==(mode?77:0) && packed==(mode==2) && seen[0]==3);
        assert(calls==(mode==2?1:2) && (calls==1 || !seen[1]));
    }
    puts("PASS old/new plugin, independent AFW, explicit off, preset gating, rejected context");
}
