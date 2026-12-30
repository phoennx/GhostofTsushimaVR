#include "../mod/src/afw_submit_context.h"
#include <cassert>
#include <cstring>
#include <initializer_list>
int main(){
    for(const unsigned hz:{48u,60u,72u,80u,90u,100u,120u,144u,165u,240u}){
        afw_submit::Window w{};
        const int64_t p=1000000000ll/hz;
        const uint64_t half=(uint64_t(p)+1999)/2000;
        w.note({1,3,3,0,false,false,true,false},p,half-1);
        w.note({2,3,0,1,false,false,false,true},p,half);
        w.note({3,1,3,1,true,true,false,true},p,44999);
        w.note({4,2,0,1,true,true,false,false},p,45000);
        w.note({5,0,0,1,false,true,false,false},p,45001);
        w.note({16,3,3,12,true,true,true,true},p,200);
        w.note({24,3,3,23,false,false,false,false},-1,75000);
        w.note({},p,75000);
        char a[176],s[176],b[176];
        w.all.format(a);w.slow.format(s);w.stall.format(b);
        assert(!std::strcmp(a,"6 1/1/2/2 3/2/2 5/3/4 2/3"));
        assert(!std::strcmp(s,"4 0/1/2/1 1/2/0 4/2/3 0/2"));
        assert(!std::strcmp(b,"2 0/0/1/1 0/1/0 2/1/2 0/0"));
        w={};w.note({2,3},100000000,45000);
        assert(w.all.count==1 && w.slow.count==0 && w.stall.count==1);
    }
    std::puts("PASS AFW layers, partial and retained depth, HUD participation, timing boundaries, reset, 48-240 Hz");
}
