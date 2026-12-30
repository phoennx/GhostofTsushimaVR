// Included inside cbt. The tracker belongs to the game thread; native
// outcome callbacks receive only its immutable result for this XR sample.
static SRWLOCK adultMotionLock=SRWLOCK_INIT;
static adult_parry::Motion adultMotion{};
static void publishAdultParryMotion(const blade_contact::Stamp &stamp,atk::V3 hand,atk::V3 tip,u64 guardChain,
                                    const float *grip=nullptr){
    static adult_parry::Trace trace;
    u64 linked=0;
    {
        // The blade was published for this same sample just before.
        const std::lock_guard<std::mutex> lock(adultGuard.lock);
        if(guardChain && adultGuard.hand.chain==guardChain)linked=adultGuard.hand.linked;
    }
    const auto result=trace.record(stamp,hand,tip,qpcMs(),GetTickCount64(),
        gtr::icpt::on?gtr::icpt::moveSpeed:gtr::icpt::stillSpeed,gtr::icpt::stillSpeed,
        gtr::oz::minSpeed,gtr::oz::minNetCm,guardChain,grip,linked);
    AcquireSRWLockExclusive(&adultMotionLock);
    adultMotion=result;
    ReleaseSRWLockExclusive(&adultMotionLock);
}
static adult_parry::Motion readAdultParryMotion(){
    AcquireSRWLockShared(&adultMotionLock);
    const auto value=adultMotion;
    ReleaseSRWLockShared(&adultMotionLock);
    return value;
}
