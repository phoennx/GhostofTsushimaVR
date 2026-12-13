#pragma once
#include <cstdint>

// DS3VR xr.cpp cadence transition history, adapted for the two-process
// GoTVR renderer. Record *completed host frames* and actual game publications.
// A long interval is an observation, not evidence of SSW, FG or GPU overload.
namespace xr_cadence {
struct Frame {
    uint64_t when=0, publications=0;
    uint32_t wait=0, build=0, end=0, control=0, period=0;
    uint32_t left=0,right=0,flags=0;
};
struct Record {
    static constexpr unsigned size=150;
    Frame frames[size]{};
    uint64_t event=0;
    unsigned count=0,base=0,serial=0;
    bool reduced=false;
};
struct History {
    Frame frames[Record::size]{};
    uint64_t event=0,lastEvent=0,bits=0,previous=0;
    unsigned count=0,cursor=0,base=0,samples=0,slow=0,remaining=0,dumps=0;
    bool reduced=false,eventReduced=false;
    void clearWindow(){
        samples=slow=count=cursor=remaining=base=0;bits=previous=0;reduced=false;
    }
    bool add(Frame row,bool valid=true){
        if(!valid||row.period<2000||row.period>100000||!row.when){clearWindow();return false;}
        // Exclude visibility losses, pauses and clock resets. A runtime can
        // double its period while throttled. Keep the shortest observed base.
        if(previous&&(row.when<=previous||row.when-previous>1000000))clearWindow();
        if(!base||row.period<base){
            if(base&&row.period*4<base*3)clearWindow();
            base=row.period;
        }
        frames[cursor]=row;cursor=(cursor+1)%Record::size;
        if(count<Record::size)++count;
        const uint64_t delta=previous?row.when-previous:0;previous=row.when;
        if(!delta)return false;
        const bool late=delta*2>=3u*base;
        slow-=unsigned(bits>>44)&1u;slow+=unsigned(late);
        bits=((bits<<1)|uint64_t(late))&((1ull<<45)-1);
        if(samples<45)++samples;
        if(remaining && !--remaining){++dumps;return true;}
        if(samples<45)return false;
        const bool next=reduced?slow>10:slow>=35;
        if(next!=reduced){
            reduced=next;
            if(!remaining&&dumps<12&&(!lastEvent||row.when-lastEvent>=10000000)){
                event=lastEvent=row.when;eventReduced=reduced;remaining=30;
            }
        }
        return false;
    }
    void capture(Record &out)const{
        out.event=event;out.serial=dumps;out.count=count;out.base=base;out.reduced=eventReduced;
        for(unsigned i=0;i<count;++i)
            out.frames[i]=frames[(cursor+Record::size-count+i)%Record::size];
    }
};
}
