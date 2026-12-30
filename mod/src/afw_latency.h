#pragma once
#include <atomic>
#include <cstdint>

// AFW latency stages, based on phoennx's afw-latency-log. Use the producer's
// existing fence observations. These only bound when the GPU finished, so a
// sample spanning the deadline counts as uncertain. No waits or worker thread.
namespace afw_latency {
struct Tick {
    std::atomic<uint64_t> key{}, start{}, end{};
};
struct Sample {
    uint64_t fence, start, observed, budget;
};
struct Window {
    uint64_t images{}, tickUs{}, queueUs{}, submitUs{}, busy{}, missed{};
    uint64_t completed{}, upperUs{}, late{}, uncertain{}, noRate{};
    uint64_t keyMiss{}, clockMiss{}, full{};
};
struct Trace {
    Tick ticks[32]{};
    Sample pending[8]{};
    unsigned head{}, tail{};
    uint32_t epoch{}, generation{};
    uint64_t lastFence{}, windowStart{};
    Window current{}, report{};
    std::atomic<bool> ready{};

    // Game thread. A tick must match the frame and the render epoch.
    void tick(uint32_t frame,uint32_t run,uint64_t start,uint64_t end) {
        auto& slot=ticks[frame&31];
        slot.key.store(0);
        slot.start.store(start);
        slot.end.store(end);
        slot.key.store((uint64_t(run)<<32)|frame);
    }

    // Render thread, called in the serialized publication path.
    void observe(uint32_t run,uint32_t gen,uint64_t done,uint64_t before,uint64_t after) {
        if(run!=epoch || gen!=generation) {
            epoch=run; generation=gen; head=tail=0; lastFence=0;
            windowStart=after; current={};
        }
        while(head!=tail) {
            auto& sample=pending[head&7];
            if(sample.fence>done) {
                // The observation bounds every still-pending image.
                for(unsigned i=head;i!=tail;++i)pending[i&7].observed=before;
                break;
            }
            ++head;
            if(after<sample.start)continue;
            ++current.completed;
            current.upperUs+=after-sample.start;
            if(!sample.budget)++current.noRate;
            else if(sample.observed>sample.start+sample.budget)++current.late;
            else if(after>sample.start+sample.budget)++current.uncertain;
        }
        if(after-windowStart>=10000000 && !ready.load(std::memory_order_acquire)) {
            report=current;
            ready.store(true,std::memory_order_release);
            current={}; windowStart=after;
        }
    }
    void submitted(uint32_t frame,uint64_t present,uint64_t signal,uint64_t fence,
                   uint64_t done,uint32_t milliHz) {
        const auto& slot=ticks[frame&31];
        const uint64_t key=(uint64_t(epoch)<<32)|frame;
        const bool busy=lastFence>done;
        lastFence=fence;
        if(!key || slot.key.load()!=key){++current.missed;++current.keyMiss;return;}
        const uint64_t start=slot.start.load(),end=slot.end.load();
        if(slot.key.load()!=key){++current.missed;++current.keyMiss;return;}
        if(!start || end<start || present<end || signal<present){++current.missed;++current.clockMiss;return;}
        if(tail-head>=8){++current.missed;++current.full;return;}
        ++current.images;
        current.tickUs+=end-start;
        current.queueUs+=present-end;
        current.submitUs+=signal-present;
        current.busy+=busy;
        // Same 2P+3 ms diagnostic reference as the fork. The actual late-pick
        // budget adapts to refresh and slack, and does not read these numbers.
        // Display refresh reporting is optional. Without a reported rate,
        // keep all timestamps and omit only the deadline comparison.
        pending[tail++&7]={fence,start,present,milliHz ? 2000000000ull/milliHz+3000 : 0};
    }
    // Existing log worker.
    bool take(Window& snapshot) {
        if(!ready.load(std::memory_order_acquire))return false;
        snapshot=report;
        ready.store(false,std::memory_order_release);
        return true;
    }
};
}
