// Real launcher UI, synthetic native bridge and settings only. No install or game access.
const assert = require('node:assert/strict');
const path = require('path'), fs = require('fs'), {pathToFileURL} = require('url');
let pw;
try { pw = require('playwright'); } catch { pw = require(path.resolve(process.execPath,'../../node_modules/playwright')); }
const labels = ['Realism (Experimental - more challenging)', 'Realism/arcade-y (Prior combat builds)'];
const ui = path.resolve(process.argv[2] || path.join(__dirname, '../ui'));
const settings = (style) => ({section:'gotvr',key:'combat_style',value:style});
const url = pathToFileURL(path.join(ui, 'index.html')).href;
(async function(){
  const fallback = ['C:/Program Files/Google/Chrome/Application/chrome.exe','C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe'].find(fs.existsSync);
  const browser = await pw.chromium.launch({headless:true,...(fs.existsSync(pw.chromium.executablePath())?{}:{executablePath:fallback})});
  try {
    const context = await browser.newContext({viewport:{width:1040,height:760}});
    context.setDefaultTimeout(4500);
    const errors = [];
    async function start({installed=true, style, difficulty='easy', hash='0123456789abcdef', crash=false, conflict=false, noFile=false}={}) {
      const page = await context.newPage();
      page.on('pageerror', e => errors.push(e.message));
      await page.addInitScript(({installed,style,difficulty,hash,conflict,noFile})=>{
        const entries = Object.entries({xr:'4',play_mode:'vr',vr_same_frame:'1',vr_afw:'0',vr_runtime:'auto',
          ...(difficulty?{vr_combat_difficulty:difficulty}:{}),grip_base_roll:'13',private_test_key:'leave',...(style?{combat_style:style}:{})})
          .map(([key,value])=>({section:'gotvr',key,value,count:1}));
        const file = {path:'fixture/profile.ini',revision:'a',exists:!noFile,entries};
        const info = {dir:'fixture',profile:'GoTVR',modInstalled:installed,gameFound:true,matchesPackage:true,ini:{present:installed&&!noFile}};
        const events=[]; window.saves=[];
        window.chrome={webview:{addEventListener:(_,fn)=>events.push(fn),postMessage:m=>{
          let result={},error;
          if(m.action==='inspect')result={gameRunning:false,installation:info,candidates:[],payload:{complete:true,ownerDefaults:true,
            dir:'fixture/package/'+hash+'/payload',files:[{path:'xinput1_4.dll',size:9999}]}};
          if(m.action==='readIni')result=m.args.id==='gotvr'?file:{exists:false};
          if(m.action==='settingsSnapshot')result={gameRunning:false,profile:'GoTVR',files:{gotvr:file}};
          if(m.action==='install'){info.modInstalled=info.ini.present=file.exists=true;result={files:[],ini:'created',dir:'fixture'};}
          if(m.action==='saveIni'){
            window.saves.push(m.args);
            if(conflict||m.args.revision!==file.revision)error={code:'changed',message:'Settings changed. Nothing saved.'};
            else {
              for(const item of m.args.changes){
                const old=entries.find(row=>row.key===item.key);
                if(old)old.value=item.value;else entries.push({...item,count:1});
              }
              file.revision+='1';
              result={file};
            }
          }
          const data=JSON.parse(JSON.stringify({id:m.id,ok:!error,error,result}));
          setTimeout(()=>events.forEach(fn=>fn({data})),m.action==='saveIni'?35:0);
        }}};
      },{installed,style,difficulty,hash,conflict,noFile});
      await page.goto(url+(crash?'#crash':''));
      await page.waitForFunction(()=>window.GoTVRNative && document.querySelector('#content h1'));
      return page;
    }
    const saves = page=>page.evaluate(()=>window.saves);
    const seen = page=>page.evaluate(()=>localStorage.getItem('gotvr.guideSeen'));
    async function chooser(pg, value){
      await pg.locator('#guide .guide-styles').waitFor();
      const note=pg.locator('#guide-training');
      assert.match(await note.textContent(), /combat style does not affect young jin.s training fight.*different backend combat system.*janky/i);
      assert.equal(await pg.locator('.guide-styles').getAttribute('aria-describedby'),'guide-training');
      assert.ok(await note.evaluate(n=>{
        const s=getComputedStyle(n.querySelector('strong')),body=n.parentElement;
        return +s.fontWeight>=700 && parseFloat(s.fontSize)>=18 && body.scrollTop===0 &&
          n.getBoundingClientRect().bottom<=body.querySelector('fieldset').getBoundingClientRect().top;
      }),'training warning is prominent and precedes the choices');
      assert.deepEqual(await pg.locator('.guide-styles label strong').allTextContents(),['Realism (RECOMMENDED, Experimental)',labels[1]]);
      assert.deepEqual(await pg.locator('.guide-styles label small').allTextContents(),[
        'Tighter timing, hitboxes need to line up better with actual sword contact, and more intentional movement. Harder, but more realistic, and closer to the flat game.',
        'Combat from old builds. Timing is looser, yet more tested and very fun (in a different way - almost a mix of Sekiro/Ghost of Tsushima and Hack-and-Slash). Still difficult and requires a focus on parrying/blocking.'
      ]);
      assert.equal(await pg.evaluate(()=>document.activeElement.value),value);
      assert.equal(await pg.locator('#guide input:checked').inputValue(),value);
      assert.match(await pg.locator('#guide-body').textContent(),/any time in Settings › Combat/);
    }
    async function buglog(pg) {
      await pg.locator('#guide-body .guide-buglog').waitFor();
      assert.equal(await pg.textContent('#guide-step'),'1 / 4');
      assert.equal(await pg.evaluate(()=>document.activeElement.id),'guide-next');
      await pg.click('#guide-skip');
      await pg.waitForFunction(()=>!document.getElementById('guide').open);
    }
    let pg = await start({installed:false});
    assert.equal(await pg.locator('#guide').isVisible(),false);
    await pg.click('#guide-open'); await buglog(pg);
    assert.equal(await seen(pg),null);
    await pg.click('button[data-action=install]');
    await pg.click('#dialog-close');
    await chooser(pg,'realism');
    assert.deepEqual(await saves(pg),[]);
    for(const width of [1040, 680, 420, 350]){
      await pg.setViewportSize({width,height:540});
      const fit=await pg.evaluate(()=>{
        const box=document.getElementById('guide'), r=box.getBoundingClientRect(), body=document.getElementById('guide-body');
        return r.left>=0&&r.top>=0&&r.right<=innerWidth&&r.bottom<=innerHeight&&document.getElementById('guide-next').getBoundingClientRect().bottom<=r.bottom&&body.scrollWidth<=body.clientWidth+1;
      });
      assert.ok(fit,'fits at '+width);
    }
    await pg.setViewportSize({width:1040,height:760});
    await pg.keyboard.press('ArrowDown');
    assert.equal(await pg.textContent('#guide-next'),'Save & continue');
    assert.deepEqual(await saves(pg),[]);
    await pg.evaluate(()=>{document.getElementById('guide-next').click();document.getElementById('guide-next').click();});
    await buglog(pg);await pg.waitForFunction(()=>localStorage.getItem('gotvr.guideSeen'));
    assert.deepEqual(await saves(pg),[{id:'gotvr',changes:[settings('classic')],revision:'a'}]);
    await pg.click('[data-page=settings]');await pg.click('button[data-category=Combat]');
    const select=pg.getByLabel('Combat Style',{exact:true});
    assert.equal(await select.inputValue(),'classic');
    assert.deepEqual(await select.locator('option').allTextContents(),labels);
    for(const width of [1366,1040,924,840,680,420]){
      await pg.setViewportSize({width,height:660});
      const fits=await select.evaluate(el=>{
        const r=el.getBoundingClientRect(),css=getComputedStyle(el),ctx=document.createElement('canvas').getContext('2d');
        ctx.font=css.fontSize+' '+css.fontFamily;
        return r.right<=innerWidth&&r.left>=0&&Array.from(el.options).every(o=>ctx.measureText(o.text).width+43<=r.width);
      });
      assert.ok(fits,'combat labels fit at '+width);
    }
    await pg.setViewportSize({width:1040,height:760});
    await select.selectOption('realism');
    assert.equal((await saves(pg)).length,1);
    await pg.click('button[data-action=save]');
    await pg.waitForFunction(()=>window.saves.length===2&&!document.querySelector('#guide').open&&document.getElementById('f-combat_style')?.disabled===false);
    assert.deepEqual((await saves(pg))[1].changes,[settings('realism')]);
    assert.equal((await saves(pg))[1].revision,'a1');
    // Existing installs lack the new key. Changing style must leave it
    // unwritten and the runtime and launcher defaults must match.
    const protect=pg.getByLabel('Failed defense protection (Experimental)',{exact:true});
    assert.ok(await protect.isVisible());
    assert.ok(await protect.isChecked());
    for(const enabled of [false,true]){
      const before=(await saves(pg)).length;
      await protect.setChecked(enabled);
      assert.equal((await saves(pg)).length,before);
      await pg.click('button[data-action=save]');
      await pg.waitForFunction(n=>window.saves.length===n+1&&document.getElementById('f-failed_defense_protection')?.disabled===false,before);
      assert.deepEqual((await saves(pg))[before].changes,[{section:'gotvr',key:'failed_defense_protection',value:enabled?'1':'0'}]);
      assert.equal(await protect.isChecked(),enabled);
      assert.equal(await select.inputValue(),'realism');
    }
    await pg.close();
    pg=await start({style:'realism'});
    assert.equal(await pg.locator('#guide').isVisible(),false);
    await pg.click('#guide-open');await buglog(pg);await pg.close();
    const update={hash:'1111111111111111',style:'CLASSIC'};
    pg=await start({...update,crash:true});
    assert.equal(await pg.locator('#guide').isVisible(),false); await pg.close();
    pg=await start(update);await chooser(pg,'classic');
    await pg.keyboard.press('ArrowUp');await pg.keyboard.press('Escape');
    await buglog(pg);assert.deepEqual(await saves(pg),[]);
    await pg.waitForFunction(()=>localStorage.getItem('gotvr.guideSeen').includes('1111111111111111'));await pg.close();
    pg=await start(update);assert.equal(await pg.locator('#guide').isVisible(),false);await pg.close();
    pg=await start({hash:'2222222222222222',conflict:true});
    await chooser(pg,'realism');await pg.keyboard.press('ArrowDown');await pg.click('#guide-next');
    await pg.getByText('Settings changed. Nothing saved.').waitFor();
    assert.equal((await saves(pg)).length,1);
    await pg.click('#guide-skip');await buglog(pg);await pg.close();
    pg=await start({hash:'3333333333333333'});
    await chooser(pg,'realism');await pg.click('#guide-next');await buglog(pg);
    assert.deepEqual(await saves(pg),[]);await pg.close();
    pg=await start({hash:'4444444444444444',noFile:true});await buglog(pg);
    assert.deepEqual(await saves(pg),[]);await pg.close();
    pg=await start({hash:'4444444444444444',style:'future-choice'});
    await pg.locator('#guide .guide-styles').waitFor();
    assert.equal(await pg.locator('#guide input:checked').count(),0);
    assert.ok(await pg.locator('#guide-next').isDisabled());
    await pg.click('#guide-skip');await buglog(pg);assert.deepEqual(await saves(pg),[]);
    await pg.close();
    pg=await start({hash:'4444444444444444',installed:false});
    await pg.click('button[data-action=install]');await pg.click('#dialog-confirm');
    await chooser(pg,'realism');await pg.click('#guide-skip');await buglog(pg);
    assert.deepEqual(await saves(pg),[]);await pg.close();
    const timing=value=>({section:'gotvr',key:'vr_combat_difficulty',value});
    pg=await start({hash:'5555555555555555',installed:false,difficulty:null});
    await pg.click('button[data-action=install]');await pg.click('#dialog-confirm');
    await chooser(pg,'realism');
    const picker=pg.getByLabel('VR combat timing difficulty',{exact:true});
    assert.equal(await picker.inputValue(),'default');
    assert.deepEqual(await picker.locator('option').allTextContents(),['Default','Easy','Hard']);
    await picker.selectOption('hard');
    assert.equal(await pg.textContent('#guide-next'),'Save & continue');
    await pg.click('#guide-next');await buglog(pg);
    assert.deepEqual(await saves(pg),[{id:'gotvr',changes:[timing('hard')],revision:'a'}]);
    await pg.click('[data-page=settings]');await pg.click('button[data-category=Combat]');
    assert.equal(await pg.locator('#f-vr_combat_difficulty').inputValue(),'hard');
    await pg.close();
    pg=await start({hash:'6666666666666666',style:'classic',difficulty:'HARD'});
    await chooser(pg,'classic');
    assert.equal(await pg.locator('#guide-difficulty').inputValue(),'hard');
    await pg.keyboard.press('ArrowUp');await pg.selectOption('#guide-difficulty','easy');
    await pg.click('#guide-next');await buglog(pg);
    assert.deepEqual(await saves(pg),[{id:'gotvr',changes:[settings('realism'),timing('easy')],revision:'a'}]);
    await pg.close();
    pg=await start({hash:'7777777777777777',difficulty:'unlisted'});
    await chooser(pg,'realism');
    assert.equal(await pg.locator('#guide-difficulty').inputValue(),'unlisted');
    await pg.selectOption('#guide-difficulty','easy');await pg.click('#guide-skip');await buglog(pg);
    assert.deepEqual(await saves(pg),[]);await pg.close();
    assert.deepEqual(errors,[]);
    console.log('PASS launcher combat style, install, update, same-size package, manual guide, keyboard, responsive layout, single-key saves and conflicts');
  } finally { await browser.close(); }
})().catch(e=>{console.error(e);process.exitCode=1;});
