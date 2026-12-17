#include "../mod/src/ranged_slot.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace ranged_slot;
int main(){
    Evidence e{}; e.add(13,5);e.add(5,639); assert(e.result()==Seen::Unknown);
    e.add(12,10);assert(e.result()==Seen::ThrowStowed);
    e.add(10,639);assert(e.result()==Seen::OtherHand);
    e.add(12,639);assert(e.result()==Seen::Unknown);
    e={};e.add(12,639);assert(e.result()==Seen::ThrowHand);
    Channel chan;
    Restore r;
    r.startGrip();
    chan.request.store(Channel::pack(1000,r.id));
    assert(chan.active(1000)==r.id && chan.active(1181)==0 && chan.active(999)==0);
    chan.answer.store(Channel::pack(1010,r.id,Seen::ThrowHand));
    assert(chan.read(1009,r.id)==Seen::Unknown && chan.read(1010,r.id)==Seen::ThrowHand);
    r.stop(chan); assert(!chan.active(1010));
    r.startGrip(); assert(chan.read(1010,r.id)==Seen::Unknown);
    unsigned cases=0;
    const int speeds[]={30,45,60,72,80,90,120,144,165,240};
    for(int hz:speeds)for(int ms=0;ms<50;ms+=4)for(int accepted=1;accepted<=4;accepted++){
        r.startGrip();
        int presses=0,pulses=0,confirmed=0,exhausted=0;
        bool prev=false,switched=false;
        Time first=0,last=0;
        for(int i=0;i<5*hz;++i){
            Time t=10000+i*1000/hz;
            if(presses>=accepted && t>=last+70)switched=true;
            Seen s=switched?Seen::OtherHand:t<10000u+ms?Seen::Unknown:t<10150?Seen::ThrowStowed:Seen::ThrowHand;
            auto o=r.poll(t,s,false,true,false);
            if(o.pressed){++presses;last=t;if(!first)first=t;}
            if(o.dpad && !prev)++pulses;
            prev=o.dpad;
            if(wrong(s))assert(o.inhibit);
            confirmed+=o.confirmed;
            exhausted+=o.exhausted;
            if(switched && t>=last+400)assert(!o.inhibit);
        }
        assert(presses==(accepted<=3?accepted:3) && pulses==presses);
        assert(first>=10150 && first<10270);
        assert(confirmed==(accepted<=3) && exhausted==(accepted>3));++cases;
    }
    r.startGrip();
    for(Time t=1000;t<5000;t+=11) {
        auto o=r.poll(t,Seen::OtherHand,false,true,false);
        assert(!o.pressed&&!o.dpad&&!o.inhibit);
    }
    r.startGrip();
    assert(!r.poll(1000,Seen::Unknown,true,true,false).dpad);
    assert(r.poll(1700,Seen::Unknown,true,true,false).pressed); // missed nominal window
    assert(r.poll(1760,Seen::Unknown,true,true,false).dpad);
    assert(r.poll(1860,Seen::Unknown,true,true,false).completed);
    assert(!r.poll(2010,Seen::Unknown,false,true,false).inhibit);
    r.startGrip();
    assert(!r.poll(1000,Seen::ThrowHand,false,true,false).dpad);
    assert(!r.poll(1170,Seen::ThrowHand,false,false,false).dpad);
    assert(!r.poll(1200,Seen::ThrowHand,false,true,false).dpad);
    assert(!r.poll(1370,Seen::Unknown,false,true,false).dpad);
    assert(!r.poll(1700,Seen::ThrowHand,false,true,true).dpad);
    assert(!r.poll(1850,Seen::ThrowHand,false,true,false).dpad);
    for(auto seen:{Seen::ThrowHand,Seen::ThrowStowed})for(bool manual:{false,true}){
        r.startGrip();
        assert(r.poll(1000,seen,false,true,false).inhibit);
        assert(r.poll(1150,seen,false,true,false).dpad);
        assert(r.poll(1300,Seen::Unknown,false,true,false).completed);
        assert(r.poll(1451,Seen::Unknown,false,true,manual).inhibit);
        for(int j=0;j<15;++j){
            const auto o=r.poll(1452+70*j,Seen::Unknown,false,(j%2)!=0,false);
            assert(o.inhibit&&!o.dpad&&!o.pressed);
        }
        assert(!r.poll(3000,Seen::OtherHand,false,true,false).inhibit);
        assert(!r.poll(3100,Seen::Unknown,false,true,false).inhibit);
        r.stop(chan);r.startGrip();
        assert(!r.poll(3333,Seen::Unknown,false,true,false).inhibit);
    }
    ModelWait w;
    int scans=0,warns=0;
    for(Time t=3000;t<4000;t++)if(w.due(t)){++scans;if(w.late(t))++warns;}
    assert(scans<=40 && scans>=36 && warns==1);
    assert(w.due(4500));
    printf("ranged slot: %u recovery cases + control, stale, blocked, missed, late and manual checks passed\n",cases);
}
