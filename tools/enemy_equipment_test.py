"""Check the production weapon cache using the synthetic inventory from shield_contact_test."""
import argparse
import os
from pathlib import Path
import subprocess


root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--compiler", type=Path, required=True, help="llvm-mingw bin directory or clang++.exe")
parser.add_argument("--source", type=Path, default=root / "mod/src/gotvr.cpp")
parser.add_argument("--out", type=Path, default=root / "build/enemy-equipment")
args = parser.parse_args()
source = args.source.resolve()
game = source.read_text(encoding="utf-8")
out = args.out.resolve()
out.mkdir(parents=True, exist_ok=True)


def production(start, stop):
    first = game.index(start)
    end = game.index(stop, first + len(start))
    return f'\n#line {game.count(chr(10), 0, first) + 1} "gotvr.cpp"\n{game[first:end]}\n'


inventory = (root / "tools/shield_contact_test.cpp").read_text(encoding="utf-8")
cpp = r'''
#include "shield_gadget.h"
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
using u8=uint8_t;
using u32=uint32_t;
using u64=uint64_t;
'''
cpp += inventory[inventory.index("using namespace melee;"):inventory.index("static Shield read(")] + "}\n"
cpp += r'''
namespace fp {static std::atomic<u64> rigEpoch{1};}
static std::atomic<u64> g_simTicks{1000};
static std::atomic<u32> t_tick{1};
static void logf(const char*,...) {}
static int enemyGripRole(u8 *,bool,shield_gadget::PoleLine *line=nullptr,u64=0,bool=false);
static u32 currentThread=1;
static u32 GetCurrentThreadId(){return currentThread;}
static constexpr int NR=3;
static u8 *reg[NR]{};
static u32 regGen[NR]{};
static int regIdx(const u8 *e){
    if(e)for(int i=0;i<NR;++i)if(reg[i]==e)return i;
    return -1;
}
namespace katana_gadget {static constexpr Address gadgetVtableRva=0x1000;}
static Address g_base=native::vtable-katana_gadget::gadgetVtableRva;
namespace part_view {
    static Address effectiveDefinition(const death_fx::Memory&,Address){return 0;}
}
enum class Change {None, Tick, Generation, Scene, Actor, Attachment};
static Change change=Change::None;
static bool safeCopy(void *dst,const void* src,size_t n){
    if(Address(src)==native::item+0xf0){
        switch(change){
        case Change::Tick:++g_simTicks;break;
        case Change::Generation:++regGen[1];break;
        case Change::Scene:++fp::rigEpoch;break;
        case Change::Actor:reg[1]=(u8*)native::other;break;
        case Change::Attachment:native::put(native::item+0x5e8,native::modes);break;
        default:break;
        }
        change=Change::None;
    }
    return native::copy(dst,src,n);
}
'''
cpp += production("struct GripSnapshot {", "// 23 Nov 02:06 (owner:")
cpp += r'''
#line 1 "grip_cache_cases.cpp"
using namespace native;
static u8* en=(u8*)actor;
static constexpr int rightJoint=632;
static void fresh(int slot){
    ++g_simTicks;
    currentThread=1;
    reg[1]=en;
    ++regGen[1];
    setup();
    change=Change::None;
    put(definition+0x330,slot);
    put(names+8*rightJoint,0x26124d93678d8full);
    if(slot!=17 && slot!=9){
        put(held+0x50,1);
        put(held+0x54,0);
        put(item+0xf0,rightJoint);
    }
    reads=0;
}
// The observed slot-48 attacks carry flag 9, hand 0. The point is
// +141.73 in gadget Z, regardless of joint X or the other hand.
static const float poleBounds[]={-5.63f,-6.72f,-126.48f,1.f,5.63f,6.72f,141.73f,1.f};
static const float world[]={0,1,0,0, 0,0,-1,0, -1,0,0,0, 130,2,121,1};
static void armed(int slot=48,bool left=false){
    fresh(slot);
    put(held+0x54,int(left));
    put(held+0x50,left?2:9);
    const int mount=left?joint:rightJoint;
    put(item+0xf0,mount);
    put(definition+0x290,poleBounds);
    put(item+0x150,world);
    put(palette+64*(mount+1)+48,V3{170,3,121});
}
static void expectLine(bool expected){
    shield_gadget::PoleLine line{};
    const int role=enemyGripRole(en,false,&line);
    if(expected){
        check(role==2 && line.slot && len(sub(line.grip,{170,2,121}))<.01f &&
              len(sub(line.tip,{-11.73f,2,121}))<.02f,"native pole in the correct world frame");
    }else check(line.slot==0,"no unverified weapon was exposed");
    const int before=reads;
    currentThread=2;
    for(int j=0;j<12;++j){
        auto copy=line;
        check(role==enemyGripRole(en,true,&copy) && line.slot==copy.slot &&
              !len(sub(line.tip,copy.tip)) && !len(sub(line.grip,copy.grip)) && reads==before,
              "coherent same-tick line with no worker native walk");
    }
    ++g_simTicks;
    check(enemyGripRole(en,true,&line)==-1 && !line.slot && reads==before,"expired weapon cleared");
}
// Single-sword duel. The blade is +Z on the held item, not the line
// through two guessed arm joints. No second sword or shield in this list.
static void katana(){
    constexpr u64 move=0xdbf00989836b4bbfull;
    auto equip=[](u64 id){
        armed(7);
        const float bounds[]={-3.86f,-4.44f,-21.97f,1,3.73f,5.46f,84.79f,1};
        put(definition+0x290,bounds);put(combat+0x570,item);
        put(held,id);put(held+0x50,11);put(held+0x54,0);
        put(item+0x180,170.f);
    };
    auto checkPose=[](bool expected,u64 id){
        shield_gadget::PoleLine blade{};
        const int role=enemyGripRole(en,false,&blade);
        const bool found=role==shield_gadget::Separate && blade.slot==7 &&
            !blade.second && blade.owner==item && blade.attack==id &&
            len(sub(blade.grip,{170,2,121}))<.01f && len(sub(blade.tip,{85.21f,2,121}))<.02f;
        check(expected?found:!blade.slot,"live slot-7 guard, current hand and attack only");
        const int before=reads;
        currentThread=2;
        shield_gadget::PoleLine cached{};
        check(role==enemyGripRole(en,true,&cached) && cached.slot==blade.slot &&
              cached.attack==blade.attack && cached.owner==blade.owner && reads==before,
              "no worker inventory reads or stale katana");
        currentThread=1;
    };
    for(u64 id:{move-1,move,u64(0x70651e10836d1840ull),u64(0x70651e10836d1841ull)}){
        equip(id);checkPose(true,id);
        shield_gadget::PoleLine now{};
        put(item+0x184,11.f);
        const int count0=reads;
        currentThread=2;
        check(enemyGripRole(en,false,&now,id,true)==1 && now.tip.y==2.f && reads==count0,"worker never refreshes inventory");
        currentThread=1;
        check(enemyGripRole(en,false,&now,id,true)==1 && now.tip.y==11.f,"recheck sword at damage in the same tick");
        put(held,id+2);
        check(enemyGripRole(en,false,&now,id+2)==1 && now.attack==id+2,"fresh combo link in same tick");
        put(item+0x38,other);
        check(!enemyGripRole(en,false,&now,id+2,true) && !now.slot,"lost mount cannot reuse pose on hit");
        equip(id);put(held+0x50,9);checkPose(true,id);
        for(int fault=0;fault<14;++fault){
            equip(id);
            switch(fault){
            case 0:put(combat+0x570,sword);break;
            case 1:put(held+0x54,1);break;
            case 2:put(item+0xf4,u8(0));break;
            case 3:put(held+0x50,0);break;
            case 4:put(item+0xf0,joint);break;
            case 5:put(item+0x180,219.f);break;
            case 6:put(item+0x5a8,sword);break;
            case 7:put(item+0x38,other);break;
            case 8:put(item+0x178,NAN);break;
            case 9:put(held,u64(0));break;
            case 10:put(held,~u64(0));break;
            case 11:put(item+0x5e8,modes);break;
            case 12:put(definition+0x290+24,650.f);break;
            case 13:put(item+0xe2,u8(5));break;
            }
            checkPose(false,id);
        }
    }
}
int main(){
    setup();
    put(names+8*570,death_fx::name("r_hand"));
    put(names+8*566,death_fx::name("r_forearm"));
    auto lookup=[](){return enemyForearm((u8*)actor,(const float*)palette,655,570);};
    check(lookup()==566,"alternate hand 570 has a named forearm 566");
    currentThread=2;const auto prior=reads;
    check(lookup()==-1 && prior==reads,"no rig lookup off the game thread");
    currentThread=1;
    put(names+8*564,death_fx::name("r_forearm"));
    check(lookup()==-1,"ambiguous forearm");
    put(names+8*566,0ull);check(lookup()==564,"read the name instead of a guessed offset");
    deny=names+8*564;check(lookup()==-1,"unavailable forearm names");deny=0;
    put(names+8*570,death_fx::name("l_hand"));check(lookup()==-1,"wrong hand on this layout");
    put(names+8*570,death_fx::name("r_hand"));put(rig+0x18,654);
    check(lookup()==-1,"wrong skeleton length");
    katana();
    for(int slot:{15,16,48})for(bool left:{false,true}){
        armed(slot,left);expectLine(true);
        for(Address field:{item+0x150,definition+0x290,actor+0x180,
            palette+64*(1+(left?joint:rightJoint))+48,actor+0x278,item+0x38,held+0x54,item+0xf4}){
            armed(slot,left);deny=field;expectLine(false);
        }
        armed(slot,left);put(item+0x5e8,modes);expectLine(false);
        armed(slot,left);put(item+0x150,0.7f);expectLine(false);
        armed(slot,left);put(item+0x184,75.f);expectLine(false);
        armed(slot,left);put(item+0x180,550.f);expectLine(false);
        armed(slot,left);put(item+0x178,NAN);expectLine(false);
        armed(slot,left);put(item+0x28,Address{});expectLine(false);
        armed(slot,left);put(definition+0x290+24,850.f);expectLine(false);
    }
    armed(8);expectLine(false);
    armed();put(definition+0x290+24,263.39f);
    const Address parts=actor+0x3c00;
    put(definition+0x2b0,parts);put(definition+0x2ba,uint16_t(4));
    put(parts,poleBounds);put(parts+8,-20.15f);
    expectLine(true);
    armed();put(definition+0x290+24,263.39f);
    put(definition+0x2b0,parts);put(definition+0x2ba,uint16_t(4));
    put(parts,poleBounds);put(parts+8,-20.15f);deny=parts;
    expectLine(false);
    for(int slot:{17,8,9,15,16,48,49,70}){
        const int role=slot==70?0:slot==15||slot==16||slot==48?2:1;
        fresh(slot);
        currentThread=2;
        check(enemyGripRole(en,false)==-1 && !reads,"worker cold read");
        Target t{};
        readHeldShield(t,1);
        check(t.shieldPending && !t.shield.item && !reads,"worker shield read is postponed");
        currentThread=1;
        check(enemyGripRole(en,true)==-1 && !reads,"unpublished role distinct from known unknown without reading equipment");
        check(enemyGripRole(en,false)==role && reads>0 && reads<80,"game-thread role read");
        int count=reads;
        currentThread=2;
        for(int i=0;i<256;++i)
            check(enemyGripRole(en,(i&1)!=0)==role && reads==count,"cached worker read");
        ++gripSnapshots[1].revision;
        check(enemyGripRole(en,false)==-1 && reads==count,"worker skips writer");
        ++gripSnapshots[1].revision;
        ++g_simTicks;
        check(enemyGripRole(en,false)==-1 && reads==count,"new tick");
        currentThread=1;
        readHeldShield(t,1);
        check(!t.shieldPending && (t.shield.item!=0)==(slot==17),"pending completes");
        currentThread=2;
        count=reads;
        check(enemyGripRole(en,false)==role && reads==count,"worker sees same tick");
        ++regGen[1];
        check(enemyGripRole(en,false)==-1 && reads==count,"same address, new occupant");
        --regGen[1];
        ++fp::rigEpoch;
        check(enemyGripRole(en,false)==-1 && reads==count,"scene changed");
        --fp::rigEpoch;
        reg[1]=(u8*)other;
        check(enemyGripRole((u8*)other,false)==-1 && reads==count,"address changed");
        if(!role)continue;
        for(Change transition:{Change::Tick,Change::Generation,Change::Actor,Change::Scene,Change::Attachment}){
            fresh(slot);
            change=transition;
            check(!enemyGripRole(en,false),"unstable read was discarded");
            currentThread=2;
            check(enemyGripRole(reg[1],false)==(transition==Change::Attachment?0:-1),"unstable result not published");
        }
        fresh(slot);
        deny=actor+0x278;
        check(!enemyGripRole(en,false),"missing palette");
        deny=0;
        readHeldShield(t,1);
        check(enemyGripRole(en,true)==role,"pose became available");
        put(item+0x5e8,modes);
        readHeldShield(t,1);
        check(!enemyGripRole(en,true) && !t.shield.item,"stow clears role and staged shield");
        fresh(slot);
        put(combat+0x48,33);
        check(!enemyGripRole(en,false) && reads<=5,"invalid count never iterated");
        fresh(slot);
        put(combat+0x48,32);
        for(int i=0;i<32;++i)put(list+i*8,item);
        check(enemyGripRole(en,false)==role && reads<1300,"bounded full-list walk");
    }
    std::printf("Enemy equipment snapshots: %d checks passed\n",checks);
}
'''
fixture = out / "enemy-equipment.cpp"
exe = out / "enemy-equipment.exe"
fixture.write_text(cpp, encoding="utf-8")
compiler = args.compiler.resolve()
if compiler.is_dir():
    compiler = compiler / "clang++.exe"
env = dict(os.environ, TMP=str(out), TEMP=str(out))
subprocess.run([str(compiler), "-std=c++17", "-O2", "-static", "-I" + str(source.parent),
                str(fixture), "-o", str(exe)], check=True, env=env, cwd=out)
subprocess.run([str(exe)], check=True, env=env, cwd=out, timeout=30)
