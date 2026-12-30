// No frame readback or file I/O on the normal present path.
namespace afw_trace {
// The first and last wk=0 GPU timestamps bracket only the reconstructed eye,
// before final swapchain copies. After a reported AFW stall, look for one
// recurrence with a stamp after the rest of the headset list. Respect the
// one-second report throttle and stop after 120 stamps across the session.
// No extra command list, readback allocation, CPU wait or new fence.
struct TailProbe {
    u64 after=0;
    unsigned remaining=120;
    void arm(u64 entered) {after=entered+1000000;}
    bool due(u64 ready) const {
        return after && remaining && ready>=after && ready-after<4000000;
    }
    bool mark(ID3D12GraphicsCommandList* c,int slot) {
        if(!remaining || !c || slot<0 || slot>=3 || !afw::qh || !afw::tsFreq || !afw::tsUsed[slot][0] ||
           !afw::tsPtr[slot] || !afw::tsRb[slot])return false;
        const u32 index=3*afw::kListStamp+slot;
        c->EndQuery(afw::qh,D3D12_QUERY_TYPE_TIMESTAMP,index);
        c->ResolveQueryData(afw::qh,D3D12_QUERY_TYPE_TIMESTAMP,index,1,
                            afw::tsRb[slot],afw::kListStamp*sizeof(u64));
        --remaining;
        return true;
    }
};
static TailProbe tailProbe;
struct StallWindow {
    u64 ready,entered,returned,completed,required;
    bool rebuilt,reused,captured;
};
struct ClockSample {
    u64 gpu,cpu,qpcHz,qpcNow,before,after;
};
struct WarpTiming {double firstMs,lastMs,gapMs,tailMs=-1.;};
static bool clocks(ClockSample& sample) {
    LARGE_INTEGER hz{},now{};
    if(!queue || !QueryPerformanceFrequency(&hz) || hz.QuadPart<=0 ||
       FAILED(queue->GetClockCalibration(&sample.gpu,&sample.cpu)))return false;
    // steady_clock and QPC need not have the same epoch. Bound the skew
    // between their two readings. GetClockCalibration returns CPU ticks in QPC.
    sample.before=hostCpuUs();
    if(!QueryPerformanceCounter(&now) || now.QuadPart<0)return false;
    sample.after=hostCpuUs();
    sample.qpcHz=u64(hz.QuadPart);
    sample.qpcNow=u64(now.QuadPart);
    return true;
}
template<class ReadClock>
static const char* warpTiming(const StallWindow& w,const u64* ticks,u64 gpuHz,ReadClock read,WarpTiming& out,
                              const u64* listEnd=nullptr) {
    if(w.entered<w.ready || w.returned<w.entered || w.returned-w.entered<45000)return "invalid stall window";
    if(w.captured)return "capture reused the command ring";
    if(w.reused)return "reused previous warp";
    if(!w.rebuilt || !w.required || !ticks || !gpuHz)return "no timed warp";
    if(w.completed==UINT64_MAX)return "device removed";
    if(w.completed<w.required)return "headset commands incomplete at return";
    for(int i=1;i<afw::kTs;i++)if(ticks[i]<ticks[i-1])return "unordered timestamps";
    const u64 first=ticks[0],last=ticks[afw::kTs-1];
    ClockSample s{};
    if(first==last || !read(s) || !s.qpcHz || s.qpcNow<s.cpu || last>s.gpu ||
       s.after<s.before || s.after-s.before>250)return "clock calibration unavailable";
    const double calibrated=double(s.before)+.5*double(s.after-s.before)-double(s.qpcNow-s.cpu)*1e6/s.qpcHz;
    const double start=calibrated-double(s.gpu-first)*1e6/gpuHz;
    const double finish=calibrated-double(s.gpu-last)*1e6/gpuHz;
    if(start+250.<double(w.ready) || finish>double(w.returned)+250. || finish<=start)
        return "timestamps outside headset frame";
    out={(start-double(w.entered))/1000.,(finish-double(w.entered))/1000.,(double(w.returned)-finish)/1000.};
    // No mapped memory may be read before validating this list's fence.
    if(listEnd && *listEnd>=last && *listEnd<=s.gpu) {
        const double tail=double(*listEnd-last)*1000./gpuHz;
        if(tail<=out.gapMs+.25)out.tailMs=tail;
    }
    return nullptr;
}
static void reportStall(const StallWindow& w,int slot,bool marked) {
    WarpTiming t{};
    const u64* ticks=afw::tsUsed[slot][0]?afw::tsPtr[slot]:nullptr;
    const u64* listEnd=marked && ticks ? ticks+afw::kListStamp : nullptr;
    if(const char* why=warpTiming(w,ticks,afw::tsFreq,clocks,t,listEnd))
        logf("AFW STALL GPU: no estimate (%s)",why);
    else logf("AFW STALL GPU: other-eye warp %.3f ms, stamps %+.3f to %+.3f ms relative to xrEndFrame entry, %.3f ms from last stamp to return (warp excludes final copies and compositor)",
              t.lastMs-t.firstMs,t.firstMs,t.lastMs,t.gapMs);
    if(t.tailMs>=0.) {
        tailProbe.remaining=0;
        logf("AFW STALL LIST: %.3f ms from warp through remaining headset commands, %.3f ms from final GPU stamp to xrEndFrame return",
             t.tailMs,t.gapMs-t.tailMs);
    } else if(!w.captured && w.required)tailProbe.arm(w.entered);
}

struct Record {u64 present=0,submitted=0,completed=0;LONG generation=0,epoch=0;int eye=0,model=-1;afw::WarpTrace warp;Shown source[2];};
static Record records[256],frozen[256];
static u64 head=0;static unsigned pending=0,frozenCount=0;
// The full input ring is consumed exclusively by the hostlive afw_pres_dump
// command. Keep the one-time transition marker in ordinary sessions without
// copying two complete Shown records or querying another fence per warp.
struct Summary { LONG epoch{}; int model{},actual{}; bool success{}; GvPose dst{}; };
static Summary previous[2];
static bool havePrevious[2]{},announced=false;
static void note(const Shown* pick,int freshEye,LONG epoch,u64 submitted,bool full=true){
 if(!full && announced)return;
 for(int e=0;e<2;e++){const auto& w=afw::trace[e];if(!w.called)continue;
  const int model=freshEye>=0&&e!=freshEye?r3m::lastReason:-1;
  bool transition=false;if(havePrevious[e] && previous[e].epoch==epoch){const auto& old=previous[e];
   transition=model!=old.model || w.actual!=old.actual || w.success!=old.success;
   double deg,mm;pres::delta(w.dst,old.dst,deg,mm);transition=transition||deg>15||mm>250;
  }
  previous[e]={epoch,model,w.actual,w.success,w.dst};havePrevious[e]=true;
  if(!full){
   if(!transition)continue;
   announced=true;
   logf("AFW trace: model/resolve/camera transition at present %llu",(unsigned long long)pres::presFrame);
   return;
  }
  Record r;r.present=pres::presFrame;r.submitted=submitted;r.completed=ownFence?ownFence->GetCompletedValue():0;r.generation=texGen;r.epoch=epoch;r.eye=e;r.model=model;r.warp=w;
  const afw::Src* src[2]={&w.a,&w.b};for(int s=0;s<2;s++)for(int p=0;p<2;p++)if(pick[p].valid&&(int)pick[p].tex==src[s]->tex&&pick[p].fence==src[s]->fence)r.source[s]=pick[p];
  records[head++&255u]=r;
  if(!pending && !frozenCount && transition){pending=17;logf("AFW trace: model/resolve/camera transition at present %llu; retaining input records around it",(unsigned long long)r.present);}
  if(pending && !--pending){frozenCount=(unsigned)(head<256?head:256);for(unsigned i=0;i<frozenCount;i++)frozen[i]=records[(head-frozenCount+i)&255u];}
 }
}
static void camera(FILE* f,const char* label,const GvPose& p,const float* fov){
 fprintf(f,"  %s q %.9g %.9g %.9g %.9g p %.9g %.9g %.9g fov %.9g %.9g %.9g %.9g\n",label,p.q[0],p.q[1],p.q[2],p.q[3],p.p[0],p.p[1],p.p[2],fov[0],fov[1],fov[2],fov[3]);
}
static void write(FILE* f,const Record& r){
 fprintf(f,"present %llu eye %d gen %ld epoch %ld model %d requested %d actual %d cache %d success %d submit %llu completed %llu\n",(unsigned long long)r.present,r.eye,r.generation,r.epoch,r.model,r.warp.requested,r.warp.actual,r.warp.reused,r.warp.success,(unsigned long long)r.submitted,(unsigned long long)r.completed);
 const afw::Src* s[2]={&r.warp.a,&r.warp.b};for(int i=0;i<2;i++){const auto& p=r.source[i];
  fprintf(f," source %c texture %d fence %llu imgFrame %u depthFrame %u epoch %u rebaseFrame %u mask %d hero %d near %.9g depthSize %u %u\n",'A'+i,s[i]->tex,(unsigned long long)s[i]->fence,p.imgFrame,p.dFrame,p.epoch,p.rebFrame,s[i]->cam.moveBit,s[i]->cam.heroBit,s[i]->cam.nearM,s[i]->cam.dW,s[i]->cam.dH);
  camera(f,"shader",s[i]->cam.pose,s[i]->cam.fov);camera(f,"image",p.imgPose,p.imgFov);camera(f,"raw",p.raw,p.imgFov);
 }
 camera(f,"destination",r.warp.dst,r.warp.dfov);
}
static void dump(int id){wchar_t path[MAX_PATH];swprintf(path,MAX_PATH,L"%ls\\afw_inputs_%d.txt",g_dir,id);FILE* f=_wfopen(path,L"w");if(!f)return;
 fprintf(f,"# %s\n# Actual shader inputs; completion is sampled after queue submission, not an assertion of visual correctness.\n",HOST_VERSION);
 fprintf(f,"# retained transition window (%u records)\n",frozenCount);for(unsigned i=0;i<frozenCount;i++)write(f,frozen[i]);
 fprintf(f,"# latest window\n");u64 start=head>256?head-256:0;for(u64 i=start;i<head;i++)write(f,records[i&255u]);fclose(f);frozenCount=pending=0;
}
}
