// Only successful, audible steel events count. Shield plate audio has its own
// delivery. The Wwise hook must never wait for a game thread or post a sound.
struct SteelVoices {
    struct Voice { u64 scene,at; u32 cue,playing; };
    struct Slot { std::atomic<u64> serial{0},scene{0},at{0}; std::atomic<u32> cue{0},playing{0}; };
    static constexpr unsigned capacity=32;
    Slot slots[capacity]{};
    std::atomic<u64> written{0};
    std::atomic<unsigned> posting{0};
    void publish(u64 scene,u64 at,u32 cue,u32 playing) {
        if(!playing || !at)return;
        const u64 serial=written.fetch_add(1)+1;
        auto &q=slots[serial%capacity];
        q.serial=0;q.scene=scene;q.at=at;q.cue=cue;q.playing=playing;q.serial=serial;
    }
    bool read(u64 serial,Voice &out)const{
        const auto &q=slots[serial%capacity];
        if(q.serial.load()!=serial)return false;
        out={q.scene.load(),q.at.load(),q.cue.load(),q.playing.load()};
        return q.serial.load()==serial;
    }
};
static SteelVoices steelVoices;
struct ObserveSteel {
    u64 at=0,scene=0; u32 cue=0; bool parked=false;
    ObserveSteel(u32 event,u64 obj){
        if(!obj || !guardCue(event) || shield_impact::nativeCue(event) || ours(obj) || g_playFlat)return;
        const u64 now=GetTickCount64();
        // A successful post at a known parked (10 km) position is not audible.
        // A mute window alone cannot prove that an emitter was moved.
        for(int i=0;i<32;++i)if(aud::jParked[i].load()==obj && aud::jObj[i].load()==obj &&
            aud::jOwner[i].load()==fp::node && now-aud::jSeen[i].load()<=250){
            parked=true;return;
        }
        // An in-scope guard post already has its own actor/stroke-specific
        // plateSound. Don't also spend it on a different pending contact.
        if(!combat_style::classic() && cbt::gtr::r6::spawningGuard.actor)return;
        ++steelVoices.posting;at=now;scene=fp::rigEpoch.load();cue=event;
    }
    void result(u32 playing)const{
        if(!cue)return;
        steelVoices.publish(scene,at,cue,playing);
        --steelVoices.posting;
    }
};
