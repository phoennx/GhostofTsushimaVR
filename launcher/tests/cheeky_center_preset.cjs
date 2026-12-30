// Real launcher UI with an isolated bridge. No game, registry or live companion files.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {pathToFileURL} = require('node:url');
let pw;
try { pw = require('playwright'); }
catch { pw = require(path.resolve(process.execPath, '../../node_modules/playwright')); }
const ui = path.resolve(process.argv[2] || path.join(__dirname, '../ui'));
const section = 'CheekyFoveatedDLSS';
const center = '#f-cheeky_center_preset';

(async () => {
  const fallback = ['C:/Program Files/Google/Chrome/Application/chrome.exe',
    'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe'].find(fs.existsSync);
  const browser = await pw.chromium.launch({headless:true,
    ...(fs.existsSync(pw.chromium.executablePath()) ? {} : {executablePath:fallback})});
  try {
    for (const profile of ['existing','fresh','unavailable','unreadable','nonDLSS']) {
      const page = await browser.newPage({viewport:{width:900,height:760}});
      page.setDefaultTimeout(5000);
      const errors = [];
      page.on('pageerror', e => errors.push(e.message));
      await page.addInitScript(({profile,section}) => {
        addEventListener('DOMContentLoaded', () => { document.getElementById('guide').showModal = () => {}; });
        const listeners = [];
        const record = (section, data) => ({exists:true, path:'fixture/'+section+'.ini', revision:'1',
          entries:Object.entries(data).map(([key,value]) => ({section,key,value,count:1}))});
        const plugin = {Width:'0.55', FixMotionBlur:'0', unknown:'preserve'};
        if (profile === 'unavailable' || profile === 'nonDLSS') plugin.CenterPreset = '12';
        window.files = JSON.parse(sessionStorage.getItem('presetFiles')) || {
          gotvr:record('gotvr',{vr_aa:profile === 'nonDLSS' ? 'FSR' : 'DLSS',foveated_dlss:'1',
            dlss_preset:'k',dlss_latest_override:'1',xr:'4',vr_same_frame:'1',vr_afw:'0',play_mode:'vr'}),
          cheeky:profile === 'fresh' || profile === 'unreadable'
            ? {exists:false,path:'fixture/cheeky.ini'} : record(section,plugin)
        };
        window.saves = [];
        window.edit = (id,key,value) => {
          const f = files[id], old = f.entries.find(x => x.key === key);
          if (old) old.value = value;
          else f.entries.push({section:id==='cheeky'?section:'gotvr',key,value,count:1});
          f.revision = String(+f.revision + 1);
        };
        window.chrome = {webview:{addEventListener:(_,fn)=>listeners.push(fn), postMessage:m=>{
          let result = {};
          if (m.action === 'inspect') result = {gameRunning:false, installation:{dir:'fixture',profile:'GoTVR',
            gameFound:true,modInstalled:true}, candidates:[],payload:{complete:false}};
          if (m.action === 'companions') result = {cheeky:{installed:profile !== 'unavailable',
            settings:files.cheeky.exists || profile === 'unreadable'}};
          if (m.action === 'readIni') result = files[m.args.id] || {exists:false};
          if (m.action === 'settingsSnapshot') result = {gameRunning:false,profile:'GoTVR',files};
          if (m.action === 'listIni') result = [];
          if (m.action === 'saveIni') {
            const {id,revision,changes} = m.args;
            saves.push({id,revision,changes});
            if (!files[id].exists) files[id] = record(section,{});
            for (const ch of changes) edit(id,ch.key,ch.value);
            sessionStorage.setItem('presetFiles',JSON.stringify(files));
            result = {file:files[id],changed:[],appended:[]};
          }
          const data = structuredClone({id:m.id,ok:true,result});
          setTimeout(()=>listeners.forEach(fn=>fn({data})),0);
        }}};
      }, {profile,section});
      const picture = () => page.locator('[data-category="Picture"]').click();
      const graphics = () => page.locator('[data-category="Graphics"]').click();
      const field = page.locator(center), selected = () => field.locator('option:checked').textContent();
      const writes = () => page.evaluate(()=>saves);
      async function save(id, revision, key, value) {
        assert.deepEqual(await writes(), []);
        await page.locator('[data-action="save"]').click();
        await page.waitForFunction(()=>saves.length && document.querySelector('.savebar strong')?.textContent==='Settings');
        assert.deepEqual(await writes(), [{id,revision,changes:[{section:id==='cheeky'?section:'gotvr',key,value}]}]);
        await page.evaluate(()=>{saves.length = 0;});
      }
      await page.goto(pathToFileURL(path.join(ui,'index.html')).href+'#settings');
      await picture();
      await page.waitForFunction(()=>document.querySelector('#f-cheeky_center_preset'));
      assert.deepEqual(await field.locator('option').evaluateAll(o => o.map(x=>x.value)), ['0','5','10','11','12','13']);
      if (profile === 'existing' || profile === 'fresh') {
        await page.waitForFunction(()=>!document.querySelector('#f-cheeky_center_preset')?.disabled);
        assert.equal(await field.inputValue(),'0');
        assert.equal(await selected(),'Follow overall · K');
        assert.equal(await page.locator('[data-action="save"]').isDisabled(),true);
        if (profile === 'fresh') {
          assert.equal(await page.locator('#f-cheeky_width').isDisabled(),true);
          assert.equal(await page.locator('#f-cheeky_center_motion').isDisabled(),true);
          await field.selectOption('13');
          await page.locator('[data-action="discard"]').click();
          await page.locator('#dialog-confirm').click();
          assert.equal(await field.inputValue(),'0');
          await field.selectOption('11');
          await save('cheeky','','CenterPreset','11');
          assert.equal(await field.inputValue(),'11');
        } else {
          await graphics();
          await page.locator('#f-dlss_preset').selectOption('13');
          await picture();
          assert.equal(await selected(),'Follow overall · M');
          await save('gotvr','1','dlss_preset','13');
          await field.focus();
          await field.press('ArrowDown');
          assert.equal(await field.inputValue(),'5');
          await save('cheeky','1','CenterPreset','5');
          await page.reload();
          await picture();
          assert.equal(await field.inputValue(),'5');
          await page.evaluate(()=>{edit('gotvr','dlss_preset','J');window.dispatchEvent(new Event('focus'));});
          await page.waitForFunction(()=>document.querySelector('#f-cheeky_center_preset option[value="0"]')?.textContent==='Follow overall · J');
          assert.equal(await field.inputValue(),'5');
          await field.selectOption('0');
          await save('cheeky','2','CenterPreset','0');
          await page.evaluate(()=>{edit('cheeky','CenterPreset','97');window.dispatchEvent(new Event('focus'));});
          await page.waitForFunction(()=>document.querySelector('#f-cheeky_center_preset')?.value==='97');
          assert.match(await selected(),/97 .*from your INI/);
          await graphics();
          await page.locator('#f-dlss_latest_override').selectOption('2');
          await picture();
          assert.equal(await field.inputValue(),'97');
          assert.equal(await field.locator('option[value="0"]').textContent(),'Follow overall');
          assert.equal(await field.isEnabled(),true);
          assert.equal(await page.evaluate(()=>files.cheeky.entries.find(x=>x.key==='unknown').value),'preserve');
          await page.locator('[data-action="discard"]').click();
          await page.locator('#dialog-confirm').click();
        }
      } else {
        assert.equal(await field.isDisabled(),true);
        assert.equal(await field.inputValue(),profile==='unreadable'?'0':'12');
      }
      assert.deepEqual(await writes(),[]);
      assert.deepEqual(errors,[]);
      await page.close();
    }
    console.log('PASS Cheeky center follows Graphics, isolated overrides, first save, live reload, custom values and unavailable controls');
  } finally { await browser.close(); }
})().catch(e=>{ console.error(e);process.exit(1); });
