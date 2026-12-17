// Native attached entities retain their local transform when their parent
// joint changes. Exercise both game-thread calls and the resulting world mesh.
namespace attachment {
static u8* g_base=reinterpret_cast<u8*>(uintptr_t(0x140000000));
alignas(16) static u8 heroMemory[0x300],caseMemory[0x200],steelMemory[0x200],caseDef[0x350],steelDef[0x350];
static float worlds[656*16];
static u8* node=heroMemory,*katanaHero=node;
static u8* heroPtr(){return node;}
static std::atomic<int> t_tick{7},g_flatRender{0},g_cineCur{0},g_gameCamView{0},g_mythStandoff{0},rigKind{655};
static std::atomic<u64> rigEpoch{5};
static bool activeNow=true,g_playFlat=false,otherThread=false;
static bool activityBody(){return false;}
static unsigned GetCurrentThreadId(){return otherThread?6:7;}
namespace vrin {static bool manualThird(){return false;}}
static katana_gadget::Seen katanaSeen;
static u64 katanaSeenTick=0,katanaEpoch=5;
static bool readable(const void* p,size_t size){
    auto in=[&](const void* base,size_t cap){
        auto a=(uintptr_t)p,b=(uintptr_t)base;return a>=b&&a-b<=cap&&size<=cap-(a-b);
    };
    return in(heroMemory,sizeof heroMemory)||in(caseMemory,sizeof caseMemory)||in(steelMemory,sizeof steelMemory)||
           in(caseDef,sizeof caseDef)||in(steelDef,sizeof steelDef)||in(worlds,sizeof worlds);
}
template<class T> static void put(u8* at,size_t offset,T value){memcpy(at+offset,&value,sizeof value);}
static bool katanaRead(uintptr_t address,void* out,size_t n){
    if(address==(uintptr_t)g_base+katana_gadget::gadgetVtableRva+0x160&&n==sizeof(uintptr_t)){
        const uintptr_t native=(uintptr_t)g_base+GV_RVA(0x592f50);memcpy(out,&native,n);return true;
    }
    if(!readable((void*)address,n))return false;
    memcpy(out,(void*)address,n);return true;
}
namespace hlock {
@LOCAL@
}
static int caseUpdates=0,steelUpdates=0,nativeConvention=0;
static bool animateDuringUpdate=false;
static void applyLocal(u8* entity,const float* pos,const float* quat){
    fing::Aff parent,local{};
    if(!hlock::parentOf(entity,parent))return;
    hlock::quatToR(quat,nativeConvention,local.R);memcpy(local.t,pos,12);
    const auto scale=(const float*)(entity+0x100);
    for(int i=0;i<9;++i)local.R[i]*=scale[i%3];
    fing::toPose(fing::mul(parent,local),reinterpret_cast<float*>(entity+0x150));
    if(animateDuringUpdate){
        animateDuringUpdate=false;parent.t[0]+=13;
        fing::toPose(parent,worlds+16*(1+katana_gadget::field<int>(entity,0xf0)));
    }
    (entity==caseMemory?caseUpdates:steelUpdates)++;
}
static auto bladeSetLocal=&applyLocal;
@REFRESH@
static void test(){
    put(node,0x278,worlds);
    auto setup=[&](u8* e,u8* def,int slot,int joint,float x){
        put(e,0,(uintptr_t)g_base+katana_gadget::gadgetVtableRva);
        put(e,0x28,def);put(def,0x330,slot);put(e,0x38,node);put(e,0xf0,joint);e[0xf4]=1;e[0xe2]=4;
        float* scale=(float*)(e+0x100);scale[0]=scale[1]=scale[2]=1;
        float* local=(float*)(e+0x110);memset(local,0,8*sizeof(float));local[3]=1;local[4]=x;local[5]=2;local[6]=-3;
        fing::toPose(translated(0),(float*)(e+0x150));
    };
    setup(caseMemory,caseDef,41,592,3);setup(steelMemory,steelDef,7,637,7);
    katanaSeen.casing=(uintptr_t)caseMemory;katanaSeen.caseDefinition=(uintptr_t)caseDef;
    katanaSeen.entity=(uintptr_t)steelMemory;katanaSeen.joint=592;katanaSeen.why=katana_gadget::Found;
    katanaSeenTick=g_simTicks.load();sp={};sp.owner=rigOwner(node,655);
    const fing::Aff socket{{0,-1,0,1,0,0,0,0,1},{8250,-390000,300}};
    auto place=[&](int joint,const fing::Aff& frame){fing::toPose(frame,worlds+16*(1+joint));};
    place(592,socket);place(637,fing::mul(socket,translated(32)));
    refreshCarriedForView();
    require(caseUpdates==1&&steelUpdates==1,"case and manual blade native entities update after same-tick remount");
    require(near(fing::fromPose((float*)(caseMemory+0x150)),fing::mul(socket,translated(3,2,-3))),"native case mesh matches actual socket times original local");
    require(near(fing::fromPose((float*)(steelMemory+0x150)),fing::mul(socket,translated(39,2,-3))),"native exposed mesh arrives at the final rendered guard");
    refreshCarriedForView();require(caseUpdates==1&&steelUpdates==1,"same view does not rewrite matching native entities");
    place(592,translated(99));place(637,translated(135));sp.state=sword::S_SHEATHING;
    otherThread=true;refreshCarriedForView();otherThread=false;
    g_simTicks++;refreshCarriedForView();katanaSeenTick=g_simTicks.load();
    require(caseUpdates==1&&steelUpdates==1,"wrong thread and old discovery cannot update native entities");
    refreshCarriedForView();require(caseUpdates==2&&steelUpdates==2,"insertion carries both stale render entities");
    place(637,translated(200));sp.state=sword::S_DRAWN;refreshCarriedForView();
    sp.state=sword::S_DRAWING;sp.looseBlade=true;refreshCarriedForView();
    require(steelUpdates==2,"loose or freely drawn sword never follows case at scene submission");
    sp.looseBlade=false;sp.state=sword::S_SHEATHED;refreshCarriedForView();
    require(steelUpdates==3,"fully seated sword still attached at hand socket refreshes");
    place(637,translated(201));put(steelDef,0x330,8);refreshCarriedForView();
    put(steelDef,0x330,7);put(steelMemory,0x38,caseMemory);refreshCarriedForView();
    put(steelMemory,0x38,node);steelMemory[0xf4]=0;refreshCarriedForView();
    require(steelUpdates==3,"wrong slot, other parent and detached model cannot be written");
    setup(caseMemory,caseDef,41,592,0);
    auto* fields=(float*)(caseMemory+0x100);
    float* q=fields+4;float* offset=fields+8;
    offset[0]=offset[1]=offset[2]=0;
    sp.state=sword::S_DRAWN;
    int checked=0;
    for(nativeConvention=0;nativeConvention<4;++nativeConvention)
        for(int shape=0;shape<3;++shape){
            ++katanaEpoch;rigEpoch=katanaEpoch;
            sp.owner=rigOwner(node,655);
            fields[0]=shape==2?.7f:1.f;fields[2]=shape==2?1.3f:1.f;
            q[0]=q[1]=q[2]=0;q[3]=1;
            if(shape==1){q[0]=q[1]=q[2]=q[3]=.5f;}
            if(shape==2){q[0]=.6f;q[1]=0;q[2]=.48f;q[3]=.64f;}
            auto nativeLocal=translated(0);hlock::quatToR(q,nativeConvention,nativeLocal.R);
            for(int i=0;i<9;++i)nativeLocal.R[i]*=fields[i%3];
            for(int degrees=150;degrees<=210;++degrees){
                const auto at=translated(8100,-390000,300);
                place(592,at);applyLocal(caseMemory,offset,q);refreshCarriedForView();
                auto turned=at;const float a=degrees*.01745329252f;
                turned.R[0]=turned.R[4]=std::cos(a);
                turned.R[1]=-std::sin(a);turned.R[3]=std::sin(a);
                place(592,turned);refreshCarriedForView();
                require(near(fing::fromPose((float*)(caseMemory+0x150)),fing::mul(turned,nativeLocal)),
                        "native mesh follows half-turn with a zero local offset");
                const int count=caseUpdates;
                refreshCarriedForView();require(caseUpdates==count,"matching scaled native world is reused");
                ++checked;
            }
        }
    const int before=caseUpdates;
    caseMemory[0xe2]=0;place(592,translated(70));refreshCarriedForView();
    require(caseUpdates==before,"native update-disabled case cannot seed an observed local");
    caseMemory[0xe2]=4;nativeConvention=0;
    int redundant=0,originals=0;
    for(int i=0;i<12000;++i){
        const float a=i*.021f,b=i*.033f,ca=std::cos(a),sa=std::sin(a),cb=std::cos(b),sb=std::sin(b);
        fing::Aff at{{ca*cb,-sa,ca*sb,sa*cb,ca,sa*sb,-sb,0,cb},
                     {8100+25*std::sin(b),-390000+30*std::cos(a),350+std::cos(b)}};
        for(int k=0;k<9;++k){const float sc[]={.75f,1.25f,.95f};at.R[k]*=sc[k%3];}
        if(i%500==0){
            fields[0]=.8f+.02f*float(i%7);fields[1]=1.2f;fields[2]=1;
            q[0]=std::sin(a/2);q[1]=q[2]=0;q[3]=std::cos(a/2);
            offset[0]=std::sin(b)*7;offset[1]=-4;offset[2]=std::cos(a)*3;
        }
        place(592,at);applyLocal(caseMemory,offset,q);
        const int original=caseUpdates;
        refreshCarriedForView();
        if(i%500==0){originals+=caseUpdates-original;}
        else redundant+=caseUpdates-original;
    }
    require(redundant==0&&originals==24,"matching native animation is reused, each changed model local is learned once");
    ++katanaEpoch;rigEpoch=katanaEpoch;sp.owner=rigOwner(node,655);
    const auto beforeRace=translated(34,20,-15);place(592,beforeRace);
    animateDuringUpdate=true;const int beforeRaceCount=caseUpdates;
    refreshCarriedForView();refreshCarriedForView();refreshCarriedForView();
    auto afterRace=beforeRace;afterRace.t[0]+=13;
    auto model=translated(offset[0],offset[1],offset[2]);hlock::quatToR(q,nativeConvention,model.R);
    for(int i=0;i<9;++i)model.R[i]*=fields[i%3];
    require(caseUpdates==beforeRaceCount+2&&near(fing::fromPose((float*)(caseMemory+0x150)),fing::mul(afterRace,model)),
            "if the pose job moves a socket during refresh, only the next consistent placement calibrates it");
    // Belt-mounted manual insertion uses the latest rendered 592 + 637.
    // No generic refresh for ordinary draw, pickup, combat or unheld return.
    nativeConvention=0;
    setup(caseMemory,caseDef,41,592,3);setup(steelMemory,steelDef,7,637,7);
    const int cases=caseUpdates,blades=steelUpdates;
    sp.carrySheath=false;sp.onHilt=1;sp.looseBlade=false;
    place(592,translated(3,10));place(637,translated(8,27));
    for(auto st:{sword::S_DRAWING,sword::S_DRAWN,sword::S_SHEATHED}){
        sp.state=st;refreshCarriedForView();
    }
    sp.state=sword::S_SHEATHING;
    sp.onHilt=0;refreshCarriedForView();sp.onHilt=1;
    sp.looseBlade=true;refreshCarriedForView();sp.looseBlade=false;
    sp.holdW[1]=.5f;refreshCarriedForView();sp.holdW[1]=1.f;
    g_cineCur=1;refreshCarriedForView();g_cineCur=0;
    sp.gameBlade=616;refreshCarriedForView();sp.gameBlade=637;
    require(caseUpdates==cases&&steelUpdates==blades,"inactive belt guards leave native entities alone");
    refreshCarriedForView();refreshCarriedForView();
    require(caseUpdates==cases+1&&steelUpdates==blades+1,"stale belt entities update once");
    require(near(fing::fromPose((float*)(steelMemory+0x150)),translated(15,29,-3)),"native blade follows the returning wrist");
    place(637,fing::Aff{});refreshCarriedForView();
    require(steelUpdates==blades+1,"invalid rendered joint never refreshes steel");
    // A stationary guard can rotate the socket without moving its origin.
    // Check the attached model itself, including the return to neutral.
    sp.carrySheath=false;sp.state=sword::S_DRAWN;sp.looseBlade=false;
    nativeConvention=0;
    const int stillCase=caseUpdates;
    for(int joint:{katana_gadget::handJoint,katana_gadget::hipJoint}){
        ++katanaEpoch;rigEpoch=katanaEpoch;sp.owner=rigOwner(node,655);
        setup(steelMemory,steelDef,7,joint,7);
        katanaSeen.joint=joint;katanaSeen.flags=4;
        katanaSeenTick=++g_simTicks;
        const auto rest=translated(31,-35,145),local=translated(7,2,-3);
        place(joint,rest);
        auto *bladeLocal=(float*)(steelMemory+0x110);
        applyLocal(steelMemory,bladeLocal+4,bladeLocal);
        const int neutralWrites=steelUpdates;
        auto kick=rest;
        const float angle=.16f;
        kick.R[0]=kick.R[8]=std::cos(angle);
        kick.R[2]=std::sin(angle);kick.R[6]=-kick.R[2];
        place(joint,kick);
        auto refresh=[&](){refreshRecoilForView(joint);};
        auto mesh=[&](){return fing::fromPose((float*)(steelMemory+0x150));};
        otherThread=true;refresh();otherThread=false;
        ++g_simTicks;refresh();katanaSeenTick=g_simTicks.load();
        put(steelDef,0x330,8);refresh();put(steelDef,0x330,7);
        sp.looseBlade=true;refresh();sp.looseBlade=false;
        sp.state=sword::S_SHEATHED;refresh();sp.state=sword::S_DRAWN;
        steelMemory[0xe2]=0;refresh();steelMemory[0xe2]=4;
        steelMemory[0xf4]=0;refresh();steelMemory[0xf4]=1;
        put(steelMemory,0x38,caseMemory);refresh();put(steelMemory,0x38,node);
        refreshRecoilForView(joint==637?592:637);
        require(steelUpdates==neutralWrites && near(mesh(),fing::mul(rest,local)),
                "recoil refuses stale, unowned, mismatched, inactive or non-drawn attachments");
        refresh();
        require(steelUpdates==neutralWrites+1 && near(mesh(),fing::mul(kick,local)),
                "stationary guard rotates the actual drawn mesh after socket publication");
        refresh();
        require(steelUpdates==neutralWrites+1,"same recoil pose in the other eye needs no second setter");
        katanaSeenTick=++g_simTicks;
        place(joint,rest);refresh();
        require(steelUpdates==neutralWrites+2 && near(mesh(),fing::mul(rest,local)),
                "last recoil frame restores the actual drawn mesh to neutral");
    }
    require(caseUpdates==stillCase,"drawn recoil refresh never moves the scabbard");
    std::printf("12000 already-animated native placements: %d refreshed locals, %d redundant writes\n",originals,redundant);
    std::printf("%d zero-offset native half-turns across four layouts, three shapes and duplicate snapshots\n",checked);
    std::printf("native entity refresh: case %d, blade %d, stale/duplicate/free guards checked\n",caseUpdates,steelUpdates);
}
}
