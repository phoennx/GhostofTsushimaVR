/* First-start walkthrough: four pages, shown once for each launcher build (first install and after every update) and again
   from "First steps" in the footer. Nothing here reads or writes a settings file; "seen" is remembered in the launcher's own
   browser storage (%LOCALAPPDATA%\GoTVR\Launcher\WebView2), keyed by the mod files this launcher carries. */
window.GOTVR_GUIDE = (() => {
  'use strict';
  const KEY = 'gotvr.guideSeen';
  const buglog = window.GOTVR_BUGLOG;
  const GUIDE_REVISION = '4|' + (buglog?.revision || 'missing');
  const esc = s => String(s).replace(/[&<>"]/g, c => ({'&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;'}[c]));
  const list = items => '<ul>' + items.map(i => Array.isArray(i) ? `<li>${esc(i[0])}<ul>${i.slice(1).map(x => `<li>${esc(x)}</li>`).join('')}</ul></li>` : `<li>${esc(i)}</li>`).join('') + '</ul>';
  const SETTINGS = [
    ['Display mode', 'Windowed', 'The headset picture is sized through the window. The launcher selects it when you press Play in VR.'],
    ['Dynamic resolution', 'Off', 'A changing resolution breaks DLSS in VR.'],
    ['VSync', 'Off', 'The headset sets the timing.'],
    ['Motion blur', 'Off', 'Smears the picture when you move your head.'],
    ['Ambient occlusion', 'XeGTAO', 'SSAO can show scenery through your arms. XeGTAO is experimental.'],
    ['Screen-space reflections', 'Off', 'Reflects your hands onto surfaces.'],
    ['Screen-space shadows', 'On', 'Off brings the see-through arms back.'],
    ['Upscaling', 'DLSS/TAA/FSR', 'Pick it in the launcher. DLSS needs an NVIDIA RTX card; FSR runs on every card.'],
  ];
  const TIPS = [
    ["Rendering", [
      "START WITH NATIVE STEREO. THIS IS THE MOST TESTED AND VISUALLY BEST. THEN AER. AFW HAS A LOT OF ISSUES AND NEEDS IMPROVEMENT.",
      "For frame generation, the order goes FidelityFX > DLSS-G > Optical Flow, REGARDLESS OF GPU. EVEN WITH AN RTX 5080, FidelityFX has better performance. FG can be used in native stereo.",
      "NVIDIA Reflex can be turned on if you experience heavy input lag, but I’m not sure how that will impact the game.",
      "Please use the shipped game settings first, and then tune from there. I tried to make the game perform well on default Medium settings.",
    ]],
    ["Sword Combat", [
      "COMBAT IS BEST APPROACHED REALISTICALLY, LIKE IN THE REGULAR GAME. PLAY DEFENSIVELY AND FOCUS ON PARRYING AND COUNTERATTACKS.",
      "Grab your sword sheath with your left hand (if desired — as adult Jin, you can also grab the sheath and move it by double-tapping the left trigger) and grab the hilt with your right. Slide it out of the sheath to draw. If you release your right grip, it goes back into its sheath automatically.",
      "Dual handing brings stability to the blade.",
      "Blocking is done by holding your sword up and intercepting the enemy blade.",
      ["Parrying is akin to blocking, but you must move your sword into their blade to intercept it at the right angle. Think about it like trying to redirect the enemy’s attack, like you flow with their sword. This triggers a parry.","After a parry, the enemy will stumble around you (like in the real game). You will automatically turn to face them UNLESS YOU SNAP TURN OR ANOTHER ENEMY COMES TO ATTACK YOU AT THE SAME TIME."],
      "Perfect parrying is done by moving your sword to parry them RIGHT before the attack lands.",
      "Heavy attacks are done by holding the right trigger, keeping your blade relatively still while it charges, and slashing. Performing a stabbing motion instead will stab.",
    ]],
    ["Bows", [
      "Reach over your left shoulder to grab a bow.",
      "Reach over your right shoulder to grab an arrow.",
      "X swaps to the blowgun. Y swaps bow type.",
      "Right stick changes arrow type AND DOES NOT TURN WHILE HOLDING BOWS.",
      "Pressing the left trigger starts focus time/concentration.",
    ]],
    ["Ghost Weapons", [
      "Grab ghost weapons (kunai, sticky bombs and smoke bombs) at your right hip. Just toss them.",
      "Grab throwables (firecrackers, wind chimes and black powder bombs) from your back pouch. Hold your non-throwing hand up to show a throwing arc, or just toss them.",
      "To use Way of the Flame, grab your blade with your left hand while holding your katana, and drag your hand along the blade.",
    ]],
    ["General", [
      "Bringing your left hand up to your head and hitting the trigger will show your objectives.",
      "Bringing your right hand up to your head and hitting the trigger will blow wind.",
      "Bowing in game is done by bowing in real life.",
      "Flick your wrist to flick the blood off your blade.",
      "A is jump, B is dodge, Y is chain assassinate (IF AVAILABLE), and X is heal (REGULAR ASSASSINATE IF AVAILABLE).",
      "Tap X to heal or hold X for the item wheel. To open the game menu, keep holding X, point the right stick down and let the stick return to centre.",
      "Left trigger alone is focus, or standoff when the option is available.",
    ]],
  ];
  // The buglog is supplied by the build. Preserve text and line breaks as
  // written, including plain URLs or markup, without treating it as HTML.
  const buglogBody = () => '<div class="guide-buglog">' + buglog.text.split('\n').map(line => {
    const style = /^[-*] /.test(line) ? 'item' : /:\s*$/.test(line) ? 'heading' : 'text';
    return '<span class="' + style + '">' + esc(line) + '</span>';
  }).join('\n') + '</div>';
  const PAGES = [
    ...(buglog?.text ? [{title: 'Running buglog', body: buglogBody}] : []),
    {title: 'Work in progress', body: () =>
      `<p>GoTVR is an alpha. Expect bugs, crashes, and things that change from one update to the next.</p>
       <p class="guide-warn"><strong>THE YOUNG JIN VS LORD SHIMURA TRAINING SECTION IN THE INTRODUCTION IS KNOWN TO BE JANKY. I AM TRYING TO FIX IT. IT USES A DIFFERENT BACKEND COMBAT SYSTEM FROM REGULAR GAMEPLAY.</strong></p>
       <p>When something goes wrong, use <b>Report a problem</b> at the bottom of this window. It collects the logs so the problem can be found.</p>
       <p>The next two pages cover the game settings the mod needs and how to play. You can open them again from <b>First steps</b> at the bottom of the window.</p>`},
    {title: 'Required game settings', body: () =>
      `<p class="guide-warn"><b>ONLY CHANGE GRAPHICS SETTINGS THROUGH THE LAUNCHER. DO NOT CHANGE IN GAME.</b></p>
       <p>Press <b>Play in VR</b> to start the game: the launcher sets Windowed and the VR settings it can for that session.</p>
       <table class="guide-table"><tbody>${SETTINGS.map(r => `<tr><th>${esc(r[0])}</th><td class="guide-use">${esc(r[1])}</td><td>${esc(r[2])}</td></tr>`).join('')}</tbody></table>
       <p>If the headset goes black or freezes after a settings change, restart the game.</p>`},
    {title: 'TIPS AND TRICKS', body: () =>
      `<p>THERE IS AN IN-GAME TUTORIAL, BUT IT IS QUITE BASIC.</p>
       <p>The grab locations below are the defaults. To move or resize a zone, open <b>Settings › Combat › Edit grab zones</b>. Reach into the zone before squeezing the grip.</p>
       ${TIPS.map(s => `<h3>${esc(s[0])}</h3>${list(s[1])}`).join('')}`},
  ];
  let page = 0, sig = '';
  const dlg = () => document.getElementById('guide');
  function draw() {
    const d = dlg(); if (!d) return; const p = PAGES[page], last = page === PAGES.length - 1;
    d.querySelector('#guide-step').textContent = `${page + 1} / ${PAGES.length}`;
    d.querySelector('#guide-title').textContent = p.title;
    const b = d.querySelector('#guide-body'); b.innerHTML = p.body(); b.scrollTop = 0;
    d.querySelector('#guide-back').hidden = page === 0;
    d.querySelector('#guide-next').textContent = last ? 'Done' : 'Next';
  }
  function seen() { try { localStorage.setItem(KEY, sig || 'seen'); } catch {} }
  function open(at) { const d = dlg(); if (!d) return; page = at || 0; draw(); if (!d.open) d.showModal(); d.querySelector('#guide-next').focus(); }
  function init() {
    const d = dlg(); if (!d || d.dataset.ready) return; d.dataset.ready = '1';
    d.querySelector('#guide-back').onclick = () => { if (page > 0) { page--; draw(); } };
    d.querySelector('#guide-next').onclick = () => { if (page < PAGES.length - 1) { page++; draw(); } else d.close(); };
    d.querySelector('#guide-skip').onclick = () => d.close();
    d.addEventListener('close', seen);
    const again = document.getElementById('guide-open'); if (again) again.onclick = e => { e.preventDefault(); open(0); };
  }
  // signature: what identifies this launcher build (the mod files it carries). Shown when it differs from the one last seen.
  function maybeShow(signature) {
    init(); sig = GUIDE_REVISION + '|' + (signature || 'seen');
    let last = ''; try { last = localStorage.getItem(KEY) || ''; } catch {}
    if (last === sig || location.hash === '#crash') return false;
    open(0); return true;
  }
  document.addEventListener('DOMContentLoaded', init);
  return {maybeShow, open, pages: PAGES.length};
})();
