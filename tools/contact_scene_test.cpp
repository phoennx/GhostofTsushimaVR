#include "../mod/src/contact_scene.h"
#include "../mod/src/contact_palm_egress.h"
#include "../mod/src/contact_arm_egress.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <limits>
using namespace contact_scene;
static void check(bool yes,const char *why){if(!yes){std::fprintf(stderr,"FAIL: %s\n",why);std::exit(1);}}
static contact_shape_snapshot::Snapshot cube(){
    contact_shape_snapshot::Snapshot s;s.collider=123;s.root=0;s.minimum={-100,-100,-100};s.maximum={100,100,100};
    s.nodes={{0,1,-1},{1,2,-1},{2,3,-1},{3,4,-1},{4,5,-1},{5,-1,-1}};
    s.planes={{{1,0,0},100},{{-1,0,0},100},{{0,1,0},100},{{0,-1,0},100},{{0,0,1},100},{{0,0,-1},100}};
    for(unsigned i=0;i<4;++i)s.world[i*5]=1;return s;
}
static float approach(Scene &scene,V from,V to,float speed,float radius,Part part){
    contact_constraints::State state;contact_feedback::BatchGate gate;
    Point point{from,radius,part};Frame frame{scene.epoch,1000000000,true,true,true,&point,1};
    QueryContext context{&scene,scene.epoch,frame.sample,true,true};
    auto r=state.step(frame,query,&context);gate.step(1000,frame.epoch,true,r.valid,r.contacts,r.count);
    frame.sample+=20000000;context.time=scene.time=frame.sample;
    r=state.step(frame,query,&context);gate.step(1020,frame.epoch,true,r.valid,r.contacts,r.count);
    check(r.valid,"second free sample primes full scene");
    V direction;check(normal(sub(to,from),direction),"nonzero test sweep");
    const float distance=length(sub(to,from));const unsigned steps=unsigned(std::ceil(distance/(speed*.02f)));
    for(unsigned i=1;i<=steps;++i){
        frame.sample+=20000000;context.time=scene.time=frame.sample;
        point.position=add(from,mul(direction,std::min(distance,i*speed*.02f)));
        r=state.step(frame,query,&context);check(r.valid,"full scene produces valid constrained sample");
        const auto p=gate.step(frame.sample/1000000,frame.epoch,true,r.valid,r.contacts,r.count);
        if(r.constrained){
            check(r.count>0,"actual contacts accompany constrained target");
            // Continue pushing, which must not restart the impact envelope.
            for(unsigned j=0;j<5;++j){frame.sample+=20000000;context.time=scene.time=frame.sample;
                point.position=add(point.position,mul(direction,.001f));r=state.step(frame,query,&context);
                check(r.valid&&!gate.step(frame.sample/1000000,frame.epoch,true,r.valid,r.contacts,r.count).milliseconds,"resting/pressing contact remains quiet");}
            return p.amplitude;
        }
    }
    return 0;
}
static void checkKnownSurfaceAheadOfGap(){
    Scene s;s.epoch=3;s.time=17;s.complete=true;s.minimum={-4,-4,-4};s.maximum={4,4,4};
    auto wall=std::make_shared<Surface>();
    check(solid(cube(),{},100,*wall),"prepare solid for covered-path test");
    s.surfaces.push_back(wall);
    s.unavailable.push_back({{-.2f,-2,-2},{.2f,2,2}});
    for(Part part:{Part::Hand,Part::Weapon}){
        SweptBounds certified;
        QueryContext context{&s,s.epoch,s.time,true,true};context.tested=&certified;
        Sweep approach{{2,0,0},{-.1f,0,0},.04f,part};
        Hit hit{};
        check(query(&context,&approach,1,&hit)&&hit.touching&&hit.surface==wall->id,
              "a known surface stops the sweep before an incomplete neighbour");
        check(hit.fraction>.44f&&hit.fraction<.48f&&certified.coveredBy(s),
              "only the reachable sweep prefix needs worker coverage");
        // The target can move farther than the prior worker acquisition.
        // A covered near-side stop remains authoritative. A miss stays unknown.
        auto fast=context;fast.observedSurfacesOnly=true;
        SweptBounds extent;fast.tested=&extent;
        Sweep beyond{{2,0,0},{-5,0,0},.04f,part};
        check(query(&fast,&beyond,1,&hit)&&hit.touching&&extent.coveredBy(s),
              "a fast target beyond capture stops on the measured near side");
        check(!query(&context,&beyond,1,&hit),"strict queries require complete target coverage");
        beyond.from.y=beyond.to.y=2.f;
        check(!query(&fast,&beyond,1,&hit),"an uncovered miss cannot authorize free travel");
        std::swap(beyond.from,beyond.to);
        check(!query(&fast,&beyond,1,&hit),"an uncovered origin cannot seed the next sweep");
        Sweep around{{2,1.6f,0},{-.1f,1.6f,0},.04f,part};
        check(!query(&context,&around,1,&hit),"an unoccluded gap is still unknown");
        auto before=s;before.unavailable[0]={{1.3f,-2,-2},{1.4f,2,2}};
        context.scene=&before;
        check(!query(&context,&approach,1,&hit),"a gap in front of the wall cannot certify a collision");
    }
}
static bool rotatingEdgeOnWall(bool faceted,unsigned tickMs,bool flip){
    Scene scene;scene.complete=true;scene.epoch=1;scene.time=1000000000;
    scene.minimum={-4,-4,-4};scene.maximum={4,4,4};
    auto wall=std::make_shared<Surface>();wall->id=42;
    const Triangle triangles[]={{{0,-2,-2},{0,2,-2},{0,2,2}},{{0,-2,-2},{0,2,2},{0,-2,2}},
                                {{-2,1,-2},{-2,2,-2},{-1,2,2}}};
    check(wall->mesh.build(triangles,faceted?3:2),"prepare blade roll wall");
    scene.surfaces.push_back(wall);
    Point blade{{.012f,.2f,.12f},.043f,Part::Weapon};
    blade.along={0,0,.025f};blade.skin=.003f;
    State state;contact_feedback::BatchGate motor;
    Frame frame{1,scene.time,false,true,true,&blade,1};
    QueryContext context{&scene,1,scene.time,false,true};
    const auto roll=[&](float angle){
        blade.across={.014f*std::sin(flip?angle:-angle),.014f*std::cos(angle),0};
        scene.time+=tickMs*1000000;frame.sample=context.time=scene.time;
        const auto result=state.step(frame,query,&context);
        check(result.valid,"rotating blade retains a valid world solution");
        const auto pulse=motor.step(scene.time/1000000,1,true,true,result.contacts,result.count);
        const float approach=result.count?contact_feedback::approachSpeed(result.contacts[0]):0;
        return std::array<float,4>{approach,pulse.amplitude,motor.scrape,result.translation.x};
    };
    const auto clear=roll(0),entry=roll(1.04719755f),drag=roll(1.3962634f),hold=roll(1.3962634f);
    const float expectedSpeed=.014f*std::sin(1.04719755f)*1000/tickMs;
    const float expectedAmplitude=contact_feedback::impact(expectedSpeed).amplitude;
    std::printf("Blade roll %s %u ms%s: impact speed %.3f m/s, amplitude %.3f, slide %.3f, at rest %.3f, wrist correction %.3f mm\n",
        faceted?"mesh":"plane",tickMs,flip?" reversed":"",entry[0],entry[1],drag[2],hold[2],entry[3]*1000);
    return clear[3]==0 && entry[3]>0 && std::fabs(entry[0]-expectedSpeed)<.003f && std::fabs(entry[1]-expectedAmplitude)<.003f &&
           drag[1]==0 && drag[2]>0 && hold[1]==0 && hold[2]==0;
}
static bool rollingBladeAgainstFreePalm(){
    Scene scene;scene.complete=true;scene.epoch=1;scene.time=1020000000;
    scene.minimum={-4,-4,-4};scene.maximum={4,4,4};
    HandObstacle blade;blade.id=71;blade.radius=.003f;blade.continuous=true;
    blade.previousTime=1000000000;blade.a=blade.previousA={0,0,-.03f};blade.b=blade.previousB={0,0,.03f};
    blade.previousWidth={0,.014f,0};blade.halfWidth={.014f,0,0};
    QueryContext context{&scene,1,scene.time,true,false,&blade,1};
    Sweep palm{{.020f,0,0},{.020f,0,0},.010f,Part::Hand,blade.previousTime,scene.time};
    Hit hit;
    check(query(&context,&palm,1,&hit)&&hit.touching&&hit.motionKnown,"rolling blade reaches the free palm");
    // Current blade width points along X. The same material point previously lay
    // at (-y,x,z). The stationary palm must feel the relative incoming edge.
    const V expected{(hit.point.x+hit.point.y)*50,(hit.point.y-hit.point.x)*50,0};
    const float approach=contact_feedback::approachSpeed({},hit.surfaceVelocity,hit.normal);
    std::printf("Free palm: rolling blade surface speed %.3f m/s, expected %.3f, approach %.3f\n",
                length(hit.surfaceVelocity),length(expected),approach);
    const bool matched=length(sub(hit.surfaceVelocity,expected))<.0002f && approach>.1f;
    blade.previousWidth=blade.halfWidth;
    check(query(&context,&palm,1,&hit)&&hit.touching&&length(hit.surfaceVelocity)<.00001f,"stationary blade stays quiet");
    blade.previousA.x-=.015f;blade.previousB.x-=.015f;palm.from.x-=.015f;
    check(query(&context,&palm,1,&hit)&&hit.touching&&hit.motionKnown&&length(sub(hit.surfaceVelocity,{.75f,0,0}))<.00001f &&
          contact_feedback::approachSpeed({.75f,0,0},hit.surfaceVelocity,hit.normal)<.00001f,"palm travelling with the blade stays quiet");
    blade.continuous=false;
    check(query(&context,&palm,1,&hit)&&hit.touching&&!hit.motionKnown,"a new blade contact has no invented surface velocity");
    return matched;
}
static void checkNativeTreeWithoutTriangleMesh(){
    auto native=cube();
    native.minimum={-300,-300,-300};native.maximum={300,300,300};
    // The query bounds lie inside the native broad-phase box but outside its solid.
    // The complete native tree must still supply verifiable real faces.
    const V emptyCorner[2]={{180,180,180},{200,200,200}};
    Surface surface;check(solid(native,{},100,surface,emptyCorner)&&surface.traceSolid,
                          "retain native boundaries when local tessellation yields no mesh");
    Touch hit{};
    Sweep face{{-1.4f,0,0},{-.7f,0,0},.05f,Part::Hand};
    check(surface.sweep(face,hit)==Status::Hit&&std::fabs(hit.point.x+1)<.001f&&hit.normal.x<-.99f,
          "unmeshed native wall stops a palm on its measured exterior");
    Sweep floor{{0,0,1.35f},{0,0,.93f},.01f,Part::Weapon};
    check(surface.sweep(floor,hit)==Status::Hit&&std::fabs(hit.point.z-1)<.001f&&hit.normal.z>.99f,
          "blade catches the native upper face");
    Sweep corner{{1.04f,1.04f,1.4f},{1.04f,1.04f,.9f},.05f,Part::Hand};
    check(surface.sweep(corner,hit)==Status::Miss,"expanded box corner alone cannot trigger contact");
    // A fast pass grazes a real vertex and then runs along its adjoining edge.
    // Both endpoints, the center ray and all six cardinal offset rays are clear.
    for(unsigned axis=0;axis<3;++axis)for(float sign:{-1.f,1.f}){
        V from{1.05f,1.05f,1.05f},to=from;from[axis]=-2*sign;to[axis]=2*sign;
        Sweep graze{from,to,.1f,Part::Weapon};
        const float first=(1-std::sqrt(.1f*.1f-2*.05f*.05f))/4;
        V expected{1,1,1};expected[axis]=-sign;
        check(surface.sweep(graze,hit)==Status::Hit&&std::fabs(hit.fraction-first)<.0001f&&
              length(sub(hit.point,expected))<.0001f&&std::fabs(hit.normal[axis]+sign*.707107f)<.001f,
              "native unmeshed diagonal graze stops at the actual vertex in both directions");
        for(unsigned i=0;i<3;++i)if(i!=axis)graze.from[i]=graze.to[i]=1.075f;
        check(surface.sweep(graze,hit)==Status::Miss,"outside the rounded vertex stays clear in both directions");
    }
    Sweep slide{{0,1.05f,1.05f},{.5f,1.05f,1.05f},.1f,Part::Hand};
    check(surface.sweep(slide,hit)==Status::Hit&&hit.fraction==0&&length(sub(hit.point,{0,1,1}))<.0001f&&
          hit.normal.y>.70f&&hit.normal.z>.70f,"palm already touching an edge has a stable diagonal contact normal");
    for(unsigned hz:{72u,90u,120u})for(float speed:{.7f,9.f}){
        const float reach=std::sqrt(.05f*.05f-.025f*.025f-.030f*.030f);
        const float first=-1-reach,last=1+reach;
        for(unsigned tick=0;;++tick){
            const float x=-1.4f+speed*tick/hz,next=-1.4f+speed*(tick+1)/hz;
            if(x>1.45f)break;
            Sweep step{{x,1.025f,1.030f},{next,1.025f,1.030f},.05f,Part::Hand};
            const auto status=surface.sweep(step,hit);
            if(next<first||x>last){
                check(status==Status::Miss,"no native contact outside the rounded ends at any update rate");
                continue;
            }
            const float centerX=std::max(x,first),nearestX=std::clamp(centerX,-1.f,1.f);
            V radial;normal({centerX-nearestX,.025f,.030f},radial);
            check(status==Status::Hit&&std::fabs(x+(next-x)*hit.fraction-centerX)<.0001f&&
                  length(sub(hit.point,{nearestX,1,1}))<.0001f&&dot(hit.normal,radial)>.9999f,
                  "slow drag and fast sweep follow the rounded corner continuously at 72, 90 and 120 Hz");
        }
    }
    Sweep interior{{.98f,0,0},{.97f,0,0},.025f,Part::Hand};
    check(surface.sweep(interior,hit)==Status::Hit&&hit.normal.x>.99f,"recover through the true exterior");
}
static void testHeldBladeOnTerrain(){
    Surface ground;ground.id=7;
    const Triangle floorA{{-1,-1,0},{1,-1,0},{1,1,0}},floorB{{-1,-1,0},{1,1,0},{-1,1,0}};
    const Triangle remote{{2,0,0},{3,0,0},{2,1,.2f}};
    const Triangle first[]={floorA,floorB,remote};
    check(ground.mesh.build(first,3),"terrain with a distant slope");
    Point blade{{-.05f,0,.0028f},.021f,Part::Weapon,{.016f,0,0},{0,.008f,0},.002f};
    Sweep path{blade.position,{.05f,0,.0028f},blade.radius,Part::Weapon,1,2,&blade,&blade};
    Touch hit{};V delta{};float adjust=0;
    check(panelSweep(ground,path,hit,adjust,delta)==Status::Miss,"unconstrained physical blade clears under-one-millimetre gap above the flat face");
    check(panelSweep(ground,path,hit,adjust,delta,true)==Status::Miss,"actual rounded blade can continue over flat ground");
    auto crossing=path;crossing.to.z=-.01f;
    check(panelSweep(ground,crossing,hit,adjust,delta,true)==Status::Hit,"blade crossing the actual floor remains blocked");
    const Triangle ridge{{0,-.1f,0},{0,.1f,0},{0,0,.02f}};
    const Triangle folded[]={floorA,floorB,ridge,remote};check(ground.mesh.build(folded,4),"raised terrain edge");
    check(panelSweep(ground,path,hit,adjust,delta,true)==Status::Hit,"a real ridge between the two endpoints blocks the swept blade");
    Point rotated=blade;rotated.along={.012f,0,-.012f};
    auto turn=path;turn.patch=&rotated;
    check(panelSweep(ground,turn,hit,adjust,delta,true)==Status::Hit,"rotating an edge below the ground remains a hit");
}
static void checkNativePanelOpening(){
    auto shell=cube();
    shell.nodes[5].negative=6;
    for(auto plane:{contact_bsp::Plane{{0,1,0},90},contact_bsp::Plane{{0,-1,0},-96},
                    contact_bsp::Plane{{0,0,1},90},contact_bsp::Plane{{0,0,-1},-96}}){
        auto j=short(shell.planes.size());shell.planes.push_back(plane);
        shell.nodes.push_back({uint16_t(j),-1,short(j==9?-1:j+1)});
    }
    Surface wall;check(solid(shell,{},100,wall)&&wall.solidTree&&!wall.traceSolid,"native solid with narrow opening builds");
    Point p{};p.along={0,.011f,0};p.across={0,0,.009f};p.skin=.003f;
    const auto crossing=[&](V from,V to,Touch &hit){
        const Sweep s{from,to,.023f,Part::Weapon,0,1,&p,&p};float adjust=0;V motion;
        return panelSweep(wall,s,hit,adjust,motion);
    };
    Touch gap,lip,inside,again;
    check(crossing({1.06f,.93f,.93f},{.8f,.93f,.93f},gap)==Status::Miss,"full blade section passes through an open bore");
    check(crossing({1.06f,.895f,.93f},{.8f,.895f,.93f},lip)==Status::Hit&&lip.normal.x>.999f&&lip.fraction<.25f,
          "overhanging blade corner still catches the rim");
    check(crossing({.99f,.87f,.93f},{.99f,.87f,.93f},inside)==Status::Hit&&inside.fraction==0,
          "inside start is never discarded as an empty panel");
    check(crossing({1.06f,.895f,.93f},{.8f,.895f,.93f},again)==Status::Hit&&
          length(sub(again.point,lip.point))==0&&again.fraction==lip.fraction,
          "coplanar tied contacts preserve the same witness");
}

// One wall can consist of several adjacent scenery colliders. Drag a material
// point along their shared plane under constant pressure.
static void checkDragAcrossSurfaceSeams(){
    bool continuous=true;
    for(Part part:{Part::Hand,Part::Weapon}){
        Scene scene;scene.epoch=1;scene.complete=true;scene.minimum={-2,-2,-2};scene.maximum={2,2,2};
        for(unsigned i=0;i<20;++i){
            const float a=i*.045f,b=(i+1)*.045f;
            const Triangle triangles[]={{{0,a,-.25f},{0,b,-.25f},{0,b,.25f}},
                                        {{0,a,-.25f},{0,b,.25f},{0,a,.25f}}};
            auto strip=std::make_shared<Surface>();strip->id=100+i;
            check(strip->mesh.build(triangles,2),"static wall strip");scene.surfaces.push_back(strip);
            scene.motion.push_back(contact_motion::Sample::stationary());
        }
        State state;contact_feedback::BatchGate gate;
        Point point{{-.045f,.018f,0},.006f,part};
        if(part==Part::Weapon){point.across={0,0,.014f};point.along={0,.009f,0};point.skin=.003f;point.radius=.0265f;}
        Frame frame{1,0,true,true,true,&point,1};
        QueryContext context{&scene,1,0,true,true};
        unsigned lost=0,seams=0,unexpectedHits=0;uint64_t previous=0;
        for(unsigned i=0;i<110;++i){
            if(i==2)point.position.x=.008f;
            if(i>=3&&i<101)point.position.y+=.0075f; // 0.75 m/s
            if(i==106)point.position.x=-.06f;
            frame.sample=scene.time=context.time=1000000000ull+i*10000000ull;
            const auto found=state.step(frame,query,&context);
            check(found.valid,"remains on wall during strip crossing");
            const auto pulse=gate.stepAt(frame.sample,1,true,true,found.contacts,found.count);
            const auto output=contact_feedback::motorScrape(gate.scrape);
            if(i>2&&pulse.milliseconds)++unexpectedHits;
            if(i>=8&&i<101){
                check(found.count==1&&found.contacts[0].shownSlide>.65f,"real tangential displacement at the wall");
                if(previous&&previous!=found.contacts[0].surface)++seams;
                previous=found.contacts[0].surface;
                if(output==0)++lost;
            }
            if(i>=101)check(output==0,"stationary pressure and withdrawal are silent");
        }
        std::printf("%s sustained wall drag: %u collider seams, %u silent moving samples, %u extra taps\n",
                    part==Part::Hand?"hand":"blade",seams,lost,unexpectedHits);
        continuous=continuous&&seams>=12&&!lost&&!unexpectedHits;
    }
    check(continuous,"continuous measured drag survives adjacent scenery collider boundaries");
}

static Scene seamWall(unsigned strips){
    Scene scene;scene.complete=true;scene.epoch=1;scene.minimum={-3,-6,-2};scene.maximum={3,6,2};
    for(unsigned i=0;i<strips;++i){
        const float a=-4.f+i*(8.f/strips),b=-4.f+(i+1)*(8.f/strips);
        const Triangle faces[]={{{0,a,-.6f},{0,b,-.6f},{0,b,.6f}},{{0,a,-.6f},{0,b,.6f},{0,a,.6f}}};
        auto strip=std::make_shared<Surface>();strip->id=1+i;
        check(strip->mesh.build(faces,2),"make authored strip");
        scene.surfaces.push_back(strip);scene.motion.push_back(contact_motion::Sample::stationary());
    }
    return scene;
}
static void checkAngledPanelAtSeams(){
    auto single=seamWall(1),tiled=seamWall(80);
    unsigned samples=0;float worst=0;
    for(bool turning:{false,true})for(float tilt:{0.f,.38f,.8f})
    for(float speed:{.05f,.5f,2.f,5.f})for(float pressure:{.008f,.095f,.235f,.4f}){
        State smooth,pieces;Point p{{-.12f,-.83f,0},.0485f,Part::Weapon};
        p.skin=.003f;p.across={0,0,.014f};
        Frame frame{1,0,true,true,true,&p,1};
        QueryContext a{&single,1,0,true,true},b{&tiled,1,0,true,true};
        for(int i=0;i<130;++i){
            const float angle=tilt+(turning?.15f*std::sin(.1f*i):0.f);
            p.along={.031f*std::sin(angle),.031f*std::cos(angle),0};
            if(i>1&&i<31)p.position.x=-.12f+(.12f+pressure)*(i-1)/29.f;
            if(i>=31&&i<110)p.position.y+=speed/90.f;
            if(i>116)p.position.x=pressure-(pressure+.12f)*(i-116)/13.f;
            frame.sample=a.time=b.time=single.time=tiled.time=1000000000ull+i*11111111ull;
            const auto whole=smooth.step(frame,query,&a),joined=pieces.step(frame,query,&b);
            check(whole.valid&&joined.valid,"a pressured blade has a usable pose over seams");
            worst=std::max(worst,length(sub(whole.translation,joined.translation)));++samples;
        }
    }
    std::printf("Tilted / turning blade: %u contact poses, worst seam deviation %.5f mm\n",samples,worst*1000);
    check(worst<.0001f,"contiguous faces do not kick or alternate the tilted sword sideways");
    Scene slots;slots.epoch=1;slots.time=100;slots.complete=true;slots.minimum={-2,-2,-2};slots.maximum={2,2,2};
    for(float sign:{-1.f,1.f}){
        auto side=std::make_shared<Surface>();side->id=1+slots.surfaces.size();
        const float a=sign*.025f,b=sign*.6f;
        const Triangle t[]={{{0,a,-.3f},{0,b,-.3f},{0,b,.3f}},{{0,a,-.3f},{0,b,.3f},{0,a,.3f}}};
        check(side->mesh.build(t,2),"finite wall with actual aperture");slots.surfaces.push_back(side);
    }
    QueryContext querySlots{&slots,1,100,true,true};
    for(bool turning:{false,true})for(float y:{-.02f,0.f,.02f}){
        Point start{{-.35f,y,0},.05f,Part::Weapon},end=start;end.position.x=.35f;
        start.along=end.along={0,0,.03f};start.across={0,.013f,0};end.across={turning?.004f:0,.013f,0};
        start.skin=end.skin=.003f;
        const Sweep cross{start.position,end.position,start.radius,Part::Weapon,90,100,&start,&end};Hit hit;
        check(query(&querySlots,&cross,1,&hit)&&hit.touching==(y!=0),"open slot clears blade; exposed true edges catch it");
    }
}

// A fixed separating plane must cover the player's measured limb and the
// rounded steel throughout the interval. Endpoint-only tests miss crossing arms.
static void checkContinuousBladeAndLimb(){
    Surface limb;limb.form=Form::Capsule;limb.kind=Kind::Player;limb.bodyHistory=true;
    limb.radius=limb.bodyPreviousRadius=.030f;limb.bodyPreviousTime=100;limb.bodyTime=200;
    Point blade{};blade.skin=.003f;blade.along={.025f,0,0};blade.across={0,.020f,0};
    blade.part=Part::Weapon;
    Sweep path{{0,0,0},{.018f,0,0},.048f,Part::Weapon,100,200,&blade,&blade};
    const auto position=[&](float before,float after){
        limb.bodyPreviousA={0,before,-.06f};limb.bodyPreviousB={0,before,.06f};
        limb.a={0,after,-.06f};limb.b={0,after,.06f};
    };
    position(.0538f,.057f);
    check(bodyClearsPanel(limb,path),"actual capsule remains clear at both poses and between them");
    position(.0528f,.058f);
    check(!bodyClearsPanel(limb,path),"skin touching at the start cannot be cleared");
    position(.071f,-.071f);
    check(!bodyClearsPanel(limb,path),"opposite-side endpoints do not certify a moving limb through the blade");
    position(.09f,.09f);path.fromTime=99;
    check(!bodyClearsPanel(limb,path),"missing owner time coverage cannot certify clearance");
    path.fromTime=100;limb.bodyHistory=false;
    check(!bodyClearsPanel(limb,path),"unmeasured limb cannot certify clearance");
}
static void checkOpeningWristHardware(){
    const uint64_t now=1020000000,previous=1000000000;
    Surface wrist;wrist.kind=Kind::Player;wrist.form=Form::Capsule;
    wrist.bodyHistory=true;wrist.bodyPreviousTime=previous;wrist.bodyTime=now;
    wrist.id=97;wrist.radius=wrist.bodyPreviousRadius=.030f;
    wrist.a=wrist.bodyPreviousA={-.27f,0,0};wrist.b=wrist.bodyPreviousB={0,0,0};
    Point grip{{0,.054f,0},.034f,Part::Weapon};grip.skin=.005f;
    grip.along={.012f,0,0};grip.across={0,.022f,0};grip.gripHardware=true;
    Point end=grip;end.position={0,.14f,0};
    const auto path=[&](){return Sweep{grip.position,end.position,grip.radius,Part::Weapon,previous,now,&grip,&end};};
    check(exitingHeldHardware(wrist,path()),"opening wrist may withdraw from its own clasped hilt");
    auto lostTime=path();lostTime.fromTime=0;check(!exitingHeldHardware(wrist,lostTime),"unmeasured window");
    auto hand=path();hand.part=Part::Hand;check(!exitingHeldHardware(wrist,hand),"ordinary hand checks still apply");
    auto same=wrist;same.bodyHistory=false;check(!exitingHeldHardware(same,path()),"missing posed wrist history");
    same=wrist;same.kind=Kind::World;check(!exitingHeldHardware(same,path()),"world remains solid");
    auto cutting=grip;cutting.gripHardware=false;auto steel=path();steel.oldPatch=&cutting;
    check(!exitingHeldHardware(wrist,steel),"blade never receives the hilt exception");
    const auto original=end.position;end.position=grip.position;check(!exitingHeldHardware(wrist,path()),"stationary clasp");
    end.position={0,-.14f,0};check(!exitingHeldHardware(wrist,path()),"crossing behind the wrist");
    end.position=original;
    same=wrist;same.b={0,.13f,0};check(!exitingHeldHardware(same,path()),"wrist overtakes handle");
    grip.position.x=end.position.x=-.14f;check(!exitingHeldHardware(wrist,path()),"near forearm at a distance from the wrist");
    grip.position.x=end.position.x=0;
    Scene scene;scene.complete=true;scene.epoch=1;scene.time=now;scene.minimum={-2,-2,-2};scene.maximum={2,2,2};
    scene.surfaces.push_back(std::make_shared<Surface>(wrist));
    QueryContext context{&scene,1,now,true,true};context.certifyHeldPanel=true;
    Hit hit;auto sweep=path();
    check(query(&context,&sweep,1,&hit)&&hit.touching&&hit.surface==wrist.id,"ordinary clasp collision active");
    for(unsigned part:{0u,1u,2u,5u,6u,7u}){
        auto arm=std::make_shared<Surface>(wrist);arm->id=96+part;
        arm->attachedHandMask=(part==1||part==2)?1u:(part==5||part==6)?2u:0u;
        scene.surfaces[0]=arm;
        end.swingForearm=2;
        check(query(&context,&sweep,1,&hit)&&hit.touching==(part!=6),"swing skips primary forearm only");
        end.swingForearm=0;
        check(query(&context,&sweep,1,&hit)&&hit.touching,"stationary handle or separate guard still blocks");
    }
    scene.surfaces[0]=std::make_shared<Surface>(wrist);
    context.releasingWrist=wrist.id+1;check(query(&context,&sweep,1,&hit)&&hit.touching,"unrelated opening hand");
    context.releasingWrist=wrist.id;check(query(&context,&sweep,1,&hit)&&!hit.touching,"eligible release clears only its opening wrist");
    auto wall=std::make_shared<Surface>();wall->kind=Kind::World;wall->form=Form::Capsule;wall->id=222;
    wall->a={-.3f,.12f,0};wall->b={.3f,.12f,0};wall->radius=.006f;scene.surfaces.push_back(wall);
    check(query(&context,&sweep,1,&hit)&&hit.touching&&hit.surface==wall->id,"scenery beyond the same opening wrist still blocks");
}
static void verifyRoundHiltAgainstMovingBody(){
    Surface chest{};chest.form=Form::Capsule;chest.kind=Kind::Player;chest.bodyHistory=true;
    chest.bodyPreviousTime=100;chest.bodyTime=200;
    chest.a=chest.bodyPreviousA={0,0,-.3f};chest.b=chest.bodyPreviousB={0,0,.3f};
    chest.radius=chest.bodyPreviousRadius=.20f;
    Point old{},now{};
    old.along=now.along={0,-.08f,0};old.across=now.across={0,.08f,0};old.capsuleSkin=now.capsuleSkin=.017f;
    Sweep path{{.219f,-.02f,0},{.219f,.03f,0},.026f,Part::Weapon,100,200,&old,&now};
    float adjustment=0;V offset{};Touch hit;
    check(chest.sweep(path,hit)==Status::Hit,"round hilt broad phase catches oversized witness");
    check(panelSweep(chest,path,hit,adjustment,offset,true,false)==Status::Hit,"curved path keeps its existing angular checks");
    check(panelSweep(chest,path,hit,adjustment,offset,true,true)==Status::Miss,"two millimetre hilt clearance verified over whole sweep");
    path.from.x=.29f;path.to.x=-.30f;
    check(!bodyClearsRoundSection(chest,path)&&panelSweep(chest,path,hit,adjustment,offset,true,true)==Status::Hit,"passing through the torso between two clear poses still collides");
    path.from.x=path.to.x=.219f;path.fromTime=90;
    check(!bodyClearsRoundSection(chest,path),"missing body sample does not prove separation");
    path.fromTime=100;
    unsigned verified=0,encounters=0;
    // The body and the actual tool both move. Cross-check each accepted proof
    // against the surface distance at 65 independent instants in the interval.
    for(int pos=-8;pos<=8;++pos)for(int motion=-4;motion<=4;++motion)for(int cross=-3;cross<=3;++cross){
        const float x=.205f+.009f*pos;
        chest.a.x=chest.b.x=.010f*motion;chest.a.y=chest.b.y=.010f*cross;
        path.from={x,-.046f,.012f};path.to={x+.013f*motion,.031f*cross,-.012f};
        bool safe=bodyClearsRoundSection(chest,path);
        for(int i=0;i<=64;++i){
            const float t=i/64.f;
            V station=add(path.from,mul(sub(path.to,path.from),t));
            V a=add(chest.bodyPreviousA,mul(sub(chest.a,chest.bodyPreviousA),t));
            V b=add(chest.bodyPreviousB,mul(sub(chest.b,chest.bodyPreviousB),t));
            float u,v;const float d=length(closestLinks(add(station,old.along),add(station,old.across),a,b,u,v));
            if(d<chest.radius+old.capsuleSkin){++encounters;check(!safe,"a real moving-body collision must never be certified clear");break;}
        }
        if(safe)++verified;
    }
    check(verified>300&&encounters>350,"moving-hilt positive and negative controls");
}


static void verifyPlantedGripClearance(){
    Surface torso;torso.id=(1ull<<63)|(103ull<<5);torso.kind=Kind::Player;torso.form=Form::Capsule;
    torso.radius=torso.bodyPreviousRadius=.2f;torso.bodyHistory=true;torso.bodyPreviousTime=100;torso.bodyTime=200;
    torso.a=torso.bodyPreviousA={0,0,-.3f};torso.b=torso.bodyPreviousB={0,0,.3f};
    Point old{},now{};old.capsuleSkin=now.capsuleSkin=.017f;
    old.along=now.along={0,-.08f,0};old.across=now.across={0,.08f,0};
    Sweep path{{.2173f,0,0},{.2173f,0,0},.026f,Part::Weapon,100,200,&old,&now};
    check(!bodyClearsRoundSection(torso,path),"general angular allowance continues to reject submillimetre broad contact");
    check(bodyClearsRoundSection(torso,path,0),"stationary pommel with 0.3 mm actual clearance clears the torso");
    check(!bodyClearsRoundSection(torso,path,.0004f),"actual material arc larger than the gap still blocks the pommel");
    path.to.x=-path.from.x;check(!bodyClearsRoundSection(torso,path,0),"a straight path across the same chest still stops");
    path.to=path.from;torso.a.x=torso.b.x=.05f;
    check(!bodyClearsRoundSection(torso,path,0),"moving the chest into the fixed pommel still stops");
    torso.a.x=torso.b.x=-.04f;
    contact_runtime::Frame before{},after{};before.time=100;after.time=200;
    for(unsigned side:{0u,1u}){
        auto &a=before.hand[side],&b=after.hand[side];a.palmTracked=b.palmTracked=true;
        a.palm=b.palm={side?.21196f:.34f,0,0};a.shape.addPad({},.012f);
        a.shape.addPad({0,.025f,0},.008f,0);b.shape=a.shape;
    }
    const auto clears=[&](unsigned side,uint64_t owner){return contact_palm_egress::skinLeaves(torso,before,after,{},side,owner);};
    check(clears(0,torso.id)&&clears(1,torso.id),"both physical palms and their full finger links clear as the chest retreats");
    check(!clears(1,torso.id+32),"a different torso cannot authorize this grasp");
    before.hand[1].palm.x=.211f;check(!clears(1,torso.id),"an already embedded holding palm cannot authorize a release");
    before.hand[1].palm.x=.21196f;after.hand[0].shape.pads[1].offset={-.7f,0,0};
    check(!clears(0,torso.id),"a crossing free fingertip or connecting link still blocks the pair");
    after.hand[0].shape=before.hand[0].shape;torso.a.x=torso.b.x=.04f;
    check(!clears(1,torso.id),"a recoverable existing touch cannot be driven deeper");
}

static void verifyOpenPalmWithdrawal(){
    Surface arm;arm.kind=Kind::Player;arm.form=Form::Capsule;arm.attachedHandMask=2;arm.bodyHistory=true;
    arm.a=arm.bodyPreviousA={0,0,0};arm.b=arm.bodyPreviousB={0,0,.5f};
    arm.radius=arm.bodyPreviousRadius=.035f;arm.bodyPreviousTime=100;arm.bodyTime=200;
    contact_runtime::Frame was{},now{};was.time=100;now.time=200;
    auto &oldHand=was.hand[0],&hand=now.hand[0];oldHand.palmTracked=hand.palmTracked=true;
    oldHand.palm={.040f,0,.25f};hand.palm={.075f,0,.25f};
    oldHand.shape.addPad({},.012f);hand.shape=oldHand.shape;
    auto leaves=[&](){return contact_palm_egress::skinLeaves(arm,was,now,{},0);};
    check(leaves(),"previous finger overlap can withdraw outside the actual forearm");
    hand.palm.x=-.08f;check(!leaves(),"open palm cannot emerge through the other side");
    oldHand.palm.x=.085f;check(!leaves(),"clear endpoints do not excuse a crossing between samples");
    oldHand.palm.x=hand.palm.x=.040f;
    arm.a.x=arm.b.x=-.04f;check(leaves(),"forearm moving away from a stationary finger");
    arm.a.x=arm.b.x=.015f;check(!leaves(),"forearm still pushing through a stationary finger");
    arm.a.x=arm.b.x=0;hand.palm.x=.085f;
    oldHand.shape.addPad({.015f,0,0},.008f,0);hand.shape=oldHand.shape;
    hand.shape.pads[1].offset.x=-.15f;check(!leaves(),"one crossing fingertip rejects an otherwise clear palm");
    hand.shape=oldHand.shape;check(leaves(),"both ends of a linked finger leave on the same side");
    arm.bodyPreviousTime=90;check(!leaves(),"an unrelated prior arm cannot authorize withdrawal");
}

static void closedSceneryArmExit(){
    using contact_arm_egress::Pieces;
    const auto cubeAt=[](float center){
        std::vector<Triangle> result;
        V p[8];
        for(unsigned i=0;i<8;++i)p[i]={center+(i&1?.1f:-.1f),i&2?.1f:-.1f,i&4?.1f:-.1f};
        const unsigned sides[][4]={{0,4,6,2},{1,3,7,5},{0,1,5,4},{2,6,7,3},{0,2,3,1},{4,5,7,6}};
        for(const auto& q:sides){result.push_back({p[q[0]],p[q[1]],p[q[2]]});result.push_back({p[q[0]],p[q[2]],p[q[3]]});}
        return result;
    };
    const auto faces=cubeAt(0.f);auto both=faces;const auto second=cubeAt(.25f);both.insert(both.end(),second.begin(),second.end());
    Pieces closed;check(closed.build(both)&&closed.hulls.size()==2,"both closed components of one collider keep independent ownership");
    const auto clears=[&](float before,float after,float curve=0.f){
        for(const auto& hull:closed.hulls)
            if(!hull.clear({before,-.03f,0},{before,.03f,0},{after,-.03f,0},{after,.03f,0},.02f,curve))return false;
        return true;
    };
    check(clears(.085f,.123f),"an arm embedded in one solid can leave that same side");
    check(!clears(.085f,.075f)&&!clears(.085f,-.15f),"an arm cannot deepen overlap or exit through the far face");
    check(!clears(.085f,.145f),"escaping the original solid cannot breach another component");
    check(!clears(.125f,.126f,.06f),"the complete curved sweep can veto two clear endpoints");
    auto open=faces;open.pop_back();Pieces sheet;check(!sheet.build(open),"an open surface cannot grant an overlap exception");
    auto reversed=faces;std::swap(reversed[0].b,reversed[0].c);Pieces winding;
    check(!winding.build(reversed),"inconsistent winding cannot grant an overlap exception");
    auto concave=faces;
    for(auto& f:concave)for(V* v:{&f.a,&f.b,&f.c})if(v->x>0&&v->y>0&&v->z>0)*v={-.03f,-.03f,-.03f};
    Pieces indent;check(!indent.build(concave),"a concave mesh has no global face-support guarantee");

    Scene world;world.epoch=1;world.time=200;world.complete=true;world.minimum={-3,-3,-3};world.maximum={3,3,3};
    const auto snapshot=cube();auto prepared=std::make_shared<Surface>();
    check(solid(snapshot,{},100,*prepared)&&prepared->solidTree&&!prepared->traceSolid&&prepared->wholeSolidMesh,
          "native BSP cube supplies a complete prepared exterior");
    world.surfaces.push_back(prepared);world.motion.push_back(contact_motion::Sample::stationary());
    auto arm=[](float x){
        contact_runtime::Frame f{};f.hand[0].elbowTracked=true;
        f.hand[0].wrist={x,0,.25f};f.hand[0].elbow={x,0,0};f.hand[0].reach.center={0,0,-.50f};return f;
    };
    SweptBounds tested;
    const auto exit=[&](float x){return contact_arm_egress::clear(arm(.98f),arm(x),0,world,tested,.13f);};
    check(exit(1.10f)&&!exit(.94f)&&!exit(-1.10f),"native BSP allows only the outward arm exit");
    world.motion.clear();check(!exit(1.10f),"missing stationary world evidence cannot authorize an arm exit");
    world.motion.push_back(contact_motion::Sample::firstObservation());
    check(!exit(1.10f),"one snapshot cannot establish a stationary obstacle");
    world.motion[0]=contact_motion::Sample::stationary();
    const V crop[]={{-200,-60,-200},{200,60,200}};
    prepared=std::make_shared<Surface>();world.surfaces[0]=prepared;
    check(solid(snapshot,{},100,*prepared,crop)&&!prepared->wholeSolidMesh&&!exit(1.10f),
          "a synthetic clipping face cannot authorize an arm exit");
}

static void movingGripHardwareAndHands(){
    Scene scene;scene.epoch=1;scene.time=1020000000;scene.complete=true;scene.minimum={-1,-1,-1};scene.maximum={1,1,1};
    HandObstacle item;item.continuous=true;item.previousTime=1000000000;item.id=9;item.radius=.006f;
    QueryContext context{&scene,scene.epoch,scene.time,true,false,&item,1};
    const auto sample=[&](V palm,unsigned start,unsigned finish,Hit &hit){
        Sweep s{palm,palm,.008f,Part::Hand,item.previousTime+start*1000000ull,item.previousTime+finish*1000000ull};
        check(query(&context,&s,1,&hit),"moving grip query has valid measured geometry");
        return hit.touching;
    };
    Hit hit;
    for(bool flat:{false,true}){
        item.previousA={-.080f,-.05f,0};item.previousB={-.080f,.05f,0};
        item.a={.080f,-.05f,0};item.b={.080f,.05f,0};
        item.previousWidth=item.halfWidth=flat?V{0,0,.016f}:V{};
        const float z=flat?.020f:.003f;
        check(sample({-.052f,0,z},2,6,hit)&&hit.fraction<.5f,"moving grip hardware reaches the finger in the early substep");
        check(!sample({.080f,0,z},2,6,hit),"the same hilt or blade has not reached its end position in the early substep");
        check(sample({-.040f,0,z},5,5,hit),"instantaneous query uses the measured intermediate grip");
        check(!sample({.080f,0,z},5,5,hit),"a future grip cannot block an earlier endpoint");
        item.sampleTime=1010000000;
        check(sample({.070f,0,z},7,10,hit),"a local grip interval ends at its own timestamp inside the outer solve");
        item.sampleTime=0;
    }
    // The wrist stays still while a finger travels 8 cm. Its velocity and
    // endpoint are evaluated at the same substep as the stationary other hand.
    HandShape previous,current;previous.addPad({-.04f,0,0},.005f);current.addPad({.04f,0,0},.005f);
    item.a=item.b=item.previousA=item.previousB={};item.radius=.05f;item.palm=&current;item.priorPalm=&previous;
    item.halfWidth=item.previousWidth={};
    check(sample({-.026f,0,0},2,6,hit),"curling finger contacts a stationary hand during first substep");
    check(std::fabs(hit.surfaceVelocity.x-4.f)<.001f,"subdividing the same finger motion preserves the contact speed");
    check(!sample({.042f,0,0},2,6,hit),"the far final fingertip produces no early hand contact");
    check(sample({.042f,0,0},15,20,hit),"later thumb contact is retained");
}

static void plantedBladeLeavingThinWall(){
    Surface wall;wall.id=1;wall.kind=Kind::World;
    const Triangle faces[]={{{0,-1,-1},{0,1,-1},{0,1,1}},{{0,-1,-1},{0,1,1},{0,-1,1}}};
    check(wall.mesh.build(faces,2),"prepare wall for held blade clearance");
    const auto probe=[&](float oldGap,float newGap,bool certified){
        Point old{},next{};old.along=next.along={0,.02f,0};old.across=next.across={.012f,0,0};
        old.skin=next.skin=.003f;
        const V from={.015f+oldGap,.1f,0},to={.015f+newGap,.16f,0};
        Sweep move{from,to,.038f,Part::Weapon,1000000000,1010000000,&old,&next};
        Touch hit;float bias=0;V offset{};
        return panelSweep(wall,move,hit,bias,offset,certified);
    };
    check(probe(-.000041f,.0006f,true)==Status::Miss,"an installed grip can leave its single measured plane");
    check(probe(-.000041f,-.00025f,true)==Status::Hit,"a material corner continuing into the same face is blocked");
    check(probe(-.0001f,.0006f,true)==Status::Hit,"existing penetration outside plane precision is refused");
    check(probe(.0008f,-.004f,true)==Status::Hit,"a real approaching blade remains blocked");
}
static void heldSwordLeavingFiniteCorner(){
    Surface corner;corner.id=442;corner.kind=Kind::World;
    const auto prepare=[&](bool flange){
        std::vector<Triangle> faces={{{0,-.5f,-1},{0,.5f,-1},{0,.5f,1}},
            {{0,-.5f,-1},{0,.5f,1},{0,-.5f,1}},
            {{-.33f,-.5f,-1},{-.33f,-.5f,1},{-.33f,.5f,1}}};
        if(flange){
            faces.push_back({{-.3f,.13f,-1},{.3f,.13f,-1},{.3f,.13f,1}});
            faces.push_back({{-.3f,.13f,-1},{.3f,.13f,1},{-.3f,.13f,1}});
        }
        check(corner.mesh.build(faces.data(),unsigned(faces.size())),"prepare finite static mesh");
    };
    const auto tryPath=[&](float oldGap,float newGap,uint64_t chosen,bool moving=false,float tolerance=.00025f){
        Scene scene;scene.epoch=1;scene.time=1010000000;scene.complete=true;scene.minimum={-1,-1,-1};scene.maximum={1,1,1};
        auto surface=std::make_shared<Surface>(corner);surface->moving=moving;scene.surfaces.push_back(surface);
        Point old{},now{};old.along=now.along={0,.02f,0};old.across=now.across={.012f,0,0};old.skin=now.skin=.003f;
        const V start={.015f+oldGap,.08f,0},end={.015f+newGap,.17f,0};
        const Sweep segment{start,end,.038f,Part::Weapon,1000000000,scene.time,&old,&now};
        QueryContext q{&scene,1,scene.time,true,true};q.certifyHeldPanel=true;
        q.departingWorld=chosen;q.departureTolerance=tolerance;Hit hit;
        check(query(&q,&segment,1,&hit),"finite mesh withdrawal query is complete");return hit.touching;
    };
    prepare(false);
    check(!tryPath(-.00012f,.004f,442),"measured skin departs one face of a finite trunk");
    check(tryPath(-.00012f,.004f,443),"another object's contact cannot qualify");
    check(tryPath(-.00012f,.004f,442,true),"a moving object requires its own relative motion");
    check(tryPath(-.00065f,.004f,442),"real pre-existing overlap larger than the input precision is refused");
    check(tryPath(.002f,-.001f,442),"a blade entering the face remains blocked");
    check(tryPath(-.00012f,-.00012f,442),"a blade left inside the face cannot start a withdrawal");
    prepare(true);
    check(tryPath(-.00012f,.004f,442),"exiting one face cannot cross another face of that same object");
}

static void checkBladeLeavingNativeSolid(){
    auto native=cube();
    native.minimum={-300,-300,-300};native.maximum={300,300,300};
    const V emptyBounds[2]={{180,180,180},{200,200,200}};
    Point panel{};panel.along={0,.031f,0};panel.across={0,0,.011f};panel.skin=.003f;
    const auto probe=[&](const Surface &surface,V from,V to,const Point &last,bool held){
        const Sweep path{from,to,.039f,Part::Weapon,1,2,&panel,&last};
        Touch hit;float adjust=0;V offset;
        return panelSweep(surface,path,hit,adjust,offset,held,false,.0005f,.00005f);
    };
    const V touch{1.00298f,.2f,0},leave{1.009f,.21f,0};
    for(bool traceOnly:{false,true}){
        Surface post;
        check(solid(native,{},100,post,traceOnly?emptyBounds:nullptr)&&post.solidTree&&post.traceSolid==traceOnly,
              "native post prepared with the intended geometry");
        {
            Sweep pinned{{.997f,.2f,0},{1.012f,.2f,0},.012f,Part::Hand,1,2};
            Touch exact{};
            check(post.sweep(pinned,exact)==Status::Hit,"inside a wall resolves to its outside face");
            OriginMemo memo;
            for(unsigned i=0;i<256;++i){
                pinned.to.z=.001f*i;pinned.radius=.012f+.001f*(i%4);
                Touch repeated{};
                check(post.sweep(pinned,repeated)==Status::Hit && repeated.sourcePlane==exact.sourcePlane &&
                      length(sub(exact.point,repeated.point))==0 &&
                      length(sub(exact.normal,repeated.normal))==0,"pressure retries recover the same exterior face");
            }
            pinned.from.x=1.03f;pinned.to.x=1.05f;
            check(post.sweep(pinned,exact)==Status::Miss,"release does not inherit a cached overlap");
        }
        check(probe(post,touch,leave,panel,true)==Status::Miss,"a previously planted blade leaves the native face");
        check(probe(post,touch,leave,panel,false)==Status::Hit,"ordinary contact still detects the face");
        check(probe(post,touch,{.995f,.21f,0},panel,true)==Status::Hit,"an inward-moving held blade stays blocked");
        check(probe(post,{1.001f,.2f,0},leave,panel,true)==Status::Hit,"deep initial overlap requires normal recovery");
        auto turned=panel;turned.along={-.025f,.018f,0};
        check(probe(post,touch,leave,turned,true)==Status::Hit,"rotating an edge inward while the wrist retreats is blocked");
        post.moving=true;
        check(probe(post,touch,leave,panel,true)==Status::Hit,"moving scenery keeps its measured contact");
    }
    // Two filled regions in one native BSP, with a narrow empty channel.
    auto channel=cube();
    channel.nodes={{0,-1,1},{1,-1,-1}};
    channel.planes={{{1,0,0},0},{{-1,0,0},-2.3f}};
    Surface both;
    check(solid(channel,{},100,both)&&both.solidTree,"native solid has an opposing wall in the same collider");
    check(probe(both,{.00298f,0,0},{.010f,0,0},panel,true)==Status::Miss,"short withdrawal stays in empty channel");
    check(probe(both,{.00298f,0,0},{.045f,0,0},panel,true)==Status::Hit,"leaving the near wall cannot skip the far wall");
    Scene scene;scene.complete=true;scene.epoch=1;scene.time=1000000000;
    scene.minimum={-4,-4,-4};scene.maximum={4,4,4};
    scene.surfaces.push_back(std::make_shared<Surface>(both));
    scene.motion.push_back(contact_motion::Sample::stationary());
    const Sweep leaving{{.00298f,0,0},{.010f,0,0},.039f,Part::Weapon,scene.time-10000000,scene.time,&panel,&panel};
    QueryContext context{&scene,scene.epoch,scene.time,false,true};
    context.certifyHeldPanel=true;context.departingWorld=both.id;context.departureTolerance=.00005f;
    Hit contact;
    check(query(&context,&leaving,1,&contact)&&!contact.touching,"verified static native geometry can release");
    scene.motion[0].gradient[0].y=2;
    check(query(&context,&leaving,1,&contact)&&contact.touching,"rotation recorded separately from the cached mesh still blocks an uncertain release");
    scene.motion[0]=contact_motion::Sample::firstObservation();
    check(query(&context,&leaving,1,&contact)&&contact.touching,"unknown geometry motion keeps the ordinary contact");
}
static void rotatingArmContact() {
    struct Path {float half,pointRadius;V a,b,from,to;bool shouldHit;};
    const Path cases[]={
        {.135449901f,.005344890f,{-.163518742f,-.117049225f,-.007349329f},{.075113416f,.011174791f,-.006610854f},
         {.134235889f,-.038277827f,.021513047f},{.115934893f,.002311919f,-.001247546f},true},
        {.132925421f,.020583760f,{-.128317207f,-.017925024f,-.015357425f},{.110175051f,.099540368f,-.003751798f},
         {-.001277924f,.078475446f,.035585172f},{.067209817f,.058785491f,.051564716f},false}
    };
    for(const auto &p:cases)for(unsigned hz:{72u,90u,120u}){
        Surface arm;arm.kind=Kind::Player;arm.form=Form::Capsule;arm.bodyHistory=true;
        arm.bodyPreviousA={-p.half,0,0};arm.bodyPreviousB={p.half,0,0};arm.a=p.a;arm.b=p.b;
        arm.radius=arm.bodyPreviousRadius=.032f;arm.bodyPreviousTime=1000000000;arm.bodyTime=arm.bodyPreviousTime+1000000000/hz;
        Sweep path{p.from,p.to,p.pointRadius,p.shouldHit?Part::Weapon:Part::Hand,arm.bodyPreviousTime,arm.bodyTime};
        Touch hit;const Status result=arm.sweep(path,hit);
        check(result==(p.shouldHit?Status::Hit:Status::Miss),"turning forearm admits a clear palm and catches the blade midway");
        if(p.shouldHit){
            check(hit.fraction>.20f&&hit.fraction<.28f&&unit(hit.normal),"reported entry has the genuine time and unit normal");
            check(std::fabs(length(sub(hit.point,closestSegment(hit.point,arm.a,arm.b)))-arm.radius)<.0001f,
                  "correction references the current arm skin");
        }
    }
}

int main(int argc,char **argv){
    rotatingArmContact();
    heldSwordLeavingFiniteCorner();
    checkBladeLeavingNativeSolid();
    plantedBladeLeavingThinWall();
    verifyOpenPalmWithdrawal();
    verifyPlantedGripClearance();
    verifyRoundHiltAgainstMovingBody();
    movingGripHardwareAndHands();
    closedSceneryArmExit();
    checkOpeningWristHardware();
    checkContinuousBladeAndLimb();
    checkAngledPanelAtSeams();
    checkDragAcrossSurfaceSeams();
    checkNativePanelOpening();
    testHeldBladeOnTerrain();
    checkNativeTreeWithoutTriangleMesh();
    bool edge=true;
    for(bool faceted:{false,true})for(unsigned ms:{12u,20u,40u})for(bool flip:{false,true})
        edge=rotatingEdgeOnWall(faceted,ms,flip)&&edge;
    const bool palm=rollingBladeAgainstFreePalm();
    check(edge&&palm,"the touching blade material point drives impact and scraping");
    checkKnownSurfaceAheadOfGap();
    Scene scene;scene.epoch=5;scene.time=1000000000;scene.complete=true;scene.minimum={-20,-20,-20};scene.maximum={20,20,20};
    auto surface=std::make_shared<Surface>();auto s=cube();
    s.world[12]=-107883;s.world[13]=-337724;s.world[14]=5099;
    check(solid(s,{-107883,-337724,5099},100,*surface),"prepare native solid into owned query mesh");scene.surfaces.push_back(surface);
    QueryContext context{&scene,5,1000000000,true,true};Sweep sweep{{-2,0,0},{2,0,0},.05f,Part::Hand};Hit hit;
    check(!query(nullptr,&sweep,1,&hit),"missing scene adapter is refused without dereferencing it");
    check(query(&context,&sweep,1,&hit)&&hit.touching&&std::fabs(hit.fraction-.2375f)<1e-5,"full native transform/units path hits expected face");
    const Sweep inside{{0,0,0},{.1f,0,0},.05f,Part::Hand};
    check(!query(&context,&inside,1,&hit),"acquired inside a BSP solid is not a clear or arbitrary internal-face contact");
    {
        State state;Point p{{-.99f,0,0},.05f,Part::Hand};
        Frame f{scene.epoch,scene.time,true,true,true,&p,1};
        check(!state.step(f,query,&context).valid&&!state.have,"BSP interior is rejected at initial acquisition");
        f.hasSeed=true;f.seedTranslation={-.5f,0,0};
        auto recovered=state.step(f,query,&context);
        check(recovered.valid&&recovered.constrained&&std::fabs(p.position.x+recovered.translation.x+1.051f)<1e-5,"BSP interior recovers through verified outside seed");
        check(recovered.count==1&&contact_feedback::approachSpeed(recovered.contacts[0].velocity,recovered.contacts[0].surfaceVelocity,recovered.contacts[0].normal)==0,"BSP recovery is not an impact");
        Scene empty=scene;empty.surfaces.clear();QueryContext e{&empty,empty.epoch,empty.time,true,true};
        Sweep invalid{{-2,0,0},{2,0,0},.05f,Part::Hand};
        invalid.from.x=std::numeric_limits<float>::quiet_NaN();
        check(!query(&e,&invalid,1,&hit),"empty scene cannot bless a nonfinite sweep");
        invalid.from.x=-2;invalid.radius=-1;
        check(!query(&e,&invalid,1,&hit),"empty scene cannot bless a negative volume");
        invalid.radius=.05f;empty.minimum.x=empty.maximum.x+1;
        check(!query(&e,&invalid,1,&hit),"invalid coverage refused before empty-scene miss");
    }
    {
        Surface terrain;
        contact_mesh::Triangle triangles[]={{{0,0,0},{3,0,0},{3,3,0}},
                                            {{0,0,0},{3,3,0},{0,3,0}},
                                            {{3,0,0},{3,0,2},{3,3,0}}};
        check(terrain.mesh.build(triangles,3),"build ground joined to wall");
        check(!terrain.bendsNear({1,1,0},{0,0,1},.6f),"distant wall cannot claim a flat ground grip");
        check(terrain.bendsNear({2.8f,1,0},{0,0,1},.6f),"blade can reach adjacent edge");
        check(terrain.mesh.build(triangles,2),"build flat ground");
        check(!terrain.bendsNear({1,1,0},{0,0,1},.6f),"shared triangle diagonal is still flat");
        check(terrain.bendsNear({0,1,0},{-.8f,0,.6f},.6f),"rounded blade on open mesh edge");
    }
    const float soft=approach(scene,{-1.06f,0,0},{-.9f,0,0},.2f,.05f,Part::Hand);
    const float hard=approach(scene,{-1.06f,0,0},{-.9f,0,0},2.f,.05f,Part::Hand);
    check(soft>0&&hard>soft,"prepared native scene produces proportional impact rumble");
    surface->kind=Kind::Living;sweep.part=Part::Weapon;context.time=scene.time;
    check(query(&context,&sweep,1,&hit)&&!hit.touching,"weapon skips living owner");
    surface->kind=Kind::ActorAttachment;
    check(query(&context,&sweep,1,&hit)&&!hit.touching,"enemy weapon does not stop player weapon");
    sweep.part=Part::Hand;
    check(query(&context,&sweep,1,&hit)&&!hit.touching,"enemy weapon does not stop player hand");
    sweep.part=Part::Weapon;
    surface->kind=Kind::Player;check(query(&context,&sweep,1,&hit)&&hit.touching,"weapon retains player body");
    surface->kind=Kind::World;surface->velocity={-.5f,0,0};surface->angularVelocity={0,0,2};surface->motionCenter={};
    check(query(&context,&sweep,1,&hit)&&std::fabs(hit.surfaceVelocity.y+2)<1e-5,"impact uses linear and angular surface velocity");
    scene.motion.emplace_back();
    check(query(&context,&sweep,1,&hit)&&hit.touching&&!hit.motionKnown,"unknown surface motion constrains geometry without inventing an impact speed");
    scene.motion[0]=contact_motion::Sample::stationary();
    check(query(&context,&sweep,1,&hit)&&hit.motionKnown&&length(hit.surfaceVelocity)==0,"per-acquisition motion replaces old surface motion");
    scene.motion.clear();
    ++context.epoch;check(!query(&context,&sweep,1,&hit),"old scene epoch refused");--context.epoch;
    context.time+=100000001;check(!query(&context,&sweep,1,&hit),"stale geometry refused");context.time=scene.time;
    scene.complete=false;check(!query(&context,&sweep,1,&hit),"incomplete native query not interpreted as clear");scene.complete=true;
    sweep.to.x=30;check(!query(&context,&sweep,1,&hit),"outside snapshot coverage refused");
    unsigned nativeControls=0;
    if(argc==2){
        FILE *f=std::fopen(argv[1],"rb");check(f!=nullptr,"private controls open");unsigned scenes=0;
        check(std::fread(&scenes,4,1,f)==1&&scenes<128,"private scene count");
        for(unsigned si=0;si<scenes;++si){
            unsigned nn,np,nr;int root;float bounds[6];
            check(std::fread(&nn,4,1,f)==1&&std::fread(&np,4,1,f)==1&&std::fread(&nr,4,1,f)==1&&std::fread(&root,4,1,f)==1&&nn<4096&&np<4096&&nr<4096,"private scene limits");
            check(std::fread(bounds,sizeof bounds,1,f)==1,"bounds");contact_shape_snapshot::Snapshot native;
            native.collider=si+1;native.root=root;native.minimum={bounds[0],bounds[1],bounds[2]};native.maximum={bounds[3],bounds[4],bounds[5]};
            native.nodes.resize(nn);native.planes.resize(np);for(unsigned i=0;i<4;++i)native.world[i*5]=1;
            check(std::fread(native.nodes.data(),sizeof(contact_bsp::Node),nn,f)==nn&&std::fread(native.planes.data(),sizeof(contact_bsp::Plane),np,f)==np,"private geometry");
            auto object=std::make_shared<Surface>();check(solid(native,{},1,*object),"native capture prepares into actual scene");
            Scene actual;actual.epoch=si+1;actual.time=1000000000;actual.complete=true;
            actual.minimum={-1000,-1000,-1000};actual.maximum={1000,1000,1000};actual.surfaces.push_back(object);
            for(unsigned ri=0;ri<nr;++ri){float v[7];check(std::fread(v,sizeof v,1,f)==1,"private ray");
                const V a{v[0],v[1],v[2]},b{v[3],v[4],v[5]};
                QueryContext qc{&actual,actual.epoch,actual.time,true,true};Sweep sw{a,b,.0001f,Part::Weapon};Hit h;
                check(query(&qc,&sw,1,&h)&&h.touching&&std::fabs(h.fraction-v[6])<.006f,"native observed ray -> prepared scene control");
                V dir;check(normal(sub(b,a),dir),"captured ray direction");
                // Approach only the verified surface, with a real hand radius;
                // log endpoints are precision-limited, so derive the crossing
                // point from the native-backed mesh rather than rounded text.
                const V start=sub(h.point,mul(dir,.08f)),end=add(h.point,mul(dir,.01f));
                const float feedback=approach(actual,start,end,1,.01f,Part::Weapon);
                check(feedback>0,"native captured wall -> constraint -> impact feedback");++nativeControls;
            }
        }
        std::fclose(f);
    }
    std::printf("owned contact scene: prepared geometry, impact feedback, living/self filters, stale/coverage refusal PASS; native controls=%u\n",nativeControls);
}
