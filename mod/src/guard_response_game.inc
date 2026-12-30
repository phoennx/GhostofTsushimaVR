// Called by the game thread. Keep one pending visual per actor, separate
// from the damage decision, spark, sound and controller pulses.
static bool requestBlockResponse(int i,const blade_clash::GuardKey &k,bool enabled) {
    if(g_playFlat || !k.stroke || i<0 || i>=NR || fp::rigKind.load()!=655 ||
       g_cfg.xr!=4 || vrin::manualThird())return false;
    if(!enabled || (combat_style::classic() && (!fnOk || !pSeq)) || !k.actor || k.actor!=reg[i] || k.generation!=regGen[i])return true;
    const u64 now=GetTickCount64();
    if(responses[i].start(k,now)) responsePending=true;
    else {
        static u64 rejected=0;
        if(++rejected<=10 || rejected%50==0)
            logf("GUARD CLIP: skipped %s stroke %llu, contact %llu now %llu | %s",
                 blade_clash::recent(now,k.at,blade_clash::maxContactAge)?"duplicate or superseded":"outside contact window",
                 (unsigned long long)k.stroke,(unsigned long long)k.at,(unsigned long long)now,enemyLabel(reg[i]));
    }
    return true;
}
static void blockResponseTick(u64 now){
    if(!responsePending)return;
    responsePending=false;
    for(int i=0;i<NR;++i){
        auto &r=responses[i];
        if(!r.pending)continue;
        const auto key=r.key;
        auto *en=reg[i];
        if(!en || en!=key.actor || regGen[i]!=key.generation || key.scene!=fp::rigEpoch.load() ||
           g_playFlat || fp::rigKind.load()!=655 || vrin::manualThird() || activityBody() ||
           !alive(en) || en==fp::heroPtr() || cbt::eg::brokenFor(i,now)){
            r.pending=false;continue;
        }
        const auto stage=r.step(now);
        // Keep the same receipt window and never try an unbound clip.
        // A passive monitor only reacts to a stationary pose, and rechecks
        // actor ownership, attack and live defence on every game tick.
        if(!combat_style::classic() && (stage==guard_response::Step::Native || !fnOk || !pSeq)){
            if(stage==guard_response::Step::Wait){responsePending=true;continue;}
            if(stage==guard_response::Step::Native || stage==guard_response::Step::Replay){
                r.pending=false;
                if(!brace::attack(en) && blade_clash::recent(now,key.at,blade_clash::maxContactAge) &&
                   (stage!=guard_response::Step::Native || blade_clash::recent(now,r.observed,blade_clash::maxContactAge)))
                    brace::schedule(i,key,guard_brace::Intent::Passive,now);
                logf("GUARD CLIP: %s stroke %llu, age %llu ms | %s",
                     stage==guard_response::Step::Native?"observed native":"no playback binding",
                     (unsigned long long)key.stroke,(unsigned long long)(now-key.at),enemyLabel(en));
                continue;
            }
        }
        // Account for an already observed game clip before testing a new
        // attack. Never interrupt an attack to replay an earlier defence.
        const int attack=(stage==guard_response::Step::Wait || stage==guard_response::Step::Replay)
            ?brace::attack(en):0;
        if(attack){
            if(attack==1)brace::schedule(i,key,guard_brace::Intent::Windup,now);
            r.pending=false;
            logf("GUARD CLIP: attack superseded pending block stroke %llu, age %llu ms | %s",
                 (unsigned long long)key.stroke,(unsigned long long)(now-key.at),enemyLabel(en));
            continue;
        }
        if(stage==guard_response::Step::Wait){responsePending=true;continue;}
        if(stage==guard_response::Step::Replay){
            u8 *res=ownReaction(en,9);
            const u64 h=res?hashOf(dbOf(en),res):0;
            const auto *c=h?seqFor(h,false):nullptr;
            // Never substitute another actor's clip, a synthetic state or an
            // animation-less blocked hit. Unknown types can still learn natively.
            if(!c || !c->ok || c->synth || !seqBelievable(c->seq,res)){
                r.pending=false;
                brace::schedule(i,key,guard_brace::Intent::Missing,now);
                logf("GUARD CLIP: no exact recorded timing for %016llx, stroke %llu | %s",
                     (unsigned long long)h,(unsigned long long)key.stroke,enemyLabel(en));
                continue;
            }
            if(!playBlock(en,h,&key,r.previousNative(now))){
                // A busy actor gets a bounded retry, never a late flinch.
                if(!strncmp(pbWhy,"the enemy is busy",17)){
                    snprintf(r.busy,sizeof r.busy,"%s",pbWhy);
                    responsePending=true;continue;
                }
                r.pending=false; ++nGbAnimRefused;
                brace::schedule(i,key,guard_brace::Intent::Missing,now);
                logf("GUARD CLIP: refused stroke %llu: %s | %s",(unsigned long long)key.stroke,pbWhy,enemyLabel(en));
                continue;
            }
            r.pending=false; ++nGbAnim;
            brace::schedule(i,key,guard_brace::Intent::Monitor,now);
        }
        if(stage==guard_response::Step::Expired){
            ++nGbAnimRefused;
            logf("GUARD CLIP: expired stroke %llu, age %llu ms, observed %llu, %s | %s",
                 (unsigned long long)key.stroke,(unsigned long long)(now-key.at),
                 (unsigned long long)r.observed,r.busy[0]?r.busy:"no timely tick",enemyLabel(en));
            continue;
        }
        logf("GUARD CLIP: %s stroke %llu, age %llu ms | %s",
            stage==guard_response::Step::Native?"observed native":"started recorded",
            (unsigned long long)key.stroke,(unsigned long long)(now-key.at),enemyLabel(en));
    }
}
