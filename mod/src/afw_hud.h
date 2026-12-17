#pragma once
#include "afw_frame.h"

// AFW publishes the physical left HUD, even if eye order was swapped.
// A discarded right render still has native UI draws (including subtitles).
// Keep those draws off the shared ring. If a null RTV is unavailable,
// reserve the last shared slot as scratch, cancelling its old publication.
namespace afw_hud {
constexpr int scratch=GV_UITEX;
constexpr int discardIndex(bool privateRT){return privateRT?scratch:scratch-1;}
static_assert(scratch>=3,"AFW needs an in-ring discard fallback and two samples");
enum Role : uint32_t { Recording, Ready, Reading, Editing, Sampled, LegacyRead, LegacyEdit, LegacyPinnedEdit };
inline LONG token(uint32_t generation,Role role) {
    return LONG((generation<<3)|uint32_t(role));
}
inline bool validGeneration(uint32_t gen){return gen && gen<=0x1fffffffu;}
inline bool change(GvSlot& s,LONG from,LONG to) {
    return InterlockedCompareExchange(&s.uiAccess,to,from)==from;
}
// A normal frame keeps its original ring rotation. Its last GPU read still
// fences an AFW restart, even if that normal frame came from a flat menu.
inline bool ordinary(LONG role,uint32_t gen){return !role || role==token(gen,LegacyRead);}
// Editing spans only the stamp update, not the render. A skipped Present
// can leave a Recording, which a later draw may invalidate without waiting.
inline int begin(GvShared& shared,bool afw,bool reference,uint32_t frame,uint32_t next,bool privateRT) {
    const uint32_t gen=uint32_t(shared.uiGen);
    if(!validGeneration(gen))return -1;
    const int count=afw ? discardIndex(privateRT) : GV_UITEX;
    if(afw && reference && (shared.afwDebug&16) && (frame&1)){
        // Fixed-eye AFW can produce a new HUD every tick. If the host is
        // three draws behind, all three become future images before its
        // first read. Maintain ordinary AFW cadence until the host catches
        // up. Full-rate delivery resumes without a wait or an INI setting.
        bool recent=false;
        for(int i=0;i<count && !recent;++i){
            auto &s=shared.ui[i];const LONG role=s.uiAccess;
            if(role!=token(gen,Reading) && role!=token(gen,Sampled))continue;
            uint32_t f=0;
            recent=gvRead(&s.seq,[&]{f=s.frame;}) && role==s.uiAccess && uint32_t(frame-f)<=uint32_t(count);
        }
        reference=recent;
    }
    bool busy=false;
    if(afw && reference)for(int i=0;i<count;++i)
        busy|=shared.ui[i].uiAccess==token(gen,Reading);
    const auto reserve=[&](int k){
        auto& s=shared.ui[k];
        const LONG before=s.uiAccess;
        if(!afw && ordinary(before,gen))return true; // unchanged ordinary image rotation
        // When the oldest target is still being sampled, taking the next
        // unconsumed one early can erase the only eligible frame. Preserve
        // its ordinary left-eye rotation interval. No wait for a slow host.
        if(busy && before==token(gen,Ready)){
            uint32_t f=0;
            if(!gvRead(&s.seq,[&]{f=s.frame;}) || uint32_t(frame-f)<2u*uint32_t(count))return false;
        }
        // Neither a stale generation nor a failed compare/exchange grants
        // permission to replace an in-progress CPU metadata transaction.
        if((uint32_t(before)&7u)==Editing || (uint32_t(before)&7u)>=LegacyEdit ||
           before==token(gen,Reading) || before==token(gen,LegacyRead) ||
           shared.uiGen!=LONG(gen) || !change(s,before,token(gen,Editing)))return false;
        gvWriteBegin(&s.seq);
        s.fence=0;s.tex=uint32_t(k);s.gen=gen;s.frame=frame;s.flags=0;
        gvWriteEnd(&s.seq);
        return change(s,token(gen,Editing),afw ? token(gen,Recording) : 0);
    };
    if(!afw || reference)for(int n=0;n<count;++n) {
        const int k=int((next+uint32_t(n))%uint32_t(count));
        if(reserve(k))return k;
    }
    // A saturated producer never falls through to a borrowed texture.
    if(!afw)return -1;
    if(privateRT)return scratch;
    return reserve(count) ? count : -1;
}

struct Publication {
    GvSlot *slot=nullptr;
    LONG edit=0,undo=0,publish=0;
    Publication()=default;
    Publication(const Publication&)=delete;
    Publication& operator=(const Publication&)=delete;
    bool claim(GvShared& shared,int k,uint32_t frame,uint32_t generation) {
        if(k<0 || k>=scratch || !validGeneration(generation) ||
           shared.uiGen!=LONG(generation))return false;
        auto& s=shared.ui[k];
        if(!change(s,token(generation,Recording),token(generation,Editing)))return false;
        if(s.frame!=frame || s.gen!=generation || s.tex!=uint32_t(k) || s.fence) {
            change(s,token(generation,Editing),token(generation,Recording));
            return false;
        }
        slot=&s;edit=token(generation,Editing);undo=token(generation,Recording);
        publish=token(generation,Ready);return true;
    }
    bool legacy(GvShared& shared,int k,uint32_t expected=0) {
        const uint32_t gen=uint32_t(shared.uiGen);
        if(k<0 || k>=scratch || !validGeneration(gen) || (expected && expected!=gen))return false;
        auto& s=shared.ui[k];
        for(int i=0;i<3;++i){
            const LONG before=s.uiAccess;
            if(!ordinary(before,gen))return false;
            const LONG pending=token(gen,before ? LegacyPinnedEdit : LegacyEdit);
            if(change(s,before,pending)){
                slot=&s;edit=pending;undo=publish=before;return true;
            }
        }
        return false;
    }
    void release(LONG after){
        if(slot && !change(*slot,edit,after) && (uint32_t(edit)&7u)==LegacyPinnedEdit){
            // The GPU read completed while the writer held the metadata.
            change(*slot,token(uint32_t(edit)>>3,LegacyEdit),0);
        }
        slot=nullptr;
    }
    void ready(){release(publish);}
    ~Publication(){release(undo);}
};

inline bool activePiece(const GvShared::Wui* e,uint32_t n){
    for(uint32_t i=0;i<n && i<GV_WUI_N;++i){
        const auto k=e[i].kind;
        if((k==4 || k==9 || k==10) && e[i].size[0]>=.001f && e[i].size[1]>=.001f)return true;
    }
    return false;
}
// A hidden room/head panel is never sampled directly. Its keyed image can
// still feed the world crops and a converted wrist. Include every crop,
// even cut-only entries and overlaps, and keep a two-texel filter margin.
// Invalid geometry, visible panels and spectator copies use a full draw.
struct KeyRegion {
    RECT clip{};
    bool clipped=false,draw=true,world=true;
    const RECT* scissor()const{return clipped ? &clip : nullptr;}
    bool full()const{return draw && !clipped;}
};
inline KeyRegion hiddenRegion(uint32_t flags,uint32_t width,uint32_t height,
    const GvShared::Wui *pieces,uint32_t count,const int32_t *convertedWrist) {
    if((flags!=(GV_UI_HEAD|GV_UI_NOPANEL) && flags!=(GV_UI_WORLD|GV_UI_NOPANEL)) ||
       !width || !height || width>16384 || height>16384 ||
       count>GV_WUI_N || (count && !pieces))return {};
    RECT clip{LONG(width),LONG(height),0,0};
    const auto include=[&](const int32_t *q){
        if(q[0]<0 || q[1]<0 || q[2]<=0 || q[3]<=0 ||
           uint32_t(q[0])+uint32_t(q[2])>width || uint32_t(q[1])+uint32_t(q[3])>height)return false;
        if(q[0]<clip.left)clip.left=q[0];
        if(q[1]<clip.top)clip.top=q[1];
        if(q[0]+q[2]>clip.right)clip.right=q[0]+q[2];
        if(q[1]+q[3]>clip.bottom)clip.bottom=q[1]+q[3];
        return true;
    };
    bool world=false;
    for(uint32_t i=0;i<count;++i){
        const auto& e=pieces[i];
        if(e.kind>=8 && e.kind<=10)continue; // solid marker drawn straight to world UI
        if(!include(e.px))return {};
        world=true;
    }
    if(convertedWrist && !include(convertedWrist))return {};
    if(!world && !convertedWrist)return {{},false,false,false};
    clip.left=clip.left>2 ? clip.left-2 : 0;
    clip.top=clip.top>2 ? clip.top-2 : 0;
    clip.right=clip.right+2<LONG(width) ? clip.right+2 : LONG(width);
    clip.bottom=clip.bottom+2<LONG(height) ? clip.bottom+2 : LONG(height);
    if(!clip.left && !clip.top && clip.right==LONG(width) && clip.bottom==LONG(height))return {};
    return {clip,true,true,world};
}
// OpenXR may filter past imageRect. A moving cutout otherwise picks up
// color from the previous use of that swapchain image. Only the exterior
// needs clearing. Clip to the texture and never generate an empty RECT.
inline uint32_t border(const int32_t* xywh,uint32_t w,uint32_t h,RECT* out){
    if(!xywh || !out || !w || !h || w>16384 || h>16384 ||
       xywh[0]<0 || xywh[1]<0 || xywh[2]<=0 || xywh[3]<=0 ||
       uint32_t(xywh[0])+uint32_t(xywh[2])>w || uint32_t(xywh[1])+uint32_t(xywh[3])>h)return 0;
    const LONG x=xywh[0],y=xywh[1],r=x+xywh[2],b=y+xywh[3];
    const LONG l=x>2?x-2:0,t=y>2?y-2:0;
    const LONG right=r+2<LONG(w)?r+2:LONG(w),bottom=b+2<LONG(h)?b+2:LONG(h);
    uint32_t n=0;
    if(y>t)out[n++]={l,t,right,y};
    if(b<bottom)out[n++]={l,b,right,bottom};
    if(x>l)out[n++]={l,y,x,b};
    if(r<right)out[n++]={r,y,right,b};
    return n;
}

struct Layout {
    float degrees=0,aspect=0;
    bool sized()const{return degrees>=20.f && degrees<=120.f;}
    float angle(float fallback)const{return sized()?degrees:fallback;}
    float display(float fallback)const{return aspect>.5f && aspect<=4.f ? aspect : fallback;}
};
struct Sample {
    uint32_t tex{},frame{},flags{};
    uint64_t fence{};
    LONG revision{};
    Layout layout{};
    GvPose pose{};
    float width{},height{};
};
inline bool read(GvSlot& slot,Sample& p,uint32_t gen,int index,uint64_t done){
    uint32_t generation=0;
    return gvRead(&slot.seq,[&]{
        p.revision=slot.seq;p.tex=slot.tex;p.frame=slot.frame;
        p.fence=slot.fence;p.flags=slot.flags;generation=slot.gen;
        p.layout={slot.fov[2],slot.fov[3]};
        if(p.flags&GV_UI_ACTIVITY){p.pose=slot.pose;p.width=slot.fov[0];p.height=slot.fov[1];}
    }) && p.tex==uint32_t(index) && generation==gen && p.fence && p.fence<=done;
}
template<class Eye>
inline int source(const Eye (&pair)[2],int fresh,uint32_t epoch,uint32_t origin) {
    // Before the first successful warp, even a plain-copy fallback must obey
    // the newer flat transition. Pick records still have their native tags.
    if(fresh<0)fresh=pair[1].valid && (!pair[0].valid || pair[1].fence>pair[0].fence) ? 1 : 0;
    const auto& scene=pair[fresh];
    return scene.valid && scene.epoch==epoch && scene.localOrigin==origin &&
        !(scene.flags&(GV_SLOT_FLAT|GV_SLOT_THEATER)) ? fresh : -1;
}
struct Readers {
    struct Held { uint32_t generation{};uint64_t until{}; } held[scratch]{},legacy[scratch]{};
    // A racing producer may invalidate the newest candidate between scan
    // and claim. Never flash an earlier (possibly pre-fade) HUD in its place.
    uint64_t lastFence=0;
    uint32_t lastGen=0,lastEpoch=0,lastOrigin=0;
    bool pending()const{
        for(int i=0;i<scratch;++i)if(held[i].generation || legacy[i].generation)return true;
        return false;
    }
    void retire(GvShared& shared,uint64_t completed){
        if(completed==UINT64_MAX)return; // device removed, not a completion
        for(int i=0;i<scratch;++i) {
            auto& normal=legacy[i];
            if(normal.generation && normal.until<=completed) {
                auto& s=shared.ui[i];const uint32_t g=normal.generation;
                // Release even during the last publication before a restart.
                // The writer retains its edit lock until the stamp is done.
                for(int n=0;n<3;++n){
                    const LONG v=s.uiAccess;
                    if(v==token(g,LegacyRead) && !change(s,v,0))continue;
                    if(v==token(g,LegacyPinnedEdit) && !change(s,v,token(g,LegacyEdit)))continue;
                    normal={};break;
                }
            }
            auto& h=held[i];
            if(!h.generation || h.until>completed)continue;
            change(shared.ui[i],token(h.generation,Reading),token(h.generation,Sampled));
            h={};
        }
    }
    // An AFW HUD read can finish during xrWaitFrame. With two slots
    // still marked in flight, the producer may have to skip consecutive
    // left draws. Recheck once before waking it. Leave metadata-only
    // claims, generation changes and legacy transfers to normal retirement.
    template<class Fence> void afterWait(GvShared& shared,Fence* fence) {
        if(!fence || !shared.afwOn)return;
        const uint32_t gen=uint32_t(shared.uiGen);
        int live=0;
        for(int i=0;i<scratch;++i) {
            const auto& h=held[i];
            if(legacy[i].generation || (h.generation && (h.generation!=gen || !h.until)))return;
            if(h.generation)++live;
        }
        if(live>=2)retire(shared,fence->GetCompletedValue());
    }
    bool holdLegacy(GvShared& shared,uint32_t gen,uint32_t k,uint32_t frame,uint64_t fence) {
        if(!validGeneration(gen) || k>=scratch || shared.uiGen!=LONG(gen))return false;
        auto& s=shared.ui[k];auto& h=legacy[k];
        const LONG pin=token(gen,LegacyRead);
        if(h.generation!=gen || s.uiAccess!=pin) {
            if(!change(s,0,pin))return false;
            h={gen,0};
        }
        bool match=false;
        return gvRead(&s.seq,[&]{match=s.frame==frame && s.fence==fence && s.tex==k && s.gen==gen;}) &&
               match && shared.uiGen==LONG(gen) && !shared.afwOn;
    }
    void legacySubmitted(uint32_t k,uint64_t fence) {
        if(k<scratch && legacy[k].generation)legacy[k].until=fence;
    }
    void submitted(const Sample& sample,uint64_t fence) {
        if(sample.fence && sample.tex<scratch && held[sample.tex].generation)
            held[sample.tex].until=fence;
    }
    // Each ready slot has one world-piece record even when the list is empty.
    // Its captured epoch and LOCAL origin qualify the entire atlas, including
    // the unsplit panel. Never accept a newer UI over an older rendering.
    bool take(GvShared& shared,const Sample& p,uint32_t gen,uint32_t epoch,uint32_t origin) {
        if(!p.fence || p.tex>=scratch || !validGeneration(gen) || shared.uiGen!=LONG(gen))return false;
        auto& slot=shared.ui[p.tex];auto& h=held[p.tex];
        const LONG prior=slot.uiAccess;
        const bool borrowed=h.generation==gen && prior==token(gen,Reading);
        if(!borrowed && ((prior!=token(gen,Ready) && prior!=token(gen,Sampled)) ||
           !change(slot,prior,token(gen,Reading))))return false;
        auto& ws=shared.wui[p.tex];
        const auto& space=shared.wuiSpace[p.tex];
        bool matches=false;
        if(slot.seq==p.revision && !(p.revision&1) && slot.gen==gen && slot.tex==p.tex &&
           slot.frame==p.frame && slot.fence==p.fence && shared.uiGen==LONG(gen) &&
           gvRead(&ws.seq,[&]{matches=ws.frame==p.frame && ws.n<=GV_WUI_N &&
               space.frame==p.frame && space.epoch==epoch && shared.wuiLocalOrigin[p.tex]==origin;}) && matches) {
            if(!borrowed)h={gen,0};
            return true;
        }
        if(!borrowed)change(slot,token(gen,Reading),prior);
        return false;
    }
    template<class Textures>
    Sample select(GvShared& shared,const Textures& tex,uint32_t gen,uint64_t done,
                  uint32_t epoch,uint32_t origin,uint32_t sceneFrame,uint64_t sceneFence) {
        if(!validGeneration(gen) || !sceneFence || !done || done==UINT64_MAX)return {};
        Sample candidates[scratch]{};
        int count=0;
        for(int i=0;i<scratch;++i) {
            auto& slot=shared.ui[i];Sample s;
            if(!tex[i] || !read(slot,s,gen,i,done) || s.fence>sceneFence ||
               uint32_t(sceneFrame-s.frame)>3u ||
               (lastGen==gen && lastEpoch==epoch && lastOrigin==origin && s.fence<lastFence))continue;
            int j=count++;
            while(j && s.fence>candidates[j-1].fence){candidates[j]=candidates[j-1];--j;}
            candidates[j]=s;
        }
        for(int i=0;i<count;++i)if(take(shared,candidates[i],gen,epoch,origin)){
            lastGen=gen;lastEpoch=epoch;lastOrigin=origin;lastFence=candidates[i].fence;
            return candidates[i];
        }
        return {};
    }
};
// The game's 0/16 ms ticks can make the panel move backwards on screen
// during a steady head turn. Advance only the active turn on the XR clock.
// The game still chooses the direction, speed, final yaw and all placements.
struct Turn {
    int64_t at=0;
    uint8_t serial=0,reach=0;
    int16_t rate=0;
    float shown=0,finishSpeed=0;
    float step(bool same,bool read,uint8_t id,uint8_t span,int16_t velocity,float yaw,int64_t now) {
        if(!read && serial){id=serial;velocity=rate;span=reach;}
        const int magnitude=velocity<0?-int(velocity):int(velocity);
        const bool valid=id && now>0 && ((!velocity && !span) ||
            (magnitude>=320 && magnitude<=23040 && span>=1 && span<=241));
        if(!valid){*this={};return yaw;}
        const bool continuous=same && serial==id && at>0 && at<=now && now-at<=100000000;
        const float dt=continuous ? float(now-at)*1.e-9f:0;
        at=now;serial=id;rate=velocity;reach=span;
        if(!continuous){finishSpeed=0;shown=yaw;}
        else if(velocity) {
            finishSpeed=float(magnitude)*(1.f/(32.f*57.2957795f));
            const float travel=finishSpeed*dt;
            // Stop at the last target before overshooting it. A stale
            // producer cannot drive the panel for more than 60 ms.
            const float reachRad=finishSpeed*(.00025f*(span-1));
            const float d=atan2f(sinf(yaw-shown),cosf(yaw-shown));
            const float left=reachRad+(velocity>0 ? d : -d);
            if(left>0)shown+=copysignf(fminf(left,travel),float(velocity));
        } else if(finishSpeed>0) {
            // Resolve the game's final two-degree snap at the same speed.
            const float d=atan2f(sinf(yaw-shown),cosf(yaw-shown)),travel=finishSpeed*dt;
            if(fabsf(d)<=travel){shown=yaw;finishSpeed=0;}
            else shown+=copysignf(travel,d);
        } else shown=yaw;
        return shown;
    }
};

// UI::follow owns the room heading, dead zone, easing and width. It also
// follows the user's translation, but on the game's prediction clock. Move
// the same plane to this display's head centre. Both eye positions enter
// equally, independently of the fresh eye, lens tangents and overscan.
struct Panel {
    Turn turn{};
    uint32_t gen=0,epoch=0,origin=0,misses=0;
    LONG recenter=0;
    float heading=0,width=0;
    uint64_t lastFence=0;
    uint32_t lastFrame=0,lastTex=0,lastFlags=0;
    LONG lastRevision=0;
    bool sameRoom(uint32_t generation,uint32_t sceneEpoch,uint32_t localOrigin,LONG rc)const{
        return gen && gen==generation && epoch==sceneEpoch && origin==localOrigin && recenter==rc;
    }
    template<class Head,class View>
    bool place(bool read,uint32_t ok,uint32_t from,uint32_t generation,uint32_t sceneEpoch,
               uint32_t localOrigin,LONG rc,const Head& head,const View (&game)[2],
               const View (&display)[2],float d,float down,float& yaw,float& w,float (&p)[3],
               uint8_t serial,uint8_t reach,int16_t rate,int64_t displayNs,bool eyesValid=true,
               const Sample* image=nullptr){
        const bool same=sameRoom(generation,sceneEpoch,localOrigin,rc);
        // The game can already be writing a full-screen fade while the old
        // ROOM image is still on display. A cleared pose belongs to the next
        // image. Bridge it just like a missed read, only for these same pixels.
        if(read && !ok && !serial && !rate && !reach && same && from==localOrigin &&
           turn.serial && turn.at>0 && displayNs>turn.at && displayNs-turn.at<=100000000 &&
           image && lastFence && image->fence==lastFence && image->frame==lastFrame &&
           image->tex==lastTex && image->flags==lastFlags && image->revision==lastRevision)
            read=false;
        if(read) {
            if(!ok || from!=localOrigin || !(w>.05f) || !std::isfinite(w) || !std::isfinite(yaw)){
                *this={};return false;
            }
            gen=generation;epoch=sceneEpoch;origin=from;recenter=rc;
            heading=yaw;width=w;misses=0;
            lastFence=image && serial ? image->fence : 0;
            if(lastFence){
                lastFrame=image->frame;lastTex=image->tex;
                lastFlags=image->flags;lastRevision=image->revision;
            }
        }else{
            // A simultaneous game write is not an instruction to recenter.
            // Never keep the old translation, cross a mode/recenter boundary
            // or hold a stale heading through a prolonged producer failure.
            if(!gen || !same || misses>=3){*this={};return false;}
            ++misses;yaw=heading;w=width;
        }
        yaw=turn.step(same,read,serial,reach,rate,yaw,displayNs);
        // xrLocateSpace can succeed even if one of the eye queries fails.
        // Preserve the turn on the valid head. Never sample invalid eyes.
        float x=head.x,y=head.y,z=head.z;
        if(eyesValid){
            const auto& a=game[0].pose.position;const auto& b=game[1].pose.position;
            const auto& c=display[0].pose.position;const auto& e=display[1].pose.position;
            x+=.5f*((c.x-a.x)+(e.x-b.x));
            y+=.5f*((c.y-a.y)+(e.y-b.y));
            z+=.5f*((c.z-a.z)+(e.z-b.z));
        }
        p[0]=x-sinf(yaw)*d;
        p[1]=y-d*tanf(down/57.2957795f);
        p[2]=z-cosf(yaw)*d;
        return std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2]);
    }
};
// Diagnostic only. The room panel follows the display centre while the
// projection can be using an older pair. Measure the translation remaining
// for the compositor, independent of IPD, selected source eye and panel yaw.
struct SceneGap {
    uint64_t samples=0,repeats=0,steps=0,over2=0,reversals=0,cut=0;
    double sum=0,sumStep=0;
    float peak=0,peakStep=0,pos[3]{},velocity[3]{};
    int64_t last=0;
    uint32_t epoch=0,origin=0;
    template<class Projection,class Views>
    void note(const Projection* submitted,const Views* lens,bool fresh,int64_t t,
              int64_t period,uint32_t ep,uint32_t local,uint64_t shot) {
        const auto& a=submitted[0].pose.position;const auto& b=submitted[1].pose.position;
        const auto& c=lens[0].pose.position;const auto& d=lens[1].pose.position;
        const float gap[3]={500.f*((a.x-c.x)+(b.x-d.x)),500.f*((a.y-c.y)+(b.y-d.y)),
                            500.f*((a.z-c.z)+(b.z-d.z))};
        const float mm=sqrtf(gap[0]*gap[0]+gap[1]*gap[1]+gap[2]*gap[2]);
        if(!std::isfinite(mm)){last=0;return;}
        ++samples;if(!fresh)++repeats;
        sum+=mm;peak=fmaxf(peak,mm);
        if(last && t>last && t-last<period*2 && ep==epoch && local==origin && shot==cut){
            float sq=0,prev=0,dot=0;
            for(int i=0;i<3;++i){
                const float v=gap[i]-pos[i];
                sq+=v*v;prev+=velocity[i]*velocity[i];dot+=v*velocity[i];velocity[i]=v;
            }
            const float step=sqrtf(sq);
            ++steps;sumStep+=step;peakStep=fmaxf(peakStep,step);
            if(step>2.f)++over2;
            if(sq>=1.f && prev>=1.f && dot<0)++reversals;
        }else for(auto& v:velocity)v=0;
        for(int i=0;i<3;++i)pos[i]=gap[i];
        last=t;epoch=ep;origin=local;cut=shot;
    }
};
} // namespace afw_hud
