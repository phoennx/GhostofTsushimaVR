// Production UI with synthetic settings only; no real launcher, game or INI.
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path');
const {pathToFileURL}=require('node:url');
let pw;try{pw=require('playwright');}catch{pw=require(path.resolve(process.execPath,'../../node_modules/playwright'));}
(async()=>{
 const fallback=['C:/Program Files/Google/Chrome/Application/chrome.exe','C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe'].find(fs.existsSync);
 const browser=await pw.chromium.launch({headless:true,...(fs.existsSync(pw.chromium.executablePath())?{}:{executablePath:fallback})});
 try{
  const page=await browser.newPage(),errors=[];page.on('pageerror',e=>errors.push(e.message));
  await page.addInitScript(()=>{addEventListener('DOMContentLoaded',()=>{const g=document.getElementById('guide');if(g)g.showModal=()=>{};});});   // the first-start walkthrough has its own test (guide_walkthrough.cjs); here it must not cover the page
  await page.addInitScript(()=>{
   const listeners=[];window.calls=[];window.running=false;
   const record=(section,values)=>({exists:true,path:'fixture/'+section,revision:'1',entries:Object.entries(values).map(([key,value])=>({section,key,value,count:1}))});
   window.files={gotvr:record('gotvr',{xr:'4',play_mode:'vr',vr_same_frame:'1',vr_afw:'0',vr_aa:'dlss',dlss_quality:'quality',vr_runtime:'auto',cutscene_bars_scale:'1.5'}),game:record('Graphics',{VSync:'4',TextureQuality:'3',ShadowQuality:'3',DOFQuality:'3',AA:'3',UpscaleMethod:'1',UpscaleQuality:'3'})};
   window.changeGame=(key,value)=>{files.game.entries.find(e=>e.key===key).value=value;files.game.revision=String(+files.game.revision+1);window.dispatchEvent(new Event('focus'));};
   window.chrome={webview:{addEventListener:(_,fn)=>listeners.push(fn),postMessage:m=>{
    calls.push(m);let result={};
    if(m.action==='inspect')result={gameRunning:running,installation:{dir:'fixture',profile:'GoTVR',gameFound:true,modInstalled:true},candidates:[],payload:{complete:false}};
    if(m.action==='readIni')result=files[m.args.id]||{exists:false};
    if(m.action==='settingsSnapshot')result={gameRunning:running,profile:'GoTVR',files:{...files,cheeky:{exists:false},ofxr:{exists:false},'ofxr-profile':{exists:false},'ofxr-host':{exists:false}}};
    if(m.action==='saveIni'){
     const file=files[m.args.id];
     if(file.revision!==m.args.revision){setTimeout(()=>listeners.forEach(fn=>fn({data:{id:m.id,ok:false,error:{code:'changed',message:'Changed outside launcher'}}})),0);return;}
     for(const change of m.args.changes){const old=file.entries.find(e=>e.key===change.key);if(old)old.value=change.value;else file.entries.push({...change,count:1});}
     file.revision=String(+file.revision+1);
     if(m.args.id==='gotvr'){
      window.assertGraphicsRevision=m.args.graphicsRevision===files.game.revision;
      const get=k=>file.entries.find(e=>e.key===k)?.value;
      const put=(k,v)=>{files.game.entries.find(e=>e.key===k).value=v;};
      const up=get('vr_aa').toLowerCase(),q=get(up==='fsr'?'fsr_quality':'dlss_quality');
      const nativeAA=q==='dlaa'||q==='native';
      put('UpscaleMethod',nativeAA?'0':up==='dlss'?'1':up==='fsr'?'2':'0');
      put('AA',nativeAA?(up==='dlss'?'4':'5'):'3');
      const quality=['ultra_performance','performance','balanced','quality'].indexOf(q);
      if(quality>=0)put('UpscaleQuality',String(quality));
      put('VSync','0');files.game.revision=String(+files.game.revision+1);
     }
     result={file,changed:[],appended:[]};
    }
    if(m.action==='listIni')result=[];
    const data=JSON.parse(JSON.stringify(result));const deliver=()=>listeners.forEach(fn=>fn({data:{id:m.id,ok:true,result:data}}));
    if(m.action==='settingsSnapshot'&&window.holdSnapshots)window.releaseSnapshot=deliver;else setTimeout(deliver,0);
   }}};
  });
  await page.goto(pathToFileURL(path.join(__dirname,'../ui/index.html')).href+'#settings');
  await page.waitForFunction(()=>document.querySelector('[data-key="vr_aa"]'));
  await page.evaluate(()=>location.hash='settings');
  await page.locator('[data-category="Picture"]').click();
  assert.equal(await page.locator('#f-vr_aa').inputValue(),'DLSS');
  assert.equal(await page.locator('#f-dlss_quality').isDisabled(),false);
  await page.locator('[data-category="Graphics"]').click();
  // Every native graphics row uses the current snapshot, including locked rows.
  // Populate all of them as though the original game launcher wrote the profile.
  await page.evaluate(()=>{
    for(const d of GOTVR_SETTINGS.filter(d=>d.file==='game'))if(!files.game.entries.some(e=>e.key===d.key))
      files.game.entries.push({section:'Graphics',key:d.key,value:d.type==='display'?'0':'1',count:1});
    files.game.revision=String(+files.game.revision+1);window.dispatchEvent(new Event('focus'));
  });
  await page.waitForFunction(()=>document.querySelector('#f-g_Bloom')?.checked===true);
  await page.evaluate(()=>{changeGame('MotionBlurScale','750');changeGame('FilmGrainStrength','1000');});
  await page.waitForFunction(()=>document.querySelector('#f-g_MotionBlurScale')?.value==='75%'&&document.querySelector('#f-g_FilmGrainStrength')?.value==='100%');
  assert.equal(await page.locator('#f-g_FilmGrainStrength').inputValue(),'100%');
  assert.deepEqual(await page.evaluate(()=>GOTVR_SETTINGS.filter(d=>d.file==='game'&&d.category==='Graphics').flatMap(d=>{
    const e=document.querySelector('#f-'+d.id),v=files.game.entries.find(e=>e.key===d.key)?.value;
    const shown=e?.type==='checkbox'?(e.checked?'1':'0'):e?.value;
    if (d.key==='AmbientOcclusionQuality' && d.hidden) return e ? ['duplicate raw AO control'] : [];
    return d.type!=='display'&&shown!==v?[d.key+': '+shown+' != '+v]:[];
  })),[]);
  assert.equal(await page.locator('#f-g_VSync').inputValue(),'4');
  assert.equal(await page.locator('#f-g_VSync').isDisabled(),true);
  assert.equal(await page.evaluate(()=>files.game.entries.find(e=>e.key==='VSync').value),'4'); // Read-only inspection.
  assert.equal(await page.locator('#f-g_DOFQuality').inputValue(),'3');
  assert.equal(await page.locator('#f-g_DOFQuality').isDisabled(),false);
  await page.evaluate(()=>changeGame('VSync','1'));
  await page.waitForFunction(()=>document.querySelector('#f-g_VSync')?.value==='1');
  await page.evaluate(()=>changeGame('ShadowQuality','1'));
  await page.waitForFunction(()=>document.querySelector('#f-g_ShadowQuality')?.value==='1');
  assert.equal(await page.evaluate(()=>calls.filter(c=>c.action==='saveIni').length),0);
  // An INI edit survives an independent game-graphics refresh.
  await page.locator('[data-category="Picture"]').click();
  await page.evaluate(()=>changeGame('UpscaleQuality','1'));
  await page.waitForFunction(()=>document.querySelector('#f-dlss_quality')?.value==='performance');
  assert.equal(await page.evaluate(()=>files.gotvr.entries.find(e=>e.key==='dlss_quality').value),'quality');
  assert.equal(await page.evaluate(()=>calls.filter(c=>c.action==='saveIni').length),0);
  await page.locator('#f-dlss_quality').selectOption('balanced');
  await page.evaluate(()=>changeGame('TextureQuality','1'));
  await page.waitForFunction(()=>calls.filter(c=>c.action==='settingsSnapshot').length>=3);
  assert.equal(await page.locator('#f-dlss_quality').inputValue(),'balanced');
  await page.locator('[data-category="Graphics"]').click();
  await page.waitForFunction(()=>document.querySelector('#f-g_TextureQuality')?.value==='1');
  await page.locator('#f-g_ShadowQuality').selectOption('2');
  // Saving both files must save graphics before DLSS preparation changes its revision.
  await page.locator('[data-action="save"]').click();
  await page.waitForFunction(()=>calls.filter(c=>c.action==='saveIni').length===2);
  assert.deepEqual(await page.evaluate(()=>calls.filter(c=>c.action==='saveIni').map(c=>c.args.id)),['game','gotvr']);
  assert.equal(await page.evaluate(()=>assertGraphicsRevision),true);
  await page.waitForFunction(()=>document.querySelector('[data-action="save"]')?.disabled);
  await page.locator('#f-g_ShadowQuality').selectOption('3');
  await page.evaluate(()=>changeGame('ShadowQuality','4'));
  await page.locator('[data-action="settings-reload"]').waitFor();
  assert.equal(await page.locator('#f-g_ShadowQuality').inputValue(),'3');
  await page.locator('[data-action="settings-reload"]').click();await page.locator('#dialog-confirm').click();
  await page.waitForFunction(()=>document.querySelector('#f-g_ShadowQuality')?.value==='4');
  assert.equal(await page.evaluate(()=>calls.filter(c=>c.action==='saveIni').length),2);
  // A read that started before Save must not replace Save's newer result.
  await page.waitForTimeout(100);
  await page.evaluate(()=>{window.holdSnapshots=true;window.dispatchEvent(new Event('focus'));});
  await page.waitForFunction(()=>typeof window.releaseSnapshot==='function');
  await page.locator('#f-g_ShadowQuality').selectOption('3');await page.locator('[data-action="save"]').click();
  await page.waitForFunction(()=>calls.filter(c=>c.action==='saveIni').length===3&&document.querySelector('[data-action="save"]')?.disabled);
  await page.evaluate(()=>{window.holdSnapshots=false;window.releaseSnapshot();});await page.waitForTimeout(100);
  assert.equal(await page.locator('#f-g_ShadowQuality').inputValue(),'3');
  await page.evaluate(()=>{files.gotvr.entries.find(e=>e.key==='play_mode').value='flat';files.gotvr.revision=String(+files.gotvr.revision+1);window.dispatchEvent(new Event('focus'));});
  await page.waitForFunction(()=>document.querySelector('#f-g_VSync')?.disabled===false);
  assert.equal(await page.locator('#f-g_VSync').inputValue(),'0');
  // Original launcher changes propagate into Picture and Play, with no writes
  // merely from observing them. The VR INI is reconciled only on Save/Play.
  await page.evaluate(()=>{changeGame('UpscaleMethod','0');changeGame('AA','4');});
  await page.locator('[data-category="Picture"]').click();
  await page.waitForFunction(()=>document.querySelector('#f-dlss_quality')?.value==='dlaa');
  await page.evaluate(()=>{changeGame('AA','3');changeGame('UpscaleMethod','2');changeGame('UpscaleQuality','0');});
  await page.waitForFunction(()=>document.querySelector('#f-vr_aa')?.value==='FSR');
  assert.equal(await page.locator('#f-fsr_quality').inputValue(),'ultra_performance');
  await page.evaluate(()=>location.hash='play');
  await page.waitForFunction(()=>document.querySelector('#f-quick_dlss')?.value==='fsr:ultra_performance');
  assert.equal(await page.evaluate(()=>calls.filter(c=>c.action==='saveIni').length),3);
  // A bare reset back to DLAA at game exit must leave a previously saved
  // Balanced preset intact, even if the launcher starts in Flat mode.
  await page.evaluate(()=>{
    for(const [key,value] of Object.entries({AA:'4',UpscaleMethod:'0',FrameGen:'0',ScreenSpaceReflections:'0'}))
      files.game.entries.find(e=>e.key===key).value=value;
    files.game.revision=String(+files.game.revision+1);window.dispatchEvent(new Event('focus'));
  });
  await page.waitForFunction(()=>document.querySelector('#f-quick_dlss')?.value==='dlss:dlaa');
  await page.locator('[data-experience="vr"]').click();
  assert.equal(await page.locator('#f-quick_dlss').inputValue(),'dlss:balanced');
  assert.match(await page.locator('body').innerText(),/game saved DLAA/i);
  await page.locator('#f-render_size').selectOption('4096');
  await page.evaluate(()=>location.hash='settings');
  await page.locator('[data-category="Picture"]').click();
  assert.equal(await page.locator('#f-dlss_quality').inputValue(),'balanced');
  await page.locator('[data-action="save"]').click();
  await page.waitForFunction(()=>calls.filter(c=>c.action==='saveIni').length===4&&document.querySelector('[data-action="save"]')?.disabled);
  assert.deepEqual(await page.evaluate(()=>calls.filter(c=>c.action==='saveIni').at(-1).args.changes.map(x=>x.key).sort()),['play_mode','render_size']);
  await page.evaluate(()=>location.hash='play');
  await page.locator('#f-quick_dlss').selectOption('dlss:dlaa');
  await page.evaluate(()=>location.hash='settings');
  await page.locator('[data-action="save"]').click();
  await page.waitForFunction(()=>calls.filter(c=>c.action==='saveIni').length===5&&document.querySelector('[data-action="save"]')?.disabled);
  assert.equal(await page.evaluate(()=>files.gotvr.entries.find(e=>e.key==='dlss_quality').value),'dlaa');
  assert.equal(await page.locator('#f-dlss_quality').inputValue(),'dlaa');
  assert.deepEqual(errors,[]);
  console.log('PASS: native DLSS/DLAA/FSR and VSync reflect in Graphics/Picture/Play; editable DOF; no incidental writes; pending edits and save conflicts preserved');
 }finally{await browser.close();}
})().catch(e=>{console.error(e);process.exitCode=1;});
