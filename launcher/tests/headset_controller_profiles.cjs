// Exercise production detection, layout and saved hand placement without a headset or launcher process.
const assert=require('node:assert/strict');
const fs=require('node:fs'),path=require('node:path'),vm=require('node:vm');
const ui=path.resolve(__dirname,'../ui');
const noop=()=>{},prefs=new Map();
const window={addEventListener:noop,GOTVR_OWNER_DEFAULTS:{values:{}}};
const sandbox=vm.createContext({window,document:{addEventListener:noop,querySelector:()=>({addEventListener:noop})},
  localStorage:{getItem:k=>prefs.get(k),setItem:(k,v)=>prefs.set(k,v)}});
vm.runInContext(fs.readFileSync(path.join(ui,'catalog.js'),'utf8'),sandbox);
const app=fs.readFileSync(path.join(ui,'app.js'),'utf8').replace(/\r\n/g,'\n');
const boot=app.indexOf('  applyConfig();\n  go();');
assert.ok(boot>0);
vm.runInContext(app.slice(0,boot)+`
  window.test={decide,scheme,play,controls,syncHandSet,profileName,pimaxPitch,pimaxPanel,handValue,editHand,patchList,
    fromFile:values=>{iniData.gotvr={exists:true,entries:Object.entries(values).map(([key,value])=>({key,value,section:'gotvr'}))};applyConfig();},
    draft:()=>draft,
    session:raw=>{detRaw=raw;det=decide(raw);},
    open:values=>{draft=values;iniData.gotvr={exists:true,entries:[]};}};
})();`,sandbox);
const t=window.test,hs=window.GOTVR_HEADSETS,keys=window.GOTVR_HAND_KEYS;
const session=(system,leftProfile,rightProfile=leftProfile)=>({lastSession:{found:true,system,leftProfile,rightProfile}});
const index='/interaction_profiles/valve/index_controller',vive='/interaction_profiles/htc/vive_controller';
assert.deepEqual([...hs.beyond2.panel],[2560,2560]);assert.deepEqual([...hs.beyond2.hz],[75,90]);
assert.equal(hs.quest2.scheme,'touch2');assert.equal(hs.quest3s.scheme,'touch');
for(const model of ['Bigscreen Beyond 2','Bigscreen Beyond 2e','Beyond_2'])
  assert.equal(window.GOTVR_HEADSET_FROM_NAME(model),'beyond2');
assert.equal(window.GOTVR_HEADSET_FROM_NAME('Bigscreen Beyond'),'');
assert.equal(t.decide({devices:[{name:'Valve Index Controller',vendor:'valve'}]}),null);
assert.equal(t.decide(session('',index)),null);
assert.equal(t.decide({...session('Meta Quest 2',index),devices:[{name:'Meta USB device',vendor:'meta'}]}).id,'quest2');
assert.equal(t.decide({devices:[{name:'Meta USB device',vendor:'meta'}]}),null);
assert.match(t.profileName('/interaction_profiles/meta/touch_controller_quest_2'),/Quest 2/);
t.open({play_mode:'vr',mode:'native'});
const initialDraft=JSON.stringify(t.draft());
for(const choice of ['frame','auto','quest3']){
  prefs.set('gotvr.headset',choice);
  t.session(choice==='frame'?session('Valve Index',index):session('Steam Frame','/interaction_profiles/valve/frame_controller_valve'));
  for(const view of [t.play,t.controls]){
    const html=view();
    if(choice==='quest3')assert.doesNotMatch(html,/Now Playing → VR Controller Settings/);
    else assert.match(html,/VRIK.*Now Playing → VR Controller Settings.*Gamepad.*VR controllers.*Steam Input.*Close the SteamVR dashboard/);
  }
}
assert.equal(JSON.stringify(t.draft()),initialDraft);
prefs.set('gotvr.headset','beyond2');
t.open(Object.assign(Object.fromEntries(keys.map((k,i)=>[k,String(i+1)])),{
  fp_hand_headset:'quest2',fp_hand_set_quest3:'11 12 13 14 15 16',fp_hand_set_index:'20 21 22 23 24 25'}));
t.session(session('Valve Index',index));assert.equal(t.scheme(),window.GOTVR_SCHEMES.steamvr);
assert.equal(t.syncHandSet(),'');assert.equal(t.draft().fp_hand_headset,'quest2');
t.session(session('Bigscreen Beyond 2',index));assert.equal(t.scheme(),window.GOTVR_SCHEMES.index);
assert.match(t.controls(),/Left trackpad/);assert.equal(t.syncHandSet(),'saved');
assert.equal(t.draft().fp_hand_headset,'beyond2_index');assert.equal(t.draft().fp_hand_set_quest2,'1 2 3 4 5 6');
t.draft()[keys[0]]='32';
t.session(session('Bigscreen Beyond 2',vive));assert.equal(t.scheme(),window.GOTVR_SCHEMES.vive);
assert.match(t.controls(),/Left grip \+ left pad click/);
assert.equal(t.syncHandSet(),'start');assert.equal(t.draft().fp_hand_set_beyond2_vive,'11 12 13 14 15 16');
assert.equal(t.draft().fp_hand_set_beyond2_index,'32 21 22 23 24 25');
prefs.set('gotvr.beyondControllers','index');assert.equal(t.syncHandSet(),'saved');assert.equal(t.draft()[keys[0]],'32');
prefs.set('gotvr.beyondControllers','auto');t.session(session('Bigscreen Beyond 2',index,vive));
assert.equal(t.scheme(),window.GOTVR_SCHEMES.steamvr);assert.equal(t.syncHandSet(),'');
prefs.set('gotvr.headset','quest3s');t.draft().fp_hand_set_quest3s='41 42 43 44 45 46';
assert.equal(t.syncHandSet(),'saved');assert.equal(t.draft()[keys[0]],'41');
console.log('PASS: Beyond 2/2e, Quest 2/3S, unrelated SteamVR controllers, existing calibrations, independent Index/wand placements and physical button guides');
// Exercise the real patch list, not just the six fields shown on screen.
const original={fp_hand_headset:'quest3',fp_hand_set_quest3:'20 10 -10 6 5 -1',grip_relative:'1',
  ...Object.fromEntries(keys.map((k,i)=>[k,['20.0','10.0','-10.0','6.0','5.0','-1.0'][i]]))};
Object.assign(window.GOTVR_OWNER_DEFAULTS.values,original);
const changes=()=>[...t.patchList()].filter(c=>c.key.startsWith('fp_hand_')||c.key.startsWith('grip_'));
prefs.set('gotvr.headset','auto');
t.fromFile(original);
t.session(session('Meta Quest 3','/interaction_profiles/oculus/touch_controller'));
assert.equal(t.pimaxPanel(),'');
t.syncHandSet();
assert.equal(changes().length,0);
for(const p of [index,'/interaction_profiles/oculus/touch_controller','']){
  t.fromFile(original);
  t.session(session('Pimax Crystal Light',p));
  assert.match(t.pimaxPanel(),/Pimax \(20&deg;\).*Valve Index \(48&deg;\)/);
  assert.equal(+t.handValue(keys[0]),20);
  assert.equal(changes().length,0); // Neither detection nor drawing settings edits the file.
  assert.equal(t.syncHandSet(),'start');
  assert.equal(t.draft().fp_hand_set_crystal,'20 10 -10 6 5 -1');
  assert.equal(t.draft().fp_hand_set_quest3,original.fp_hand_set_quest3);
  assert.ok(!changes().some(c=>keys.includes(c.key)));
}
const cust='48 14 -17.5 8.5 12 -13';
t.fromFile({...original,fp_hand_set_crystal:cust});
t.session(session('Pimax Crystal Light',index));
assert.equal(t.handValue(keys[0]),'48'); // Do not guess if a saved value was a starting value.
assert.equal(t.handValue(keys[4]),'12');
assert.equal(changes().length,0);
t.editHand(keys[2],'-14');
t.syncHandSet(); // Play after a late auto-detection should not replace the edit.
assert.equal(t.draft().fp_hand_set_crystal,'48 14 -14 8.5 12 -13');
assert.equal(t.draft().fp_hand_set_quest3,original.fp_hand_set_quest3);
t.editHand(keys[0],t.pimaxPitch(false));
assert.equal(t.draft().fp_hand_set_crystal,'20 14 -14 8.5 12 -13');
for(let i=0;i<2;i++)t.editHand(keys[0],t.pimaxPitch(true));
assert.equal(t.draft().fp_hand_set_crystal,'48 14 -14 8.5 12 -13');
assert.ok(!changes().some(c=>c.key.startsWith('grip_')||c.key==='fp_hand_set_quest3'));
// In-game hotkeys only change the live fields. Remember these before switching.
t.draft()[keys[5]]='9.5';
prefs.set('gotvr.headset','quest3');
assert.equal(t.syncHandSet(),'saved');
assert.equal(t.draft().fp_hand_set_crystal,'48 14 -14 8.5 12 9.5');
assert.equal(keys.map(k=>Number(t.draft()[k])).join(' '),original.fp_hand_set_quest3);
prefs.set('gotvr.headset','index');
assert.equal(t.syncHandSet(),'start');assert.equal(t.draft()[keys[0]],'48');
prefs.set('gotvr.headset','crystal');
assert.equal(t.syncHandSet(),'saved');assert.equal(t.draft()[keys[5]],'9.5');
t.fromFile({...original,grip_relative:'0',grip_base_pitch_deg:'14.5',fp_hand_set_crystal:cust});
assert.equal(t.pimaxPitch(false),'14.5');assert.equal(t.pimaxPitch(true),'42.5');
assert.equal(t.draft().grip_relative,'0');
assert.equal(changes().length,0);
t.syncHandSet();
assert.equal(t.draft().fp_hand_set_crystal,cust);
assert.ok(!changes().some(c=>c.key.startsWith('grip_')));
console.log('PASS: Pimax grip pitch, no automatic bias, auto detection, explicit old profiles, Quest, Index and in-game changes preserved');
