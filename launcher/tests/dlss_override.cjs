// Exercise the catalog and actual INI read, display and diff code without a live game profile.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const read = name => fs.readFileSync(path.join(__dirname,'../ui',name),'utf8');
const c = vm.createContext({window:{}});
for(const file of ['defaults/owner-defaults.js','catalog.js'])vm.runInContext(read(file),c);
const app = read('app.js');
const preset='dlss_preset',latest='dlss_latest_override';
const schema=c.window.GOTVR_SETTINGS.filter(row=>[preset,latest].includes(row.id));
assert.equal(schema.length,2);
for(const d of schema){
  assert.equal(d.category,'Graphics');
  assert.equal(d.section,'gotvr');
  assert.equal(d.file,'gotvr');
  assert.equal(d.key,d.id);
}
const model=schema.find(d=>d.id===preset);
const runtime=schema.find(d=>d.id===latest);
assert.equal(runtime.label,'DLSS runtime override');
assert.equal(runtime.type,'select');
assert.deepEqual(Array.from(runtime.options,x=>x[0]),['1','2','0']);
assert.ok(model.locked({vr_aa:'DLSS',dlss_latest_override:'2'}));
assert.ok(runtime.help.includes('bundled NVIDIA DLSS 310.9.1'));
assert.ok(runtime.help.includes('without a download'));
assert.ok(runtime.help.includes('DLSS/NVIDIA-LICENSE.txt'));
assert.ok(runtime.help.includes('restore the previous DLL'));
assert.doesNotMatch(runtime.help,/internet access|cached copy|checks for a signed/i);
assert.deepEqual(Array.from(model.options,option=>option[0]),['0','10','11','12','13']);
assert.ok(model.locked({vr_aa:'TAA'}));
assert.equal(model.locked({vr_aa:'DLSS'}),'');
Object.assign(c,{schema,owner:c.window.GOTVR_OWNER_DEFAULTS.values, inherited:new Set(),iniData:{},
  same:(a,b)=>a===b,UPSCALING_KEYS:['vr_aa','dlss_quality','fsr_quality'],restoredDesktopGraphics:()=>false});
function extract(start,end){
  const i=app.indexOf(start),j=app.indexOf(end,i);
  assert.ok(i>=0&&i<j);
  vm.runInContext(app.slice(i,j),c);
}
extract('const lc=', 'function ofxrTargets(');
extract('function readSetting(', 'function gameUpscaling(');
extract('function gameUpscaling(', 'function restoredDesktopGraphics(');
extract('function optionsOf(', '// ---------------------------------------------------------------- small UI');
extract('function patchList(', 'const dirty=');
function load(values){
  c.iniData.gotvr={exists:!!values,entries:Object.entries(values||{}).map(([key,value])=>({section:'gotvr',key,value}))};
  c.saved=Object.fromEntries(schema.map(d=>[d.id,c.readSetting(d)]));
  c.draft={...c.saved};
}
const patches=()=>JSON.parse(JSON.stringify(c.patchList(true)));
for(const values of [null,{}, {dlss_quality:'balanced',vr_aa:'DLSS'}]){
  load(values);
  assert.deepEqual(c.saved,{[latest]:'1',[preset]:'0'});
  assert.deepEqual(patches(),[]);
}
for(const [stored,display] of [['j','10'],['K','11'],['l','12'],['M','13'],['2','2'],['F','F'],['17','17'],['10','10']]){
  load({[preset]:stored,[latest]:'0',vr_aa:'DLSS',dlss_quality:'quality'});
  assert.equal(c.saved[preset],display);
  assert.ok(c.optionsOf(model).some(([v])=>v===display));
  assert.deepEqual(patches(),[]);
  c.draft[latest]='1';
  assert.deepEqual(patches(),[{file:'gotvr',section:'gotvr',key:latest,value:'1',id:latest}]);
  assert.equal(c.readSetting(model),display);
}
load({[preset]:'K',[latest]:'2',vr_aa:'DLSS'});
assert.equal(c.saved[latest],'2');
assert.equal(c.saved[preset],'11');
assert.deepEqual(patches(),[]);
c.draft[latest]='0';
assert.deepEqual(patches(),[{file:'gotvr',section:'gotvr',key:latest,value:'0',id:latest}]);
for(const value of ['0','10','11','12','13']){
  load({[preset]:'7'});
  c.draft[preset]=value;
  assert.deepEqual(patches(),[{file:'gotvr',section:'gotvr',key:preset,value,id:preset}]);
}
load({});
c.draft[latest]='0';
assert.deepEqual(patches(),[{file:'gotvr',section:'gotvr',key:latest,value:'0',id:latest}]);
console.log('PASS DLSS model and runtime override, fallback, aliases, custom values, no implicit writes and isolated saves');
