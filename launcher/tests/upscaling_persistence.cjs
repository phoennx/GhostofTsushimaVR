// The tester saved frame generation after exiting a VR session at 2432 pixels.
// Replay both sources and the production Save/Play builder without writing a real INI.
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path'),vm=require('node:vm');
const ui=fs.readFileSync(process.argv[2]||path.join(__dirname,'../ui/app.js'),'utf8');
const section=(a,b)=>ui.slice(ui.indexOf(a),ui.indexOf(b,ui.indexOf(a)));
const c=vm.createContext({raw:{},schema:[],inherited:new Set(),owner:{},fileOk:()=>true,
  UPSCALING_KEYS:['vr_aa','dlss_quality','fsr_quality'],MODE_KEYS:['xr','vr_same_frame','vr_afw'],modes:{},lc:v=>String(v||'').toLowerCase(),same:(a,b)=>a===b});
c.val=(f,s,k)=>c.raw[f]?.[k];
for(const k of ['vr_aa','dlss_quality','fsr_quality','vr_frame_generation','render_size','render_width','render_height'])
  c.schema.push({id:k,key:k,file:'gotvr',section:'gotvr'});
for(const k of ['AA','UpscaleMethod','UpscaleQuality','FrameGen','AmbientOcclusionQuality','ScreenSpaceReflections'])
  c.schema.push({id:'g_'+k,key:k,file:'game',section:'Graphics'});
c.schema[0].options=[['TAA'],['DLSS'],['FSR']];
vm.runInContext(section('function readSetting(','async function loadSettingsFiles('),c);
vm.runInContext(section('function patchList(', 'const dirty='),c);
const load=()=>{
  c.raw={gotvr:{xr:'4',play_mode:'vr',vr_aa:'DLSS',dlss_quality:'quality',vr_frame_generation:'2',render_size:'2432',render_width:'0',render_height:'0'},
    game:{AA:'4',UpscaleMethod:'0',UpscaleQuality:'3',FrameGen:'2',AmbientOcclusionQuality:'4',ScreenSpaceReflections:'3'}};
  refresh();
};
function refresh(){c.saved=c.buildSaved();c.draft={...c.saved};}
const patch=(forLaunch=false)=>Object.fromEntries(c.patchList(forLaunch).map(e=>[e.key,e.value]));
load();
assert.equal(c.saved.dlss_quality,'quality','desktop profile replaced the displayed VR Quality preset');
assert.equal(c.saved.g_AA,'4','native Graphics must still display actual desktop DLAA');
c.draft.vr_frame_generation='0';
assert.deepEqual(patch(),{vr_frame_generation:'0'},'22:55 frame-generation save copied unrelated DLAA or resolution');
assert.deepEqual(patch(true),{vr_frame_generation:'0'},'no-edit relaunch must use stored VR preset and resolution');
c.draft.dlss_quality='dlaa';
assert.equal(patch().dlss_quality,'dlaa','the user can still deliberately opt into native scaling');
load();Object.assign(c.raw.game,{FrameGen:'0',AmbientOcclusionQuality:'0',ScreenSpaceReflections:'0'});
refresh();assert.equal(c.saved.dlss_quality,'quality','DLAA alone must not overwrite an explicit headset preset');
assert.equal(c.saved.g_AA,'4','actual game settings remain visible');
c.draft.render_size='2880';
assert.deepEqual(patch(),{render_size:'2880'},'independent resolution Save must not import observed AA');
assert.deepEqual(patch(true),{render_size:'2880'},'resolution-only launch must not switch to DLAA');
c.draft.dlss_quality='dlaa';
assert.deepEqual(patch(),{dlss_quality:'dlaa',render_size:'2880'},'explicitly choosing DLAA is supported');
for(const [up,key,mode,aa] of [['DLSS','dlss_quality','dlaa','4'],['FSR','fsr_quality','native','5']]){
  for(const play_mode of ['vr','vr_third']){
    load();Object.assign(c.raw.gotvr,{play_mode,vr_aa:up,[key]:'balanced'});
    Object.assign(c.raw.game,{FrameGen:'0',AmbientOcclusionQuality:'0',ScreenSpaceReflections:'0',AA:aa});
    refresh();assert.equal(c.saved[key],'balanced');assert.deepEqual(patch(true),{});
    c.draft[key]=mode;assert.deepEqual(patch(true),{[key]:mode});
    c.raw.gotvr[key]=mode;refresh();assert.equal(c.saved[key],mode);assert.deepEqual(patch(true),{});
  }
}
load();Object.assign(c.raw.game,{AA:'3',UpscaleMethod:'1',UpscaleQuality:'2'});
refresh();assert.equal(c.saved.dlss_quality,'balanced','external DLSS quality still updates');
assert.deepEqual(patch(true),{dlss_quality:'balanced'});
delete c.raw.gotvr.vr_aa;refresh();c.draft.dlss_quality='performance';
assert.deepEqual(patch(),{vr_aa:'DLSS',dlss_quality:'performance'},'missing upscaler key must accompany a quality edit');
load();Object.assign(c.raw.game,{AA:'3',UpscaleMethod:'1',UpscaleQuality:'2'});c.raw.gotvr.dlss_quality='game';
refresh();assert.deepEqual(patch(true),{},'inherit the native quality across repeat launches');
load();c.raw.gotvr.play_mode='flat';refresh();assert.equal(c.saved.dlss_quality,'dlaa','flat view follows real desktop settings');
assert.deepEqual(patch(true),{},'flat play keeps desktop settings separate from VR');
console.log('PASS tester desktop reset, frame-gen-only save, retained 2432px, independent AA edit, explicit DLAA/Quality, native quality inheritance and flat');
