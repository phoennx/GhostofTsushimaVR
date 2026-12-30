const assert=require('node:assert/strict');
const fs=require('node:fs'),path=require('node:path'),vm=require('node:vm');
const ui=path.join(__dirname,'../ui');
const noop=()=>{};
let poll,run=false,host=false,release=null,delay=false,fail=false;
const calls=[];
const window={addEventListener:noop,GOTVR_OWNER_DEFAULTS:{values:{}},GoTVRNative:{
  available:true,call:async action=>{
    calls.push(action);
    if(action==='settingsSnapshot'){
      if(delay)await new Promise(done=>{release=done;});
      if(fail)throw Error('Transient settings error');
      return {gameRunning:run||host,profile:'GoTVR',files:{}};
    }
    assert.equal(action,'detectHeadset');
    return {devices:[],services:[],lastSession:{found:false}};
  }
}};
const document={hidden:false,addEventListener:noop,querySelector:()=>({open:false,addEventListener:noop})};
const ctx=vm.createContext({window,document,localStorage:{getItem:()=>null},
  setInterval:(fn,ms)=>{assert.equal(ms,5000);poll=fn;}});
vm.runInContext(fs.readFileSync(path.join(ui,'catalog.js'),'utf8'),ctx);
const app=fs.readFileSync(process.env.GOTVR_TEST_APP||path.join(ui,'app.js'),'utf8').replace(/\r\n/g,'\n');
const i=app.indexOf('  applyConfig();\n  go();'),j=app.lastIndexOf('    setInterval('),k=app.indexOf('},5000);',j);
assert(i>0&&j>i&&k>j);
vm.runInContext(app.slice(0,i)+
  'render=()=>{};notify=()=>{};patchList=()=>[];buildSaved=()=>({});booting=false;'+
  'inst={gameRunning:false,installation:{dir:"game",modInstalled:true,profile:"GoTVR"}};'+
  'window.test={manual:()=>detectNow(false),setProbing:v=>probing=v,setLaunch:v=>preparingLaunch=v,'+
  'install:v=>inst.installation.modInstalled=v,folder:v=>inst.installation.dir=v};'+
  app.slice(j,k+'},5000);'.length)+'\n})();',ctx);
const check=(...expected)=>assert.deepEqual(calls.splice(0),expected);
(async()=>{
  await poll();check('settingsSnapshot','detectHeadset');
  run=true;
  for(let i=0;i<50;++i)await poll();
  assert.equal(calls.filter(x=>x==='detectHeadset').length,0,'Unnecessary discovery while running');
  assert.equal(calls.filter(x=>x==='settingsSnapshot').length,50,'Live settings must still refresh');
  calls.length=0;
  await window.test.manual();check('detectHeadset');
  host=true;run=false;await poll();check('settingsSnapshot');
  host=false;await poll();check('settingsSnapshot','detectHeadset');
  fail=true;run=true;await poll();check('settingsSnapshot');
  fail=false;await poll();check('settingsSnapshot');
  delay=true;run=true;
  const pending=poll();
  await poll();check('settingsSnapshot');
  release();await pending;check();
  delay=false;run=false;document.hidden=true;await poll();check();
  document.hidden=false;window.test.setProbing(true);await poll();check('settingsSnapshot');
  window.test.setProbing(false);window.test.setLaunch(true);await poll();check('settingsSnapshot');
  window.test.setLaunch(false);await poll();check('settingsSnapshot','detectHeadset');
  window.test.install(false);await poll();check('detectHeadset');
  window.test.folder('');await poll();check();
  console.log('PASS background scan pauses in play, settings stay live, manual rescan, exit, overlapping reads, visibility, runtime probe and launch.');
})().catch(e=>{console.error(e);process.exitCode=1;});
