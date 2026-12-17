#pragma once
// 22 Nov (owner: "FIGURE OUT THE OFXR LAG"). Where it stood after four headset runs: the stall is in the VR runtime's
// xrEndFrame (VirtualDesktopXR 1.1.0, below OFXR) - a 50 - 100 ms stall on an exact 10.00 s clock in every run, and in the
// fourth run's fight a 9 s stretch with such a stall every 0.2 s (OFXR's flight log: downstream_first_end_frame /
// internal_end_frame; 98 presenter transitions, every FSR recovery failing with DXGI_ERROR_WAS_STILL_DRAWING). The mod, the
// host and OFXR's own stages do not grow. What no log says is what the GRAPHICS CARD is doing at those moments and for
// whom: whether it is full, and which program's use jumps every 10 s.
// This samples Windows' own per-program GPU counters ("GPU Engine" in Performance Monitor, the numbers Task Manager shows)
// once a second on a below-normal thread, and the host prints one line every 5 s: the 3D and video-encode load on its own
// adapter (mean / max), dedicated memory, and the programs with the highest 3D use (mean / max). A program whose max is
// far above its mean is the one doing something in bursts. gpu_load_log (gotvr.ini, read only): 1 on, 0 off; when the key
// is absent it is on in the GoTVR-vr-test profile only. Nothing here touches the VR session or the GPU.
#include <windows.h>
#include <pdh.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include "gpu_conditions.h"

namespace gpu_load {
// PDH_FMT_NOCAP100 preserves additive utilization across engines. Each
// pid/LUID/physical-engine entry still covers only one engine. Drop an
// invalid interval (observed a counter reset returning trillions of percent)
// instead of inventing zero or reporting a full engine for that sample.
// Allow small rounding and adjacent sample time skew on individual counters.
inline bool plausibleEngine(double v) { return v >= 0.0 && v <= 105.0; }
struct Program { unsigned pid = 0; double sum = 0, peak = 0; unsigned n = 0; };
struct Window {
    static const int MAXP = 96;
    Program p[MAXP]; int np = 0;
    double all3dSum = 0, all3dPeak = 0, encSum = 0, encPeak = 0, otherAdapterSum = 0, otherAdapterPeak = 0, memGb = 0, costMsSum = 0;
    unsigned samples = 0, discarded = 0;
    void add(unsigned pid, double v) {
        for (int i = 0; i < np; i++) if (p[i].pid == pid) { p[i].sum += v; if (v > p[i].peak) p[i].peak = v; p[i].n++; return; }
        if (np < MAXP) { p[np].pid = pid; p[np].sum = v; p[np].peak = v; p[np].n = 1; np++; }
    }
};
// "pid_1234_luid_0x00000000_0x00015244_phys_0_eng_0_engtype_3D" -> pid, luid, engine type
inline bool parse(const wchar_t *name, unsigned &pid, unsigned long &luidHigh, unsigned long &luidLow, const wchar_t *&type) {
    if (!name || wcsncmp(name, L"pid_", 4)) return false;
    wchar_t *end = nullptr; pid = (unsigned)wcstoul(name + 4, &end, 10); if (!end || end == name + 4) return false;
    const wchar_t *l = wcsstr(end, L"_luid_0x"); if (!l) return false;
    luidHigh = wcstoul(l + 8, &end, 16); if (!end || wcsncmp(end, L"_0x", 3)) return false;
    luidLow = wcstoul(end + 3, &end, 16);
    const wchar_t *t = wcsstr(end, L"_engtype_"); if (!t) return false; type = t + 9; return true;
}
struct Sampler {
    SRWLOCK lock = SRWLOCK_INIT; Window win;
    std::atomic<int> state{0};          // 0 not started, 1 running, -1 unavailable
    std::atomic<bool> stop{false};
    std::atomic<unsigned> failed{0};    // samples Windows did not hand over (the counter list larger than the buffer, or an error)
    LUID adapter{}; HANDLE thread = nullptr;
    char adapterName[192]{};
    gpu_conditions::Reading conditions[6]{};
    unsigned nextCondition=0;
    char why[160] = "";
    typedef PDH_STATUS (WINAPI *OpenQ)(LPCWSTR, DWORD_PTR, PDH_HQUERY *);
    typedef PDH_STATUS (WINAPI *AddC)(PDH_HQUERY, LPCWSTR, DWORD_PTR, PDH_HCOUNTER *);
    typedef PDH_STATUS (WINAPI *Collect)(PDH_HQUERY);
    typedef PDH_STATUS (WINAPI *GetArr)(PDH_HCOUNTER, DWORD, LPDWORD, LPDWORD, PPDH_FMT_COUNTERVALUE_ITEM_W);
    typedef PDH_STATUS (WINAPI *CloseQ)(PDH_HQUERY);
    static DWORD WINAPI entry(void *self) { ((Sampler *)self)->run(); return 0; }
    void fail(const char *what, long code) { snprintf(why, sizeof why, "%s (0x%08lx)", what, (unsigned long)code); state = -1; }
    void run() {
        HMODULE pdh = LoadLibraryW(L"pdh.dll"); if (!pdh) { fail("pdh.dll could not be loaded", (long)GetLastError()); return; }
        const OpenQ openQ = (OpenQ)(void *)GetProcAddress(pdh, "PdhOpenQueryW"); const AddC addC = (AddC)(void *)GetProcAddress(pdh, "PdhAddEnglishCounterW");
        const Collect collect = (Collect)(void *)GetProcAddress(pdh, "PdhCollectQueryData"); const GetArr getArr = (GetArr)(void *)GetProcAddress(pdh, "PdhGetFormattedCounterArrayW");
        const CloseQ closeQ = (CloseQ)(void *)GetProcAddress(pdh, "PdhCloseQuery");
        if (!openQ || !addC || !collect || !getArr || !closeQ) { fail("pdh.dll lacks the counter functions", 0); return; }
        PDH_HQUERY q = nullptr; PDH_HCOUNTER engines = nullptr, memory = nullptr; PDH_STATUS s = openQ(nullptr, 0, &q);
        if (s != ERROR_SUCCESS) { fail("the performance query could not be opened", (long)s); return; }
        s = addC(q, L"\\GPU Engine(*)\\Utilization Percentage", 0, &engines);
        if (s != ERROR_SUCCESS) { closeQ(q); fail("Windows has no GPU Engine counters here", (long)s); return; }
        addC(q, L"\\GPU Adapter Memory(*)\\Dedicated Usage", 0, &memory);   // optional
        collect(q); state = 1;
        const DWORD bufSize = 4u << 20; unsigned char *buf = (unsigned char *)malloc(bufSize); LARGE_INTEGER f; QueryPerformanceFrequency(&f);   // heap: a static of an inline function made the exe 4 MB larger
        if (!buf) { closeQ(q); fail("no memory for the counter list", 0); return; }
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        gpu_conditions::Monitor monitor;
        monitor.initGpu(adapterName);
        monitor.initWifi();
        while (!stop.load()) {
            for (int i = 0; i < 10 && !stop.load(); i++) Sleep(100);
            if (stop.load()) break;
            LARGE_INTEGER a, b; QueryPerformanceCounter(&a);
            if (collect(q) != ERROR_SUCCESS) continue;
            Window one; DWORD size = bufSize, count = 0;
            if (getArr(engines, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &size, &count, (PPDH_FMT_COUNTERVALUE_ITEM_W)buf) == ERROR_SUCCESS) {
                const PDH_FMT_COUNTERVALUE_ITEM_W *it = (const PDH_FMT_COUNTERVALUE_ITEM_W *)buf; double all3d = 0, enc = 0, other = 0;
                for (DWORD i = 0; i < count; i++) { unsigned pid; unsigned long hi, lo; const wchar_t *type; const double v = it[i].FmtValue.doubleValue;
                    if (it[i].FmtValue.CStatus != 0u && it[i].FmtValue.CStatus != 1u) continue;   // PDH_CSTATUS_VALID_DATA / PDH_CSTATUS_NEW_DATA
                    if (v == 0.0 || !parse(it[i].szName, pid, hi, lo, type)) continue;
                    const bool ours = (LONG)hi == adapter.HighPart && lo == adapter.LowPart;
                    const bool graphics = !wcscmp(type, L"3D");
                    const bool encoding = ours && !wcsncmp(type, L"VideoEncode", 11);
                    if (!graphics && !encoding) continue;
                    if (!plausibleEngine(v)) { one.discarded = 1; break; }
                    if (graphics) { if (ours) { all3d += v; one.add(pid, v); } else other += v; }
                    else enc += v; }
                one.all3dSum = all3d; one.encSum = enc; one.otherAdapterSum = other;
            } else { failed.fetch_add(1); continue; }
            size = bufSize; count = 0; double mem = 0;
            if (memory && getArr(memory, PDH_FMT_LARGE, &size, &count, (PPDH_FMT_COUNTERVALUE_ITEM_W)buf) == ERROR_SUCCESS) {
                const PDH_FMT_COUNTERVALUE_ITEM_W *it = (const PDH_FMT_COUNTERVALUE_ITEM_W *)buf; wchar_t want[64];
                swprintf(want, 64, L"luid_0x%08lx_0x%08lx", (unsigned long)adapter.HighPart, (unsigned long)adapter.LowPart);
                for (DWORD i = 0; i < count; i++) if (it[i].szName && !_wcsnicmp(it[i].szName, want, wcslen(want))) mem = (double)it[i].FmtValue.largeValue / 1073741824.0; }
            const auto reading=monitor.read();
            QueryPerformanceCounter(&b); const double cost = (double)(b.QuadPart - a.QuadPart) * 1000.0 / (double)f.QuadPart;
            AcquireSRWLockExclusive(&lock);
            conditions[nextCondition]=reading;nextCondition=(nextCondition+1)%6;
            if (one.discarded) { ++win.discarded; ReleaseSRWLockExclusive(&lock); continue; }
            win.samples++; win.all3dSum += one.all3dSum; if (one.all3dSum > win.all3dPeak) win.all3dPeak = one.all3dSum;
            win.encSum += one.encSum; if (one.encSum > win.encPeak) win.encPeak = one.encSum;
            win.otherAdapterSum += one.otherAdapterSum; if (one.otherAdapterSum > win.otherAdapterPeak) win.otherAdapterPeak = one.otherAdapterSum;
            win.memGb = mem; win.costMsSum += cost; for (int i = 0; i < one.np; i++) win.add(one.p[i].pid, one.p[i].sum);
            ReleaseSRWLockExclusive(&lock);
        }
        closeQ(q); free(buf);
    }
    void start(LUID luid,const wchar_t *gpuName=nullptr) {
        if(thread)return;
        adapter=luid;
        if(gpuName)WideCharToMultiByte(CP_UTF8,0,gpuName,-1,adapterName,sizeof adapterName,nullptr,nullptr);
        thread=CreateThread(nullptr,0,entry,this,0,nullptr);
        if(!thread)fail("the sampling thread could not be started",(long)GetLastError());
    }
    void history(gpu_conditions::Reading (&out)[6]){
        AcquireSRWLockShared(&lock);
        for(unsigned i=0;i<6;++i)out[i]=conditions[(nextCondition+i)%6];
        ReleaseSRWLockShared(&lock);
    }
    void end() { stop = true; if (thread) { WaitForSingleObject(thread, 2000); CloseHandle(thread); thread = nullptr; } }
    // One line for the last window; false = nothing to say (not running yet / no sample).
    bool report(char *out, size_t cap) {
        Window w; AcquireSRWLockExclusive(&lock); w = win; win = Window(); ReleaseSRWLockExclusive(&lock);
        if (!w.samples && w.discarded) {
            snprintf(out, cap, "GPU LOAD/5s: no valid engine readings (%u invalid intervals discarded)", w.discarded);
            return true;
        }
        if (!w.samples) { const unsigned f = failed.exchange(0); if (!f) return false; snprintf(out, cap, "GPU LOAD/5s: no sample - Windows did not hand over the GPU counters %u times", f); return true; }
        int o = snprintf(out, cap, "GPU LOAD/5s: 3D, all programs, mean %.0f %% max %.0f %% | video encode mean %.0f %% max %.0f %% | dedicated memory %.1f GB | other adapters 3D max %.0f %% | by program, 3D mean / max %%:",
                         w.all3dSum / w.samples, w.all3dPeak, w.encSum / w.samples, w.encPeak, w.memGb, w.otherAdapterPeak);
        for (int k = 0; k < 6; k++) { int best = -1; for (int i = 0; i < w.np; i++) if (w.p[i].pid && (best < 0 || w.p[i].peak > w.p[best].peak)) best = i;
            if (best < 0 || w.p[best].peak < 0.5) break;
            wchar_t path[MAX_PATH] = L"?"; DWORD len = MAX_PATH; HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, w.p[best].pid);
            if (h) { if (!QueryFullProcessImageNameW(h, 0, path, &len)) wcscpy(path, L"?"); CloseHandle(h); }
            const wchar_t *exe = wcsrchr(path, L'\\'); exe = exe ? exe + 1 : path;
            if (o > 0 && (size_t)o < cap) o += snprintf(out + o, cap - (size_t)o, " %ls %.0f/%.0f,", exe, w.p[best].sum / w.samples, w.p[best].peak);
            w.p[best].pid = 0; }
        if (w.discarded && o > 0 && (size_t)o < cap)
            o += snprintf(out + o, cap - (size_t)o, " | %u invalid intervals discarded", w.discarded);
        if (o > 0 && (size_t)o < cap) snprintf(out + o, cap - (size_t)o, " | %u samples, %.1f ms each", w.samples, w.costMsSum / w.samples);
        return true;
    }
};
// The parsing, checked at start-up without Windows: a wrong offset here would silently report nothing.
inline bool selfTest() {
    unsigned pid = 0; unsigned long hi = 9, lo = 0; const wchar_t *type = nullptr;
    if (!parse(L"pid_51932_luid_0x00000000_0x00015244_phys_0_eng_0_engtype_3D", pid, hi, lo, type) || pid != 51932 || hi != 0 || lo != 0x15244 || wcscmp(type, L"3D")) return false;
    if (!parse(L"pid_4_luid_0x0000000A_0x0001FFFF_phys_0_eng_5_engtype_VideoEncode", pid, hi, lo, type) || pid != 4 || hi != 10 || lo != 0x1ffff || wcsncmp(type, L"VideoEncode", 11)) return false;
    if (parse(L"luid_0x00000000_0x00015244_phys_0", pid, hi, lo, type) || parse(L"pid_x", pid, hi, lo, type) || parse(nullptr, pid, hi, lo, type)) return false;
    if (!plausibleEngine(0.0) || !plausibleEngine(100.01) ||
        plausibleEngine(-1.0) || plausibleEngine(36669780483495.0)) return false;
    Window multi; multi.add(42, 85); multi.add(42, 80);
    if (multi.p[0].sum != 165) return false;
    Window w; w.add(7, 10); w.add(7, 30); w.add(9, 5); return w.np == 2 && w.p[0].sum == 40 && w.p[0].peak == 30 && w.p[0].n == 2;
}
}
