// Real production UI, fixture bridge only: never opens or writes a game INI.
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path');
const {pathToFileURL}=require('node:url');
let pw;try{pw=require('playwright');}catch{pw=require(path.resolve(process.execPath,'../../node_modules/playwright'));}
const ui=path.resolve(process.argv[2]||path.join(__dirname,'../ui'));
(async()=>{
 const fallback=['C:/Program Files/Google/Chrome/Application/chrome.exe','C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe'].find(fs.existsSync);
 const browser=await pw.chromium.launch({headless:true,...(fs.existsSync(pw.chromium.executablePath())?{}:{executablePath:fallback})});
 try{for(const custom of [false,true]){
  const page=await browser.newPage({viewport:{width:1100,height:800}}),errors=[];page.on('pageerror',e=>errors.push(e.message));
  await page.addInitScript(()=>{addEventListener('DOMContentLoaded',()=>{const g=document.getElementById('guide');if(g)g.showModal=()=>{};});});   // the first-start walkthrough has its own test (guide_walkthrough.cjs); here it must not cover the page
  await page.addInitScript(custom=>{
   const listeners=[];window.testCalls=[];
   const values={vr_aa:'DLSS',xr:'4',vr_same_frame:'1',vr_afw:'0',vr_frame_generation:'1',unknown_calibration:'unchanged',...(custom?{cutscene_bars_scale:'2.25',foveated_rendering:'3',vr_lod_fov_fix:'0.5'}:{})};
   const graphics={UpscaleSharpness:custom?'373':'500'};
   const gameConfig=()=>({exists:true,revision:'gfx',entries:Object.entries(graphics).map(([key,value])=>({section:'Graphics',key,value,count:1}))});
   const config=()=>({exists:true,path:'fixture/gotvr.ini',revision:'fixture',entries:Object.entries(values).map(([key,value])=>({section:'gotvr',key,value,count:1}))});
   window.chrome={webview:{addEventListener:(_,fn)=>listeners.push(fn),postMessage:m=>{
    window.testCalls.push(m);let result={};
    if(m.action==='inspect')result={gameRunning:false,installation:{dir:'fixture',gameFound:true,modInstalled:true},candidates:[],payload:{complete:false}};
    if(m.action==='readIni')result=m.args.id==='gotvr'?config():m.args.id==='game'?gameConfig():{exists:false};
    if(m.action==='saveIni'&&m.args.id==='game'){for(const ch of m.args.changes)graphics[ch.key]=ch.value;result={file:gameConfig(),changed:m.args.changes.map(ch=>ch.key),appended:[]};}
    if(m.action==='saveIni'&&m.args.id==='gotvr'){for(const ch of m.args.changes)values[ch.key]=ch.value;result={file:config(),changed:m.args.changes.map(ch=>ch.key),appended:[]};}
    if(m.action==='companions')result={ofxr:{installed:true,version:'v994'}};
    if(m.action==='listIni')result=[];
    setTimeout(()=>listeners.forEach(fn=>fn({data:{id:m.id,ok:true,result}})),0);
   }}};
  },custom);
  await page.goto(pathToFileURL(path.join(ui,'index.html')).href);
  await page.waitForFunction(()=>testCalls.some(c=>c.action==='readIni'));
  await page.evaluate(()=>location.hash='settings');
  await page.locator('[data-category="Picture"]').click();
  assert.equal(await page.locator('#f-vr_frame_generation option[value="3"]').count(),1);
  const moved=['cutscene_bars_scale','foveated_rendering','vr_lod_fov_fix'];
  for(const key of moved)assert.equal(await page.locator('#f-'+key).count(),0,key);
  await page.locator('[data-category="Graphics"]').click();
  for(const key of moved)assert.equal(await page.locator('#f-'+key).count(),1,key);
  if(custom) {
    assert.equal(await page.locator('#f-foveated_rendering').inputValue(),'3');
    assert.equal(await page.locator('#f-vr_lod_fov_fix').inputValue(),'0.5');
  }
  assert.equal(await page.locator('#f-cutscene_bars_scale').inputValue(),custom?'2.25':'1.5');
  assert.equal(await page.locator('#f-cutscene_bars_scale').getAttribute('min'),'1');
  assert.equal(await page.locator('#f-cutscene_bars_scale').getAttribute('max'),'4');
  assert.equal(await page.evaluate(()=>testCalls.filter(c=>c.action==='saveIni').length),0);
  await page.locator('#f-cutscene_bars_scale').fill('1.8');await page.locator('#f-cutscene_bars_scale').blur();
  await page.locator('[data-action="save"]').click();
  await page.waitForFunction(()=>testCalls.some(c=>c.action==='saveIni'));
  assert.deepEqual(await page.evaluate(()=>testCalls.filter(c=>c.action==='saveIni').map(c=>c.args.changes.map(e=>[e.key,e.value]))),[[['cutscene_bars_scale','1.8']]]);
  await page.waitForFunction(()=>!document.querySelector('[data-action="save"]') || document.querySelector('[data-action="save"]').disabled);
  await page.locator('[data-category="Picture"]').click();
  const sharp=page.locator('#f-dlss_sharpness');
  assert.equal(await sharp.getAttribute('type'),'range');
  assert.equal(await sharp.getAttribute('min'),'0');
  assert.equal(await sharp.getAttribute('max'),'1000');
  assert.equal(await sharp.inputValue(),custom?'373':'500');
  await sharp.focus();
  await sharp.press('ArrowRight');
  assert.equal(await sharp.inputValue(),custom?'374':'501');
  assert.equal(await page.locator('output[for="f-dlss_sharpness"]').textContent(),custom?'37.4%':'50.1%');
  await sharp.press('End');
  assert.equal(await sharp.inputValue(),'1000');
  await page.locator('[data-action="save"]').click();
  await page.waitForFunction(()=>testCalls.filter(c=>c.action==='saveIni').length===2);
  assert.deepEqual(await page.evaluate(()=>testCalls.filter(c=>c.action==='saveIni').at(-1).args.changes.map(ch=>[ch.key,ch.value])),[['UpscaleSharpness','1000']]);
  await page.locator('#f-vr_aa').selectOption('FSR');
  assert.equal(await sharp.isDisabled(),true);
  assert.equal(await sharp.inputValue(),'1000');
  assert.deepEqual(errors,[]);await page.close();
 } console.log('PASS: letterbox inherited 1.5, exact live value, Graphics placement for all three VR controls, zero incidental writes, one-key save, interpolation option, native DLSS sharpness, accurate sub-percent value and keyboard editing.');}
 finally{await browser.close();}
})().catch(e=>{console.error(e);process.exitCode=1;});
