#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>

// Per-interval samples. The packed exchange keeps time and count in sync
// across publishers. 32 bits of microseconds cover over an hour per poll.
namespace activity_sample {
struct Window {
    uint32_t count=0,us=0;
    double meanUs()const{return count?double(us)/count:0.;}
    double ms()const{return double(us)*.001;}
};
struct Total {
    std::atomic<uint64_t> packed{0};
    void record(uint64_t ns){
        const auto us=ns/1000+(ns%1000>=500);
        if(us<=0xffffffffull)packed.fetch_add((1ull<<32)+us,std::memory_order_relaxed);
    }
    Window take(){
        const auto v=packed.exchange(0,std::memory_order_relaxed);
        return {uint32_t(v>>32),uint32_t(v)};
    }
};
using Clock=std::chrono::steady_clock;
struct Measure {
    Total& out;
    Clock::time_point start;
    explicit Measure(Total& total):out(total),start(Clock::now()){}
    ~Measure(){
        const auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count();
        if(ns>=0)out.record(uint64_t(ns));
    }
    Measure(const Measure&)=delete;
    Measure& operator=(const Measure&)=delete;
};
}
