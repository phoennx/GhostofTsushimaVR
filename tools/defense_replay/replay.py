"""Compile the GoTVR defense replay fixture against a local source tree.

Only isolated functions and headers are compiled. No game or mod is launched.
Use --historical exclusively for diagnostic comparisons with older sources.
"""
from pathlib import Path
import argparse
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent


def make_replay(p, tag, strict):
    s = (p / 'gotvr.cpp').read_text(encoding='utf-8-sig')
    h = (p / 'combat_contact_identity.h').read_text(encoding='utf-8-sig')
    required = ['matchesIntercept', 'struct AttackOwner', 'movingPass', 'struct DefenseHistory',
                'struct DeferredTouch', 'motionAt(', 'bool settledOffer(']
    entry_points = ['resolvedParryOpen(', 'const bool originalCut=!trainingPhysical',
                    'static void guardedSignal(u8 *at,']
    if strict and (any(arg not in h for arg in required) or any(arg not in s for arg in entry_points)):
        raise ValueError("Current defense code is missing. For older source comparisons pass --historical.")
    # Extract production functions directly. Keep fixture code isolated.
    def part(start,stop='\n'):
        i=s.find(start)
        j=s.find(stop,i+len(start))
        if i<0 or j<0: raise ValueError("Missing source anchor: "+repr(start if i<0 else stop))
        return '\n#line %d "gotvr.cpp"\n%s\n'%(s.count('\n',0,i)+1,s[i:j])
    def fn(start):
        i=s.find(start)
        if i<0: raise ValueError("Missing function: "+repr(start))
        j=s.index('{',i)
        depth=1
        for match in re.finditer(r'(?s:/\*.*?\*/)|//[^\n]*|"(?:\\.|[^"\\])*"|[{}]',s[j+1:]):
            if match[0]=='{':depth+=1
            if match[0]=='}':depth-=1
            if not depth:return '\n#line %d "gotvr.cpp"\n%s\n'%(s.count('\n',0,i)+1,s[i:j+1+match.end()])
        raise ValueError(start)
    inc_path = p/'adult_intercept_game.inc'
    inc = inc_path.read_text(encoding='utf-8-sig') if inc_path.is_file() else ''
    if strict and not inc: raise ValueError("Missing adult_intercept_game.inc")
    failed_guard = 'static bool failedGuardCarry(' in s
    request_start = ('if(!trainingPhysical && !kill && !kind && !shieldSlot && src && !strcmp(src,"katana") &&'
                     if failed_guard else
                     'if (!trainingPhysical && src && !strcmp(src,"katana") && ordinaryParryProtected(i,touchedAt,stroke,"request"))')
    lines=[
    '#define TAG "'+tag+'"',
    '#define NEW '+str(int('matchesIntercept' in h)),
    '#define OWNER '+str(int('struct AttackOwner' in h)),
    '#define RESOLVED '+str(int('resolvedParryOpen(' in s)),
    '#define MOVING '+str(int('movingPass' in h)),
    '#define HISTORY '+str(int('struct DefenseHistory' in h)),
    '#define MOTION_PROOF '+str(int('motionAt(' in h and 'struct DeferredTouch' in h)),
    '#define SETTLED_OFFER '+str(int('bool settledOffer(' in h)),
    '#define DEFENSIVE_LIFT '+str(int('defensive_raise::measure(' in s)),
    '#define TURN_BRIDGE '+str(int('Time previousMovingPass=' in h)),
    '#define APPROACH_WAIT '+str(int('Time approachWait=' in h)),
    '#define GUARD_PROBE '+str(int('bool guardProbe=' in h)),
    '#define GUARD_EXIT '+str(int('defensive_raise::guardExit(' in s)),
    '#define BLUE_PASS '+str(int('bool blueProbe=' in h)),
    '#define APPROACH_SPEED '+str(int('static bool fastIncomingSteel(' in inc)),
    '#define SIGNAL_GUARD '+str(int('static void guardedSignal(u8 *at,' in s)),
    '#define LANDED_PROOF '+str(int('const bool originalCut=!trainingPhysical' in s)),
    '#define STRICT '+str(int(strict)),
    '#include "combat_style.h"' if (p/'combat_style.h').is_file() else '',
    '#include "stubs.h"',
    'static void comboEndByParry(u8 *own,u64 occurrence=0);' if 'comboEndByParry(u8 *own,u64 occurrence=0)' in s else '',
    part('struct AK { u8 *own;'),
    fn('static int kindOf(u8 *own, u64 *atkOut = nullptr)'),
    part('struct Ph { u8 *own;'),
    part('static int phase(u8 *own, u64 *sinceStart = ','// GPTHANDOFF: conservative threat gate'),
    '} // gtr',
    '#include "guard_focus.h"\nstatic guard_focus::Read replayFocus=guard_focus::Read::Unknown;static guard_focus::Read guardFocus(u8*,bool=false){return replayFocus;}'
    'static guard_focus::Read outgoingGuardFocus(u8*){return replayFocus;}'
        if 'guard_focus::noRun(' in s else '',
    'static int parryEngine=5;',
    inc[inc.index("static bool adultBladeDefense("):inc.index("\n}",inc.index("static combat_contact::AttackOwner adultAttackOwner("))+2] if inc else 'static bool adultBladeDefense(const u8*){return true;}',
    'static bool perfectGuardAllowed(u8*,u64);',
    fn('static bool ppCutOk(u8 *en) {'),
    fn('static bool parryOpen(const u8 *en,'),
    part('static gdg::ParOpen g_parOpen;', 'static int g_atkInvuln'),
    fn('static bool parryTurns(const u8 *att,'),
    part('static combat_contact::AttackBook observedAttacks;', 'static DefStream g_defStream;'),
    part('struct CtRec {', '// 30 Nov 13:57 (combat_policy::impactOwner)'),
    fn('static void readCommittedDefense(u8 *att,u64 now) {'),
    part('static int g_dodgeNoHitMs ='),
    fn('static dodge_recovery::Cycle playerDodgeCycle()'),
    fn('static bool dodgeProtected(u64 touched)'),
    part('struct BladeDelivery {','static blade_clash::GuardKey currentGuardKey('),
    fn('static bool ordinaryParryProtected('),
    '\n'.join([
        '#include "failed_defense.h"',
        'static std::atomic<u64> g_drawnAt{0};',
        part('static u8 *hitAtt = nullptr;'),
        part('static failed_defense::Receipt failedGuards['),
        (part('static failed_defense::Interrupted interruptedMotion[') + '\n' +
         fn('static bool interruptedPass(')) if 'static bool interruptedPass(' in s else '',
        fn('static bool failedGuardCarry('),
    ]) if failed_guard else '',
    fn('static bool resolvedParryOpen(') if 'resolvedParryOpen(' in s else '',
    fn('static bool comboBlocksDelivery('),
    fn('static u64 recImpact('),
    fn('static bool blowDueRec(const CtRec *r,'),
    fn('static bool adultDefenseBlocks(u8 *en, u64 now) {'),
    'static void deflectFeedback(u8*,const float*,u64){} static bool noDefDropFor(int){return false;} static bool windupOpenFor(int,u64){return true;}',
    'static void request(int i,float,bool kill,int kind,const char* src,const float* ctc,u64 stroke,u64 touchedAt,u64 physicalBegan,int shieldSlot,const int*,windup_cut::Stamp) { ++releasedCount; releasedPass=stroke;releasedAt=touchedAt; replaySeen=releasedTouch; if(!replayDefense)return; BladeDelivery context(stroke,touchedAt);replayRefused=true;const bool trainingPhysical=false;const u64 feedbackAt=touchedAt;',
    part(request_start, 'if (!trainingPhysical && pcMode == 0 && !ppCut && !strcmp(src, "katana") && reg[i] && reg[i] == defAtt'),
    part('const bool replayed=ppCut &&') if 'const bool replayed=ppCut &&' in s else 'const bool replayed=false;',
    'replayBonus=ppCut && perfectGuardAllowed(reg[i],replayed?feedbackAt:GetTickCount64());',
    'replayRefused=false; }',
    'static void recordedQuery(u8* en,u64 attack,int got,u64 stroke){',
    'physicalStroke.store(stroke);fixturePass.store(stroke);TestQuery c{en,attack};c.defendingPass=stroke;',
    part('if (!g_playFlat && c.ninj && (got == 9 || got == 10 || got == 11))', '// 0.18.98 (session 38:'),
    '}',
    part('struct InterceptQueue {','static std::atomic<int> swingArmed'),
    '\n'.join([
        'static Req queuedContact(const combat_contact::BladePass &physicalPass,contact::Input& body,u64 now,u64 touchTick,u64 publishedStart,bool targetingLesson=false,int j=0){',
        'Req R{};auto *h=&body;int k=0;struct {u64 swingBeganAt;} intent{publishedStart};',
        ('const bool recovered=false;'+part('const bool ownsStroke=h[k].stroke && physicalPass.id==h[k].stroke &&','bool checkBrush=')+
         part('R.physicalBegan=recovered ?',' R.mult = (dmgMin')) if 'R.physicalBegan=recovered ?' in s else
         part('R.physicalBegan=(h[k].stroke && physicalPass.id==h[k].stroke &&',' R.mult = (dmgMin'),
        'return R;}',
        'static void deliverQueued(InterceptQueue &intercepts,Req *q,u64 tq){uptime=tq;for(int k=0;k<1;++k){',
        part('if(regGen[q[k].i]!=q[k].gen) continue;', '// 0.18.99 (owner:'),
        part('request(q[k].i, q[k].mult, q[k].kill != 0, q[k].kind, "katana"', '; }'),
        ';}}'
    ]) if 'motionAt(' in h and 'struct DeferredTouch' in h else '',
    '\n'.join([
        'namespace eg {static u64 landedStamp=0;static void parryHitLanded(int,u8*,u32,u64,u64 stamp){landedStamp=stamp;}}',
        'namespace fragments {static bool prepareCounter(int,u32,u64,const float*,u64){return true;}}',
        'static float fixtureHealth=100; static float rdF(const u8*){return fixtureHealth;}',
        'static bool landedCut(int i,const char *src,u64 stroke,u64 touch,bool damage){',
        'const bool kill=false,recOnly=false,egSend=false,trainingPhysical=false;u8 *en=reg[i];const float *ctc=nullptr;',
        'const BladeDelivery proof(stroke,touch);eg::landedStamp=0;fixtureHealth=100;',
        part('const bool originalCut=!trainingPhysical', 'if (rdF(hero + 0x1974) <= 0.0f)'),
        part('const bool counterPrepared=!g_playFlat &&', 'if (cbtMode == 2 && oHitProc && !forceMsg)'),
        'if(damage)fixtureHealth-=5;return counterPrepared;}'
    ]) if 'const bool originalCut=!trainingPhysical' in s else '',
    '\n'.join([
        'namespace delivery {',
        # Exercise the real hand-off and the final strike gate without the
        # native game tick, combat animations, engine damage or AI planning.
        'static unsigned attempts;static bool allowed;static combat_contact::DeferredTouch seen{};',
        'static u64 calledAt,calledStroke;static bool archerRole(u8*){return false;}',
        'static unsigned nInvuln[4];static bool comboFreeEnemy(u8*){return false;}',
        'static int khotunImpactProtection(u8*,u64){return 0;}',
        'static bool childDefenseBlocks(const CtRec*,u64,u64,u64){return false;}',
        'static bool strike(int i,float,bool kill,int kind,const char *src){',
        'const bool egSend=false,trainingPhysical=false;auto *en=reg[i];',
        '++attempts;allowed=false;calledAt=deliveringTouch;calledStroke=deliveringStroke;seen=releasedTouch;',
        part('if (!trainingPhysical && !egSend && src && (!strcmp(src,"katana")', '// A rejected/guarded hit never consumes'),
        'return allowed=true;}',
        'namespace eg {struct Flurry {u8* enemy=nullptr;bool eligible=false,countOnly=false;Flurry(int,bool){}void rememberCounter(bool,float){}void delivered(bool,float){} };}',
        part('struct Pend { int i = -1; float mult = 1;'),
        'namespace gdw {',
        part('struct HeldBlow { int i = -1;', 'static int judge(int i, int kind, u64 contactAt, bool *rewritten)'),
        'static int nHold;static void sample(){} static int judge(int,int,u64,bool*){return gdg::V_HIT;} }',
        'static void save(const Req& h0,bool guard,int assistDelayMs=200){',
        'const int i=h0.i,kind=h0.kind;float mult=h0.mult;const bool kill=h0.kill; const char *src="katana";',
        'const float *ctc=nullptr; const u64 cAt=uptime,stroke=h0.stroke,feedbackAt=h0.touchedAt,physicalBegan=h0.physicalBegan,now=uptime;',
        'const auto window=h0.window;const bool resume=false;eg::Flurry flurry(i,false);if(guard){',
        part('if (!resume && gdw::held.i < 0) { gdw::HeldBlow &h =','// Coalesce duplicates of this very contact only.'),
        'return;}',
        part('pend.window=window;' if 'pend.window=window;' in s else 'pend.deferred=releasedTouch.forPass(', 'assistUntil = now +'),
        '}',
        fn('static void assistTick() {'),
        fn('static void gdwHeldTick() {'),
        '}'
    ]) if 'const bool originalCut=!trainingPhysical' in s else '',
    '\n'.join([
        '#include "adult_intercept.h"',
        '#include "impact_guard.h"' if (p/'impact_guard.h').is_file() else '',
        'static int pcPhysMs=400,guardPoseGraceMs=120;',
        inc[inc.index('static u64 adultGuardFollowMs()'):inc.index('static struct AdultGuard {')],
        ('static u64 qpcMs(){return uptime;}\n'+inc[inc.index('static struct AdultGuard {'):
           inc.index('\n}',inc.index('static bool fastIncomingSteel('))+2])
            if 'static bool fastIncomingSteel(' in inc else '',
        inc[inc.index('struct GuardPollTrace {'):inc.index('// Only transitions for the same attack')]
            if 'struct GuardPollTrace {' in inc else '',
        fn('static void guardedSignal(u8 *at,const adult_intercept::Swing &swing,'),
    ]) if 'static void guardedSignal(u8 *at,' in s else '',
    'struct Flurry {',
    part('struct PendingCounter {', 'void rememberCounter('),
    '};',
    fn('static bool ordinaryDamageGateEnabled() {'),
    'static bool caller(contact::Input& h0,const combat_contact::BladePass& physicalPass,u64 touchTick,int aph,bool heavy=false,bool targetingLesson=false,float hv9=7.f,int j=0,combat_contact::LateIntercept *candidate=nullptr){',
    'auto *h=&h0;int k=0;uptime=touchTick;bool checkBrush=false,checkBluePass=false,checkDefensePass=false,meleeWu=true,wOk=false;float bladeGapCm=-1,wD=-1,swingLungeMinSpeed=4.f;',
    part('const bool defender = !heavy && !targetingLesson','// 0.18.91'),
    part('        combat_contact::LateIntercept intercept{};','            if(incomingMelee' if '            if(incomingMelee' in s else '            if (paired) {'),
    'if(candidate)*candidate=intercept;return paired||brush;}return false;}',
    'namespace eg {using Flurry=::Flurry;}',
    fn('static void publishNativeParryTurn() {'),
    '\n'.join([
        '#include "defensive_raise.h"' if 'defensive_raise::measure(' in s else '#include "attack.h"',
        'namespace gtr {static float parryViewDeg=90.f,viewAngle=0.f;static float viewOffDeg(u8*){return viewAngle;}',
        fn('static bool adultGuardView(u8 *att){'),
        '}',
        'static int parryOn=1;' if 'bool guardProbe=' in h else '',
        fn('static void noteIncomingDamage(u8* actor,u64 tick,u64 pass') if 'bool guardProbe=' in h else '',
        fn('static bool interruptedGuard(') if 'bool guardProbe=' in h else '',
        'static bool approachCaller(combat_contact::LateIntercept& result, contact::Input& input, const combat_contact::BladePass& physicalPass,',
        '   u64 touchTick,float hv9,float atCm,float bladeGapCm,int j=0,bool heavy=false,atk::Intent intent={},u64 sampleAge=0,float upright=72.f){',
        'auto *h=&input;int k=0;uptime=touchTick;const bool parryOn=true,targetingLesson=false;',
        'atk::Cfg acfg;acfg.minTravelCm=14.f;melee::V3 gd{},tip{6,18,upright};',
        'bool checkBrush=false,checkDefensePass=false,incomingMelee=false;u64 previousOpeningAt=0,previousOccurrence=0;u64 wdef=0,wu=0,windupBegan=0;const u64 now=intent.lastNow+sampleAge;',
        'const int aph=gtr::phase(reg[j],&wu,nullptr,&wdef,&windupBegan);const bool meleeWu=gtr::isMeleeDef(wdef);',
        'const bool wOk=false;const float wD=-1,swingLungeMinSpeed=4.f,clashCm=18.f;',
        'combat_contact::LateIntercept guardProbe{};const bool ownsStroke=h[k].stroke && physicalPass.id==h[k].stroke && physicalPass.recognizedPass && !physicalPass.rearmed;' if 'bool guardProbe=' in h else '',
        part('const bool defender = !heavy && !targetingLesson','// 0.18.91'),
        part('const u64 tpo = GetTickCount64(); bool parriedOpen = resolvedParryOpen(',';\n'),
        ';',part('const bool firstThreat=checkBrush' if 'const bool firstThreat=checkBrush' in s else 'incomingMelee=checkBrush','            const bool inAtk ='),
        '\n'.join([
            part('const bool stoppedCut=defender', '            if (prot)'),
            part('// A body may enter reach before' if 'const bool classicLift=' in s else 'if(firstThreat && (stoppedCut', '                        // Keep a real plate impact'),
            part('if((carry || rising) && !starting' if 'bool risingProbe=' in h else 'if(carry && !starting && !(firstThreat && lift.raised))','else if(h[k].shieldSlot)')+'else ' if 'bool guardProbe=' in h else '',
            'return true;}}}'
        ]) if 'defensive_raise::measure(' in s else '',
        part('        combat_contact::LateIntercept intercept{};', '                        if(heel){'),
        'if(heel)return true;}}}',
        part('const bool bodyOrArm=!shield', '            if (paired) {') if 'bool guardProbe=' in h else '',
        'if(paired||brush)return true;}result=intercept;return false;}',
        'namespace gtr::oz { static float minSpeed=3.f; }',
        'static void recordCrossing(int j,float avg,float ang,u64 stroke,u64 ts,combat_contact::BladePass physicalPass={}){',
        'bool woodenLesson=false;float defenseCrossDeg=20.f;physicalStroke.store(stroke);',
        part('if(!woodenLesson && avg>=gtr::oz::minSpeed && ang>=defenseCrossDeg &&',
             '                    if (fresh) { clashSwing = g_lastSwingAt.load();'),
        '}'
    ]) if 'Time approachWait=' in h else '',

    '#define REDIRECT_TEST '+str(int('struct LiftReview {' in s)),
    '\n'.join([
        '#include "melee.h"',
        'namespace redirect {',
        'static bool already=false; static bool bladeClaimed(int,u64){return already;} static bool bladeStepActive(){return false;}',
        'static melee::Core core{}; static combat_contact::BladePass physicalPass{}; static atk::Intent intent{}; static atk::Cfg acfg{};',
        'static std::atomic<u64> g_simTicks{0}; static std::atomic<u32> g_consumedLocalOrigin{1}; static u8* clashAtt=nullptr; static u64 clashAt=0; static u8* defAtt=nullptr; static u64 defAt=0;',
        part('struct LiftReview {','static int vrBlade('),
        '}'
    ]) if 'struct LiftReview {' in s else '',
    '#include "cases.h"',
    '#include "matrix.h"',
    ]

    return '\n'.join(lines)


def fingerprint(replay, source):
    """Hash the selected source blocks and local headers without path-specific metadata."""
    digest = hashlib.sha256()
    seen = set()
    def feed(name, text):
        if name in seen: return
        seen.add(name)
        digest.update(name.encode()+b'\0'+text.encode()+b'\0')
        for child in re.findall(r'(?m)^\s*#include\s*"([^"]+)"', text):
            if child in seen: continue
            path = ROOT/child
            if not path.is_file(): path = source/child
            feed(child, path.read_text(encoding='utf-8-sig'))
    feed('replay.cpp', replay)
    return digest.hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Local directory containing mod/src, or mod/src itself")
    parser.add_argument("--cc", default=os.environ.get("CXX"), help="clang++ or g++ path (defaults to CXX or PATH)")
    parser.add_argument("--tag", default="current", help="Identifier in test output")
    parser.add_argument("--historical", action="store_true", help="Compare earlier releases and report diagnostic gaps without failing on those gaps")
    args = parser.parse_args()
    if not re.fullmatch(r'[._a-zA-Z0-9-]{1,48}', args.tag):
        parser.error("Only letters, digits, dots, underscores and hyphens allowed in --tag")
    p = args.source.resolve()
    if not (p/'gotvr.cpp').is_file(): p = p/'mod/src'
    cc = shutil.which(args.cc) if args.cc else (shutil.which('clang++') or shutil.which('g++'))
    if not cc: parser.error("C++ compiler not found. Use --cc to specify clang++ or g++.")
    try:
        replay = make_replay(p, args.tag, not args.historical)
    except (OSError, ValueError) as err:
        parser.error(str(err))
    with tempfile.TemporaryDirectory(prefix='defense-', dir=ROOT) as scratch:
        work = Path(scratch)
        source = work/'replay.cpp'
        exe = work/('replay.exe' if os.name=='nt' else 'replay')
        source.write_text(replay, encoding='utf8')
        env = dict(os.environ, TMP=scratch, TMPDIR=scratch, TEMP=scratch)
        env['PATH'] = str(Path(cc).parent)+os.pathsep+env.get('PATH','')
        # No game code is linked outside the extracted blocks and listed headers.
        command = [cc, '-std=c++17', '-O0', '-fno-strict-aliasing', '-I', str(ROOT), '-I', str(p), str(source), '-o', str(exe)]
        compiled = subprocess.run(command,cwd=work,env=env)
        if compiled.returncode: return compiled.returncode
        print('Replay SHA-256', fingerprint(replay, p), flush=True)
        result = subprocess.run([str(exe)],cwd=work,env=env,timeout=60)
        return result.returncode


if __name__ == "__main__":
    sys.exit(main())
