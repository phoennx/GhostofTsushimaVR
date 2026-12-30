#pragma once
#include <atomic>
#include <cstdint>

// Pure observers. Neither side submits, waits for, or signals anything.
// Match the two logs by uptime. The native frame fence is *not* the
// independently shared eye-copy fence. Do not infer progress of one
// from a sampled value of the other.
namespace wait_trace {
using U = std::uint64_t;
using I = std::uint32_t;
constexpr U slowUs = 40000;
enum class Call : I { single, singleEx, multiple, multipleEx, sleep, sleepEx };
inline const char *name(Call k) {
    switch (k) {
    case Call::single: return "WaitForSingleObject";
    case Call::singleEx: return "WaitForSingleObjectEx";
    case Call::multiple: return "WaitForMultipleObjects";
    case Call::multipleEx: return "WaitForMultipleObjectsEx";
    case Call::sleep: return "Sleep";
    default: return "SleepEx";
    }
}
struct Wait {
    U endTick=0, duration=0, submitted=0, observed=0;
    I frame=0, site=0, timeout=0, result=0, error=0, parent[4]{};
    Call api=Call::single;
    bool november=false;
    bool fence() const {
        return api==Call::single && site==(november?0x4f9b6eu:0x4f9d6eu);
    }
    const char *path() const {
        if(!fence()) return "other";
        // Only November callers below were verified against the installed EXE.
        if(november && parent[0]==0x4f816du)return "game-fence-begin";
        if(november && parent[0]==0x502bf8u)return "game-fence-end";
        return "game-fence";
    }
    // Keep only relative game image offsets, never stack memory or full addresses.
    // Require the actual wait-site frame before grading its parent.
    void stack(U image, void *const *frames, unsigned count) {
        unsigned n=0; bool seen=false;
        for(unsigned i=0;i<count && n<4;i++) {
            const U r=reinterpret_cast<std::uintptr_t>(frames[i])-image;
            if(!r || r>=0x4000000u) continue;
            if(!seen) seen=(r==site);
            else parent[n++]=I(r);
        }
    }
};

// Wait records are written only on the slow branch. One drain thread.
// Try a single reservation, never spin or take a lock on a game thread.
struct Rows {
    Wait rows[16]{};
    std::atomic<unsigned> write{0}, read{0}, dropped{0};
    std::atomic_flag writer=ATOMIC_FLAG_INIT;
    bool push(const Wait &w) {
        if(writer.test_and_set(std::memory_order_acquire)){dropped++;return false;}
        const unsigned next=write.load(std::memory_order_relaxed);
        const bool ok=(next-read.load(std::memory_order_acquire))<16;
        if(ok){rows[next&15]=w;write.store(next+1,std::memory_order_release);}
        else dropped++;
        writer.clear(std::memory_order_release);
        return ok;
    }
    bool pop(Wait &w) {
        const unsigned next=read.load(std::memory_order_relaxed);
        if(next==write.load(std::memory_order_acquire))return false;
        w=rows[next&15];read.store(next+1,std::memory_order_release);return true;
    }
};

// On the host each observation uses the fence values and metadata that
// the compositor already samples. Never query a device or claim a lease.
struct Snapshot {
    U tick=0, stamp=0, copyDone=0, hostDone=0, published=0;
    I generation=0, frame=0;
    void consider(I gen, U value, I id) {
        if(gen==generation && value>published && value!=UINT64_MAX) {published=value;frame=id;}
    }
};
struct Span {
    Snapshot first{},last{};
    unsigned count=0;
    bool pending=false;
    U elapsed() const { return last.stamp-first.stamp; }
    bool useful() const { return count>=4 && elapsed()>=60000; }
};
struct Monitor {
    Span current{}, rows[16]{};
    unsigned n=0, dropped=0;
    void finish() {
        if(current.useful()){
            if(n<16)rows[n++]=current;else ++dropped;
        }
        current={};
    }
    void sample(const Snapshot& s) {
        if(!s.stamp || !s.generation || !s.published || s.copyDone==UINT64_MAX || s.hostDone==UINT64_MAX) {
            finish();return;
        }
        const auto &a=current.first;
        const auto &b=current.last;
        // Preserve the initial pending target even if newer frames arrive.
        // If a target completes, a new one starts a new observation.
        // A poll gap is missing evidence, never itself a queue stall.
        if(current.count && (s.generation!=a.generation || s.stamp<=b.stamp ||
            s.stamp-b.stamp>50000 || s.copyDone<b.copyDone || s.hostDone<b.hostDone ||
            s.published<b.published || (current.pending ? s.copyDone>=a.published :
                (s.published!=a.published || s.copyDone!=a.copyDone))))finish();
        if(!current.count){current.first=s;current.pending=(s.copyDone<s.published);}
        current.last=s;++current.count;
    }
    // Call only on the existing report cadence or at shutdown. Don't turn
    // a long-lived pending target into a succession of unrelated samples.
    template<typename F> void drain(F emit) {
        for(unsigned i=0;i<n;i++)emit(rows[i],false);
        n=0;
        if(current.useful())emit(current,true);
    }
};
}
