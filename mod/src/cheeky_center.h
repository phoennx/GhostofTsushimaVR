#pragma once
#include "dlss_model.h"
#include <atomic>
#include <cstring>

// The companion owns CenterPreset in its own INI. Sending the effective
// global model via a set command would persist it and break follow on restart.
namespace cheeky_center {
constexpr int unknown=-1, disabled=-2;
inline int setting(const char* state) {
    if(!state)return unknown;
    if(std::strstr(state,"\"Enabled\":false,"))return disabled;
    if(!std::strstr(state,"\"Enabled\":true,"))return unknown;
    constexpr char key[]="\"CenterPreset\":";
    const char* p=std::strstr(state,key);
    if(!p)return unknown;
    p+=sizeof(key)-1;
    int n=0;
    if(*p<'0' || *p>'9')return unknown;
    do {
        n=n*10+(*p++-'0');
        if(n>13)return unknown;
    } while(*p>='0' && *p<='9');
    if(*p!=',' && *p!='}')return unknown;
    return (n==0 || n==5 || (n>=10 && n<=13)) ? n : unknown;
}
inline std::atomic<int> current{unknown};
using Readable=bool(*)(const void*,size_t);
struct View {
    const char* key=nullptr;
    unsigned hint=0;
    bool globalK=false, supportsK=false;
    Readable readable=nullptr;
    bool pack(int center) const {
        return center==11 ? supportsK : (center==0 || center==unknown) && globalK;
    }
};
// NGX indexes quality 0..5. Streamline reserves 0 for Off.
inline View select(int quality,int submitted,int requested,bool globalK,bool lowRes,
                   unsigned major,unsigned minor,Readable readable) {
    static constexpr const char* keys[]={
        "DLSS.Hint.Render.Preset.Performance", "DLSS.Hint.Render.Preset.Balanced",
        "DLSS.Hint.Render.Preset.Quality", "DLSS.Hint.Render.Preset.UltraPerformance",
        "DLSS.Hint.Render.Preset.UltraQuality", "DLSS.Hint.Render.Preset.DLAA"
    };
    if(quality<0 || quality>=6 || submitted<0 || submitted>13)return {};
    const bool forward=submitted==requested && dlss_model::supported(submitted,major,minor);
    return {keys[quality],forward?unsigned(submitted):0u,lowRes && globalK,
            lowRes && dlss_model::supported(11,major,minor),readable};
}
// Cheeky v0.6.3 creates its private center feature from *evaluation*
// parameters. They need not be the object that received the original hint.
// Bridge only the active quality key, only inside a matched SR evaluation.
// The companion still supplies its own DLAA hint for the separate edge.
struct Follow {
    using Get=unsigned(*)(void*,const char*,unsigned*);
    using Set=void(*)(void*,const char*,unsigned);
    Set set=nullptr;
    void* object=nullptr;
    const char* key=nullptr;
    unsigned prior=0;
    void apply(int center,const View& view,void* params) {
        if(center!=0 || !view.hint || !view.key || !view.readable || !params || set ||
           !view.readable(params,sizeof(void*)))return;
        void** vt=*static_cast<void***>(params);
        if(!vt || !view.readable(vt,17*sizeof(void*)) || !vt[4] || !vt[12])return;
        // NGX MSVC slots for unsigned. Never touch an unreadable key.
        auto get=reinterpret_cast<Get>(vt[12]);
        if(get(params,view.key,&prior)!=1 || prior==view.hint || prior>13)return;
        key=view.key;object=params;set=reinterpret_cast<Set>(vt[4]);
        set(object,key,view.hint);
    }
    void restore(){if(set){set(object,key,prior);set=nullptr;}}
    ~Follow(){restore();}
    Follow()=default;
    Follow(const Follow&)=delete;
    Follow& operator=(const Follow&)=delete;
};
}
