#pragma once
#include <windows.h>
#include <wlanapi.h>
#include <cstdio>
#include <cstring>

// DS3VR gpumon.cpp, adapted to GoTVR's optional PDH worker. Only query
// when gpu_load_log already enabled; never scan, switch interfaces or read
// WLAN names/addresses. Unsupported counters are marked unavailable (-1).
namespace gpu_conditions {
struct Reading {
    ULONGLONG when=0;
    int temperature=-1,mhz=-1,power=-1,encoder=-1,quality=-1,rx=-1,tx=-1;
    unsigned long long reasons=~0ull;
    bool present()const{return when&&(temperature>=0||mhz>=0||power>=0||encoder>=0||quality>=0||reasons!=~0ull);}
    void format(char *text,size_t cap)const{
        char cause[104]="unavailable";
        if(reasons!=~0ull)snprintf(cause,sizeof cause,"0x%llx%s%s%s%s",reasons,(reasons&4)?" POWER-CAP":"",
            (reasons&32)?" SW-THERMAL":"",(reasons&64)?" HW-THERMAL":"",(reasons&128)?" POWER-BRAKE":"");
        snprintf(text,cap,"tick %llu GPU %d C %d MHz %d W NVENC %d %% clock reasons %s | PC Wi-Fi quality %d %% Rx/Tx %d/%d Mbps (-1 unavailable)",
            when,temperature,mhz,power,encoder,cause,quality,rx,tx);
    }
};
struct Monitor {
    using Dev=void*;
    HMODULE nv=nullptr,wlan=nullptr;
    int (*shutdown)()=nullptr;
    int (*clock)(Dev,unsigned,unsigned*)=nullptr,(*temperature)(Dev,unsigned,unsigned*)=nullptr;
    int (*power)(Dev,unsigned*)=nullptr,(*enc)(Dev,unsigned*,unsigned*)=nullptr;
    int (*reasons)(Dev,unsigned long long*)=nullptr;
    Dev dev=nullptr;
    HANDLE client=nullptr;
    decltype(&WlanCloseHandle) close=nullptr;
    decltype(&WlanQueryInterface) query=nullptr;
    decltype(&WlanFreeMemory) release=nullptr;
    decltype(&WlanEnumInterfaces) interfaces=nullptr;
    template<class T> static T proc(HMODULE lib,const char *name){return reinterpret_cast<T>(GetProcAddress(lib,name));}
    void initGpu(const char *adapter) {
        if(!adapter||!*adapter)return;
        nv=LoadLibraryExW(L"nvml.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!nv)return;
        const auto init=proc<int(*)()>(nv,"nvmlInit_v2");
        const auto end=proc<int(*)()>(nv,"nvmlShutdown");
        const auto count=proc<int(*)(unsigned*)>(nv,"nvmlDeviceGetCount_v2");
        const auto get=proc<int(*)(unsigned,Dev*)>(nv,"nvmlDeviceGetHandleByIndex_v2");
        const auto name=proc<int(*)(Dev,char*,unsigned)>(nv,"nvmlDeviceGetName");
        if(!init||!end||!count||!get||!name||init()!=0)return;
        shutdown=end;unsigned n=0;
        if(count(&n)!=0||!n||n>64)return;
        // Never substitute GPU zero. The headset can use a different adapter.
        Dev match=nullptr;
        for(unsigned i=0;i<n;++i){
            Dev current=nullptr;char label[192]{};
            if(get(i,&current)||!current||name(current,label,sizeof label))continue;
            if(_stricmp(adapter,label))continue;
            if(match)return; // indistinguishable adapters
            match=current;
        }
        if(!match)return;
        dev=match;
        temperature=proc<decltype(temperature)>(nv,"nvmlDeviceGetTemperature");
        clock=proc<decltype(clock)>(nv,"nvmlDeviceGetClockInfo");
        power=proc<decltype(power)>(nv,"nvmlDeviceGetPowerUsage");
        enc=proc<decltype(enc)>(nv,"nvmlDeviceGetEncoderUtilization");
        reasons=proc<decltype(reasons)>(nv,"nvmlDeviceGetCurrentClocksEventReasons");
        if(!reasons)reasons=proc<decltype(reasons)>(nv,"nvmlDeviceGetCurrentClocksThrottleReasons");
    }
    void initWifi(){
        wlan=LoadLibraryExW(L"wlanapi.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!wlan)return;
        const auto open=proc<decltype(&WlanOpenHandle)>(wlan,"WlanOpenHandle");
        close=proc<decltype(close)>(wlan,"WlanCloseHandle");
        query=proc<decltype(query)>(wlan,"WlanQueryInterface");
        release=proc<decltype(release)>(wlan,"WlanFreeMemory");
        interfaces=proc<decltype(interfaces)>(wlan,"WlanEnumInterfaces");
        DWORD version=0;
        if(open&&close&&query&&release&&interfaces&&open(2,nullptr,&version,&client)!=ERROR_SUCCESS)client=nullptr;
    }
    Reading read()const{
        Reading r;r.when=GetTickCount64();
        if(dev){
            unsigned v=0,t=0;
            if(temperature&&!temperature(dev,0,&v))r.temperature=int(v);
            if(clock&&!clock(dev,0,&v))r.mhz=int(v);
            if(power&&!power(dev,&v))r.power=int(v/1000);
            if(enc&&!enc(dev,&v,&t))r.encoder=int(v);
            unsigned long long mask=0;
            if(reasons&&!reasons(dev,&mask))r.reasons=mask;
        }
        if(!client)return r;
        WLAN_INTERFACE_INFO_LIST *list=nullptr;
        if(interfaces(client,nullptr,&list)!=ERROR_SUCCESS||!list)return r;
        // Newer Windows SDKs call opcode 19 realtime_connection_quality. Its
        // prefix has four ULONGs and contains no location-sensitive BSSID.
        // Older systems may reject it. Do not fall back to current_connection.
        for(DWORD i=0;i<list->dwNumberOfItems;++i) {
            const auto &inf=list->InterfaceInfo[i];if(inf.isState!=wlan_interface_state_connected)continue;
            void *data=nullptr;DWORD size=0;
            const DWORD rc=query(client,&inf.InterfaceGuid,static_cast<WLAN_INTF_OPCODE>(19),nullptr,&size,&data,nullptr);
            if(!rc&&data){
                ULONG values[4]{};
                if(size>=sizeof values){
                    std::memcpy(values,data,sizeof values);
                    if(values[1]<=100){r.quality=int(values[1]);r.rx=int(values[2]/1000);r.tx=int(values[3]/1000);}
                }
                release(data);
            }
            break;
        }
        release(list);
        return r;
    }
    ~Monitor(){
        if(client&&close)close(client,nullptr);
        if(wlan)FreeLibrary(wlan);
        if(shutdown)shutdown();
        if(nv)FreeLibrary(nv);
    }
};
}
