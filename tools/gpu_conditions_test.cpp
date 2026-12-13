#define WIN32_LEAN_AND_MEAN
#include "../mod/src/gpu_conditions.h"
#include <cassert>
// Exercise the exact sampler with local APIs. No WLAN or GPU calls.
static WLAN_INTERFACE_INFO_LIST net{};
static bool fail=false;
static unsigned released=0;
static DWORD WINAPI enumerate(HANDLE,PVOID,PWLAN_INTERFACE_INFO_LIST *p){
    net.dwNumberOfItems=1;net.InterfaceInfo[0].isState=wlan_interface_state_connected;
    *p=&net;return ERROR_SUCCESS;
}
static DWORD WINAPI sample(HANDLE,const GUID*,WLAN_INTF_OPCODE op,PVOID,PDWORD n,PVOID *data,PWLAN_OPCODE_VALUE_TYPE){
    assert(unsigned(op)==19); // never request the BSSID-bearing connection data
    static ULONG values[]={1,91,850000,1100000};
    if(fail)return ERROR_NOT_SUPPORTED;
    *n=sizeof values;*data=values;return ERROR_SUCCESS;
}
static void WINAPI done(void *){++released;}
int main(){
    gpu_conditions::Monitor m;
    assert(!m.read().present());
    m.client=HANDLE(&m);m.interfaces=enumerate;m.query=sample;m.release=done;
    const auto wire=m.read();
    assert(wire.present()&&wire.quality==91&&wire.rx==850&&wire.tx==1100&&wire.mhz==-1&&released==2);
    fail=true;
    assert(!m.read().present()&&released==3);
    m.dev=&m;
    m.clock=[](void*,unsigned sensor,unsigned *mhz){assert(!sensor);*mhz=2305;return 0;};
    m.temperature=[](void*,unsigned,unsigned*){return 1;};
    m.power=[](void*,unsigned *v){*v=105000;return 0;};
    m.reasons=[](void*,unsigned long long *v){*v=4|64;return 0;};
    m.enc=[](void*,unsigned *v,unsigned*){*v=24;return 0;};
    const auto gpu=m.read();
    assert(gpu.present()&&gpu.mhz==2305&&gpu.temperature==-1&&gpu.quality==-1&&gpu.power==105&&gpu.encoder==24);
    char desc[360];gpu.format(desc,sizeof desc);
    assert(std::strstr(desc,"POWER-CAP")&&std::strstr(desc,"HW-THERMAL")&&!std::strstr(desc,"SW-THERMAL"));
    puts("PASS: telemetry optional GPU/WLAN, no location data, thermal/power reasons, units and unsupported APIs");
}
