const path = require('path');
const fs = require('fs');
let pw;
try { pw = require('playwright'); } catch { pw = require(path.resolve(process.execPath, '../../node_modules/playwright')); }
const {chromium} = pw;
// The first-start walkthrough (ui/guide.js): shown once per launcher build, again after an update, never over the crash report page.
// Usage: node tests/guide_walkthrough.cjs [ui root that holds launcher/index.html] [screenshot dir]
const ui = path.resolve(process.argv[2] || path.join(__dirname, '../dist/GoTVRLauncher/ui')), out = path.resolve(process.argv[3] || require('os').tmpdir());
const dir = 'E:\\Games\\Ghost of Tsushima DIRECTOR\'S CUT';
const file = p => ({path: p, present: true, size: 3310592, modified: '2026-11-08 12:52', sha256: 'ab12'});
const mk = size => ({gameRunning: false, installation: {dir, source: 'steam', gameFound: true, modInstalled: true, matchesPackage: true, dll: file('x'), host: file('h'), loader: file('l'), ini: file('i')}, candidates: [], payload: {complete: true, ownerDefaults: true, files: [{path: 'xinput1_4.dll', size}]}});
(async () => {
  const systemBrowser = ['C:/Program Files/Google/Chrome/Application/chrome.exe','C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe'].find(p => fs.existsSync(p));
  const b = await chromium.launch({headless:true, ...(!fs.existsSync(chromium.executablePath()) && systemBrowser ? {executablePath:systemBrowser} : {})});
  let fails = 0; const check = (c, t) => { if (!c) { fails++; console.log('FAIL', t); } else console.log('ok  ', t); };
  for (const [w, h, dsf] of [[1366, 900, 2], [1040, 760, 1]]) {
    const ctx = await b.newContext({viewport: {width: w, height: h}, deviceScaleFactor: dsf});
    await ctx.addInitScript(([dir]) => {
      const listeners = [];
      const reply = (id, result) => setTimeout(() => listeners.forEach(f => f({data: {id, ok: true, result}})), 30);
      window.chrome = {webview: {addEventListener: (t, f) => listeners.push(f), postMessage: m => {
        if (m.action === 'inspect') reply(m.id, window.__inspect);
        else if (m.action === 'readConfig') reply(m.id, {exists: true, path: dir + '\\GoTVR\\gotvr.ini', revision: 'r1', values: {}, duplicates: []});
        else listeners.forEach(f => f({data: {id: m.id, ok: false, error: {code: 'test', message: 'not in test'}}}));
      }}};
    }, [dir]);
    const open = async (size, hash) => { const pg = await ctx.newPage(); const errors = []; pg.on('pageerror', e => errors.push(e.message)); await pg.addInitScript(i => { window.__inspect = i; }, mk(size)); await pg.goto('file://' + ui + '/launcher/index.html' + (hash || '')); await pg.waitForTimeout(700); pg.__errors = errors; return pg; };
    const isOpen = pg => pg.evaluate(() => document.getElementById('guide').open);
    const lessonNotice = 'THE YOUNG JIN VS LORD SHIMURA TRAINING SECTION IN THE INTRODUCTION IS KNOWN TO BE JANKY. I AM TRYING TO FIX IT. IT USES A DIFFERENT BACKEND COMBAT SYSTEM FROM REGULAR GAMEPLAY.';
    const showsLessonNotice = pg => pg.locator('#guide-body .guide-warn strong').evaluate((el, expected) =>
      el.getBoundingClientRect().height > 0 && Number(getComputedStyle(el).fontWeight) >= 600 && el.textContent === expected, lessonNotice);
    let pg = await open(1000);
    check(await isOpen(pg), `${w}: first start - the walkthrough opens`);
    const bugPage = pg => pg.evaluate(() => {
      const body = document.querySelector('#guide-body .guide-buglog');
      return document.querySelector('#guide-title').textContent === 'Running buglog'
        && document.querySelector('#guide-step').textContent === '1 / 4'
        && body && body.textContent === window.GOTVR_BUGLOG.text && body.clientWidth >= body.scrollWidth - 1
        && !body.querySelector('iframe,img,script') && document.getElementById('guide-back').hidden;
    });
    check(await bugPage(pg), w + ': page one is the complete plain-text buglog');
    await pg.screenshot({path: out + '/guide-' + w + '-1.png'});
    await pg.click('#guide-next'); await pg.waitForTimeout(100);
    check((await pg.textContent('#guide-title')) === 'Work in progress' && (await pg.textContent('#guide-step')) === '2 / 4', w + ': page 2');
    check(await showsLessonNotice(pg), w + ': the bold young Jin warning still appears');
    await pg.click('#guide-next'); await pg.waitForTimeout(100);
    check((await pg.textContent('#guide-title')) === 'Required game settings', `${w}: page 3`);
    check((await pg.textContent('#guide-body p.guide-warn b')) === 'ONLY CHANGE GRAPHICS SETTINGS THROUGH THE LAUNCHER. DO NOT CHANGE IN GAME.', `${w}: the bold line on the settings page`);
    check((await pg.textContent('#guide-body')).includes('DLSS/TAA/FSR'), `${w}: upscaling lists FSR`);
    await pg.screenshot({path: `${out}/guide-${w}-2.png`});
    await pg.click('#guide-next'); await pg.waitForTimeout(150);
    check((await pg.textContent('#guide-title')) === 'TIPS AND TRICKS' && (await pg.textContent('#guide-next')) === 'Done', `${w}: page 4, the button says Done`);
    const tips = await pg.textContent('#guide-body');
    check(tips.includes('IN-GAME TUTORIAL') && tips.includes('double-tapping the left trigger') && tips.includes('at the right angle') && tips.includes('Wipe blood off your katana by drawing the blade across your left sleeve near the elbow.') && !/flick[^.]*blood/i.test(tips) && tips.includes('native stereo'), `${w}: final page includes the requested play tips`);
    check(!tips.includes('@everyone') && !tips.includes('Turn CheekyDLSS on.'), `${w}: final page omits the mention and superseded advice`);
    const fit = await pg.evaluate(() => { const d = document.getElementById('guide').getBoundingClientRect(); return d.top >= 0 && d.bottom <= innerHeight && d.left >= 0 && d.right <= innerWidth; });
    check(fit, `${w}: the dialog fits in the window`);
    await pg.screenshot({path: `${out}/guide-${w}-3.png`});
    await pg.evaluate(() => { const e = document.getElementById('guide-body'); e.scrollTop = e.scrollHeight / 2 - 150; }); await pg.screenshot({path: `${out}/guide-${w}-3b.png`});
    await pg.evaluate(() => { const e = document.getElementById('guide-body'); e.scrollTop = e.scrollHeight; }); await pg.screenshot({path: `${out}/guide-${w}-3c.png`});
    await pg.click('#guide-back'); await pg.waitForTimeout(100); check((await pg.textContent('#guide-step')) === '3 / 4', `${w}: Back`);
    await pg.click('#guide-next'); await pg.click('#guide-next'); await pg.waitForTimeout(150);
    check(!(await isOpen(pg)), `${w}: Done closes it`);
    check(pg.__errors.length === 0, `${w}: no script errors ${pg.__errors.join(' | ')}`);
    await pg.close();
    pg = await open(1000); check(!(await isOpen(pg)), `${w}: second start of the same build - not shown`);
    await pg.click('#guide-open'); await pg.waitForTimeout(150); check(await isOpen(pg) && (await pg.textContent('#guide-step')) === '1 / 4', `${w}: "First steps" in the footer opens it again`);
    await pg.keyboard.press('Escape'); await pg.waitForTimeout(100); check(!(await isOpen(pg)), `${w}: Escape closes it`);
    await pg.screenshot({path: `${out}/guide-${w}-footer.png`});
    await pg.close();
    pg = await open(2000); check(await isOpen(pg), `${w}: after an update (other mod files) - shown again`);
    check(await bugPage(pg), `${w}: the updated launcher opens the buglog first`);
    await pg.click('#guide-skip'); await pg.waitForTimeout(100); check(!(await isOpen(pg)), `${w}: Close`); await pg.close();
    pg = await open(2000); check(!(await isOpen(pg)), `${w}: closed early counts as seen`); await pg.close();
    pg = await open(2000);
    await pg.evaluate(() => localStorage.setItem('gotvr.guideSeen',localStorage.getItem('gotvr.guideSeen').replace(window.GOTVR_BUGLOG.revision, 'olderbuglog')));
    await pg.close();
    pg = await open(2000); check(await isOpen(pg) && await bugPage(pg), `${w}: existing install sees the new first page with identical mod files`);
    await pg.click('#guide-skip'); await pg.close();
    pg = await open(2000); check(!(await isOpen(pg)), `${w}: identical files after the warning was seen`); await pg.close();
    pg = await open(3000, '#crash'); check(!(await isOpen(pg)), `${w}: not over the crash report page`); await pg.close();
    pg = await open(3000); check(await isOpen(pg), `${w}: ... and shown at the next ordinary start`); await pg.close();
    await ctx.close();
  }
  await b.close(); console.log(fails ? `${fails} FAILED` : 'all passed'); process.exit(fails ? 1 : 0);
})();
