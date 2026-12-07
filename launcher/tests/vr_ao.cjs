// Exercise the catalog and actual INI read, display and diff code without a live game profile.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const read = name => fs.readFileSync(path.join(__dirname,'../ui',name),'utf8');
const c = vm.createContext({window:{}});
for(const file of ['defaults/owner-defaults.js','catalog.js'])vm.runInContext(read(file),c);
const app = read('app.js');
const key='vr_ambient_occlusion';
const schema=c.window.GOTVR_SETTINGS.filter(row=>row.id===key);
assert.equal(schema.length,1);
for(const d of schema){
  assert.equal(d.category,'Graphics');
  assert.equal(d.section,'gotvr');
  assert.equal(d.file,'gotvr');
  assert.equal(d.key,d.id);
}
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
assert.deepEqual(Array.from(schema[0].options,x=>x[0]),['0','4']);
for(const profile of [null,{}, {dlss_preset:'K',vr_aa:'DLSS'}]){
  load(profile);
  assert.equal(c.saved[key],'4');
  assert.deepEqual(patches(),[]);
}
for(const value of ['0','4']){
  load({[key]:value,dlss_preset:'K'});
  assert.equal(c.saved[key],value);
  assert.deepEqual(patches(),[]);
  c.draft[key]=value==='0'?'4':'0';
  assert.deepEqual(patches(),[{file:'gotvr',section:'gotvr',key,value:c.draft[key],id:key}]);
}
console.log('PASS AO XeGTAO default for a missing key, no implicit saves, isolated selection and rollback');
