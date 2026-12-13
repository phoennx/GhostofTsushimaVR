#include "../mod/src/particle_color_history.h"
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
using particle_color::History;
static void require(bool value) { if(!value) std::abort(); }
int main() {
    using particle_color::route;
    require(route(true,true,false,false)==1 && route(true,false,false,false)==2);
    require(route(true,false,true,false)==3 && !route(true,true,true,false));
    require(!route(true,false,true,true) && !route(false,false,true,false));
    History h; h.observe(1,1,false,0);
    require(h.forEye(1,100,10)==-1);
    // In the archived native render, the saved image preceded this eye's late copy.
    h.written(1,99,10); h.saved(0); h.written(0,100,21);
    require(h.forEye(1,101,30)==0 && h.forEye(0,101,30)==-1);
    h.saved(1); h.written(1,101,33); require(h.forEye(0,102,42)==1);
    // Under native TAA the writer can precede the bank save. Ownership follows
    // the actual write, regardless of the physical bank index or render order.
    h.written(0,102,42); h.saved(0); h.written(1,103,54);
    require(h.forEye(0,104,65)==0);
    h.restored(0); require(h.forEye(0,104,65)==-1);
    h.written(1,104,68);require(h.forEye(0,110,70)==-1 && h.forEye(0,104,270)==-1);
    h.observe(1,2,false,0);require(h.forEye(0,104,70)==-1);
    h.written(0,0xffffffffu,80);h.saved(1);h.written(1,0,90);
    require(h.forEye(0,1,100)==1 && h.forEye(-1,1,100)==-1);
    h.written(-1,1,102);require(h.forEye(0,1,102)==-1);
    h.observe(1,2,true,0);require(h.forEye(0,1,100)==-1);
    h.written(1,1,101);require(h.nativeWriter().eye==-1);

    // Two physical backing objects, either eye first, and a separate private
    // copy for each eye. Switching a backing does not rewrite either copy.
    for(int mode:{1,2,3}) for(int eye:{0,1}) {
        const int other=1-eye;
        h={}; h.observe(10,mode,false,42);
        h.written(eye,10,120);h.saved(other);
        h.observe(20,mode,false,42);require(h.nativeWriter().eye==-1);
        h.written(other,11,135);h.saved(eye);require(h.forEye(eye,11,136)==other);
        h.observe(10,mode,false,42);require(h.forEye(other,12,150)==eye);
        h.observe(30,mode,false,42);h.written(-1,12,150);
        require(h.forEye(eye,12,150)==-1);
        h.observe(20,mode,false,42);require(h.forEye(eye,12,150)==other);
        h.observe(10,mode,false,43);require(h.forEye(other,12,150)==-1);
        h.observe(20,mode,false,43);require(h.nativeWriter().eye==-1);
        h.written(other,13,160);require(h.forEye(eye,13,160)==-1);
    }
    // A backing retired from the bounded cache has to prove its writer again.
    h={}; h.observe(10,2,false,42); h.written(1,53,100); h.saved(1);
    h.written(0,54,110);require(h.forEye(1,54,111)==1);
    h.observe(10,3,false,42); h.written(0,54,110); require(h.forEye(1,54,111)==-1);
    h.written(1,55,120); h.saved(1);h.written(0,56,130);
    require(h.forEye(1,56,131)==1);
    h.observe(10,3,true,42); require(h.forEye(1,56,131)==-1);
    h={};
    for(uint64_t id=1;id<=9;++id){h.observe(id,1,false,5);h.written(1,1,10);}
    h.observe(1,1,false,5);require(h.nativeWriter().eye==-1);
    h.observe(0,0,false,5);h.written(0,5,150);require(h.nativeWriter().eye==-1);
    std::puts("Particle scene color writer, native restore, copy ownership and invalidation PASS");
}
