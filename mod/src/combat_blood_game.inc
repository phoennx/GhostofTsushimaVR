// Included in fp. Called only by a confirmed cosmetic event on the simulation
// thread. A stock weapon emitter, a wipe and the world-space cut are independent.
static bool combatBloodOn(){
    if(!S || !g_base || g_playFlat || g_flatRender.load() || g_cfg.xr!=4 ||
       GetCurrentThreadId()!=t_tick.load())return false;
    const auto &layout=game_layout::updated?death_fx::november:death_fx::june;
    return death_fx::Memory{safeCopy,nullptr}.bloodOn(death_fx::Address(g_base)+layout.preference);
}
static u64 publishCombatBlood(death_fx::V3 point,death_fx::V3 direction,bool severed){
    const float units=g_nativeUnitsPerM;
    const float length=death_fx::len(direction);
    if(!combatBloodOn() || !death_fx::valid(point) || !(units>0.f && std::isfinite(units)) ||
       !(length>.0001f && std::isfinite(length)))return 0;
    // Skin positions and gravity belong to the authored world. The eye basis
    // already incorporates tracking scale, including the user's world scale.
    const auto p=death_fx::mul(point,1.f/units);
    const auto n=death_fx::mul(direction,1.f/length);
    if(!death_fx::valid(p) || !death_fx::valid(n))return 0;
    static u64 serial=0;
    if(!++serial)++serial;
    const world_spark_event::Event event{serial,GetTickCount64(),g_renderEpoch.load(),
        g_consumedLocalOrigin.load(std::memory_order_acquire),
        {p.x,p.y,p.z},{n.x,n.y,n.z},severed?1.f:.7f,units};
    gvPublishCombatBlood(S,event);
    return serial;
}
// A damaging cut with its flinch intentionally suppressed still needs a
// visible receipt. Use the measured hit, never the camera or a later swing.
static u64 publishWindupBlood(const float *blade,const float *base,const float *player){
    if(!blade || !base || !player)return 0;
    const death_fx::V3 point{blade[0],blade[1],blade[2]};
    const death_fx::V3 tip{blade[3],blade[4],blade[5]};
    if(!death_fx::valid(point) || !death_fx::valid(tip))return 0;
    const float dx=point.x-base[0],dy=point.y-base[1],dz=point.z-base[2];
    const float vx=player[0]-base[0],vy=player[1]-base[1],range=std::sqrt(vx*vx+vy*vy);
    const float speed=death_fx::len(tip);
    if(!(speed>1.f && std::isfinite(speed) && dx*dx+dy*dy<=150.f*150.f &&
         dz>=-50.f && dz<=260.f && range>1.f && range<500.f))return 0;
    const auto cut=death_fx::mul(tip,1.f/speed);
    const float x=vx/range,y=vy/range,along=cut.x*x+cut.y*y;
    // Emerge on the near side of the impact, carrying lateral sword travel.
    const death_fx::V3 outward{x+.65f*(cut.x-along*x),y+.65f*(cut.y-along*y),.34f+.45f*cut.z};
    return publishCombatBlood({point.x+x*4.f,point.y+y*4.f,point.z},outward,false);
}
// No native preference reads outside the short burst. This also revokes
// already launched droplets if the game disables blood during their flight.
static void maintainCombatBlood(){
    if(!S || !S->combatBloodSeq || !gvCombatBloodPending(S,GetTickCount64()) || combatBloodOn())return;
    gvWriteBegin(&S->combatBloodSeq);
    for(auto &event:S->combatBlood)event={};
    S->combatBloodUntilMs=LONG(GetTickCount64());
    gvWriteEnd(&S->combatBloodSeq);
}
