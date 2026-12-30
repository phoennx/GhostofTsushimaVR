// Real launcher UI with an isolated bridge. No game, registry or live companion files.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {pathToFileURL} = require('node:url');
let pw;
try { pw = require('playwright'); }
catch { pw = require(path.resolve(process.execPath, '../../node_modules/playwright')); }
const ui = path.resolve(process.argv[2] || path.join(__dirname, '../ui'));

(async () => {
  const fallback = ['C:/Program Files/Google/Chrome/Application/chrome.exe',
    'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe'].find(fs.existsSync);
  const browser = await pw.chromium.launch({headless:true,
    ...(fs.existsSync(pw.chromium.executablePath()) ? {} : {executablePath:fallback})});
  try {
    for (const profile of ['missing','balanced','performance','native','aer','custom']) {
      const page = await browser.newPage({viewport:{width:profile==='balanced'?1280:profile==='performance'?690:900,height:760}});
      page.setDefaultTimeout(5000);
      const errors = [];
      page.on('pageerror', e => errors.push(e.message));
      await page.addInitScript(({profile}) => {
        addEventListener('DOMContentLoaded', () => { document.getElementById('guide').showModal = () => {}; });
        const listeners = [];
        const record = (section, data) => ({exists:true, path:'fixture/'+section+'.ini', revision:'1',
          entries:Object.entries(data).map(([key,value]) => ({section,key,value,count:1}))});
        const base={xr:'4',play_mode:'vr',vr_same_frame:profile==='native'?'1':'0',
            vr_afw:profile==='native'||profile==='aer'?'0':'1', vr_aa:'TAA',vr_frame_generation:'0',foveated_dlss:'0',unknown:'keep'};
        if(profile!=='missing')base.afw_preset=profile==='custom'?'extra':profile==='performance'?'performance':'balanced';
        window.files=JSON.parse(sessionStorage.getItem('presetFiles'))||{gotvr:record('gotvr',base)};
        window.saves = [];
        window.edit = (id,key,value) => {
          const f = files[id], old = f.entries.find(x => x.key === key);
          if (old) old.value = value;
          else f.entries.push({section:'gotvr',key,value,count:1});
          f.revision = String(+f.revision + 1);
        };
        window.chrome = {webview:{addEventListener:(_,fn)=>listeners.push(fn), postMessage:m=>{
          let result = {};
          if (m.action === 'inspect') result = {gameRunning:false, installation:{dir:'fixture',profile:'GoTVR',
            gameFound:true,modInstalled:true}, candidates:[],payload:{complete:false}};
          if (m.action === 'companions') result = {};
          if (m.action === 'readIni') result = files[m.args.id] || {exists:false};
          if (m.action === 'settingsSnapshot') result = {gameRunning:false,profile:'GoTVR',files};
          if (m.action === 'listIni') result = [];
          if (m.action === 'saveIni') {
            const {id,revision,changes} = m.args;
            saves.push({id,revision,changes});
            if (!files[id].exists) files[id] = record('gotvr',{});
            for (const ch of changes) edit(id,ch.key,ch.value);
            sessionStorage.setItem('presetFiles',JSON.stringify(files));
            result = {file:files[id],changed:[],appended:[]};
          }
          const data = structuredClone({id:m.id,ok:true,result});
          setTimeout(()=>listeners.forEach(fn=>fn({data})),0);
        }}};
      }, {profile});
      const field=page.locator('[data-afw-preset]');
      const chosen=()=>page.locator('[data-afw-preset][aria-pressed=true]').evaluateAll(els=>els.map(e=>e.dataset.afwPreset));
      const mode=page.locator('#f-mode');
      await page.emulateMedia({reducedMotion:'reduce'});
      await page.goto(pathToFileURL(path.join(ui,'index.html')).href+'#play');
      await page.waitForFunction(()=>document.querySelector('#f-mode')?.value && document.querySelector('#f-mode').value!=='custom');
      assert.deepEqual(await page.evaluate(()=>saves),[]);
      if(profile==='native'||profile==='aer'){
        assert.equal(await field.count(),3);
        assert.equal(await page.locator('[data-afw-preset]:disabled').count(),3);
        await mode.selectOption('afw');
        if(await page.locator('#dialog').isVisible())await page.locator('#dialog-close').click();
        assert.deepEqual(await chosen(),['balanced']);
        assert.equal(await page.locator('[data-afw-preset]:enabled').count(),3);
        await mode.selectOption(profile);
        assert.equal(await field.count(),3);
        assert.equal(await page.locator('[data-afw-preset]:disabled').count(),3);
        assert.deepEqual(await page.evaluate(()=>saves),[]);
      }else{
        const expected=profile==='missing'?'quality':profile==='custom'?'extra':profile;
        assert.deepEqual(await chosen(),profile==='custom'?[]:[expected]);
        const list=await field.evaluateAll(els=>els.map(el=>el.dataset.afwPreset));
        assert.deepEqual(list.slice(0,3),['quality','balanced','performance']);
        await field.first().waitFor({state:'visible'});
        await page.waitForFunction(()=>document.querySelector('#f-mode')?.offsetWidth && document.querySelector('.afw-choices .segmented')?.offsetWidth);
        const [a,b]=await page.evaluate(()=>['#f-mode','.afw-choices .segmented'].map(id=>document.querySelector(id).getBoundingClientRect().toJSON()));
        if(page.viewportSize().width>760)assert.ok(Math.abs(a.y-b.y)<2&&b.x>=a.x+a.width);
        else assert.ok(b.y>a.y);
        assert.ok(await field.evaluateAll(btns=>btns.every(b=>b.scrollWidth<=b.clientWidth+1 && b.offsetHeight>=40)));
        if(process.env.AFW_UI_CHECK && ['missing','balanced','performance'].includes(profile))
          await page.locator('.setup-grid').screenshot({path:path.join(process.env.AFW_UI_CHECK,profile+'.png')});
        assert.ok(b.x+b.width<=page.viewportSize().width+1);
        const choice=profile==='performance'?'quality':profile==='balanced'?'performance':'balanced';
        await page.locator('[data-afw-preset='+choice+']').click();
        assert.deepEqual(await chosen(),[choice]);
        assert.deepEqual(await page.evaluate(()=>saves),[]);
        await page.locator('[data-action="settings"]').first().click();
        await page.locator('[data-action="save"]').click();
        await page.waitForFunction(()=>saves.length && document.querySelector('.savebar strong')?.textContent==='Settings');
        assert.deepEqual(await page.evaluate(()=>saves),[{id:'gotvr',revision:'1',changes:[{section:'gotvr',key:'afw_preset',value:choice}]}]);
        await page.goto(pathToFileURL(path.join(ui,'index.html')).href+'#play');
        await page.reload();
        await page.waitForFunction(v=>document.querySelector('[data-afw-preset][aria-pressed=true]')?.dataset.afwPreset===v,choice);
        assert.deepEqual(await page.evaluate(()=>saves),[]);
      }
      assert.deepEqual(errors,[]);
      await page.close();
      console.log(profile,'PASS');
    }
  } finally { await browser.close(); }
})().catch(e=>{console.error(e);process.exitCode=1;});
