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
  window.test={decide,scheme,play,controls,syncHandSet,profileName,draft:()=>draft,
    session:raw=>{detRaw=raw;det=decide(raw);},
    open:values=>{draft=values;iniData.gotvr={exists:true};}};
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
