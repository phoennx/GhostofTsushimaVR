"""27 Nov 2026: the look-at mode's camera steering, compiled from the actual vrinput.h lines.

The game's look-at mode works on the GAME camera; in VR nothing turned that camera to the head. This check
compiles the real steering chain (bow / look-at / catch-up) with plain stand-ins for its inputs and holds:
the look-at steering pushes the right stick the same way the bow's does for the same error, does nothing
inside 1.5 deg, yields to the player's own stick, to the bow and to the game-camera view, and leaves the
catch-up exactly as it was when the mode is not up.
"""
from pathlib import Path
import argparse, subprocess
root = Path(__file__).resolve().parents[1]
p = argparse.ArgumentParser(description=__doc__); p.add_argument('--compiler', type=Path, required=True)
p.add_argument('--output', type=Path, default=root / 'build/tests/look-at-steer')
p.add_argument('--source', type=Path, default=root / 'mod/src/vrinput.h'); a = p.parse_args()
v = a.source.read_text(encoding='utf-8')
start = v.index('    const bool bowSteer = '); end = v.index('    { const u32 bm = blockMask.load()', start)
chain = v[start:end]
assert 'const bool lookSteer = !bowSteer && lookAtNow' in chain and 'else if (lookSteer)' in chain, 'the look-at steering is not in the chain'
src = r'''
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include "scripted_activity.h"
#include "world_ui_pieces.h"
static std::atomic<uint64_t> lookUse{1},lookTgtUse{1},lookTgtConfirm{0},lookConfirmSeq{0};
using u64 = uint64_t; using u32 = uint32_t; using SHORT = short;
struct Pad { SHORT sThumbRX = 0, sThumbRY = 0; };
static SHORT axis(float v) { v = v < -1 ? -1 : v > 1 ? 1 : v; return (SHORT)(v * 32767.0f); }
static float wrap180(float a) { while (a > 180) a -= 360; while (a < -180) a += 360; return a; }
static void logf(const char *, ...) {}
static std::atomic<int> bowHeld{0}, bowWOk{0}, gameYawOk{1}, headYawOk{1};
static std::atomic<bool> g_mythStandoff{false};
static std::atomic<float> bowYawW{0}, bowPitchW{0}, gameYaw{0}, gamePitch{0}, headYawNow{0}, headPitchNow{0};
static std::atomic<u64> bleedUntil{0}, nBowSteer{0}, nLookSteer{0};
static std::atomic<float> lookTgtYawW{0}, lookTgtPitchW{0}; static std::atomic<u64> lookTgtAt{0};   // 29 Nov the target you look at
static float bowPitchSign = 1.0f; static bool catching = false;
static int failures = 0; static void check(bool ok, const char *what) { if (!ok) { failures++; printf("FAIL: %s\n", what); } }
struct In { bool gameCam = false, chordBusy = false, r3Quiet = false, lookAtNow = false; float rs[2] = {0, 0}; float yawOff = 0; u64 now = 1000; };
static Pad run(const In &in) {
    Pad g; const bool gameCam = in.gameCam, chordBusy = in.chordBusy, r3Quiet = in.r3Quiet, lookAtNow = in.lookAtNow; const float rs[2] = {in.rs[0], in.rs[1]}; const float yawOff = in.yawOff; const u64 now = in.now;
''' + chain + r'''
    return g;
}
int main() {
    // the bow's own answer for "30 deg to the left, 10 deg down" - the convention the look-at steering must share
    bowHeld = 1; bowWOk = 1; gameYaw = 20.0f; gamePitch = 0.0f; bowYawW = 50.0f; bowPitchW = -10.0f; In in; Pad b = run(in);
    check(b.sThumbRX < 0 && b.sThumbRY < 0, "negative control: the bow's steering pushes the stick for +30 / -10 (its own self-test's signs)");
    bowHeld = 0; bowWOk = 0;
    // look-at mode up, the head 30 deg left of the game camera and 10 deg below it
    headYawNow = 50.0f; headPitchNow = -10.0f; in.lookAtNow = true; bleedUntil = 0; nLookSteer = 0; Pad l = run(in);
    check(l.sThumbRX < 0 && l.sThumbRY < 0, "look-at: the game camera is pushed toward the head, the same way as the bow's for the same error");
    check(bleedUntil.load() == in.now + 250 && nLookSteer.load() == 1, "every degree it turns goes into the view offset (the bleed window is opened)");
    headYawNow = -10.0f; headPitchNow = 12.0f; l = run(in); check(l.sThumbRX > 0 && l.sThumbRY > 0, "the other way round for the other side");
    headYawNow = 21.0f; headPitchNow = 1.0f; bleedUntil = 0; l = run(in); check(l.sThumbRX == 0 && l.sThumbRY == 0 && bleedUntil.load() == 0, "inside 1.5 deg nothing is pushed");
    headYawNow = 179.0f; gameYaw = -179.0f; headPitchNow = 0.0f; l = run(in); check(l.sThumbRX > 0, "across the +-180 seam it takes the short way (2 deg, not 358)"); gameYaw = 20.0f;
    // it yields
    headYawNow = 50.0f; headPitchNow = -10.0f;
    { In x = in; x.rs[0] = 0.5f; Pad r = run(x); check(r.sThumbRX == 0 && r.sThumbRY == 0, "the player's own right stick wins"); }
    { In x = in; x.gameCam = true; Pad r = run(x); check(r.sThumbRX == 0 && r.sThumbRY == 0, "not in the game-camera view"); }
    { In x = in; x.chordBusy = true; Pad r = run(x); check(r.sThumbRX == 0 && r.sThumbRY == 0, "not while a played stick flick owns the stick"); }
    { g_mythStandoff = true; Pad r = run(in); g_mythStandoff = false; check(r.sThumbRX == 0 && r.sThumbRY == 0, "not in a standoff"); }
    { headYawOk = 0; Pad r = run(in); headYawOk = 1; check(r.sThumbRX == 0 && r.sThumbRY == 0, "not without a head direction"); }
    { bowHeld = 1; bowWOk = 1; bowYawW = 10.0f; bowPitchW = 0.0f; Pad r = run(in); bowHeld = 0; bowWOk = 0; check(r.sThumbRX > 0, "with the bow up the bow's line is steered to (the head is 30 deg the other way)"); }
    // while it is up the catch-up does not fight it; when it is not up the catch-up is exactly as before
    { In x = in; headYawNow = 20.5f; headPitchNow = 0.0f; catching = true; x.yawOff = -20.0f; Pad r = run(x); check(r.sThumbRX == 0, "on the head already: the catch-up does not pull the camera back while look-at mode is up"); }
    { In x; x.lookAtNow = false; catching = true; x.yawOff = -20.0f; headYawNow = 50.0f; Pad r = run(x); check(r.sThumbRX > 0 && r.sThumbRY == 0, "mode not up: the catch-up as before (yaw only, toward the view)"); catching = false; }
    { In x; x.lookAtNow = false; headYawNow = 50.0f; headPitchNow = -10.0f; Pad r = run(x); check(r.sThumbRX == 0 && r.sThumbRY == 0, "mode not up and nothing to catch up: the stick is left alone"); }
    // 29 Nov: with a target you look at, the game camera is steered onto THAT - not onto the head (the tester's run: 9 - 13 deg to go for 40 s)
    { In x; x.lookAtNow = true; gameYaw = 20.0f; gamePitch = 0.0f; headYawNow = 49.0f; headPitchNow = -9.0f; lookTgtYawW = 50.0f; lookTgtPitchW = -10.0f; lookTgtAt = x.now - 50; bleedUntil = 0;
      Pad r = run(x); check(r.sThumbRX < 0 && r.sThumbRY < 0, "a target 30 deg left / 10 deg down of the game camera: steered to it with the player's head nearby");
      check(r.sThumbRX == b.sThumbRX || (r.sThumbRX < 0 && b.sThumbRX < 0), "the same sign as the bow's steering for the same error");
      headYawNow=-40.f;headPitchNow=30.f;r=run(x);
      check(r.sThumbRX>0 && r.sThumbRY>0,"turning away even between render frames releases the camera immediately");
      headYawNow=20.f;headPitchNow=0.f;
      lookTgtYawW = 21.0f; lookTgtPitchW = 0.0f; r = run(x); check(r.sThumbRX <= axis(-0.25f) && r.sThumbRY == 0, "1 deg from the target: still pushed, at the game's stick dead zone at least (0.25) - it arrives");
      ++lookConfirmSeq;r=run(x);
      check(r.sThumbRX==0 && r.sThumbRY==0,"a delayed publication from before A cannot steer after A");
      lookTgtConfirm=lookConfirmSeq.load();++lookUse;r=run(x);
      check(r.sThumbRX==0 && r.sThumbRY==0,"a previous survey cannot publish over a new one");
      lookTgtUse=lookUse.load();
      lookTgtYawW = 20.5f; r = run(x); check(r.sThumbRX == 0 && r.sThumbRY == 0, "inside 0.8 deg of the target nothing is pushed");
      lookTgtYawW = 25.0f; lookTgtAt = x.now - 100; headYawNow = 20.2f; headPitchNow = 0.0f; r = run(x); check(r.sThumbRX == 0 && r.sThumbRY == 0, "a target not published for 100 ms is not steered to (the head's direction decides again)");
      lookTgtAt = 0;
      headYawNow=22.f; headPitchNow=-2.f; r=run(x);
      check(r.sThumbRX<=axis(-.25f) && r.sThumbRY<=axis(-.25f),"a small turn reaches the game above its stick dead zone");
      // Sweep away from a confirmed or unconfirmed marker. No other marker
      // needs to be visible yet. Exercise render/pad updates at different rates.
      bool reached=true;
      for (const int hz : {24,30,36,40,45,60,72,80,90,100,120,144}) {
          for (int dir : {-1,1}) {
              x.now=2000;gameYaw=0;gamePitch=0;lookTgtYawW=0;lookTgtPitchW=0;
              for(int k=0;k<=hz*2;++k){
                  x.now=2000+1000*k/hz; headYawNow=dir*std::fmin(52.f,60.f*k/hz); headPitchNow=dir*std::fmin(12.f,15.f*k/hz);
                  lookTgtAt=k<hz/2 ? x.now : 0;
                  r=run(x);
                  if(k>hz/4 && k<hz/2)reached &= r.sThumbRX*dir<=0 && r.sThumbRY*dir>=0;
                  gameYaw=gameYaw.load()-105.f/hz*(r.sThumbRX/32767.f);
                  gamePitch=gamePitch.load()+90.f/hz*(r.sThumbRY/32767.f);
              }
              reached &= fabsf(gameYaw.load()-52*dir)<1.6f && fabsf(gamePitch.load()-12*dir)<1.6f;
          }
      }
      check(reached,"pad feedback follows the gaze both ways without a pause when a stale point lingers or leaves the screen"); }
    printf("look-at steering: %d failures\n", failures); return failures ? 1 : 0;
}
'''
out = a.output; out.mkdir(parents=True, exist_ok=True); (out / 'test.cpp').write_text(src, encoding='utf-8')
exe = out / 'test.exe'
subprocess.run([str(a.compiler / 'clang++.exe'), '-std=c++17', '-O0', '-w', '-static', f'-I{root / "mod/src"}', str(out / 'test.cpp'), '-o', str(exe)], check=True)
subprocess.run([str(exe)], check=True)
