#pragma once
// AFW image latency (measurement only, AFW LATENCY/10s). The host picks an AFW eye image at the xrWaitFrame one or two headset frames after
// its pose and waits for a late one only a few ms (afw_late_pick_us): an image done later than that was shown late or never, with the GPU
// half idle. Per AFW eye image, its timeline from the pose to the GPU: the end of its tick's pace wait (the pose taken) -> the end of the
// game's tick -> the native Present (copyFrame: the render thread's work done) -> the fence signal after the copy -> the GPU done (the fence
// reached, stamped by a waiter thread on an event the render thread arms with the signal). Classed against the headset period P and split
// by stage, so a slow image shows whether the game thread, the render thread or the GPU made it late. One event and one thread wake per
// image; nothing in the game's or the render thread's path waits.
namespace afwlat {
struct Rec { u64 v, pose, tick, pres, sig; bool busy; };
static std::atomic<u64> tkPose[32], tkEnd[32]; static std::atomic<u32> tkFrame[32];   // game thread -> render thread, by engine frame id
static Rec q[8]; static HANDLE ev[8], wake; static std::atomic<u32> qw{0}, qr{0};   // render thread -> waiter (one each way); ev[i]: q[i]'s fence reached
static std::atomic<u64> nTick{0}, nUnmatched{0}, nFull{0}, nLost{0}; static u64 lastV = 0;   // lastV: the previous AFW image's fence (render thread)
// waiter thread only: the window's sums. Classes: done within P, 2P, 2P + 3 ms, 3P, later; stages: tick, tick end -> Present, Present -> signal, signal -> GPU done
static u64 n, nBusy, nCpuLate, sum, mxTotal, cls[5], st[5][4], stMax[4], hist[20];

static void report(u64 now) {
    static u64 at = 0; if (!at) at = now; if (now - at < 10000) return; at = now;
    const u64 ticks = nTick.exchange(0), unm = nUnmatched.exchange(0), full = nFull.exchange(0), lost = nLost.exchange(0);
    if (n) {
        const LONG mhz = S ? S->displayRefreshMilliHz : 0; const double P = mhz > 0 ? 1e6 / mhz : 11.111;
        char c[640]; int o = 0; static const char *nm[5] = {"<=P", "<=2P", "<=2P+3ms", "<=3P", ">3P"};
        for (int k = 0; k < 5 && o < (int)sizeof c - 80; k++) { const double d = cls[k] ? 1000.0 * cls[k] : 1.0;
            o += snprintf(c + o, sizeof c - (size_t)o, "%s %s %llu: %.1f / %.1f / %.2f / %.1f", k ? "," : "", nm[k], (unsigned long long)cls[k], st[k][0] / d, st[k][1] / d, st[k][2] / d, st[k][3] / d); }
        char h[200]; int ho = 0; for (int k = 0; k < 20; k++) ho += snprintf(h + ho, sizeof h - (size_t)ho, " %llu", (unsigned long long)hist[k]);
        const u64 late = cls[3] + cls[4];
        logf("AFW LATENCY/10s: %llu AFW images timed of %llu ticks (period P %.2f ms; not matched to their tick %llu, queue full %llu, fence wait lost %llu) | pose taken -> GPU done mean %.1f ms, max %.1f |"
             " by class, count: tick / tick end -> Present / Present -> signal / signal -> GPU done (mean ms)%s | max per stage %.1f / %.1f / %.2f / %.1f ms |"
             " done after 2P+3ms %llu, of them presented after 2P already %llu | the previous AFW image still on the GPU at Present %.0f %% | pose -> GPU done in 2 ms steps from 0 (the last 38+):%s",
             (unsigned long long)n, (unsigned long long)ticks, P, (unsigned long long)unm, (unsigned long long)full, (unsigned long long)lost, sum / 1000.0 / n, mxTotal / 1000.0,
             c, stMax[0] / 1000.0, stMax[1] / 1000.0, stMax[2] / 1000.0, stMax[3] / 1000.0, (unsigned long long)late, (unsigned long long)nCpuLate, 100.0 * nBusy / n, h); }
    n = nBusy = nCpuLate = sum = mxTotal = 0; memset(cls, 0, sizeof cls); memset(st, 0, sizeof st); memset(stMax, 0, sizeof stMax); memset(hist, 0, sizeof hist); }

static void note(const Rec &r, u64 done) {
    if (r.tick < r.pose || r.pres < r.tick || r.sig < r.pres || done < r.sig) return;   // a record from another clock reading order: not timed
    const LONG mhz = S ? S->displayRefreshMilliHz : 0; const u64 P = mhz > 0 ? (u64)(1e9 / mhz) : 11111;
    const u64 total = done - r.pose, s[4] = {r.tick - r.pose, r.pres - r.tick, r.sig - r.pres, done - r.sig};
    const int k = total <= P ? 0 : total <= 2 * P ? 1 : total <= 2 * P + 3000 ? 2 : total <= 3 * P ? 3 : 4;
    n++; cls[k]++; sum += total; if (total > mxTotal) mxTotal = total; if (r.busy) nBusy++; if (k >= 3 && r.pres - r.pose > 2 * P) nCpuLate++;
    for (int j = 0; j < 4; j++) { st[k][j] += s[j]; if (s[j] > stMax[j]) stMax[j] = s[j]; }
    const u64 b = total / 2000; hist[b < 19 ? b : 19]++; }

static DWORD WINAPI waiter(void *) {
    for (;;) {
        const u32 i = qr.load(std::memory_order_relaxed);
        if (i == qw.load(std::memory_order_acquire)) { WaitForSingleObject(wake, 1000); report(GetTickCount64()); continue; }
        const Rec r = q[i & 7]; const bool got = WaitForSingleObject(ev[i & 7], 500) == WAIT_OBJECT_0; const u64 done = afwt::us();
        qr.store(i + 1, std::memory_order_release);
        if (got) note(r, done); else nLost++;
        report(GetTickCount64()); } }

// game thread, after the game's tick of an AFW render: when its pose was taken and when the tick ended
static inline void ticked(u32 f, u64 pose, u64 end) { const u32 i = f & 31; tkPose[i].store(pose, std::memory_order_relaxed); tkEnd[i].store(end, std::memory_order_relaxed); tkFrame[i].store(f, std::memory_order_release); nTick++; }
// render thread, once an AFW eye image's copy is signalled (fence value v): completed = the fence's value read at Present
static void submitted(u32 f, ID3D12Fence *fence, u64 v, u64 completed, u64 pres, u64 sig) {
    const bool busy = completed < lastV; lastV = v;
    if (tkFrame[f & 31].load(std::memory_order_acquire) != f) { nUnmatched++; return; }
    static bool started = false, ok = false;
    if (!started) { started = true; ok = (wake = CreateEventW(nullptr, FALSE, FALSE, nullptr)) != nullptr;
        for (auto &e : ev) ok = ok && (e = CreateEventW(nullptr, FALSE, FALSE, nullptr)) != nullptr;
        HANDLE t = ok ? CreateThread(nullptr, 0, waiter, nullptr, 0, nullptr) : nullptr; ok = t != nullptr; if (t) CloseHandle(t);
        logf("AFW LATENCY: %s (each AFW eye image's pose -> tick end -> Present -> fence signal -> GPU done, AFW LATENCY/10s)", ok ? "timing" : "off - no event or thread"); }
    if (!ok) return;
    const u32 w = qw.load(std::memory_order_relaxed); if (w - qr.load(std::memory_order_acquire) >= 8) { nFull++; return; }
    const u32 i = w & 7; q[i] = Rec{v, tkPose[f & 31].load(std::memory_order_relaxed), tkEnd[f & 31].load(std::memory_order_relaxed), pres, sig, busy};
    ResetEvent(ev[i]); if (FAILED(fence->SetEventOnCompletion(v, ev[i]))) return;   // reset: a wait given up on earlier never wakes this one
    qw.store(w + 1, std::memory_order_release); SetEvent(wake); }
}
