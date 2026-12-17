// Camera-facing particles turning with the head: the particle system's camera space (native 0x74F1F0 copies
// camera+0x850) must keep the view's forward and position and lose only the roll.
#include "../mod/src/particle_basis.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
using namespace particle_basis;
static int failures;
static void check(bool ok, const char *what) { if (!ok) { std::printf("FAIL: %s\n", what); ++failures; } }
// the game's rows for a head at yaw / pitch / roll (degrees): forward, left, up; Z up
static void pose(float yaw, float pitch, float roll, float scale, float *m) {
    const float d = 0.01745329252f, cy = std::cos(yaw * d), sy = std::sin(yaw * d), cp = std::cos(pitch * d), sp = std::sin(pitch * d), cr = std::cos(roll * d), sr = std::sin(roll * d);
    const float F[3] = {cy * cp, sy * cp, sp}, L0[3] = {-sy, cy, 0}, U0[3] = {-cy * sp, -sy * sp, cp};
    for (int i = 0; i < 3; i++) { m[i] = F[i] * scale; m[4 + i] = (L0[i] * cr + U0[i] * sr) * scale; m[8 + i] = (U0[i] * cr - L0[i] * sr) * scale; }
    m[3] = m[7] = m[11] = 0; m[12] = 1234.5f; m[13] = -678.25f; m[14] = 91.0f; m[15] = 1;
}
int main() {
    {
        FrozenSimulation step;
        check(!step.defer(1,4,7),"never skip the first particle update");
        for(unsigned i=1;i<300;++i){
            step.record(31,2,i);
            check(!step.defer(32,2,i)&&!step.defer(31,3,i)&&!step.defer(31,2,i+1),"wrong manager, load and missed pair retain native update");
            check(step.defer(31,2,i)&&!step.defer(31,2,i)&&step.take(31,2,i)&&!step.take(31,2,i),"one simulation and one consumable draw from its history");
        }
        step.record(31,2,19);step.defer(31,2,19);
        check(!step.take(31,3,19)&&!step.matches(31,2,19),"change after preparation invalidates the pending pair");
    }
    {
        Heading heading;
        float reference[16]; pose(35, 0, 0, 100, reference);
        for (float pitch = -80; pitch <= 80; pitch += 5) for (float roll : {-60.f, 0.f, 60.f}) {
            float in[16], out[16]; pose(35, pitch, roll, 100, in);
            check(axial(in, out, heading), "axial rejected valid pose");
            for (int i = 0; i < 16; ++i) check(std::fabs(out[i] - reference[i]) < 0.001f, "axial basis follows pitch/roll");
            Swap swap; float saved[16]; std::memcpy(saved, in, 64);
            if (begin(in, swap, nullptr, &heading)) check(end(in, swap) && !std::memcmp(in, saved, 64), "axial swap must restore all rotation rows");
        }
        for (float pitch : {-90.f, 90.f}) {
            float in[16], out[16]; pose(100, pitch, 80, 100, in);
            check(axial(in, out, heading), "axial lost heading at pole");
            for (int i = 0; i < 12; ++i) check(std::fabs(out[i] - reference[i]) < 0.001f, "axial pole changed heading");
        }
        float in[16], out[16]; pose(35, 90, 20, 1, in); Heading fresh;
        check(!axial(in, out, fresh) && !std::memcmp(in, out, 64), "uninitialized polar heading must pass through");
        pose(35, 30, 0, 1, in); in[4] = NAN;
        check(!axial(in, out, heading), "axial accepted invalid basis");
    }
    float worstUp = 0, worstLen = 0, worstOrtho = 0; int n = 0;
    for (float yaw = -180; yaw < 180; yaw += 37) for (float pitch = -70; pitch <= 70; pitch += 17.5f) for (float roll = -85; roll <= 85; roll += 8.5f) for (float scale : {1.0f, 100.0f}) {
        float in[16], out[16], ref[16], deg = 0; pose(yaw, pitch, roll, scale, in); pose(yaw, pitch, 0, scale, ref);
        check(upright(in, out, &deg), "a valid camera was refused");
        for (int i = 0; i < 4; i++) check(out[i] == in[i] && out[12 + i] == in[12 + i], "forward or position changed");
        check(out[3] == in[3] && out[7] == in[7] && out[11] == in[11], "a w column changed");
        for (int i = 0; i < 3; i++) { worstUp = std::fmax(worstUp, std::fabs(out[4 + i] - ref[4 + i]) / scale); worstUp = std::fmax(worstUp, std::fabs(out[8 + i] - ref[8 + i]) / scale); }
        worstLen = std::fmax(worstLen, std::fabs(len3(out + 4) / scale - 1)); worstLen = std::fmax(worstLen, std::fabs(len3(out + 8) / scale - 1));
        worstOrtho = std::fmax(worstOrtho, std::fabs(dot3(out, out + 4)) / (scale * scale)); worstOrtho = std::fmax(worstOrtho, std::fabs(dot3(out + 4, out + 8)) / (scale * scale));
        check(std::fabs(deg - roll) < 0.05f, "the measured roll is not the head's roll");
        check(out[6] == 0 || std::fabs(out[6]) < 1e-4f * scale, "left is not level"); ++n;
    }
    check(worstUp < 2e-5f && worstLen < 2e-5f && worstOrtho < 2e-5f, "the upright basis is not the same view with zero roll");
    std::printf("upright basis: %d poses, worst difference from the roll-free view %.2g, length %.2g, orthogonality %.2g\n", n, worstUp, worstLen, worstOrtho);
    {   // negative control: the camera as the mod writes it today - the basis handed to the particles turns with the head
        float a[16], b[16]; pose(30, -10, 0, 1, a); pose(30, -10, 25, 1, b);
        check(std::fabs(a[4] - b[4]) + std::fabs(a[6] - b[6]) > 0.3f, "negative control: a rolled head should change the particles' right vector");
        float ua[16], ub[16]; upright(a, ua); upright(b, ub); float d = 0; for (int i = 0; i < 16; i++) d = std::fmax(d, std::fabs(ua[i] - ub[i]));
        check(d < 2e-6f, "with the repair the particles' basis still depends on the head's roll");
    }
    {   // looking straight up / down: as rendered there, a smooth blend in between, never a snap
        float in[16], out[16]; pose(10, 88, 40, 1, in); check(upright(in, out) && !std::memcmp(in, out, 64), "near vertical the basis must stay as rendered");
        float prev[16]; bool first = true; float step = 0;
        for (float pitch = 60; pitch <= 89.5f; pitch += 0.25f) { pose(10, pitch, 40, 1, in); upright(in, out);
            if (!first) for (int i = 4; i < 11; i++) step = std::fmax(step, std::fabs(out[i] - prev[i])); std::memcpy(prev, out, 64); first = false; }
        check(step < 0.05f, "the basis snapped while pitching toward vertical");
        pose(0, 20, 150, 1, in); check(upright(in, out) && std::fabs(out[6]) < 1e-5f && out[10] > 0, "an upside-down head must give the level basis, up pointing up");
    }
    {   // Both polar transition boundaries must remain continuous for large rolls too.
        float worst = 0;
        for (float roll : {-179.0f, -150.0f, -95.0f, 95.0f, 150.0f, 179.0f})
            for (float sign : {-1.0f, 1.0f}) {
                float prev[16]; bool first = true;
                for (float pitch = 74; pitch <= 89; pitch += 0.025f) {
                    float in[16], out[16]; pose(10, sign * pitch, roll, 1, in); upright(in, out);
                    if (!first) for (int i = 4; i < 11; ++i) worst = std::fmax(worst, std::fabs(out[i] - prev[i]));
                    std::memcpy(prev, out, sizeof(prev)); first = false;
                }
            }
        std::printf("large-roll polar transition max step %.6f\n", worst);
        check(worst < 0.025f, "large-roll basis snapped at the vertical-look transition");
    }
    {   // invalid input is passed through
        float in[16]{}, out[16]; check(!upright(in, out) && !std::memcmp(in, out, 64), "a zero matrix was accepted");
        pose(0, 0, 10, 1, in); in[5] = NAN; check(!upright(in, out), "a NaN basis was accepted");
    }
    {   // the substitution around the native call: restored exactly; a newer camera written meanwhile is kept
        float cam[16], orig[16]; pose(45, 5, 20, 100, cam); std::memcpy(orig, cam, 64); Swap s; float deg = 0;
        check(begin(cam, s, &deg) && std::fabs(deg - 20) < 0.05f && std::fabs(cam[6]) < 1e-3f && !std::memcmp(cam + 12, orig + 12, 16), "begin did not write the upright rows");
        check(end(cam, s) && !std::memcmp(cam, orig, 64), "end did not restore the camera bit for bit");
        check(!end(cam, s), "a second end touched the camera");
        begin(cam, s); float newer[16]; pose(50, 0, -15, 100, newer); std::memcpy(cam, newer, 64);
        check(!end(cam, s) && !std::memcmp(cam, newer, 64), "a camera written during the call was overwritten by the stale rows");
        pose(45, 5, 0, 100, cam); std::memcpy(orig, cam, 64);
        check(!begin(cam, s) && !s.active && !std::memcmp(cam, orig, 64), "a level camera must not be touched at all");
    }
    for(float yaw:{-110.f,0.f,82.f})for(int first:{0,1}){
        float w[16],inv[16]{},eyes[2][3],previous[3];
        pose(yaw,17,0,1,w);inv[15]=1;
        for(int col=0;col<3;++col){
            eyes[0][col]=w[12+col]+3.2f*w[4+col];eyes[1][col]=w[12+col]-3.2f*w[4+col];
            for(int row=0;row<3;++row)inv[4*row+col]=w[4*col+row];
        }
        float midpoint[3];std::memcpy(midpoint,w+12,12);std::memcpy(w+12,eyes[first],12);
        for(int col=0;col<3;++col)
            inv[12+col]=-(w[12]*inv[col]+w[13]*inv[4+col]+w[14]*inv[8+col]);
        std::memcpy(previous,w+12,12);StereoEmitter anchor;
        anchor.record(4,7,30,eyes[first],eyes[1-first],100);
        check(!anchor.apply(3,7,30,w,inv,previous)&&!anchor.apply(4,8,30,w,inv,previous)&&
              !anchor.apply(4,7,32,w,inv,previous),"wrong camera, epoch or stale pair rejected");
        float observer[4]={eyes[first][0],eyes[first][1],eyes[first][2],1.234f};
        check(!anchor.centerSimulationObserver(4,8,31,observer),"no observer across camera cut");
        check(anchor.centerSimulationObserver(4,7,31,observer) && !std::memcmp(observer,midpoint,12) &&
              observer[3]==1.234f,"binocular observer independent of first eye; authored FOV retained");
        observer[0]+=100;
        check(!anchor.centerSimulationObserver(4,7,31,observer),"foreign origin preserved");
        check(anchor.apply(4,7,31,w,inv,previous),"native emitter rebased");
        for(int col=0;col<3;++col){
            check(std::fabs(w[12+col]-midpoint[col])<.0001f&&previous[col]==w[12+col],"eye-order independent center and next tick");
            const double projected=double(w[12])*inv[col]+double(w[13])*inv[4+col]+double(w[14])*inv[8+col];
            check(inv[12+col]==float(-projected),"inverse translation is the correctly rounded negative projection of the shared center");
        }
        check(!anchor.apply(4,7,31,w,inv,previous),"no second shift of the same generated data");
        float prior[16],next[16];std::memcpy(prior,inv,64);prior[12]+=3.0f;
        EmitterHistory history;history.synchronize(false,10,anchor,prior);
        std::memcpy(w+12,eyes[1-first],12);std::memcpy(previous,w+12,12);
        check(anchor.apply(4,7,31,w,inv,previous),"opposite eye also uses shared origin");
        std::memcpy(next,inv,64);history.synchronize(true,11,anchor,next);
        check(next[12]==inv[12],"other weather managers keep their history");
        history.synchronize(true,10,anchor,next);
        check(!std::memcmp(prior,next,64),"same pair sees identical previous emitter transform");
        anchor.frame++;std::memcpy(next,inv,64);history.synchronize(true,10,anchor,next);
        check(next[12]==inv[12],"a later pair cannot use stale emitter history");
    }
    {
        using particle_basis::EmitterMotion;
        using particle_basis::StereoEmitter;
        StereoEmitter before,after;
        const float oldEye[3]={97,200,6},oldOther[3]={103,200,6};
        const float newEye[3]={104,199,6},newOther[3]={104,205,6};
        before.record(5,9,20,oldEye,oldOther,100,90);
        after.record(5,9,21,newEye,newOther,100,91);
        EmitterMotion motion;
        motion.advance(before,after);
        motion.advance(after,after); // repeated publication during the current render
        constexpr float dt=.125f;
        for(unsigned i=0;i<2;++i)for(unsigned j=0;j<2;++j) {
            const float *prev=i?oldOther:oldEye,*curr=j?newOther:newEye;
            float v[4]={(curr[0]-prev[0])/dt,(curr[1]-prev[1])/dt,17.f,29.f};
            check(motion.centerVelocity(after,curr,prev,dt,v),"verified eye velocity corrected");
            check(v[0]==32.f && v[1]==16.f && v[2]==17.f && v[3]==29.f,
                  "all eye orders preserve translation, height velocity and adjacent field");
        }
        const float turnLeft[3]={100,197,6},turnRight[3]={100,203,6};
        after.record(5,9,21,turnLeft,turnRight,100,91);
        float spin[3]={24,-24,1};
        check(motion.centerVelocity(after,turnLeft,oldEye,dt,spin) && spin[0]==0 && spin[1]==0,
              "turning about a stationary headset center gives the rain no sideways speed");
        const float translationLeft[3]={101,202,6},translationRight[3]={107,202,6};
        after.record(5,9,21,translationLeft,translationRight,100,91);
        float walking[3]={32,16,7};
        check(!motion.centerVelocity(after,translationLeft,oldEye,dt,walking) && walking[0]==32 && walking[1]==16,
              "straight translation is bit-identical");
        after.record(5,9,21,newEye,newOther,100,91);
        float dv[4]={56,-7,123,456},orig[4];std::memcpy(orig,dv,sizeof(dv));
        check(!motion.centerVelocity(after,newEye,oldEye,dt,dv) && !std::memcmp(dv,orig,sizeof(dv)),
              "independently authored native velocity is never partially overwritten");
        dv[1]=-8;
        check(!motion.centerVelocity(after,newEye,oldEye,0,dv) &&
              !motion.centerVelocity(after,newEye,oldEye,NAN,dv) &&
              !motion.centerVelocity(after,newEye,newEye,dt,dv),"freeze, invalid timestep and camera-cut guards");
        const float unknownPos[3]={97,201,6};
        check(!motion.centerVelocity(after,newEye,unknownPos,dt,dv),"unmatched previous native position");
        StereoEmitter changed=after;changed.frame++;motion.advance(before,changed);
        float twoEyes[3]={56,-8,123};
        check(motion.centerVelocity(changed,newEye,oldEye,dt,twoEyes) && twoEyes[0]==32 && twoEyes[1]==16,
              "adjacent simulated ticks can have two render IDs between first eyes");
        changed.simulationTick++;motion.advance(before,changed);
        check(!motion.centerVelocity(changed,newEye,oldEye,dt,dv),"missed tick discards old pair");
        changed=after;changed.camera++;motion.advance(before,changed);
        check(!motion.centerVelocity(changed,newEye,oldEye,dt,dv),"camera change discards old pair");
        changed=after;changed.epoch++;motion.advance(before,changed);
        check(!motion.centerVelocity(changed,newEye,oldEye,dt,dv),"epoch change discards old pair");
        before.frame=0xffffffffu;after.frame=0;
        before.simulationTick=UINT64_MAX;after.simulationTick=0;motion.advance(before,after);
        check(motion.centerVelocity(after,newEye,oldEye,dt,dv),"valid pair across frame counter wrap");
    }
    {
        // Live AFW. AER/native must continue using their paired update.
        for(int xr:{0,1,2,3,4})for(bool afw:{false,true})for(bool flat:{false,true})
        for(bool fixed:{false,true})for(int phase:{-1,0,1}){
            const bool active=afwWeatherView(xr,afw,flat,fixed,phase);
            check(active==(xr==4&&afw&&!flat&&!fixed&&phase<0),"live placement policy");
            check(!active||pairedPhase(xr,flat,afw,phase,0)<0,"distinct simulation paths");
        }
        // Actual left and right positions at rest in the .241 observer trace.
        const float p[2][3]={{45675.58203125f,-368677.75f,7228.2836914f},
                             {45672.47265625f,-368683.3125f,7228.2836914f}};
        struct Block {
            float world[16]{},inverse[16]{},remembered[3]{},observer[4]{};
            float velocity[3]={-143.9258f,282.9962f,19.f},step=.0112634f,history[16]={.1f,42.f};
        };
        for(int side:{0,1})for(unsigned frame:{0u,13389u,0xffffffffu}){
            AfwEmitter live;live.origin=7;live.revision=81;
            live.pair.record(101,4,frame,p[side],p[1-side],100,0xffffffffffffffffull);
            Block base;
            base.world[0]=base.world[5]=base.world[10]=base.world[15]=1;
            base.inverse[0]=base.inverse[5]=base.inverse[10]=base.inverse[15]=1;
            std::memcpy(base.world+12,p[side],12);
            std::memcpy(base.remembered,p[side],12);std::memcpy(base.observer,p[side],12);
            base.observer[3]=.83f;
            for(unsigned reject=0;reject<15;reject++){
                auto attempt=live;auto b=base;
                if(reject==1)attempt.origin++;
                if(reject==2)attempt.revision++;
                if(reject==3)attempt.revision=0;
                if(reject==4)attempt.pair.frame--;
                if(reject==5)attempt.pair.frame++;
                if(reject==6)attempt.pair.simulationTick++;
                if(reject==7)attempt.pair.camera++;
                if(reject==8)attempt.pair.epoch++;
                if(reject==9)std::memcpy(b.observer,p[1-side],12);
                if(reject==10){std::memcpy(b.world+12,p[1-side],12);std::memcpy(b.remembered,p[1-side],12);}
                if(reject==11)b.remembered[1]=0;
                if(reject==12)b.inverse[0]=NAN;
                if(reject==13)attempt.pair.record(101,4,frame,p[side],p[side],100,UINT64_MAX);
                if(reject==14)attempt.pair.record(101,4,frame,p[side],p[1-side],NAN,UINT64_MAX);
                const auto before=b;
                auto apply=[&]{return attempt.center(101,4,frame,UINT64_MAX,7,81,b.world,b.inverse,b.remembered,b.observer);};
                check(apply()==(reject==0),"strict AFW admission");
                if(reject){check(!std::memcmp(&before,&b,sizeof b),"no partial writes on invalid view");continue;}
                auto expected=before;
                for(int k=0;k<3;k++){
                    const float center=float((double(p[0][k])+p[1][k])*.5);
                    expected.world[12+k]=expected.observer[k]=expected.remembered[k]=center;
                    expected.inverse[12+k]=-center;
                }
                check(!std::memcmp(&b,&expected,sizeof b),"center only translations and observer, keep velocity and FOV");
                check(!apply()&&!std::memcmp(&b,&expected,sizeof b),"no double centering");
            }
        }
    }
    std::printf("particle basis: %d failures\n", failures); return failures ? 1 : 0;
}
