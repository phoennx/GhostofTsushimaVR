#include <cwchar>
#include <cstdio>
#include "gotvr_shared.h"
static_assert(GV_VERSION==56,"review origin layout when changing shared protocol");
static_assert(offsetof(GvShared,slotLocalOrigin)==6592,"v46 fields must not move");
static_assert(offsetof(GvShared,wuiLocalOrigin)==6616,"world UI origin tail");
static_assert(offsetof(GvShared,uiPanelLocalOrigin)==6628,"panel origin tail");
static_assert(offsetof(GvShared,armLocalOrigin)==6632,"wrist origin tail");
static_assert(offsetof(GvShared,padPollMs)==6704 && offsetof(GvShared,worldSparkSeq)==6712,"shared origin layout size/alignment");
static_assert(offsetof(GvShared,worldSpark)==6720 && offsetof(GvShared,promptSeq)==6776,"v51 effect payload");
static_assert(offsetof(GvShared,controllerPrompts)==6780 && offsetof(GvShared,wipeDropletSeq)==8608,"v52 controller prompt tail");
static_assert(offsetof(GvShared,surface)==8672 && sizeof(GvSurface)==208 && offsetof(GvShared,grappleSeq)==9920,"v54 AFW surface tail, v55 grapple reticle appended");
static_assert(offsetof(GvShared,skipHold)==9984,"v56 skip ring appended");
int main(){std::puts("LOCAL origin shared layout: PASS, v51-v53 offsets preserved, v54 AFW surface, v55 grapple reticle and v56 skip ring appended");}
