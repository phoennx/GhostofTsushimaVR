// Inside cbt. The controller sample is owned by the same live adult draw as
// bladeQuery. Contacts use calibrated guard-to-pommel and blade segments, without attack reach,
// historical guard extensions, presentation frames or the last global clash.
static bool adultBladeDefense(u8 *att,bool liftOnly=false) {
    return (liftOnly || !combat_style::classic()) && !g_playFlat && parryEngine==5 && pcMode==3 && fp::rigKind.load()==655 && clsOf(att)==14;
}
static combat_contact::AttackOwner adultAttackOwner(u8 *att,const u8 *component,bool liftOnly=false) {
    if(!adultBladeDefense(att,liftOnly))return {};
    const int i=regIdx(att);
    const u32 instance=component && readable(component+0x650,4)?*(const u32 *)(component+0x650):0;
    return {component,fp::rigEpoch.load(),gtr::attackOccurrence(att),g_renderEpoch.load(),
            i>=0?regGen[i]:0u,instance};
}
static u64 adultGuardFollowMs(){
    return (u64)fmaxf(0.f,fminf(float(pcPhysMs),guardPoseGraceMs*3.f));
}
static adult_intercept::Swing incomingSwing(u8 *att,u64 attack,u64 now,bool classicGrip=false) {
    combat_contact::AttackOwner owner{};
    u64 first=0;bool delayed=false;
    {
        AttackBookGuard lock;
        for(const auto& r:observedAttacks.rows)if(r.actor==att && r.attack==attack){
            if(!r.activeAt(now)){
                if(classicGrip)return {};
                // HitProc can arrive after the game has stopped asking for
                // outcomes. This route is for a previously offered guard
                // only, never a fresh defense or a different combo blow.
                if(!r.first || r.nextWindup || !r.owner.occurrence || !r.owner.instance ||
                   !r.owner.generation || !r.lastDefense || r.lastDefense<r.first ||
                   now<r.lastDefense || now-r.lastDefense>adultGuardFollowMs() ||
                   r.nativeBlock || r.nativeParry || r.nativePerfect || r.learned)return {};
                delayed=true;
            }
            first=r.first;owner=classicGrip?r.liftOwner:r.owner;break;
        }
    }
    if(!first || !owner.component)return {};
    if(delayed){
        u8 *ai=att && readable(att+0x9c8,8)?*(u8**)(att+0x9c8):nullptr;
        if(!ai || !readable(ai+0x570,8) || *(u8**)(ai+0x570)!=owner.component)return {};
    }
    if(!owner.accepts(adultAttackOwner(att,(const u8*)owner.component,classicGrip)))return {};
    return {(uintptr_t)att,attack,first,owner.occurrence,owner.generation,owner.component,owner.instance,delayed};
}
static struct AdultGuard {
    std::mutex lock;
    adult_intercept::Frame hand{};
    // A native query can begin one pose after a fast intercept or be
    // repeated twice for a single pose. Keep only distinct tracking samples.
    adult_intercept::Frame trail[10]{};
    unsigned cursor=0;
    u64 turn=0,chain=0,draw=0,linked=0;
    std::atomic<bool> tracking{false};
    adult_intercept::Track rows[16]{};
    impact_guard::Track impacts[16]{};
} adultGuard;

static bool fastIncomingSteel(const combat_contact::LateIntercept& pending) {
    const auto& owner=pending.source;
    const adult_intercept::Swing swing{(uintptr_t)pending.actor,pending.attack,pending.first,
        owner.occurrence,owner.generation,owner.component,owner.instance};
    const auto at=qpcMs();
    const std::lock_guard<std::mutex> lock(adultGuard.lock);
    const auto& stamp=adultGuard.hand.stamp;
    if(stamp.actor.epoch!=owner.scene || stamp.epoch!=owner.world)return false;
    for(const auto& row:adultGuard.rows)
        if(row.last.swing.actor==swing.actor)return row.rapidApproach(swing,adultGuard.hand,at);
    return false;
}

// Smooth steering advances turnSeq once per input poll. That is a change
// of yaw, not a break in LOCAL tracking. Only the small, current stick step
// can bridge consecutive samples. A snap/assist still cuts the path.
static bool adultSmoothStep(u64 now) {
    const auto at=vrin::turnAt.load();
    return vrin::cfg.turnSmooth && at && now>=at && now-at<=50;
}
static u64 publishAdultBlade(const blade_contact::Stamp& stamp,const float *datum,
                              const float *back,float setback,float hilt=0) {
    if(contact_stereo::frozenView(g_freezeNow.load()!=0,g_zPhase.load()))return 0;
    // Read the root once outside the lock, and only during a live guard.
    float h[3]{};
    u8 *root=stamp.valid() && adultGuard.tracking.load()?fp::heroPtr():nullptr;
    const bool track=root && rdF3(root,h);
    const std::lock_guard<std::mutex> lock(adultGuard.lock);
    auto& hand=adultGuard.hand;
    const auto lost=[&]()->u64{
        hand={};
        if(adultGuard.tracking.load()){
            for(auto& row:adultGuard.rows)row.clearContact();
            adultGuard.tracking.store(false);
        }
        return 0;
    };
    if(!stamp.valid() || parryEngine!=5 || pcMode!=3 || !datum || !back)return lost();
    const melee::V3 base{datum[0],datum[1],datum[2]},axis{back[0],back[1],back[2]};
    const float n=melee::len(axis);
    if(!(n>.001f && std::isfinite(n)))return lost();
    blade_contact::Steel blade;
    blade.guard=melee::add(base,melee::mul(axis,setback/n));
    blade.tip=melee::sub(blade.guard,melee::mul(axis,.76f*g_nativeUnitsPerM/n));
    if(!blade.valid(g_nativeUnitsPerM))return lost();
    const u64 now=qpcMs(),turn=vrin::turnSeq.load();
    if(!(hilt>0 && hilt<=.6f*g_nativeUnitsPerM))hilt=0;
    const bool space=stamp.sameSpace(hand.stamp);
    // The same authored bone length can jitter by a rounding error.
    // Preserve the previous stable length, never re-age a repeated pose.
    if(space && fabsf(hilt-hand.hilt)<=.001f*g_nativeUnitsPerM)hilt=hand.hilt;
    if(space && stamp.tick<=hand.stamp.tick)return hand.stamp.matches(stamp)?hand.chain:0;
    // Preserve the 40 cm restart for every sweep. A larger step
    // of a still tracked blade may deliver an accepted outcome, never
    // create a crossing across that gap. Loss or a teleport breaks both.
    const bool discontinuity=!space || hilt!=hand.hilt || stamp.tick-hand.stamp.tick!=1 ||
       (turn!=adultGuard.turn && !adultSmoothStep(GetTickCount64())) ||
       stamp.sample<hand.stamp.sample || stamp.sample-hand.stamp.sample>100000000 ||
       now-hand.readAt>100;
    const float step=melee::len(melee::sub(blade.guard,hand.blade.guard));
    if(discontinuity || step>.4f*g_nativeUnitsPerM){
        // The restart stands. Only note which chain a real hand continued.
        const float reach=adult_intercept::handReachCm(stamp.sample-hand.stamp.sample);
        adultGuard.linked=!discontinuity && step<=reach*.01f*g_nativeUnitsPerM ? hand.chain:0;
        ++adultGuard.chain;
    }
    if(discontinuity || step>.8f*g_nativeUnitsPerM || now-hand.trackedAt>100)++adultGuard.draw;
    const u64 tracked=space && stamp.sample==hand.stamp.sample ? hand.trackedAt:now;
    adultGuard.turn=turn;
    const bool distinct=hand.chain!=adultGuard.chain || stamp.sample!=hand.stamp.sample;
    hand={stamp,blade,now,tracked,adultGuard.chain,hilt,adultGuard.draw,adultGuard.linked};
    if(adultGuard.tracking.load()){
        bool any=false;
        for(auto& row:adultGuard.rows)if(row.trackingGuard()){
            if(track)row.trackGuard(hand,{h[0],h[1],h[2]},g_nativeUnitsPerM,defenseCrossDeg,adultGuardFollowMs());
            else row.clearContact();
            any|=row.trackingGuard();
        }
        adultGuard.tracking.store(any);
    }
    if(distinct)adultGuard.cursor=(adultGuard.cursor+1)%10;
    adultGuard.trail[adultGuard.cursor]=hand;
    return now-tracked<=100?hand.chain:0;
}

// Only used for an actively moving, timed parry. Never for a static block.
// A new attack can consume a live approach, never a previous enemy's answer.
template<class Check>
static bool recentAdultApproach(const adult_intercept::Witness& w,u64 maxMs,Check check) {
    if(!w.valid || !w.chain || w.sample<=0 || !maxMs)return false;
    adult_intercept::Frame previous{};
    {
        const std::lock_guard<std::mutex> lock(adultGuard.lock);
        const auto& latest=adultGuard.hand;
        if(latest.chain!=w.chain || latest.stamp.sample!=w.sample ||
           (adultGuard.turn!=vrin::turnSeq.load() && !adultSmoothStep(GetTickCount64())))return false;
        for(unsigned i=1;i<10;++i){
            const auto& f=adultGuard.trail[(adultGuard.cursor+10-i)%10];
            if(f.chain!=w.chain || f.stamp.sample<=0 || f.stamp.sample>=w.sample ||
               !f.stamp.sameSpace(latest.stamp))break;
            const int64_t age=w.sample-f.stamp.sample;
            const int64_t window=int64_t(maxMs)*1000000;
            if(age>window){
                // Test only the observed portion since the query opened.
                // A fresh 20 Hz sample straddles even the full lookback.
                // Do not extend the window or bridge a tracking outage.
                const auto& newer=previous.chain?previous:latest;
                const auto begin=w.sample-window;
                const auto span=newer.stamp.sample-f.stamp.sample;
                if(span<=0 || span>int64_t(adult_parry::freshMs)*1000000 ||
                   begin>newer.stamp.sample)break;
                const float u=float(begin-f.stamp.sample)/float(span);
                const auto point=[&](auto a,auto b){
                    return melee::add(a,melee::mul(melee::sub(b,a),u));
                };
                const auto guard=point(f.blade.guard,newer.blade.guard);
                const auto tip=point(f.blade.tip,newer.blade.tip);
                previous=f;
                previous.stamp.sample=begin;
                previous.blade.guard=guard;
                previous.blade.tip=tip;
                break;
            }
            previous=f;
            if(age>=30000000)break;
        }
    }
    return previous.chain && check(previous.blade,w.player,w.sample-previous.stamp.sample);
}

// A running blow may reach the character before the next controller poll.
// The only fallback outcome here is a proposal for ordinary parry at the
// native query. Never extend the layer that handles actual damage records.
static bool movingAdultIntercept(const adult_intercept::Witness& w,melee::V3 hero,melee::V3 enemy,
                                 float units,float degrees,float handSpeed,float clearance,
                                 bool crossBody,bool grip,bool blade,int leadMs) {
    using namespace melee;
    using namespace adult_intercept;
    if(!w.pairedWeapon || !w.continuous || w.glanced || w.withdrawalSample ||
       !w.weaponKnown || (!grip && !crossBody && !blade) || !(units>0 && clearance>0))return false;
    const float cm=.01f*units,ms=float(w.sample-w.previousSample)*1.e-6f;
    if(!(ms>0 && ms<=65) || !transverse(w.player,w.opposing,degrees))return false;
    const auto root=sub(hero,w.previousHero);
    V3 forward=sub(enemy,hero);forward.z=0;
    const float span=len(forward);
    if(!(span>10*cm && span<=350*cm))return false;
    const auto axis=mul(forward,1.f/span);
    const Steel prior{add(w.previousOpposing.guard,root),add(w.previousOpposing.tip,root)};
    const auto& now=w.opposing;
    const auto gap=[](const Steel& one,const Steel& other){
        float s,t;
        return sqrtf(segSeg(one.guard,one.tip,other.guard,other.tip,s,t));
    };
    // Require the enemy weapon itself to advance on the player. Running
    // into a still weapon cannot make the same point close in both spaces.
    const auto inbound=[&](float part) {
        const V3 before=mix(w.previousOpposing.guard,w.previousOpposing.tip,part);
        const V3 step=sub(mix(now.guard,now.tip,part),before);
        auto inward=sub(w.previousHero,before);
        inward.z+=fminf(155*cm,fmaxf(75*cm,-inward.z));
        const float range=len(inward);
        return range>cm && fminf(dot(step,inward),dot(sub(step,root),inward))>=.06f*ms*cm*range;
    };
    if(crossBody && !w.held && !w.crossed){
        // Use the visible blade crossing the finite line between bodies.
        // The XR path may have passed through center and be leaving again
        // by the first native query that sees it. Do not extend its ends.
        const V3 chest=add(hero,{0,0,120*cm}),source=add(enemy,{0,0,130*cm});
        float u,v;
        const float d2=segSeg(now.guard,now.tip,chest,source,u,v);
        if(d2<=32*32*cm*cm && gap(w.player,now)<=45*cm && inbound(u)){
            const Steel previous{add(w.previousPlayer.guard,root),add(w.previousPlayer.tip,root)};
            if(adult_parry::approaching(previous,w.player,w.sample-w.previousSample,
                      source,chest,units,fminf(clearance,10.f),degrees,handSpeed,false,true))
                return true;
        }
    }
    // A closing opponent can reach a central blade during the interval
    // between its last native outcome query and impact. A broad block
    // alone is insufficient. Demand the same two independent approaches
    // as a grip, only on the inboard blade, inside its current guard.
    if(!blade && (!grip || !(w.hiltLength>0 && w.hiltGapCm>=0) || w.hiltGapCm>24.f ||
       (w.crossed && !w.hilt)))return false;
    const Steel spanNow=blade?w.player:Steel{guardSpan(w.player,w.hiltLength).guard,w.player.guard};
    const Steel old=blade?w.previousPlayer:Steel{guardSpan(w.previousPlayer,w.hiltLength).guard,w.previousPlayer.guard};
    const float radius=cm*fminf(clearance,10.f);
    const float gapNow=gap(spanNow,now);
    const float earlier=fminf(gap(spanNow,prior),gap(spanNow,w.previousOpposing));
    if(!(earlier>=gapNow+.25f*ms*cm))return false;
    Steel target=now;
    if(gapNow>radius){
        // Only the enemy segment can advance. The player's grip and
        // blade are never extrapolated. A broad blade guard gets at
        // most 16 ms and half of the normal grip projection distance.
        const float speed=fmaxf(travel(prior,now),travel(w.previousOpposing,now))/cm;
        if(!(leadMs>0 && speed>0 && speed<=3.5f*ms))return false;
        // Sample the first entry to the radius. Using only the last
        // projected point can let an already departing hand qualify
        // on the far side, or misread an actual approach as a retreat.
        const float lead=blade?fminf(fminf(float(leadMs),16.f)/ms,7.f/speed):fminf(float(leadMs)/ms,14.f/speed);
        for(int i=1;i<=4;++i){
            target=mix(prior,now,1.f+.25f*i*lead);
            if(gap(spanNow,target)<=radius)break;
        }
        if(!transverse(w.player,target,degrees))return false;
    }
    float u,v;
    const float d2=segSeg(spanNow.guard,spanNow.tip,target.guard,target.tip,u,v);
    if(!(u>0 && u<1 && d2<=radius*radius && inbound(v)))return false;
    if(blade && (u<.04f || u>.96f || !(v>0 && v<1)))return false;
    const V3 point=mix(spanNow.guard,spanNow.tip,u),local=sub(point,hero);
    const float along=dot(local,axis);
    if(!(along>=10*cm && along<span && fabsf(axis.x*local.y-axis.y*local.x)<=32*cm &&
         local.z>=48*cm && local.z<=205*cm))return false;
    // The player's own contact point must close across the weapon,
    // independently of the opponent's approach and of the player's stride.
    const auto before=mix(old.guard,old.tip,u);
    const auto closure=[&](const Steel& weapon){
        const V3 axis=sub(weapon.tip,weapon.guard);
        const float n=len(axis);
        if(!(n>cm))return 0.f;
        const auto dir=mul(axis,1.f/n);
        const auto radial=[&](V3 p){
            const auto r=sub(p,weapon.guard);return len(sub(r,mul(dir,dot(r,dir))));
        };
        return fminf(radial(before),radial(add(before,root)))-radial(point);
    };
    const float observed=closure(now);
    const float closed=gapNow>radius?fminf(observed,closure(target)):observed;
    const auto step=sub(point,before);
    // A tangential pass cannot qualify solely because the opponent closed.
    return closed>=handSpeed*.1f*cm*ms && closed>=.4f*len(step) &&
           closed>=.4f*len(sub(step,root));
}

static adult_intercept::Witness adultIntercept(u8 *att,u64 attack,u64 now,bool impact=false,
                                               const blade_contact::Steel *classicGrip=nullptr) {
    if(!att || !attack || !S || g_flatRender.load() || g_mythStandoff.load() ||
       !g_vrKatanaDrawn.load() || vrin::manualThird() || activityBody() ||
       contact_stereo::frozenView(g_freezeNow.load()!=0,g_zPhase.load()))return {};
    const auto swing=incomingSwing(att,attack,now,classicGrip!=nullptr);
    if(!swing.first)return {};
    const auto rig=fp::rigOwner(fp::node,fp::nJ);
    const u64 tick=g_simTicks.load(),at=qpcMs();
    const adult_intercept::Rules rules{
        g_nativeUnitsPerM,fminf(20.f,pcEnhHoldCm),defenseCrossDeg,
        (u64)fmaxf(0.f,fminf(75.f,fminf(float(pcPhysMs),guardPoseGraceMs*.5f))),
        adultGuardFollowMs(),
        (u64)fmaxf(0.f,fminf(28.f,guardPoseGraceMs*.25f)),!classicGrip};
    adult_intercept::Observation o;
    bool retry=false,checkCurrent=false;
    o.swing=swing;o.at=at;o.queryTick=tick;
    {
        const std::lock_guard<std::mutex> lock(adultGuard.lock);
        o.hand=adultGuard.hand;
        const auto& s=o.hand.stamp;
        // A native query can run immediately before the next input step.
        if(tick-s.tick>1 || at-o.hand.trackedAt>100 ||
           (adultGuard.turn!=vrin::turnSeq.load() && !adultSmoothStep(now)) ||
           !s.primary(rig,s.tick,g_renderEpoch.load(),g_consumedLocalOrigin.load(),
                      S->theaterRecenter,s.sample,false,0))return {};
        for(auto& row:adultGuard.rows)
            if(row.last.swing.same(swing) && row.last.hand.stamp.matches(s)){
                // A newly published grip can correct even a confirmed axis.
                const int role=row.last.gripRole==3?1:row.last.gripRole;
                if(role>=0 && role!=enemyGripRole(att,true))break;
                // A second outcome/HitProc ask may follow animation update
                // without a new controller sample. Refresh nearby misses
                // once, never the pose time or a confirmed guard.
                if(row.secondary.held && !swing.delayed && row.last.queryTick==tick &&
                   at>=row.last.at && at-row.last.at<=rules.graceMs){
                    auto second=row.secondary;
                    second.ageMs+=at-row.last.at;
                    if(second.ageMs<=rules.graceMs)return second;
                }
                const auto result=row.current(at,rules);
                if(!result.valid || result.held || !result.weaponKnown)return result;
                if(row.retried || result.crossed || result.gapCm>45.f){
                    // A native damage record can arrive after the game's
                    // animation advanced, before another controller sample.
                    // Only recheck a current, unresolved miss at that event.
                    if(!impact || result.preciseFollowAt || swing.delayed || at-o.hand.trackedAt>60)return result;
                    checkCurrent=true;
                    break;
                }
                row.retried=retry=true;
                break;
            }
    }
    // Never discover a new skeleton or walk game memory under the cache lock.
    u8 *hero=fp::heroPtr();float a[3],h[3];
    if(!hero || !rdF3(att,a) || !rdF3(hero,h))return {};
    o.attacker={a[0],a[1],a[2]};o.hero={h[0],h[1],h[2]};
    int pendingGrip=-2;
    // Classic has already resolved this weapon for its own live hold.
    if(classicGrip){o.enemy=*classicGrip;o.known=true;}
    else {
        melee::V3 pair[2]{};
        o.known=enemyBlade(att,o.enemy.guard,o.enemy.tip,true,&pendingGrip,
                           swing.delayed?nullptr:swing.component,attack,pair,&o.second,impact);
        if(o.second)o.alternate={pair[0],pair[1]};
    }
    if(o.known){
        const float length=melee::len(melee::sub(o.enemy.tip,o.enemy.guard));
        // Two-handed weapons include the length between the hands.
        if(!(length>.15f*rules.units && length<3.f*rules.units))return {};
    }
    // Keep native pose reads outside the guard lock. No per-frame
    // skeleton scan, and nothing extra for enemies out of kick range.
    const bool physical=!classicGrip && !swing.delayed && !combat_style::classic();
    const auto legs=physical && melee::len(melee::sub(o.attacker,o.hero))<2.45f*rules.units ?
        readGuardFeet(att,o.attacker,rules.units):impact_guard::Feet{};
    const std::lock_guard<std::mutex> lock(adultGuard.lock);
    if(!adultGuard.hand.stamp.matches(o.hand.stamp))return {};
    auto *entry=adultGuard.rows;
    for(auto& row:adultGuard.rows){
        if(row.last.swing.actor==swing.actor){entry=&row;break;}
        if(row.last.at<entry->last.at)entry=&row;
    }
    if((retry || checkCurrent) && (!entry->last.swing.same(swing) ||
       !entry->last.hand.stamp.matches(o.hand.stamp)))return {};
    if(physical && pendingGrip!=-1){
        o.gripRole=pendingGrip;
        adultGuard.impacts[entry-adultGuard.rows].sample(o,legs,rules);
    }
    if(checkCurrent){
        if(!o.known || pendingGrip==-1 || pendingGrip!=entry->last.gripRole)return {};
        // No replacement weapon or line fallback. A damage callback
        // must never rewrite the query or the parry cache.
        o.gripRole=pendingGrip;
        auto w=adult_intercept::Track{}.observe(o,rules);
        // A previously measured near guard must still be visible at impact.
        // Never recover a wide estimate from a different pose or an old miss.
        if(w.junction || w.edgeGuard || (w.held && (w.central || w.hilt) && (w.measured || w.directMargin())) ||
           (w.stopsBlow() && entry->current(at,rules).nearGuard))return w;
        // The hand can be unchanged while the enemy animation advances
        // across an extended guard. Check just those two observations.
        // Require a real clock interval and the same inward motion as
        // other flank contact. A teleport or mere pose correction fails.
        if(at>entry->last.at && at-entry->last.at<=65 && entry->last.known){
            adult_intercept::Track fresh{};
            fresh.last=entry->last;
            const auto held=fresh.observe(o,rules,true);
            if(held.junction || (held.outer && held.held && held.measured && held.crossed && fresh.across.at))return held;
        }
        // Report current separation to HitProc even on the final same-pose
        // recheck. This miss cannot supply a block or modify contact history.
        if(!w.stopsBlow() && !w.glanced && w.gapCm>10.f+adult_intercept::guardMarginCm){
            // A fresh Track knows only the current hand. The matching query
            // may already have the immediately preceding controller pose.
            // Keep that for the failed-guard receipt only. No contact or
            // success state is copied into this sample or back to the track.
            const auto &prev=entry->result;
            if(prev.valid && prev.continuous && prev.draw==w.draw && prev.chain==w.chain &&
               prev.sample==w.sample && prev.weaponRole==w.weaponRole && prev.previousSample<w.sample &&
               at>=entry->last.at && at-entry->last.at<=65){
                w.previousPlayer=prev.previousPlayer;
                w.previousSample=prev.previousSample;
                w.continuous=true;
            }
            return w;
        }
        return {};
    }
    // A pre-tick worker's unverified weapon axis can be tens of cm off.
    // Keep its usual geometric answer but do not cache a guess over the
    // same-pose game-thread poll. Never read an old equipped item.
    if(pendingGrip==-1){o.gripRole=-1;auto provisional=*entry;return provisional.observe(o,rules,retry);}
    o.gripRole=pendingGrip;
    if(entry->last.gripRole>=0 && entry->last.gripRole!=pendingGrip && entry->last.hand.stamp.matches(o.hand.stamp))*entry={};
    const auto other=o.second ? entry->paired(o,rules):adult_intercept::Witness{};
    const auto result=entry->observe(o,rules,retry);
    if(entry->trackingGuard())adultGuard.tracking.store(true);
    entry->secondary.held=false;
    if(other.held && !result.stopsBlow() && !result.crossed && !result.preciseFollowAt){
        entry->secondary=other;
        return other;
    }
    return result;
}


// This is called only at a real, blockable damaging record. A held
// sword cannot become an offered parry or bank a guard for the next link.
static impact_guard::Stop supplementaryGuard(const adult_intercept::Swing& s,
                                            const adult_intercept::Witness& w) {
    if(!w.valid || w.glanced || !s.first || s.delayed || combat_style::classic())return {};
    const auto at=qpcMs();
    std::unique_lock<std::mutex> lock(adultGuard.lock);
    const auto& p=adultGuard.hand;
    if(!p.stamp.valid() || w.sample!=p.stamp.sample || w.chain!=p.chain ||
       p.stamp.tick>g_simTicks.load() || g_simTicks.load()-p.stamp.tick>1 ||
       p.stamp.epoch!=g_renderEpoch.load() || p.stamp.origin!=g_consumedLocalOrigin.load() ||
       !S || p.stamp.recenter!=S->theaterRecenter ||
       (adultGuard.turn!=vrin::turnSeq.load() && !adultSmoothStep(GetTickCount64())))return {};
    for(auto& entry:adultGuard.impacts)if(s.same(entry.prev.swing)){
        const auto hit=entry.decision(s,p,at,g_nativeUnitsPerM);
        const auto when=entry.prev.at;
        const auto count=entry.samples;
        const float foot=entry.closestFoot,grip=entry.minGrip;
        lock.unlock();
        if(hit.at || count || grip>=0.f)
            logf("GUARD PATH: %p attack %016llx sample age %llu ms, leg samples %u, nearest extending shin/foot %.1f cm, nearest grip %.1f cm, %s, contact %.1f cm age %llu ms",
                 (void*)s.actor,(unsigned long long)s.attack,(unsigned long long)(at>=when?at-when:0),
                 count,foot,grip,!hit.at?"no supplemental guard":hit.leg<0?"descending grip":hit.leg?"right kick":"left kick",
                 hit.at?hit.gap:-1.f,(unsigned long long)(hit.at?at-hit.at:0));
        return hit;
    }
    return {};
}

// The optional per-poll log has a budget. Keep the closest observation and
// last native answer for each recent blow even after that budget runs out.
// This history is for reporting only. Never consult it to award a defense.
struct GuardPollTrace {
    u8 *actor=nullptr;
    u64 key=0,first=0,at=0,bestAt=0;
    float best=-1,cosine=0,last=-1;
    unsigned polls=0;
    int measured=0,choice=0,offered=0,accepted=-99;
    bool active=false,crossed=false,glanced=false,delivered=false,hilt=false;
    const char *nearestReason="no weapon", *lastReason="no query";
    int driveAge=-1,tipAge=-1;
};
static struct GuardPollLog {
    std::mutex lock;
    GuardPollTrace entries[16]{};
    unsigned cursor=0;
    GuardPollTrace *find(u8 *actor,u64 key,u64 first) {
        for(auto& e:entries)
            if(e.actor==actor && e.key==key && e.first==first)return &e;
        return nullptr;
    }
    void query(u8 *actor,u64 key,u64 first,u64 now,const adult_intercept::Witness& w,int measured,int choice) {
        if(!actor || !first || now<first)return;
        const std::lock_guard<std::mutex> hold(lock);
        auto *e=find(actor,key,first);
        if(!e){
            e=&entries[cursor++%16];
            *e={actor,key,first};
        }
        ++e->polls;
        const bool known=w.valid && w.weaponKnown;
        const bool hilt=known && w.hiltGapCm>=0 && (w.hilt || w.gapCm<0 || w.hiltGapCm<w.gapCm);
        const float distance=known?(hilt?w.hiltGapCm:w.gapCm):-1.f;
        const char *why=measured>=10 ? "motion accepted" :
            w.queryReason ? w.queryReason : w.valid ? "no timed crossing" : "no accepted contact";
        if(distance>=0 && (e->best<0 || distance<e->best)){
            e->nearestReason=why;
            e->bestAt=now;e->best=distance;e->active=w.activeGrip;
            e->hilt=hilt;e->cosine=w.absoluteCos;e->crossed=w.crossed;e->glanced=w.glanced;
        }
        if(now<e->at)return;
        e->at=now;e->last=distance;e->measured=measured;e->choice=choice;
        e->lastReason=why;e->driveAge=w.driveAge;e->tipAge=w.tipAge;
        e->offered=0;e->accepted=-99;e->delivered=false;
    }
    void result(u8 *actor,u64 key,u64 first,u64 at,int offered,int got,bool delivered){
        const std::lock_guard<std::mutex> hold(lock);
        auto *e=find(actor,key,first);
        if(!e || e->at!=at)return;
        e->offered=offered;e->accepted=got;e->delivered=delivered;
    }
    GuardPollTrace readBlow(u8 *actor,u64 key,u64 first){
        if(!actor || !first)return {};
        const std::lock_guard<std::mutex> hold(lock);
        const auto *e=find(actor,key,first);
        return e?*e:GuardPollTrace{};
    }
} guardPollLog;
static void noteGuardHistory(u8 *actor,u64 key,u64 first,u64 at,int committed) {
    const auto e=guardPollLog.readBlow(actor,key,first);
    if(!e.polls)return;
    const float angle=e.best<0?-1.f:acosf(e.cosine)*57.2957795f;
    const char *parry=e.offered>=10?(e.accepted<10?"native declined":"offered"):
        e.choice>=10?"not submitted":e.lastReason;
    logf("GUARD SUMMARY: enemy %p attack %016llx first %llu polls %u | nearest %s %.1f cm %.1f deg +%llu ms active %d crossed %d glance %d | last %.1f cm %llu ms ago measured %d retained %d offered %d returned %d carried %d | committed %d | parry nearest %s, last %s, grip/tip age %d/%d ms",
        (void*)actor,(unsigned long long)key,(unsigned long long)first,e.polls,
        e.hilt?"hilt":"blade",e.best,angle,(unsigned long long)(e.bestAt>=first?e.bestAt-first:0),
        e.active,e.crossed,e.glanced,e.last,(unsigned long long)(at>=e.at?at-e.at:0),
        e.measured,e.choice,e.offered,e.accepted,e.delivered,committed,e.nearestReason,parry,e.driveAge,e.tipAge);
}

// Only transitions for the same attack are useful. A single slash can
// generate dozens of speculative polls before the native hit is resolved.
static void noteAdultGuard(u8 *actor,u64 key,u64 first,u64 now,
                           const adult_intercept::Witness& w,int proposal,int final) {
    guardPollLog.query(actor,key,first,now,w,proposal,final);
    if(!w.valid)return;
    struct Trace {u8 *actor=nullptr;u64 first=0,key=0;unsigned flags=0,count=0;};
    static thread_local Trace rows[16]{};
    static thread_local unsigned cursor=0;
    Trace *row=nullptr;
    for(auto& r:rows)if(r.actor==actor){row=&r;break;}
    if(!row)row=&rows[cursor++%16];
    if(row->actor!=actor || row->key!=key || row->first!=first)
        *row={actor,first,key,0,0};
    const unsigned flags=(w.valid?1:0)|(w.weaponKnown?2:0)|(w.glanced?4:0)|
        (w.closing?8:0)|(w.following?16:0)|(w.crossed?32:0)|(w.held?64:0)|
        (w.edgeGuard?128:0)|(w.weaponKnown && w.gapCm>=0.f && w.gapCm<=10.f?1u<<16:0)|
        (unsigned(proposal)<<8)|(unsigned(final)<<12)|(w.nearGuard?1u<<17:0)|(w.hilt?1u<<18:0)|(w.acrossAt?1u<<19:0)|
        (w.activeGrip?1u<<20:0)|(w.approachAt?1u<<21:0);
    if((row->count && row->flags==flags) || row->count>=8)return;
    row->flags=flags;++row->count;
    static std::atomic<u64> changes{0};
    const u64 n=++changes;
    if(n>240 && n%64)return;
    logf("GUARD QUERY: enemy %p attack %016llx first %llu +%llu ms | %s gap %.1f cm contact %.1f cm age %llu ms | glance %d crossed %d closing %d follow %d held %d | fresh %d requested %d (not a receipt) | end guard %d margin %d | hilt %d across %d | paired pose %d active grip %d grip age %d ms tip age %d ms opponent closed %d | grip gap %.1f cm, closure after drive %d",
         (void*)actor,(unsigned long long)key,(unsigned long long)first,
         (unsigned long long)(first && now>=first?now-first:0),
         !w.valid?"no current pose/owner":w.weaponKnown?"weapon":"body line",
         w.gapCm,w.distanceCm,(unsigned long long)w.ageMs,w.glanced,w.crossed,w.closing,w.following,w.held,
         proposal,final,w.edgeGuard,w.nearGuard,w.hilt,w.acrossAt!=0,
         w.pairedPose,w.activeGrip,w.driveAge,w.tipAge,w.approachAt!=0,w.hiltGapCm,w.afterDrive);
}

// Outcome logs are transition-only. A first query can be more than a metre
// off even when the close of that same swing barely misses the guard.
// Sample real damage rejections separately, once per callback, outside locks.
static void noteGuardMiss(u8 *actor,u64 key,const char *why,const adult_intercept::Witness& w={},u64 first=0,u64 at=0){
    noteGuardHistory(actor,key,first,at,0);
    const float angle=w.weaponKnown?acosf(w.absoluteCos)*57.2957795f:-1.f;
    logf("GUARD MISS: enemy %p attack %016llx | %s | %s gap %.1f hilt %.1f cm, cross %.1f deg, nearest blade ahead %.1f side %.1f high %.1f cm | glance %d continuous %d crossed %d age %llu ms held %d | source %s",
         (void*)actor,(unsigned long long)key,why,!w.valid?"no accepted pose":w.weaponKnown?"weapon":"body line",
         w.gapCm,w.hiltGapCm,angle,w.aheadCm,w.sideCm,w.heightCm,
         w.glanced,w.continuous,w.crossed,(unsigned long long)w.ageMs,w.held,
         !w.weaponKnown?"none":w.weaponRole==3?"mounted sword":w.weaponRole==4?"secondary sword":
         w.weaponRole==2?"pole":w.weaponRole==-1?"pending":"rig");
}
