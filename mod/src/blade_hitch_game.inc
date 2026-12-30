// Inside swd. The normal tick has first refusal. Only a missing simulation
// interval can request a read-only replay of an already recognized light cut.
// The data belongs to the game thread, never the pose worker or an eye.
struct BladeHitch {
    blade_hitch::Frame previous{};
    blade_contact::Stamp last{};
    melee::V3 body{};
    melee::Target prior[melee::shapeLimit]{};
    int count=0;
    u64 from=0,turn=0,draw=0,dodge=0,jump=0;
    atk::Intent intent{};
    combat_contact::BladePass pass{};
    // Scratch is touched only on a hitch. Never replace the live tracker
    // with an older replay or roll another target back to the contact.
    melee::Core before{},trial{};
    GvBladePath history{};
    blade_hitch::Path path{};
    int selected=-1;
    const char *stage="none";
    u64 at=0;
    float velocity[3]{};

    static bool frame(const cbt::BladeQuery& w,const blade_contact::Stamp& stamp,
                      const melee::Edge& e,blade_hitch::Frame& f) {
        const auto& axis=ksnd::audioBladeFit;
        if(!intentValid || !axis.valid || axis.epoch!=stamp.actor.epoch ||
           stamp.recenter!=intentRecenter || !(g_cfg.unitsPerM>0.f))return false;
        f.sample=stamp.sample;f.origin=stamp.origin;f.epoch=stamp.epoch;
        f.center=(u32)stamp.recenter;f.edge=e;f.units=g_cfg.unitsPerM;
        memcpy(f.basis,intentBasis,sizeof f.basis);
        f.two=w.two;f.steer=w.two?twoSteerK:0.f;
        f.primary={axis.primary.x,axis.primary.y,axis.primary.z};
        f.gripCm=sys.hiltT-cfg.guardCm+w.range.trim*(100.f/f.units);
        f.gripOff=cfg.releaseHome?cfg.gripOff:0.f;
        f.calibration={handTrimNow(),g_gripBase,g_gripRelative};
        f.tipCm=gestureLengthCm();
        return true;
    }

    // A replay cannot select an enemy through another actor, including a
    // moving shield. If bodies overlap the measured path, don't guess.
    bool clear(const cbt::BladeQuery& w,int n,int j,const melee::Hit& hit) const {
        for(int z=0;z<n;++z)if(z!=j){
            const auto& t=w.targets[z];
            const melee::Target* start=nullptr;
            for(int k=0;k<count;++k)if(prior[k].id==t.id){start=&prior[k];break;}
            if(!start)return false;
            const float extra=t.shield.item || t.shieldPending || start->shield.item ||
                start->shieldPending || t.owner>=0 ? 85.f : w.rules.contactCm;
            for(u32 q=0;q<path.count;++q){
                const u64 dt=blade_hitch::offset(path,q,w.time-from);
                if(q && from+dt>hit.reviewedAt+40 &&
                   from+blade_hitch::offset(path,q-1,w.time-from)>hit.reviewedAt)break;
                const float k=float(dt)/float(w.time-from);
                const auto& e=path.poses[q].edge;
                const auto a=add(start->a,mul(sub(t.a,start->a),k));
                const auto b=add(start->b,mul(sub(t.b,start->b),k));
                const float r=fmaxf(start->r,t.r)+extra;
                float u,v;
                if(!(melee::segSeg(e.guard,e.tip,a,b,u,v)>r*r))return false;
            }
        }
        return true;
    }

    bool replay(const cbt::BladeQuery& w,int n,const blade_hitch::Frame& to,melee::Hit& hit){
        path.count=0;stage="pose history";
        if(!gvRead(&S->poseSeq,[&]{history=S->bladeHistory;}) ||
           !blade_hitch::reconstruct(history,previous,to,path))return false;
        stage="no eligible actor";
        for(int j=0;j<n;++j){
            const auto& t=w.targets[j];
            if(!blade_hitch::eligible(t) || t.stroke!=pass.id ||
               t.swingAt!=g_lastSwingAt.load())continue;
            const int slot=w.index[j];
            const melee::Target* start=nullptr;
            for(int z=0;z<count;++z)if(prior[z].id==t.id){start=&prior[z];break;}
            if(!start || !blade_hitch::eligible(*start) ||
               cbt::gtr::phase(cbt::reg[slot]) || cbt::gtr::inCombo(cbt::reg[slot]) ||
               cbt::eg::guardedFollowUp(slot,t.swingClockNow) ||
               cbt::bladeClaimed(slot,w.stroke))continue;
            stage="no measured crossing";
            trial=before;
            if(!blade_hitch::recover(trial,path,from,w.time,*start,t,w.rules,body,w.body,hit))continue;
            stage="stroke continuity";
            if(!blade_hitch::samePass(intent,pass,path,w.rules,cbt::acfg,hit,from,w.time))return false;
            stage="ambiguous path";
            if(!clear(w,n,j,hit) || trial.hn<2)return false;
            const auto elapsed=hit.reviewedAt-from;
            at=start->swingClockNow+elapsed*(t.swingClockNow-start->swingClockNow)/(w.time-from);
            stage="timing or protection";
            if(at<t.swingAt || at>t.swingClockNow || cbt::dodgeProtected(at) ||
               cbt::ordinaryParryProtected(slot,at,w.stroke,"gap") ||
               cbt::ordinaryParryProtected(slot,t.swingClockNow,w.stroke,"resume"))return false;
            const int i=trial.hn-1;
            if(trial.hms[i]<=trial.hms[i-1])return false;
            const auto v=mul(sub(trial.edges[i].tip,trial.edges[i-1].tip),
                             1000.f/float(trial.hms[i]-trial.hms[i-1]));
            velocity[0]=v.x;velocity[1]=v.y;velocity[2]=v.z;
            stage="duplicate";
            if(!blade_hitch::claim(cbt::core,trial,hit,w.time,t.swingClockNow))return false;
            stage="submitted";
            selected=j;
            return true;
        }
        return false;
    }

    int step(const cbt::BladeQuery& w,const blade_contact::Stamp& stamp,
             const melee::Edge& e,int n,melee::Hit* hits,melee::BladeTrace* trace) {
        selected=-1;
        const auto& current=cbt::physicalPass;
        const bool light=n>0 && !w.kind && !w.charged && w.stroke && w.rules.rigidArc &&
            !combat_style::classic() && g_cfg.xr==4 && e.source==melee::Edge::Fitted &&
            !e.limited && !g_ghOn.load() && !g_mythNoHits.load() && !g_onSheathNow.load() &&
            current.id==w.stroke && current.recognizedPass &&
            g_lastSwingBeganAt.load()==w.stroke && w.count==n;
        const bool adjacent=light && count==n && w.time>from && w.time-from>100 &&
            w.time-from<=225 && w.time-from>u64(w.rules.maxGapMs) &&
            current.id==pass.id && !response.action.beganSwing && stamp.tick==last.tick+1 &&
            stamp.sameSpace(last) && turn==vrin::turnSeq.load() && draw==g_drawnAt.load() &&
            dodge==g_dodgeAt.load() && jump==vrin::jumpAt.load() &&
            !cbt::dodgeProtected(GetTickCount64()) && !cbt::bladeStepActive();
        if(adjacent)before=cbt::core;
        const int nh=cbt::core.step(w.time,w.datum,w.tip,w.targets,n,w.rules,hits,
            combat_style::hitLimit(melee::shapeLimit),w.speed,&w.body,w.charged,&e,trace);
        const bool gap=count>0 && w.time>from && w.time-from>100;
        if(gap && (!adjacent || nh))
            logf("BLADE GAP: pass %llu sim %llu span %llu ms, normal hits %d, eligible %d, same pass %d, same space %d, consecutive %d, targets %d/%d",
                (unsigned long long)pass.id,(unsigned long long)stamp.tick,
                (unsigned long long)(w.time-from),nh,int(light),int(current.id==pass.id),
                int(stamp.sameSpace(last)),int(stamp.tick==last.tick+1),count,n);
        if(nh || !light){count=0;return nh;}
        blade_hitch::Frame f;
        if(!frame(w,stamp,e,f)){
            if(adjacent)logf("BLADE GAP: pass %llu sim %llu no matching calibration",
                (unsigned long long)w.stroke,(unsigned long long)stamp.tick);
            count=0;return 0;
        }
        if(adjacent){
            const bool recovered=replay(w,n,f,hits[0]);
            logf("BLADE GAP: pass %llu sim %llu span %llu ms, tracked %u, proposal %d age %llu ms, verdict %s",
                (unsigned long long)w.stroke,(unsigned long long)stamp.tick,
                (unsigned long long)(w.time-from),path.count,int(recovered),
                (unsigned long long)(recovered?w.time-hits[0].reviewedAt:0),stage);
            count=0;
            if(recovered)return 1;
        }
        count=0;
        if(current.rearmed || !cbt::intent.motionAt || cbt::intent.charge ||
           cbt::intent.armed || cbt::bladeStepActive())return 0;
        for(int j=0;j<n;++j)if(blade_hitch::eligible(w.targets[j])){
            from=w.time;previous=f;last=stamp;turn=vrin::turnSeq.load();draw=g_drawnAt.load();
            dodge=g_dodgeAt.load();jump=vrin::jumpAt.load();body=w.body;
            count=n;intent=cbt::intent;pass=current;
            for(int k=0;k<n;++k)prior[k]=w.targets[k];
            break;
        }
        return 0;
    }
};
