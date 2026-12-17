// Run a copy of the launcher UI in a headless browser. Native operations, live
// settings, network and the actual game are deliberately absent from this test.
const assert = require('node:assert/strict');
const fs = require('node:fs'), path = require('node:path');
const {pathToFileURL} = require('node:url');
let pw;
try { pw=require('playwright'); }
catch { pw=require(path.resolve(process.execPath,'../../node_modules/playwright')); }
const ui=path.resolve(process.argv[2] || path.join(__dirname,'../ui'));
(async()=>{
  const fallback=['C:/Program Files/Google/Chrome/Application/chrome.exe','C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe'].find(fs.existsSync);
  const browser=await pw.chromium.launch({headless:true,...(fs.existsSync(pw.chromium.executablePath())?{}:{executablePath:fallback})});
  try {
    const page=await browser.newPage({viewport:{width:1340,height:870},deviceScaleFactor:Number(process.env.GOTVR_TEST_DPR||1)});
    const errors=[];
    page.setDefaultTimeout(4000);
    page.on('pageerror',e=>{errors.push(e.message); console.error(e.message);});
    await page.route(/^https?:/,route=>route.abort());
    await page.addInitScript(()=>{
      addEventListener('DOMContentLoaded',()=>{document.getElementById('guide').showModal=()=>{};});
      window.calls=[];
      const listeners=[];
      const profile={gotvr:{xr:'4',play_mode:'vr',vr_same_frame:'1',vr_afw:'0',vr_runtime:'auto',unknown_calibration:'keep'},
        controls:{bow_grab_m:'0.32',throw_hip_side_m:'0.24',grip_base_bow:'keep'}};
      let revision=1;
      window.externalChange=(controls,settings={})=>{
        Object.assign(profile.controls,controls);
        Object.assign(profile.gotvr,settings);
        revision++;
        window.dispatchEvent(new Event('focus'));
      };
      const file=()=>({exists:true,path:'test/gotvr.ini',revision:String(revision),
        entries:Object.entries(profile).flatMap(([section,values])=>Object.entries(values).map(([key,value])=>({section,key,value,count:1})))});
      window.chrome={webview:{addEventListener:(_,fn)=>listeners.push(fn),postMessage:m=>{
        calls.push(m);
        let result={},ok=true;
        if(m.action==='inspect') result={gameRunning:false,installation:{dir:'test',profile:'GoTVR',gameFound:true,modInstalled:true},candidates:[],payload:{complete:false}};
        if(m.action==='readIni') result=m.args.id==='gotvr'?file():{exists:false};
        if(m.action==='settingsSnapshot') result={gameRunning:false,profile:'GoTVR',files:{gotvr:file()}};
        if(m.action==='listIni') result=[];
        if(m.action==='saveIni'){
          if(m.args.revision!==String(revision)) ok=false;
          else {
            for(const {section,key,value} of m.args.changes) profile[section][key]=value;
            revision++;
            result={file:file(),changed:m.args.changes.map(e=>e.key),appended:[]};
          }
        }
        setTimeout(()=>listeners.forEach(fn=>fn({data:{id:m.id,ok,result,error:{code:'changed',message:'Profile changed.'}}})),0);
      }}};
    });
    await page.goto(pathToFileURL(path.join(ui,'index.html')).href+'#settings');
    const $=s=>page.locator(s), click=s=>$(s).click();
    const open=async()=>{await click('[data-action="grab-zones"]');await $('#grab-zones[open]').waitFor();};
    await click('[data-category="Combat"]');
    await open();
    const btn=id=>'[data-gz="'+id+'"]', zone=id=>'[data-zone="'+id+'"]', angle=id=>'[data-view="'+id+'"]';
    const read=()=>page.evaluate(()=>Object.fromEntries([...document.querySelectorAll('.gz-number input')].map(i=>[i.dataset.axis,+i.value])));
    const drag=async(selector,dx,dy,start)=>{
      const box=await $(selector).boundingBox();
      const x=box.x+(start?.x??box.width/2), y=box.y+(start?.y??box.height/2);
      await page.mouse.move(x,y);
      await page.mouse.down();
      await page.mouse.move(x+dx,y+dy,{steps:8});
      await page.mouse.up();
    };
    async function change(axis,value){
      const input=$('#gz-'+axis);
      await input.fill(String(value));
      await input.blur();
    }
    const saves=()=>page.evaluate(()=>calls.filter(c=>c.action==='saveIni').map(c=>c.args));
    const apply=async()=>{
      await click(btn('apply'));
      await $('#grab-zones').waitFor({state:'hidden'});
    };
    const save=async()=>{
      await click('[data-action="save"]');
      await page.waitForFunction(()=>document.querySelector('.savebar strong')?.textContent==='Settings' && document.querySelector('.savebar p')?.textContent.includes('Changes apply on next launch.'));
    };
    const noWrites=async()=>assert.equal((await saves()).length,0);
    const state=async expected=>assert.deepEqual(await read(),expected);
    const original={x:-20,y:-65,z:15,radius:10};
    await state(original);
    assert.equal(await $('.gz-pin').count(),5);
    assert.ok(await $('.gz-body').evaluate(c=>c.width>0&&c.height>0 && c.getContext('2d').getImageData(0,0,c.width,c.height).data.some(v=>v!==0)));
    await click(zone('bow'));await state({x:-17,y:-8,z:-10,radius:32});
    await click(zone('arrow'));await state({x:17,y:-8,z:-10,radius:32});
    await click(zone('pouch'));await state({x:0,y:-55,z:-37.5,radius:25});
    await click(zone('hip'));await state({x:24,y:-65,z:-8,radius:22});
    await click(zone('katana'));
    const front=await $('.gz-body').evaluate(c=>c.toDataURL());
    await drag('.gz-stage',70,20,{x:30,y:30});
    assert.notEqual(await $('.gz-body').evaluate(c=>c.toDataURL()),front);
    for (const view of ['Front','Right','Back','Left','3D']) {
      await click(angle(view));
      assert.equal(await $(angle(view)).getAttribute('aria-pressed'),'true');
      await state(original);
      assert.ok(await $(btn('apply')).isDisabled());
    }
    await click(angle('Front'));
    const pin='.gz-pin[data-move="katana"]';
    await drag(pin,24,-32);
    const a=await read();
    assert.ok(a.x<original.x && a.y>original.y && a.z===original.z && a.radius===original.radius,JSON.stringify(a));
    await click(angle('Right'));
    await drag(pin,36,0);
    const b=await read();
    assert.ok(b.z>a.z && b.x===a.x && b.y===a.y && b.radius===a.radius,JSON.stringify(b));
    const diamond='.gz-resize .gz-hit';
    const centerBox=await $(pin).boundingBox(), grip=await $(diamond).boundingBox();
    await drag(diamond,(grip.x-centerBox.x)*.7,(grip.y-centerBox.y)*.7);
    const c=await read();
    assert.ok(c.radius>b.radius,JSON.stringify(c));
    await click(btn('undo')); await state(b);
    await click(btn('redo')); await state(c);
    await click(btn('reset')); await state(original);
    assert.ok(await $(btn('apply')).isDisabled());
    await page.keyboard.press('Control+z');await state(c);
    await click(btn('cancel'));
    await noWrites();
    await open(); await state(original);
    await click(angle('Right'));
    await click('.gz-label[data-move="bow"] text');
    assert.equal(await $('#grab-zones').getAttribute('data-selected'),'bow');
    await click('.gz-label[data-move="arrow"] text');
    assert.equal(await $('#grab-zones').getAttribute('data-selected'),'arrow');
    await page.keyboard.press('Escape');
    await noWrites();
    await open();
    await click(angle('Front'));
    await $('.gz-stage').focus();
    for (const k of ['ArrowLeft','Shift+ArrowDown','PageUp','+']) await page.keyboard.press(k);
    await state({x:-19,y:-70,z:16,radius:11});
    await click(btn('reset'));
    for (const [id,v] of [['x',101],['y',76],['z',-101],['radius',1],['radius',61],['radius','']]) {
      const input=$('#gz-'+id);
      await input.fill(String(v));
      assert.ok(await $(btn('apply')).isDisabled());
      await input.blur();
      await state(original);
    }
    await click(zone('pouch'));
    await change('radius',23.5);
    await change('y',-60);
    await apply();
    await noWrites();
    assert.ok(await $('[data-action="save"]').isEnabled());
    await click('[data-action="review"]');
    assert.match(await $('#dialog-body').innerText(),/\[controls\] grab_pouch_radius_cm=23\.5/);
    await click('#dialog-close');
    await open();await click(zone('pouch')); await state({x:0,y:-60,z:-37.5,radius:23.5});
    await click(btn('reset'));await apply();
    assert.ok(await $('[data-action="save"]').isDisabled());
    await noWrites();
    await open();
    await click(zone('hip'));
    await change('x',21);
    await $('input[type="range"][data-axis="radius"]').press('ArrowRight');
    await state({x:21,y:-65,z:-8,radius:22.5});
    await apply();await noWrites();await save();
    const first=(await saves())[0];
    assert.equal(first.id,'gotvr');
    assert.deepEqual(first.changes,[
      {section:'controls',key:'grab_hip_x_cm',value:'21'},
      {section:'controls',key:'grab_hip_y_cm',value:'-65'},
      {section:'controls',key:'grab_hip_z_cm',value:'-8'},
      {section:'controls',key:'grab_hip_radius_cm',value:'22.5'},
    ]);
    await open();await click(zone('hip'));
    await state({x:21,y:-65,z:-8,radius:22.5});
    await change('radius',28);
    await apply();await save();
    assert.deepEqual((await saves())[1].changes,[{section:'controls',key:'grab_hip_radius_cm',value:'28'}]);
    await open();await click(zone('hip'));await click(btn('reset'));await apply();await save();
    assert.deepEqual((await saves())[2].changes,[{section:'controls',key:'grab_hip_radius_cm',value:'0'}]);
    await open();await click(zone('hip'));await state({x:24,y:-65,z:-8,radius:22});
    await click(btn('cancel'));
    await $('#search').fill('grab_pouch_y_cm');
    await open();
    await click(btn('cancel'));
    assert.equal((await saves()).length,3);
    console.log('PASS: 3D views, XYZ drags, sizing, keyboard, history, validation, cancellation, review and exact INI deltas.');
    await $('#search').fill('');
    await page.evaluate(()=>externalChange({
      throw_hip_side_m:'0.274', throw_pouch_box:'0',throw_pouch_down_m:'0.49',throw_quick_at_hip:'0',
      grab_bow_x_cm:'-16.3125',grab_bow_y_cm:'-7.125',grab_bow_z_cm:'-11.56251',grab_bow_radius_cm:'19.5',
      grab_arrow_x_cm:'-3',grab_arrow_y_cm:'15',grab_arrow_radius_cm:'9',
      grab_katana_x_cm:'nan',grab_katana_y_cm:'1',grab_katana_z_cm:'1',grab_katana_radius_cm:'10',
      grab_hip_x_cm:'101',grab_hip_radius_cm:'12'
    },{sword_hilt_grab_cm:'11.75'}));
    await page.waitForFunction(()=>document.querySelector('#f-grab-zones')?.closest('.setting-row')?.innerText.includes('1 custom'));
    await open();
    await state({...original,radius:11.75});
    await click(zone('arrow'));await state({x:17,y:-8,z:-10,radius:32});
    await click(zone('pouch'));await state({x:0,y:-49,z:-20,radius:15});
    await click(zone('hip'));await state({x:27.4,y:-65,z:-8,radius:22});
    assert.equal(await $('.gz-hint').innerText(),'Either grip for kunai.');
    await click(zone('bow'));
    const custom={x:-16.3125,y:-7.125,z:-11.56251,radius:19.5};
    await state(custom);
    await click(angle('Front'));await drag('.gz-pin[data-move="bow"]',18,0);
    const shifted=await read();
    assert.ok(shifted.x<custom.x);
    await state({...custom,x:shifted.x});
    await apply();await save();
    assert.deepEqual((await saves())[3].changes,[{section:'controls',key:'grab_bow_x_cm',value:String(shifted.x)}]);

    // Exercise readable, scrollable layouts at text zoom, reduced width and
    // extremes of the supported volume. Every circle and drag handle must fit.
    await open();
    await click(zone('arrow'));
    await change('radius',60); await change('x',100); await change('y',75); await change('z',100);
    const scale=await page.addStyleTag({content:'#grab-zones :is(button,input,p,label){font-size:18px!important}'});
    for(const [width,height] of [[1280,720],[960,640],[768,620],[375,680]]) {
      await page.setViewportSize({width,height});
      await page.evaluate(()=>new Promise(resolve=>requestAnimationFrame(()=>requestAnimationFrame(resolve))));
      const fits=await page.evaluate(()=>{
        const box=document.querySelector('.gz-stage').getBoundingClientRect();
        return [...document.querySelectorAll('#grab-zones,.gz-main,.gz-panel')].every(e=>e.scrollWidth<=e.clientWidth+1)
          && [...document.querySelectorAll('.gz-sphere circle,.gz-resize .gz-hit')].every(e=>{
            const r=e.getBoundingClientRect();
            return r.left>=box.left-1 && r.top>=box.top-1 && r.right<=box.right+1 && r.bottom<=box.bottom+1;
          });
      });
      assert.ok(fits,'Unexpected horizontal overflow or clipped grab handle at '+width+' x '+height);
    }
    await scale.evaluate(s=>s.remove());
    await page.setViewportSize({width:1220,height:780});
    await click(btn('cancel'));
    await open();
    await change('radius',20);
    // A concurrent edit must not silently replace the revision a sphere came from.
    await page.evaluate(()=>externalChange({grab_bow_radius_cm:'27'}));
    await page.waitForFunction(()=>document.getElementById('content').innerText.includes('Saved settings changed'));
    await state({...original,radius:20});
    await apply();await click('[data-action="save"]');
    await $('#dialog[open]').waitFor();
    assert.match(await $('#dialog-title').innerText(),/settings file changed/);
    const attempts=await saves();
    assert.equal(+attempts[4].revision,+attempts[3].revision+1);
    await click('#dialog-confirm');
    await page.waitForFunction(()=>document.querySelector('.savebar strong')?.textContent==='Settings');
    await open();await state({...original,radius:11.75});await click(zone('bow'));
    await state({...custom,x:shifted.x,radius:27});
    await click(btn('cancel'));
    assert.equal((await saves()).length,5);
    console.log('PASS: custom precision, malformed/incomplete groups, narrow layouts, text scaling and conflict refusal.');
    // A hand-edited radius just outside the valid interval must still be
    // correctable. Preserve numerically equal coordinate spellings in the INI.
    await page.evaluate(()=>externalChange({
      throw_hip_side_m:'0.24',grab_bow_radius_cm:'0',
      grab_hip_x_cm:'24.000',grab_hip_y_cm:'-65',grab_hip_z_cm:'-8',grab_hip_radius_cm:'1.999999'
    }));
    await page.waitForFunction(()=>document.querySelector('#f-grab-zones')?.closest('.setting-row')?.innerText.includes('All zones use their original positions'));
    await open();await click(zone('hip'));
    await state({x:24,y:-65,z:-8,radius:22});
    await change('radius',2);await apply();
    assert.ok(await $('[data-action="save"]').isEnabled(),'A radius correction from 1.999999 to 2 must be saved');
    await save();
    assert.deepEqual((await saves())[5].changes,[{section:'controls',key:'grab_hip_radius_cm',value:'2'}]);
    await open();await click(zone('hip'));
    await state({x:24,y:-65,z:-8,radius:2});
    await click(btn('cancel'));
    console.log('PASS: a sub-tolerance correction activates only the intended sphere and preserves coordinate formatting.');
    assert.deepEqual(errors,[]);
  } finally {await browser.close();}
})().catch(e=>{console.error(e);process.exitCode=1;});
