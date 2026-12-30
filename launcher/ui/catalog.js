/* GoTVR launcher catalog: headsets, controller layouts, player settings and the controls guide.
   Settings name the file, section and key they edit. Values always come from those live files (the owner profile only when
   gotvr.ini does not exist); nothing here is ever written as a default. Sources for every control: the mod's vrinput.h / xrinput.h /
   stance.h / ghost.h / throw.h, the [controls] section of gotvr.ini and docs/CONTROL_SCHEME.txt. */
(() => {
'use strict';

// ---------------------------------------------------------------- headsets
// panel: native pixels per eye (manufacturer / spec pages); lens (optional): the per-eye render size that is 1:1 with the panel
// at the lens centre - the resolution steps are based on it where known; hz: refresh rates the headset offers; scheme: its controllers.
window.GOTVR_HEADSETS = {
  quest3:  {name: 'Meta Quest 3', panel: [2064, 2208], hz: [72, 80, 90, 120], scheme: 'touch'},
  quest3s: {name: 'Meta Quest 3S', panel: [1832, 1920], hz: [72, 80, 90, 120], scheme: 'touch'},
  quest2:  {name: 'Meta Quest 2', panel: [1832, 1920], hz: [72, 80, 90, 120], scheme: 'touch2'},   // 25 Nov (owner): Quest 2 as its own headset and controllers
  beyond2: {name: 'Bigscreen Beyond 2 / 2e', panel: [2560, 2560], hz: [75, 90], scheme: 'steamvr'},
  index:   {name: 'Valve Index', panel: [1440, 1600], hz: [80, 90, 120, 144], scheme: 'index'},
  frame:   {name: 'Steam Frame', panel: [2160, 2160], hz: [72, 80, 90, 120, 144], scheme: 'frame'},
  // lens: the render size per eye that is 1:1 with the panel at the lens centre (the lens's barrel distortion needs more pixels
  // there than the panel has). PS VR2: 2804 x 2860 = SteamVR's 68 %, the size PS VR2 owners use as native (25 Nov: Liam picked
  // "100 % · panel" = 2048, about 28 % under it - the blur he reported).
  psvr2:   {name: 'PlayStation VR2', panel: [2000, 2040], lens: [2804, 2860], hz: [90, 120], scheme: 'sense'},
  crystal: {name: 'Pimax Crystal / Crystal Light', panel: [2880, 2880], hz: [72, 90, 120], scheme: 'pimax'},
  crystalsuper: {name: 'Pimax Crystal Super', panel: [3840, 3840], hz: [72, 90], scheme: 'pimax'},
  dreamair:{name: 'Pimax Dream Air', panel: [3840, 3552], hz: [72, 90], scheme: 'pimax'},
  other:   {name: 'Other OpenXR headset', panel: null, hz: null, scheme: 'touch'},
};
// Display order for the headset selector.
window.GOTVR_HEADSET_ORDER = ['quest3', 'quest3s', 'quest2', 'beyond2', 'index', 'frame', 'psvr2', 'crystal', 'crystalsuper', 'dreamair', 'other'];
// A name reported by Windows, the runtime or SteamVR -> headset id.
window.GOTVR_HEADSET_FROM_NAME = name => {
  const n = String(name || '').toLowerCase().replace(/[_-]/g,' ');
  if (/controller|base station|tracking reference/.test(n)) return '';
  if (/\bbeyond\s*2e?\b/.test(n)) return 'beyond2';
  if (/quest\s*3\s*s/.test(n)) return 'quest3s';
  if (/quest\s*3/.test(n)) return 'quest3';
  if (/quest\s*2/.test(n)) return 'quest2';
  if (/dream\s*air/.test(n)) return 'dreamair';
  if (/crystal\s*super/.test(n)) return 'crystalsuper';
  if (/pimax.*crystal|crystal\s*light/.test(n)) return 'crystal';
  if (/steam\s*frame/.test(n)) return 'frame';
  if (/(playstation|ps)\s*vr\s*2|psvr\s*2/.test(n)) return 'psvr2';   // a full product name only: a bare "vr2" matched other peripherals (a Quest 3 read as a PS VR2)
  if (/valve\s*index|index\s*hmd/.test(n)) return 'index';
  return '';
};

// SteamVR supplies the paired controllers independently of the Beyond headset.
window.GOTVR_BEYOND_SCHEME = (choice,last) => {
  if(choice==='index' || choice==='vive') return choice;
  if(!last?.found || window.GOTVR_HEADSET_FROM_NAME(last.system)!=='beyond2') return 'steamvr';
  const ids=[last.leftProfile,last.rightProfile].filter(p=>p && p!=='(none)').map(p=>{
    if(p==='/interaction_profiles/valve/index_controller')return 'index';
    if(p==='/interaction_profiles/htc/vive_controller')return 'vive';
    if(/^\/interaction_profiles\/(oculus|meta|facebook)\/touch/.test(p))return 'touch';
    return 'steamvr';
  });
  return ids.length && ids.every(id=>id===ids[0]) ? ids[0] : 'steamvr';
};

// ---------------------------------------------------------------- controller layouts
// Canonical controls (the mod's Quest-style names): LX lower-left, LY upper-left, LM left menu, RA lower-right, RB upper-right,
// LT/RT triggers, LG/RG grips, LS/RS sticks, LSC/RSC stick clicks. Each layout says which physical control does that job.
window.GOTVR_SCHEMES = {
  steamvr: {name: 'SteamVR controllers', labels: {LX:'Left primary', LY:'Left secondary', LM:'Pause', RA:'Right primary', RB:'Right secondary', LT:'Left trigger', RT:'Right trigger', LG:'Left grip', RG:'Right grip', LS:'Left movement axis', RS:'Right turn axis', LSC:'Left stick or pad click', RSC:'Right stick or pad click', RECENTER:'Recenter in SteamVR, or F11'},
    note: 'Beyond uses separately paired SteamVR controllers. Choose your paired controllers or play once with them connected. SteamVR supplies their position and rotation through the grip pose and their pointing direction through the aim pose.'},
  vive: {name: 'HTC Vive wands', labels: {LX:'Left pad centre click', LY:'Left upper menu button', LM:'Left grip + left pad click', RA:'Right pad centre click', RB:'Right upper menu button', LT:'Left trigger', RT:'Right trigger', LG:'Left grip', RG:'Right grip', LS:'Left trackpad', RS:'Right trackpad', LSC:'Left outer pad click', RSC:'Right outer pad click', RECENTER:'Recenter in SteamVR, or F11'},
    note: 'Slide your thumb across the left pad to move and the right pad to turn. Click the centre for the lower face button, or the outside for a stick click. The Steam button opens the SteamVR dashboard.'},
  touch: {name: 'Meta Touch Plus controllers', labels: {LX: 'X', LY: 'Y', LM: 'Menu (≡)', RA: 'A', RB: 'B', LT: 'Left trigger', RT: 'Right trigger', LG: 'Left grip', RG: 'Right grip', LS: 'Left stick', RS: 'Right stick', LSC: 'Left stick click', RSC: 'Right stick click', RECENTER: 'Hold the Meta button'},
    note: 'Quest 3 and Quest 3S ship with Touch Plus controllers. X and Y are on the left, A and B on the right.'},
  touch2: {name: 'Meta Touch controllers (Quest 2)', labels: {LX: 'X', LY: 'Y', LM: 'Menu (≡)', RA: 'A', RB: 'B', LT: 'Left trigger', RT: 'Right trigger', LG: 'Left grip', RG: 'Right grip', LS: 'Left stick', RS: 'Right stick', LSC: 'Left stick click', RSC: 'Right stick click', RECENTER: 'Hold the Meta button'},
    note: 'Quest 2 uses ringed Touch controllers with X and Y on the left, A and B on the right and Menu on the left. Hand placement has its own saved Quest 2 calibration.'},
  sense: {name: 'PlayStation VR2 Sense controllers', labels: {LX: '□ Square', LY: '△ Triangle', LM: 'Create', RA: '✕ Cross', RB: '○ Circle', LT: 'L2', RT: 'R2', LG: 'L1', RG: 'R1', LS: 'Left stick', RS: 'Right stick', LSC: 'L3 (left stick click)', RSC: 'R3 (right stick click)', RECENTER: 'Recenter in SteamVR, or F11'},
    note: 'Sense controllers have no OpenXR profile of their own: SteamVR presents them to games as Touch controllers, so Square and Triangle work as X and Y, Cross and Circle as A and B. If a button acts differently, change it in SteamVR → Settings → Controllers → Manage controller bindings → Ghost of Tsushima VR.'},
  index: {name: 'Valve Index controllers', labels: {LX: 'Left A (lower)', LY: 'Left B (upper)', LM: 'Left trackpad (press firmly)', RA: 'A (lower)', RB: 'B (upper)', LT: 'Left trigger', RT: 'Right trigger', LG: 'Left grip (squeeze the handle)', RG: 'Right grip (squeeze the handle)', LS: 'Left stick', RS: 'Right stick', LSC: 'Left stick click', RSC: 'Right stick click', RECENTER: 'Recenter in SteamVR, or F11'},
    note: 'The lower button works as Quest X / A and the upper as Y / B on each hand. Index has no menu button (its system button belongs to SteamVR), so the pause menu is a firm press of the left trackpad. The grips answer to a squeeze (their force sensor), not to a hand merely resting on them; Settings › Controls sets how hard.', needsNewHost: true},
  frame: {name: 'Steam Frame controllers', labels: {LX: 'D-pad down', LY: 'D-pad up (or left / right)', LM: 'View', RA: 'A', RB: 'B (or X / Y)', LT: 'Left trigger', RT: 'Right trigger', LG: 'Left grip', RG: 'Right grip', LS: 'Left stick', RS: 'Right stick', LSC: 'Left stick click', RSC: 'Right stick click', RECENTER: 'Recenter in SteamVR, or F11'},
    note: 'Laid out the way SteamVR itself maps Touch games onto the Frame controller: the D-pad\'s bottom button is X and its other three are Y; View is the menu; A is A and the other three right buttons are B. The bumpers are free.', needsNewHost: true},
  pimax: {name: 'Pimax controllers', labels: {LX: 'X (lower left button)', LY: 'Y (upper left button)', LM: 'Menu: hold the left trigger + Y', RA: 'A (lower right button)', RB: 'B (upper right button)', LT: 'Left trigger', RT: 'Right trigger', LG: 'Left grip', RG: 'Right grip', LS: 'Left stick', RS: 'Right stick', LSC: 'Left stick click', RSC: 'Right stick click', RECENTER: 'Recenter in Pimax Play / SteamVR, or F11'},
    note: 'Pimax controllers can appear as Touch or Index depending on the runtime. Check their pitch under VRIK / World. They have no trackpad, so the pause menu is a button hold: with nothing in your hands, hold the left trigger and Y (the upper left button) for two seconds (on by itself with SteamVR; otherwise turn on Pause menu by button hold under Settings › Controls). You can also give "Menu button" a button in SteamVR → Manage controller bindings → Ghost of Tsushima VR. If the grips do not answer, set Valve Index grip force to 0 there.'},
};
// What each canonical control does (summary for the diagram).
window.GOTVR_BUTTON_JOBS = {
  LX: 'Heal (tap) · item wheel (hold) · assassinate while the game offers it · bow ↔ blowgun · previous item while holding a ghost weapon or throwable',
  LY: 'Chain assassination while the game offers one (no quick attack) · in menus: the game\'s Y · half bow ↔ long bow · next item while holding a ghost weapon or throwable',
  LM: 'Pause menu',
  RA: 'Jump',
  RB: 'Dodge',
  LT: 'Focus · when Standoff appears, tap with an empty left hand · with the bow: Concentration',
  RT: 'Interact / pick up · with the katana: charge a heavy attack',
  LG: 'Grab the bow, sheath, ghost weapons or throwables',
  RG: 'Grab the katana hilt, arrows, ghost weapons or throwables',
  LS: 'Move · click: sprint',
  RS: 'Snap turn · click: crouch · with the bow: arrow / dart type',
};

// ---------------------------------------------------------------- rendering modes
// OFXR frame generation runs only in native same-frame stereo (xr=4, vr_same_frame=1, vr_afw=0); the host turns it off in
// alternate-eye and AFW, so the launcher locks it at Off there. A custom mode is judged by its own INI keys.
const sameFrame = s => s.mode === 'custom' ? s.vr_same_frame === '1' && s.vr_afw !== '1' : s.mode === 'native';
const SAME_FRAME_ONLY = 'Off outside native same-frame stereo: OFXR frame generation does not run in alternate-eye or AFW. Choose Native stereo on the Play page to use it.';
window.GOTVR_MODES = {
  native: {label: 'Native stereo', keys: {xr: '4', vr_same_frame: '1', vr_afw: '0'}},
  aer: {label: 'Alternate-eye stereo', keys: {xr: '4', vr_same_frame: '0', vr_afw: '0'}},
  afw: {label: 'AFW · experimental', keys: {xr: '4', vr_same_frame: '0', vr_afw: '1'}},
};

// ---------------------------------------------------------------- player settings
// file: an id from the launcher's INI list (gotvr, cheeky, ofxr, ofxr-profile, ofxr-host); section; key.
// type: select | toggle | text | number. pending: saved for a coming mod build (not read yet). locked(state) -> reason or ''.
const G = (key, o) => Object.assign({file: 'gotvr', section: 'gotvr', key}, o);
// Custom width x height per eye: the mod uses it only when both are 512 - 8192 and a resolution other than "Use the game's size" is chosen.
const customSizeOk = v => +v >= 512 && +v <= 8192;
const customSizeOn = s => customSizeOk(s.render_width) && customSizeOk(s.render_height) && s.render_size !== '0';
window.GOTVR_CUSTOM_SIZE = {ok: customSizeOk, on: customSizeOn};   // app.js: the Custom entry of Resolution per eye and its box
const customSizeNote = s => { const w = +s.render_width || 0, h = +s.render_height || 0;
  if (!w && !h) return '';
  if (!customSizeOk(w) || !customSizeOk(h)) return 'Your INI holds a custom size the mod does not use (both width and height must be 512 to 8192). Choose Custom to set it, or any listed size to clear it.';
  if (s.render_size === '0') return 'Your INI holds a custom size, but "Use the game\'s size" is chosen, so it is not used. Choose Custom to use it.';
  return `Custom size, used from the next launch: ${w} × ${h} per eye.`; };
// The four [controls] values of each custom sphere are a group. See vrinput.h,
// bow.h, throw.h and the katana draw check in gotvr.cpp. An incomplete group or
// radius 0 leaves that item's original geometry and calibration in control.
const grabZones = window.GOTVR_GRAB_ZONES = {
  category: 'Combat', label: 'Grab zones', id: 'grab-zones',
  help: 'Move and resize the grab zones for your katana, bow, arrows, ghost weapons and throwables on a 3D body.',
  targets: [
    {id: 'katana', label: 'Katana', hint: 'Press the right grip to draw. Your left hand still grabs the sheath at your hip.'},
    {id: 'bow', label: 'Bow', hint: 'Press the left grip with the katana sheathed.'},
    {id: 'arrow', label: 'Arrows', hint: 'Press the right grip while holding the bow.'},
    {id: 'hip', label: 'Ghost weapons', hint: 'Either grip for kunai, sticky bombs or smoke bombs.'},
    {id: 'pouch', label: 'Throwables', hint: 'Either grip for wind chimes, firecrackers or black powder bombs.'},
  ],
  axes: [
    {id: 'x', start: 'Left', end: 'Right', min: -100, max: 100},
    {id: 'y', start: 'Down', end: 'Up', min: -150, max: 75},
    {id: 'z', start: 'Back', end: 'Front', min: -100, max: 100},
    {id: 'radius', start: 'Radius', end: '', min: 2, max: 60},
  ],
  key: (target,axis) => 'grab_' + target + '_' + axis + '_cm',
};
const grabFields = grabZones.targets.flatMap(target => grabZones.axes.map(axis => {
  const key = grabZones.key(target.id, axis.id);
  return G(key, {id: key, section: 'controls', label: target.label + ' · ' + axis.start + (axis.end ? ' / ' + axis.end : ''),
    category: grabZones.category, type: 'number', hidden: true, restart: true, unit: 'cm', step: .5,
    min: axis.id === 'radius' ? 0 : axis.min, max: axis.max, help: target.hint});
}));
grabZones.keywords = [...grabFields.map(f => f.key), ...grabZones.targets.map(t => t.hint), 'quiver pouch holster'].join(' ');
window.GOTVR_SETTINGS = [
  // Audio
  G('sound_swing_gain', {id: 'sound_swing_gain', label: 'Light sword swing', category: 'Audio', type: 'range',
    min: 0, max: 3, step: .01, displayDivisor: .01, unit: '%', fallback: '0.60', restart: true, help: 'Volume of the whoosh when you swing the katana.'}),
  G('sound_swing_heavy_volume', {id: 'sound_swing_heavy_volume', label: 'Heavy sword swing', category: 'Audio', type: 'range',
    min: 0, max: 2, step: .01, displayDivisor: .01, unit: '%', fallback: '0.75', restart: true, help: 'Volume of a charged katana swing.'}),
  G('sword_collision_volume_percent', {id: 'sword_collision_volume_percent', label: 'Sword collisions', category: 'Audio', type: 'range',
    min: 0, max: 100, step: 1, unit: '%', fallback: '100', restart: true, help: 'Volume of katana impacts against the environment when weapon collisions are enabled.'}),
  G('sword_draw_sheathe_volume_percent', {id: 'sword_draw_sheathe_volume_percent', label: 'Drawing and sheathing', category: 'Audio', type: 'range',
    min: 0, max: 100, step: 1, unit: '%', fallback: '100', restart: true, help: 'Volume of the katana moving in and out of its sheath.'}),
  // Menu smoothing defaults on. Other optional displays and fatigue default off.
  // Picture
  G('render_step_aspect', {id: 'render_step_aspect', hidden: true, type: 'text', fallback: 'square', label: 'Resolution step proportions', category: 'Picture', help: 'Square or the headset reference width and height.'}),
  G('render_size', {id: 'render_size', label: 'Resolution per eye', category: 'Picture', type: 'select', dynamicOptions: 'resolution',
    help: 'Steps follow your headset\'s own panel. Square per eye uses the longer side for both dimensions. Clear it for headset proportions. Custom keeps the exact width and height you enter. Higher is sharper and costs more GPU time. The launcher selects Windowed before VR launch so this resolution can apply; desktop size is kept.',
    warn: s => customSizeNote(s)}),
  G('vr_aa', {id: 'vr_aa', label: 'Anti-aliasing', category: 'Picture', type: 'select', options: [['DLSS', 'NVIDIA DLSS'], ['FSR', 'AMD FSR 3 · any graphics card'], ['TAA', 'TAA · no upscaling']], help: 'DLSS needs an NVIDIA RTX card. FSR is the game\'s own FSR 3.1 upscaler and runs on every card; GoTVR gives each eye its own FSR history, as it does for DLSS. Applies at next launch.'}),
  G('fsr_quality', {id: 'fsr_quality', label: 'FSR quality', category: 'Picture', type: 'select', fallback: 'quality', options: [['quality', 'Quality'], ['balanced', 'Balanced'], ['performance', 'Performance'], ['ultra_performance', 'Ultra performance'], ['native', 'Native · no upscaling, FSR anti-aliasing'], ['game', 'Use game setting']],
    help: 'Quality keeps detail; Performance renders less. Applies at next launch.', locked: s => s.vr_aa !== 'FSR' ? 'Choose AMD FSR 3 first.' : ''}),
  G('fsr_sharpness', {id: 'fsr_sharpness', label: 'FSR sharpening', category: 'Picture', type: 'number', min: -1, max: 1, step: 0.1, fallback: '-1',
    help: '-1 keeps the game\'s own sharpening. 0 turns FSR\'s sharpening off (thin edges can shimmer less in a headset); up to 1 is stronger.', locked: s => s.vr_aa !== 'FSR' ? 'Choose AMD FSR 3 first.' : ''}),
  G('dlss_quality', {id: 'dlss_quality', label: 'DLSS quality', category: 'Picture', type: 'select', options: [['game', 'Use game setting'], ['quality', 'Quality'], ['balanced', 'Balanced'], ['performance', 'Performance'], ['ultra_performance', 'Ultra performance'], ['dlaa', 'DLAA · native resolution']],
      help: 'Quality keeps detail; Performance renders less. Use game setting keeps the saved quality while enabling DLSS. Save prepares your next launch, including launches through Steam.', locked: s => s.vr_aa !== 'DLSS' ? 'Choose NVIDIA DLSS first.' : ''}),
  {id: 'dlss_sharpness', file: 'game', section: 'Graphics', key: 'UpscaleSharpness', label: 'DLSS sharpness', category: 'Picture',
    type: 'range', unit: '%', displayDivisor: 10, min: 0, max: 1000, step: 1, restart: true,
    help: '50% keeps the original DLSS image. Raise it to sharpen edges or lower it for a softer image. Uses the game’s Upscale Sharpness setting.',
    locked: s => s.vr_aa !== 'DLSS' ? 'Choose NVIDIA DLSS first.' : s.dlss_sharpness === '' ? 'The game has not saved its Upscale Sharpness setting yet.' : ''},
  // The custom width x height per eye: chosen as "Custom" in Resolution per eye, which opens a box for both (app.js customSizeBox); no rows of their own.
  G('render_width', {id: 'render_width', hidden: true, label: 'Custom width per eye', category: 'Hidden', type: 'number', min: 0, max: 8192, fallback: '0', help: ''}),
  G('render_height', {id: 'render_height', hidden: true, label: 'Custom height per eye', category: 'Hidden', type: 'number', min: 0, max: 8192, fallback: '0', help: ''}),
  G('render_size_dynamic', {id: 'render_size_dynamic', label: 'Adaptive resolution', category: 'Picture', type: 'toggle', help: 'Let the mod lower the render size under sustained load. The selected resolution is its ceiling.',
    locked: s => customSizeOn(s) ? 'Not used with a custom resolution.' : ''}),
  G('afw_preset', {id: 'afw_preset', group: 'Rendering', label: 'AFW preset', category: 'Picture', type: 'select',
    options: [['quality', 'Quality'], ['balanced', 'Balanced'], ['performance', 'Performance']], fallback: 'quality', restart: true,
    source: 'mod/src/host.cpp / afw_preset',
    help: 'Quality prioritizes detail. Balanced trades some detail for speed. Performance aims for the lowest GPU cost. Applies to SDR and HDR on the next launch. Requires Shader Model 6.',
    locked: s => s.play_mode === 'flat' || !(s.mode === 'afw' || (s.mode === 'custom' && s.vr_afw === '1' && s.xr === '4' && s.vr_same_frame === '0')) ? 'Choose AFW under VR rendering on the Play page.' : ''}),
  G('desktop_mirror_30fps', {id: 'desktop_mirror_30fps', group: 'Frame pacing', label: 'Limit desktop mirror to 30 fps', category: 'Picture', type: 'toggle', fallback: '1', restart: true,
    help: 'On by default. Request 30 new desktop frames per second to reduce GPU work. Headset refresh is unchanged. Turn off for smoother desktop recording.'}),
  G('desktop_mirror_single_eye', {id: 'desktop_mirror_single_eye', group: 'Frame pacing', label: 'Single-eye desktop recording', category: 'Picture', type: 'toggle', fallback: '0', restart: true,
    help: 'Record the widescreen mirror from one eye. Try this if fast objects leave double edges in OBS Display Capture. The desktop view shifts slightly to one side. The headset still uses both eyes.'}),
  G('xr_turbo', {id: 'xr_turbo', group: 'Frame pacing', label: 'Turbo frame pacing', category: 'Picture', type: 'toggle', fallback: '0', restart: true,
    warn: s => s.xr_even_pacing === '1' ? 'Turbo pauses while Even pacing is on.' : +s.vr_frame_generation > 0 ? 'Turbo pauses while OFXR frame generation is selected.' : '',
    help: 'Start the next game frame while the headset finishes the previous one. Gains depend on the runtime. For use with frame generation and Even pacing off. Disable the VectorXR or OpenXR Toolkit layer for GoTVRHost to try this option. Applies at next launch.'}),
  G('xr_even_pacing', {id: 'xr_even_pacing', group: 'Frame pacing', label: 'Even pacing', category: 'Picture', type: 'toggle', fallback: '0',
    help: 'Off by default. Use it if frames feel uneven. On: the game runs at your headset\'s rate while it can keep up, and at exactly half that rate while it cannot, instead of an uneven rate in between. Turn on your headset\'s motion smoothing with it. Not used with frame generation. Applies at next launch.'}),
  G('pair_late_warp', {id: 'pair_late_warp', group: 'Frame pacing', label: 'Late warp', category: 'Picture', type: 'toggle', fallback: '0', restart: true,
    source: 'mod/src/host.cpp / pair_late_warp',
    help: 'Updates both eyes for your latest head position. On in new profiles. If movement stutters, turn this off and restart the game.',
    warn: s => s.mode === 'afw' || (s.mode === 'custom' && s.vr_afw === '1') ? 'AFW uses its own reprojection.' : sameFrame(s) && +s.vr_frame_generation > 0 ? 'Inactive while OFXR generates frames.' : ''}),
  G('vr_frame_generation', {id: 'vr_frame_generation', group: 'Frame generation', label: 'Frame generation (OFXR)', category: 'Picture', type: 'select', options: [['0', 'Off'], ['1', 'OFXR optical flow'], ['2', 'OFXR DLSSG · compatible GPU'], ['3', 'FidelityFX interpolation · experimental']],
    help: 'Generated frames between the game\'s frames, inside the VR host. Native same-frame stereo only; the host turns it off in AER, AFW and menus.',
    showsWhenLocked: s => s.$ofxr && !sameFrame(s) ? '0' : null,
    locked: s => !s.$ofxr ? 'OFXR is not installed (Updates page).' : !sameFrame(s) ? SAME_FRAME_ONLY : ''}),
  {id: 'ofxr_multiplier', group: 'Frame generation', label: 'OFXR multiplier', category: 'Picture', type: 'select', options: [['0', '2× · one generated frame'], ['1', '3× · two generated frames']], composite: 'ofxr_triple',
    help: 'Choose 2× or 3× for optical flow. FidelityFX interpolation always uses 2×. Your saved multiplier is kept when another method is selected.',
    locked: s => !s.$ofxr ? 'OFXR is not installed (Updates page).' : !sameFrame(s) ? SAME_FRAME_ONLY : s.vr_frame_generation === '3' ? 'FidelityFX interpolation uses 2×.' : ''},
  G('foveated_dlss', {id: 'foveated_dlss', group: 'Foveated DLSS (Cheeky)', label: 'Cheeky foveated DLSS', category: 'Picture', type: 'toggle', help: 'Full DLSS where you look, lighter processing at the edges.',
    locked: s => !s.$cheeky ? 'Cheeky is not installed (Updates page).' : s.vr_aa !== 'DLSS' ? 'Needs NVIDIA DLSS.' : ''}),
  {id: 'cheeky_center_preset', group: 'Foveated DLSS (Cheeky)', file: 'cheeky', section: 'CheekyFoveatedDLSS', key: 'CenterPreset', label: 'Center DLSS transformer preset', category: 'Picture', type: 'select', fallback: '0', restart: true,
    options: [['0', 'Follow overall'], ['5', 'E'], ['10', 'J'], ['11', 'K'], ['12', 'L'], ['13', 'M']],
    // Cheeky passes the overall hint through at 0. Update the label as the player
    // edits Graphics, keeping the saved choice independent of the current hint.
    dynamicOptions: (s, choices) => {
      const overall = s.dlss_preset || '0';
      if (overall === '0' || (s.dlss_latest_override === '2' && +overall >= 10)) return [...choices];
      const name = choices.find(([value]) => value === overall)?.[1] || overall;
      return [['0', choices[0][1] + ' · ' + name], ...choices.slice(1)];
    },
    help: 'By default, the center follows the DLSS transformer preset in Graphics. Choose a letter to change only the center on the next launch. Older runtimes may ignore newer presets.',
    locked: s => !s.$cheeky ? 'Install Cheeky from Updates to change this preset.' : s.vr_aa !== 'DLSS' ? 'Select NVIDIA DLSS under Picture to change this preset.' : '',
    warn: s => !s.$cheeky || s.vr_aa !== 'DLSS' ? '' : s.foveated_dlss !== '1' ? 'Applies when Cheeky foveated DLSS is active.' : s.dlss_latest_override === '2' ? 'DLSS 3.7.0 supports E. J, K, L and M need a newer runtime.' : ''},
  G('foveated_dlss_auto_motion', {id: 'foveated_dlss_auto_motion', group: 'Foveated DLSS (Cheeky)', label: 'Automatic center motion correction', category: 'Picture', type: 'toggle', fallback: '1', restart: true,
    help: 'Corrects motion when the center uses DLSS preset K on supported versions of the GoTVR Cheeky patch. Turn this and the manual override off to use the original behavior.',
    locked: s => !s.$cheeky ? 'Cheeky is not installed.' : '',
    warn: s => s.foveated_dlss !== '1' || s.vr_aa !== 'DLSS' ? 'Applies when Cheeky foveated DLSS is active.' : ''}),
  {id: 'cheeky_center_motion', group: 'Foveated DLSS (Cheeky)', file: 'cheeky', section: 'CheekyFoveatedDLSS', key: 'FixMotionBlur', label: 'Always request center correction', category: 'Picture', type: 'toggle', fallback: '0', restart: true,
    help: 'Turn on if the center of the view bends or smears when you move. Uses a separate motion image for the center. Costs a little GPU time and works without neural rendering.',
    locked: s => !s.$cheeky ? 'Cheeky is not installed.' : '',
    warn: s => s.foveated_dlss !== '1' || s.vr_aa !== 'DLSS' ? 'Applies when Cheeky foveated DLSS is active.' : ''},
  {id: 'cheeky_width', group: 'Foveated DLSS (Cheeky)', file: 'cheeky', section: 'CheekyFoveatedDLSS', key: 'Width', label: 'Fovea width', category: 'Picture', type: 'select', options: [['0.35', '35%'], ['0.45', '45%'], ['0.55', '55% · Cheeky default'], ['0.65', '65%'], ['0.75', '75%']],
    help: 'Share of the image width at full DLSS. Smaller is faster; the edge is easier to notice.', locked: s => !s.$cheeky ? 'Cheeky is not installed.' : ''},
  {id: 'cheeky_height', group: 'Foveated DLSS (Cheeky)', file: 'cheeky', section: 'CheekyFoveatedDLSS', key: 'Height', label: 'Fovea height', category: 'Picture', type: 'select', options: [['0.35', '35%'], ['0.45', '45% · Cheeky default'], ['0.55', '55%'], ['0.65', '65%'], ['0.75', '75%']],
    help: 'Share of the image height at full DLSS.', locked: s => !s.$cheeky ? 'Cheeky is not installed.' : ''},
  {id: 'cheeky_periphery', group: 'Foveated DLSS (Cheeky)', file: 'cheeky', section: 'CheekyFoveatedDLSS', key: 'PeripheralDlaaScale', label: 'Edge resolution', category: 'Picture', type: 'select', options: [['0.5', '50%'], ['0.6', '60%'], ['0.75', '75% · Cheeky default'], ['0.9', '90%'], ['1', '100%']],
    help: 'Resolution of the edges compared with the game\'s DLSS input.', locked: s => !s.$cheeky ? 'Cheeky is not installed.' : ''},
  // HUD warnings
  G('fx_vignette', {id: 'fx_vignette', label: 'Combat vignette', category: 'HUD', group: 'Combat feedback', type: 'toggle', help: 'The mod\'s combat edge effects (damage, block and parry flashes).'}),
  G('fx_low_health', {id: 'fx_low_health', label: 'Low-health warning', category: 'HUD', group: 'Combat feedback', type: 'toggle', help: 'The heartbeat vignette at low health.'}),
  // HUD: optional displays. Each one is added to the normal HUD and the wrist display; none replaces, cuts or hides them.
  G('hud_katana_v2', {id: 'hud_katana_v2', group: 'Extra HUD displays', label: 'Health and resolve on the katana', category: 'HUD', type: 'toggle', fallback: '0', restart: true, keywords: 'blade sword hud',
    help: 'Off by default. Adds your health and resolve to the drawn blade. Your normal HUD and wrist display stay as they are.'}),
  G('hud_ranged_v2', {id: 'hud_ranged_v2', group: 'Extra HUD displays', label: 'Bow and blowgun ammo display', category: 'HUD', type: 'toggle', fallback: '0', restart: true, keywords: 'arrow dart count ranged hud',
    help: 'Off by default. Shows your arrows or darts beside the bow or blowgun when you turn it into view. Your normal HUD and wrist display stay as they are.'}),
  G('hud_ranged_delay_ms', {id: 'hud_ranged_delay_ms', group: 'Extra HUD displays', label: 'Ammo display delay', category: 'HUD', type: 'range', min: 0, max: 2000, step: 10, unit: ' ms', fallback: '250', restart: true,
    help: 'How long you look at the bow or blowgun before the ammo display appears. 1000 ms is one second; 0 shows it at once.',
    locked: s => s.hud_ranged_v2 !== '1' ? 'Turn on "Bow and blowgun ammo display" first.' : ''}),
  G('hud_ranged_opacity', {id: 'hud_ranged_opacity', group: 'Extra HUD displays', label: 'Ammo display opacity', category: 'HUD', type: 'range', min: 10, max: 100, step: 1, unit: '%', fallback: '80', restart: true,
    help: 'Lower values let more of the world show through. 100% is solid.',
    locked: s => s.hud_ranged_v2 !== '1' ? 'Turn on "Bow and blowgun ammo display" first.' : ''}),
  G('hud_sight_v2', {id: 'hud_sight_v2', group: 'Extra HUD displays', label: 'Bow and blowgun sight', category: 'HUD', type: 'toggle', fallback: '0', restart: true, keywords: 'reticle crosshair aim',
    help: 'Off by default. Shows a ring where your bow or blowgun points. It does not change where shots go.'}),
  G('hud_sight_drop', {id: 'hud_sight_drop', group: 'Extra HUD displays', label: 'Arrow drop marker', category: 'HUD', type: 'toggle', fallback: '0', restart: true, keywords: 'reticle crosshair aim ballistic',
    help: 'Off by default. While drawing a bow, see up to three marks below the aiming ring that estimate arrow drop at different ranges. This does not change arrow flight.',
    locked: s => s.hud_sight_v2 !== '1' ? 'Turn on "Bow and blowgun sight" first.' : ''}),
  G('hud_sight_size', {id: 'hud_sight_size', group: 'Extra HUD displays', label: 'Sight size', category: 'HUD', type: 'range', min: 50, max: 200, step: 1, unit: '%', fallback: '100', restart: true, keywords: 'reticle crosshair aim',
    help: 'Size of the aiming mark. 100% is the normal size.',
    locked: s => s.hud_sight_v2 !== '1' ? 'Turn on "Bow and blowgun sight" first.' : ''}),
  G('hud_sight_opacity', {id: 'hud_sight_opacity', group: 'Extra HUD displays', label: 'Sight opacity', category: 'HUD', type: 'range', min: 15, max: 100, step: 1, unit: '%', fallback: '90', restart: true, keywords: 'reticle crosshair aim',
    help: 'Lower values let more of the target show through. 100% is solid.',
    locked: s => s.hud_sight_v2 !== '1' ? 'Turn on "Bow and blowgun sight" first.' : ''}),
  // Combat
  G('combat_style', {id: 'combat_style', label: 'Combat Style', category: 'Combat', type: 'select', fallback: 'realism', restart: true,
    options: [['realism', 'Realism (Experimental - more challenging)'], ['classic', 'Realism/arcade-y (Prior combat builds)']],
    help: 'Realism uses the new guard and parry rules. Realism/arcade-y uses combat from release 0.4. Changes apply on your next launch.'}),
  G('failed_defense_protection', {id: 'failed_defense_protection', label: 'Failed defense protection (Experimental)', category: 'Combat', type: 'toggle', fallback: '1', restart: true,
    help: 'If a block or parry fails and you take damage, the rest of that defensive motion cannot hit the attacker. A new swing can still land. Applies on your next launch.'}),
  G('vr_dismemberment', {id: 'vr_dismemberment', label: 'Dismemberment', category: 'Combat', type: 'toggle', fallback: '1', restart: true,
    help: 'Fast, clean killing blows on humanoid enemies can sever the head, upper arm, forearm, hand, thigh, lower leg, or foot. Requires Blood in the game settings. Damage and combat timing stay the same.'}),
  G('vr_combat_difficulty', {id: 'vr_combat_difficulty', label: 'VR combat difficulty (timing only)', category: 'Combat', type: 'select', fallback: 'default', restart: true,
    options: [['default', 'Default'], ['easy', 'Easy'], ['hard', 'Hard']],
    help: 'Default uses your current combat timings. Easy extends block and parry windows by 25% and requires 5 degrees less blade crossing. Hard shortens the windows by 20% and requires 5 degrees more. Applies at next launch.'}),
  G('bow_fatigue_hardcore', {id: 'bow_fatigue_hardcore', group: 'Bow', label: 'Bow draw fatigue (hardcore)', category: 'Combat', type: 'toggle', fallback: '0', restart: true, keywords: 'archery tired tremble shake',
    help: 'Off by default. Hold a drawn bow for several seconds and your aim starts to shake, then Jin looses the arrow. The longbow tires you sooner than the half bow.'}),
  ...grabFields,
  // VRIK / World
  G('fp_hat_visible', {id: 'fp_hat_visible', group: 'Body', label: 'Show equipped hat', category: 'VRIK / World', type: 'toggle', fallback: '0', help: 'Show your equipped hat in first person while keeping Jin’s face hidden. Restart the game after changing this setting.'}),
  G('fp_hat_offset_y_cm', {id: 'fp_hat_offset_y_cm', group: 'Body', label: 'Hat height adjustment', category: 'VRIK / World', type: 'number', min: -50, max: 50, step: 0.5, unit: 'cm', fallback: '0', help: 'Raise or lower the visible hat. Positive values raise it. Requires Show equipped hat; restart after changing this setting.'}),
  G('environment_collisions', {id: 'environment_collisions', group: 'Body', label: 'Hand and sword collisions', category: 'VRIK / World', type: 'toggle', fallback: '1', help: 'Stop your hands and sword at solid surfaces and Jin’s body. Contact produces vibration and sound. Restart the game after changing this setting.'}),
  G('grip_relative', {id: 'grip_relative', group: 'Hands and held items', label: 'Apply hand adjustments to held items', category: 'VRIK / World', type: 'toggle', fallback: '1', calibration: true, help: 'Move and rotate held items with your hand calibration. Off applies changes to empty hands only. Hold Shift to reverse any hand hotkey.'}),
  G('fp_hand_side_cm', {id: 'fp_hand_side_cm', group: 'Hands and held items', label: 'Hand position · side', unit: 'cm', category: 'VRIK / World', type: 'number', min: -15, max: 15, step: 0.5, calibration: true, fallback: '-1', help: 'Move the grip toward the thumb or little finger. F3 in game.'}),
  G('fp_hand_up_cm', {id: 'fp_hand_up_cm', group: 'Hands and held items', label: 'Hand position · up', unit: 'cm', category: 'VRIK / World', type: 'number', min: -15, max: 15, step: 0.5, calibration: true, fallback: '5', help: 'Move the grip toward the back of the hand or the palm. F2 in game.'}),
  G('fp_hand_back_cm', {id: 'fp_hand_back_cm', group: 'Hands and held items', label: 'Hand position · back', unit: 'cm', category: 'VRIK / World', type: 'number', min: -15, max: 20, step: 0.5, calibration: true, fallback: '6', help: 'Move the grip toward the wrist or forward. F1 in game.'}),
  G('fp_hand_pitch_deg', {id: 'fp_hand_pitch_deg', group: 'Hands and held items', label: 'Hand rotation · pitch', unit: '°', category: 'VRIK / World', type: 'number', min: -180, max: 180, step: 1, calibration: true, fallback: '20', help: 'Tilt the hand up or down. Use this to raise or lower the sword tip. F4 in game.'}),
  G('fp_hand_yaw_deg', {id: 'fp_hand_yaw_deg', group: 'Hands and held items', label: 'Hand rotation · yaw', unit: '°', category: 'VRIK / World', type: 'number', min: -180, max: 180, step: 1, calibration: true, fallback: '10', help: 'Turn the hand and sword tip left or right. F5 in game.'}),
  G('fp_hand_roll_deg', {id: 'fp_hand_roll_deg', group: 'Hands and held items', label: 'Hand rotation · roll', unit: '°', category: 'VRIK / World', type: 'number', min: -180, max: 180, step: 1, calibration: true, fallback: '-10', help: 'Twist the wrist and blade around the grip. For the direction of the tip, adjust pitch or yaw. F6 in game.'}),
  G('world_scale', {id: 'world_scale', group: 'World', label: 'World scale', unit: '×', category: 'VRIK / World', type: 'number', min: 0.5, max: 2, step: 0.05, fallback: '1.0', help: '1.0 uses the default scale. Higher values make the world feel larger.'}),
  G('player_height_cm', {id: 'player_height_cm', group: 'World', label: 'Your height', unit: 'cm', category: 'VRIK / World', type: 'number', min: 0, max: 230, step: 1, fallback: '0', help: 'Set your standing view height. 0 keeps the existing view height. Jin’s standing reference is 169 cm.'}),
  G('fp_eye_up_cm', {id: 'fp_eye_up_cm', group: 'World', label: 'Viewpoint height adjustment', unit: 'cm', category: 'VRIK / World', type: 'number', min: -60, max: 40, step: 1, fallback: '0', help: 'Raise or lower the viewpoint relative to Jin’s animated head. 0 keeps the game height. Physical head movement remains tracked.'}),
  G('units_per_m', {id: 'units_per_m', group: 'World', label: 'Tracking scale', category: 'VRIK / World', type: 'number', min: 50, max: 200, step: 1, fallback: '100', help: 'Existing game units per tracked metre. 100 is the game default; larger values make the world feel smaller.'}),
  G('fp_run_drop_scale', {id: 'fp_run_drop_scale', group: 'Camera comfort', label: 'Running camera drop', category: 'VRIK / World', type: 'number', min: 0, max: 1, step: 0.01, fallback: '0.5', help: 'Fraction of the native running height drop. Half is the default; gait bob is retained.'}),
  G('fp_roll_comfort', {id: 'fp_roll_comfort', group: 'Camera comfort', label: 'Comfortable roll camera', category: 'VRIK / World', type: 'toggle', fallback: '1', help: 'Reduce the camera drop during confirmed dodge rolls.'}),
  G('fp_roll_drop_scale', {id: 'fp_roll_drop_scale', group: 'Camera comfort', label: 'Roll camera drop', category: 'VRIK / World', type: 'number', min: 0, max: 1, step: 0.01, fallback: '0.33333333', help: 'Fraction of the native roll height drop.'}),
  G('fp_roll_body', {id: 'fp_roll_body', group: 'Camera comfort', label: 'Keep normal body during rolls', category: 'VRIK / World', type: 'toggle', fallback: '1', help: 'Keep the normal drawn body pose during confirmed rolls and recovery.'}),
  G('fp_roll_body_camera_follow', {id: 'fp_roll_body_camera_follow', group: 'Camera comfort', label: 'Align roll body with camera', category: 'VRIK / World', type: 'toggle', fallback: '1', help: 'Keep shoulders aligned with the reduced camera drop while retaining planted feet.'}),
  G('horse_view_follow', {id: 'horse_view_follow', group: 'Horse', label: 'Turn the view with the horse', category: 'VRIK / World', type: 'toggle', fallback: '0', help: 'On: while you ride unarmed, your view turns to follow the horse once it faces far enough away from where you look. Off: the view never turns by itself on a horse; turn with the stick or your body.'}),
  G('horse_view_follow_keep_look', {id: 'horse_view_follow_keep_look', group: 'Horse', label: 'Keep my look while the horse turns', category: 'VRIK / World', type: 'toggle', fallback: '1', help: 'On: when the view follows the horse it turns by exactly what the horse turned, so your look keeps its angle to the horse and looking around never turns the view. Off: the view never turns your head past the horse\'s forward, and what is left is turned when you look back.', locked: s => s.horse_view_follow === '0' ? 'Turn on "Turn the view with the horse" first.' : ''}),
  G('horse_view_follow_deg', {id: 'horse_view_follow_deg', group: 'Horse', label: 'Horse turn angle', unit: '°', category: 'VRIK / World', type: 'number', min: 5, max: 170, step: 5, fallback: '40', help: 'How far the horse must face away from your view before the view starts to follow it. 40 is the default; a larger angle lets you look around more before the view turns.', locked: s => s.horse_view_follow === '0' ? 'Turn on "Turn the view with the horse" first.' : ''}),
  // Preserve existing profiles without offering the legacy stance switch in the launcher.
  G('stance_special', {id: 'stance_special', hidden: true, label: 'Stance specials', category: 'Hidden', type: 'toggle', fallback: '0', help: ''}),
  // Hand placement per headset (kept by the launcher; never shown as rows): which headset the live fp_hand_* values belong to, and each headset's own six
  // values "pitch yaw roll back up side". See syncHandSet in app.js.
  G('fp_hand_headset', {id: 'fp_hand_headset', hidden: true, label: 'Hand values belong to', category: 'Hidden', type: 'text', fallback: '', help: ''}),
  ...['index','vive','touch'].map(c => G('fp_hand_set_beyond2_'+c, {id:'fp_hand_set_beyond2_'+c, hidden:true, label:'Beyond hand placement ('+c+')', category:'Hidden', type:'text', fallback:'', help:''})),
  ...Object.keys(window.GOTVR_HEADSETS).map(h => G('fp_hand_set_' + h, {id: 'fp_hand_set_' + h, hidden: true, label: 'Hand values · ' + window.GOTVR_HEADSETS[h].name, category: 'Hidden', type: 'text', fallback: '', help: ''})),
  // Controls · turning, moving and the sticks ([controls] in gotvr.ini)
  G('turn', {id: 'turn', section: 'controls', group: 'Turning and moving', label: 'Turning', category: 'Controls', type: 'select', options: [['snap', 'Snap turn'], ['smooth', 'Smooth turn']], fallback: 'snap',
    help: 'Right stick left / right. Snap turns the view in steps; smooth turns it continuously.'}),
  G('snap_turn_deg', {id: 'snap_turn_deg', section: 'controls', group: 'Turning and moving', label: 'Snap turn angle', unit: '°', category: 'Controls', type: 'number', min: 5, max: 90, step: 5, fallback: '30',
    help: 'How far one snap turn turns the view.', locked: s => (s.turn || 'snap') !== 'snap' ? 'Choose Snap turn first.' : ''}),
  G('smooth_turn_speed', {id: 'smooth_turn_speed', section: 'controls', group: 'Turning and moving', label: 'Smooth turn speed', category: 'Controls', type: 'number', min: 0.1, max: 1, step: 0.1, fallback: '1',
    help: '1 = 150 degrees a second with the stick fully over; lower is slower.', locked: s => (s.turn || 'snap') !== 'smooth' ? 'Choose Smooth turn first.' : ''}),
  G('move_direction', {id: 'move_direction', section: 'controls', group: 'Turning and moving', label: 'Walking direction', category: 'Controls', type: 'select', fallback: 'head',
    options: [['head', 'Head · forward is where you look'], ['controller', 'Controller · forward is where the left controller points']],
    help: 'Which way pushing the left stick forward walks. Head: where your headset faces, as before. Controller: where your left controller points, so you can look around while walking straight on.'}),
  G('move_follows_head', {id: 'move_follows_head', section: 'controls', group: 'Turning and moving', label: 'Walk where you look', category: 'Controls', type: 'toggle', fallback: '1',
    help: 'On: pushing the left stick forward walks where your head faces. Off: forward stays where the view was last turned to, whichever way you look.',
    locked: s => (s.move_direction || 'head') === 'controller' ? 'Walking direction is set to Controller.' : ''}),
  G('stick_deadzone', {id: 'stick_deadzone', section: 'controls', group: 'Turning and moving', label: 'Stick dead zone', category: 'Controls', type: 'number', min: 0, max: 0.6, step: 0.05, fallback: '0.2',
    help: 'How far a stick must move before it counts. Raise it if Jin walks or turns by himself (a drifting stick).'}),
  G('rumble_strength', {id: 'rumble_strength', section: 'controls', group: 'Turning and moving', label: 'Vibration strength', category: 'Controls', type: 'number', min: 0, max: 1, step: 0.1, fallback: '1',
    help: 'The controllers\' vibration. 0 = off.'}),
  G('rumble_multiplier', {id: 'rumble_multiplier', section: 'controls', group: 'Turning and moving', label: 'Vibration multiplier', category: 'Controls', type: 'number', unit: '%', min: 0, max: 300, step: 10, fallback: '100',
    help: '100 % by default: every vibration as it is now. 200 % doubles each one, 50 % halves it, 0 turns them off. A controller\'s full strength stays the limit. Applies at next launch.'}),
  G('ride_direction', {id: 'ride_direction', section: 'controls', group: 'Turning and moving', label: 'Riding direction', category: 'Controls', type: 'select', fallback: 'controller',
    options: [['walk', 'Same as walking'], ['head', 'Head · forward is where you look'], ['controller', 'Controller · forward is where the left controller points']],
    help: 'Which way pushing the left stick forward steers the horse. Same as walking: the Walking direction above. Controller: where your left controller points, so you can look around while riding straight on.'}),
  // Controls
  G('menu_gesture', {id: 'menu_gesture', section: 'controls', group: 'Pause menu', label: 'Pause menu by button hold', category: 'Controls', type: 'toggle', fallback: '0',
    help: 'Off by default. On: with nothing in your hands, hold the left trigger and the left upper button (Quest Y; Index left B; Steam Frame D-pad up; Pimax Y) together for two seconds to open the pause menu. The menu button keeps working either way.'}),
  G('menu_gesture_steamvr', {id: 'menu_gesture_steamvr', section: 'controls', group: 'Pause menu', label: 'Pause menu by button hold on SteamVR', category: 'Controls', type: 'toggle', fallback: '1',
    help: 'On by default. SteamVR keeps the left menu button of Quest-type (Touch) controllers for its own dashboard, so the game never gets it. Pimax controllers have no pause button of their own either. With SteamVR as the runtime, the button hold above opens the pause menu even when it is switched off. Other runtimes are not affected.'}),
  G('index_grip_force_full', {id: 'index_grip_force_full', label: 'Valve Index grip force', category: 'Controls', type: 'number', min: 0, max: 1, step: 0.05, fallback: '0.45',
    help: 'Valve Index only. Lower values need less pressure for a full grip. The default is 0.45. Set to 0 to use capacitive grip sensing. Steam Frame reports grip directly and ignores this slider.'}),
  // System
  G('vr_runtime', {id: 'vr_runtime', label: 'OpenXR runtime', category: 'System', type: 'select', options: [['auto', 'System default'], ['steamvr', 'SteamVR'], ['virtualdesktop', 'Virtual Desktop / VDXR'], ['oculus', 'Meta / Oculus'], ['custom', 'Custom manifest…']], help: 'For GoTVRHost only. Does not change Windows\' default runtime. With SteamVR chosen, Play starts SteamVR first when it is not running.'}),
  G('xr_runtime_json', {id: 'xr_runtime_json', label: 'Custom runtime manifest', category: 'System', type: 'text', help: 'Path to a runtime\'s manifest .json, used only with Custom.', locked: s => s.vr_runtime !== 'custom' ? 'Choose Custom manifest first.' : ''}),
  G('xr_display_hz', {id: 'xr_display_hz', label: 'Headset refresh rate', category: 'System', type: 'select', dynamicOptions: 'refresh', help: 'The rates your headset offers. The runtime confirms it at start.'}),
  G('cutscene_bars_scale', {id: 'cutscene_bars_scale', label: 'Letterbox bar multiplier', category: 'Graphics', group: 'VR rendering', type: 'number', unit: '×', min: 1, max: 4, step: 0.1, fallback: '1.5', source: 'mod/src/gotvr.cpp / camlb', restart: true,
    help: 'Size of the game’s cutscene bars. 1× is the original size; 1.5× is the default. Applies at next launch.'}),
  G('foveated_rendering', {id: 'foveated_rendering', label: 'Fixed foveated shading', category: 'Graphics', group: 'VR rendering', type: 'select', options: [['0', 'Off'], ['1', 'Light'], ['2', 'Medium'], ['3', 'Strong']], help: 'Shades less near the edges of each eye. Separate from Cheeky foveated DLSS.'}),
  G('vr_lod_fov_fix', {id: 'vr_lod_fov_fix', label: 'Distant detail in VR', category: 'Graphics', group: 'VR rendering', type: 'select', fallback: '1',
    options: [['1', 'Full · the flat game’s distances'], ['0.75', 'High · three quarters of the way'], ['0.5', 'Medium · half way'], ['0.25', 'Low · a quarter of the way'], ['0', 'Off · the game’s own cut for a wide view (fastest)']],
    help: 'The game draws distant things in less detail - or not at all - the wider the picture is, and the headset’s picture is very wide: far objects vanish or turn into rough shapes. Full gives them the distances of the flat game. Lower settings are faster.'}),
  G('hud_menu_mips', {id: 'hud_menu_mips', label: 'Smoother menu and HUD text', category: 'HUD', group: 'Menu and text', type: 'toggle', fallback: '1', restart: true, keywords: 'anti-aliasing antialiasing shimmer flicker subtitles map mipmap',
    help: 'On by default. Reduces shimmer on menus, the map and HUD text when they look small. Text can look slightly softer, and it uses a little more video memory. Off: menus and HUD text are drawn as before.'}),
  // Picture · frame generation and foveated DLSS
  // Graphics · launcher-managed DLSS runtime and GoTVR's per-eye NGX hint.
  // Both live in [gotvr]. Neither owns the game's AA or quality selection.
  G('dlss_latest_override', {id: 'dlss_latest_override', group: 'NVIDIA DLSS for VR', label: 'DLSS runtime override', category: 'Graphics', type: 'select', fallback: '1', restart: true,
    options: [['1', 'Latest · 310.9.1'], ['2', 'Legacy · 3.7.0'], ['0', 'Off · Restore original']],
    help: 'Choose the bundled NVIDIA DLSS 310.9.1 or 3.7.0 for VR without a download. Choose Off to restore the previous DLL on launch. Flat play restores it automatically. See DLSS/NVIDIA-LICENSE.txt and DLSS/legacy/NVIDIA-LICENSE.txt.',
    warn: s => s.vr_aa !== 'DLSS' ? 'This changes the DLSS runtime only. Select NVIDIA DLSS under Picture to use it.' : ''}),
  G('dlss_preset', {id: 'dlss_preset', group: 'NVIDIA DLSS for VR', label: 'DLSS transformer preset', category: 'Graphics', type: 'select', fallback: '0', restart: true,
    options: [['0', 'Runtime default'], ['10', 'J'], ['11', 'K'], ['12', 'L · Ultra Performance'], ['13', 'M · Performance']],
    aliases: {j:'10', k:'11', l:'12', m:'13'},
    help: 'Requests a model on compatible NVIDIA RTX cards. Older DLSS versions may ignore it. K suits Quality and Balanced. L and M require DLSS 4.5 or newer.',
    locked: s => s.vr_aa !== 'DLSS' ? 'Select NVIDIA DLSS under Picture to change this preset.' : s.dlss_latest_override === '2' ? 'DLSS 3.7.0 uses its own model. Your transformer preset is saved for the newer runtime.' : ''}),
  // Graphics · the game's own graphics settings (its registry values under HKCU\...\Ghost of Tsushima DIRECTOR'S CUT\Graphics).
  // Names, values and option lists are the game's own (v1053.9 exe: settings table, menu option lists, presets). The launcher shows
  // current values and explicit edits; mandatory compatibility values are prepared at VR launch.
  ...(() => {
    const L = (...n) => n.map((l, i) => [String(i), l]);
    const q4 = L('Low', 'Medium', 'High', 'Very High'), q5u = L('Low', 'Medium', 'High', 'Very High', 'Ultra');
    const onoff = [['0', 'Off'], ['1', 'On']];
    const g = (key, label, group, options, help, extra = {}) => ({id: 'g_' + key, file: 'game', section: 'Graphics', key, label, category: 'Graphics', group, type: 'select', options, help, ...extra});
    const t = (key, label, group, help, extra = {}) => g(key, label, group, onoff, help, {type: 'toggle', ...extra});
    const launchOff = what => s => s['g_' + what] === undefined || s['g_' + what] === '' ? 'Not in your saved game settings yet. Kept off when applying VR graphics.' : 'Current saved value shown. Turned off before VR launch with a backup, and kept off when applying in-game graphics changes. Not enforced in Flat play.';
    const byGotvr = 'Current saved game value. Change Anti-aliasing and quality on the Picture tab; Save updates the game and VR settings together.';
    return [
      g('TextureQuality', 'Texture quality', 'Detail', q4, 'Texture resolution. Very High needs the most video memory.'),
      g('TextureFiltering', 'Texture filtering', 'Detail', L('Trilinear', '2× anisotropic', '4× anisotropic', '8× anisotropic', '16× anisotropic'), 'Sharpness of textures at an angle. Cheap and worth keeping high in VR.'),
      g('LevelOfDetail', 'Level of detail', 'Detail', q4, 'How far detailed models and foliage reach.'),
      g('TerrainDetail', 'Terrain detail', 'Detail', L('Low', 'Medium', 'High'), 'Ground geometry and detail.'),
      g('HairQuality', 'Hair quality', 'Detail', L('Very Low', 'Low', 'Medium', 'High', 'Very High'), 'Hair and fur rendering.'),
      g('ShadowQuality', 'Shadow quality', 'Lighting', q5u, 'Shadow resolution and distance.'),
      // Off is not offered: with screen-space shadows off, Jin's arms show through in first person (BUG-80; the clean state is AO off + SSS on)
      g('ScreenSpaceShadows', 'Screen-space shadows', 'Lighting', [['1', 'Low'], ['2', 'High'], ['3', 'Very High']], 'Small contact shadows. Keep them on in VR: with them off, Jin\'s arms show through in first person.',
        {warn: s => s.g_ScreenSpaceShadows === '0' ? 'Off in your game settings. VR needs it on: the launcher will select Low before VR launch. You can choose High or Very High here.' : ''}),
      g('VolumetricFogQuality', 'Volumetric fog', 'Lighting', q5u, 'Fog and light shafts.'),
      g('ParticleLighting', 'Particle lighting', 'Lighting', q4, 'Lighting on smoke, embers and leaves.'),
      t('WaterCaustics', 'Water caustics', 'Effects', 'Light patterns under water.'),
      t('Bloom', 'Bloom', 'Effects', 'Glow around bright light.'),
      g('VSync', 'VSync', 'Performance', L('Off', 'On', 'Half refresh rate', 'One-third refresh rate', 'Quarter refresh rate'), 'Monitor sync. Forced off during VR so the desktop cannot limit the headset. Adjustable in Flat play.',
        {locked: s => s.play_mode === 'flat' ? '' : 'Current saved value shown. Turned off before VR launch and when applying VR graphics. Headset timing stays active.'}),
      g('ReflexMode', 'NVIDIA Reflex', 'Performance', L('Off', 'Off with latency markers', 'On', 'On + Boost'), 'Lower input latency on NVIDIA GPUs.'),
      t('AsyncCompute', 'Async compute', 'Performance', 'Runs some GPU work in parallel.'),
      // locked: needs Off for VR, or set by GoTVR
      G('vr_ambient_occlusion', {id: 'vr_ambient_occlusion', label: 'Ambient occlusion in VR', group: 'Lighting', category: 'Graphics', type: 'select', fallback: '4', restart: true,
        options: [['0','Off'],['4','XeGTAO (experimental)']],
        help: 'Adds soft shading where surfaces meet. XeGTAO uses a separate projection for each eye. If shadows show through your arms or shimmer in one eye, switch back to Off. Restart the game after changing this setting.'}),
      // Retain the saved game value for external-profile detection, separate from the VR choice.
      g('AmbientOcclusionQuality', 'Saved ambient occlusion', 'Lighting', L('Off','SSAO Performance','SSAO Quality','HBAO+','XeGTAO'), '', {hidden: true, locked: ()=>'Managed by the VR ambient occlusion setting.'}),
      g('ScreenSpaceReflections', 'Screen-space reflections', 'Off for VR · locked', L('Off', 'Low', 'High', 'Very High'), 'Reflections on water and wet surfaces. They trace the screen image, so in first person your hands get reflected and trail over glossy surfaces.', {locked: launchOff('ScreenSpaceReflections')}),
      g('DOFQuality', 'Depth of field', 'Effects', L('Off', 'Very Low', 'Low', 'Medium', 'High', 'Very High'), 'Blurs what the game camera is not focused on. Choose the quality you prefer; GoTVR keeps your choice.'),
      g('MotionBlurScale', 'Motion blur', 'Off for VR · locked', [], 'Smears the image when the camera moves.', {type: 'display', display: 'percent',
        locked: launchOff('MotionBlurScale')}),
      g('FilmGrainStrength', 'Film grain', 'Off for VR · locked', [], 'A noise overlay on the image.', {type: 'display', display: 'percent', locked: launchOff('FilmGrainStrength')}),
      t('Vignette', 'Vignette', 'Off for VR · locked', 'Darkens the edges of the image.', {locked: launchOff('Vignette')}),
      t('LensFlares', 'Lens flares', 'Off for VR · locked', 'Camera-lens flares from bright lights.', {locked: launchOff('LensFlares')}),
      t('ScreenEffects', 'Screen effects', 'Off for VR · locked', 'Full-screen effects drawn over the image.', {locked: launchOff('ScreenEffects')}),
      g('FrameGen', 'Frame generation (game)', 'Off for VR · locked', L('Off', 'FSR frame generation', 'DLSS frame generation'), 'The game\'s own frame generation. In VR use OFXR (Picture tab) instead.', {locked: launchOff('FrameGen')}),
      g('AA', 'Anti-aliasing (game)', 'Set by GoTVR · locked', L('Off', 'SMAA', 'SMAA T2x', 'TAA', 'DLAA', 'FSR', 'XeAA'), 'The game\'s anti-aliasing choice.', {locked: () => byGotvr}),
      g('UpscaleMethod', 'Upscaling (game)', 'Set by GoTVR · locked', L('Off', 'DLSS', 'FSR', 'XeSS'), 'The game\'s upscaler choice.', {locked: () => byGotvr}),
      g('UpscaleQuality', 'Upscaling quality (game)', 'Set by GoTVR · locked', L('Ultra Performance', 'Performance', 'Balanced', 'Quality', 'Ultra Quality', 'Ultra Quality Plus'), 'The game\'s upscaler quality.', {locked: () => byGotvr}),
    ];
  })(),
  // Recordings (owner, 22 Nov 2026: "add a capture to the settings under a new tab Recordings"). GoTVRHost reads it when it starts
  // (mod/src/host.cpp recorderLayer): 0 keeps the VRCapture recorder out of the game's VR session, 1 leaves it in.
  G('vrcapture_layer', {id: 'vrcapture_layer', label: 'VRCapture', category: 'Recordings', type: 'toggle', fallback: '0',
    help: 'Let the VRCapture recorder into the game\'s VR session. Turn it on before a session you want to record and off again afterwards: while it is on, the recorder takes part in every frame, recording or not. Takes effect the next time the game starts. Needs VRCapture installed.'}),
];
// ---------------------------------------------------------------- hand placement per headset
// The six hand values (where Jin's wrist sits from the controller's grip pose, and its angle) are a calibration made on Quest 3 Touch Plus controllers.
// OpenXR defines the grip pose on the HAND (palm centre, along the closed fingers), so a runtime that follows it gives every controller the same values.
// Known exception: on Valve Index controllers SteamVR's OpenXR grip pose is pitched about 28 degrees up from the hand-grip frame its own render-model
// files describe (OpenComposite's Index profile applies exactly that 28 degree correction about the side axis; its Touch, Vive wand and Reverb G2 profiles
// apply none). A Pimax headset does not establish which controllers, runtime or emulation mode are in use.
// Start new Pimax profiles without the Index bias. Saved profiles always win, including those with a custom pitch.
window.GOTVR_HAND_KEYS = ['fp_hand_pitch_deg', 'fp_hand_yaw_deg', 'fp_hand_roll_deg', 'fp_hand_back_cm', 'fp_hand_up_cm', 'fp_hand_side_cm'];
// touch2 (Quest 2 / 3S Touch): Quest 3 Touch Plus's grip axis points about 10 - 15 degrees outward from the hand where the older Touch points along it
// (Meta community reports: "around 10 degrees right on the right controller, left on the left"; a -15 degree correction made Quest 3 feel like Quest 2).
// The owner's Quest 3 calibration holds fp_hand_yaw_deg 10 for exactly that (mirrored per hand, grip_relative.h), so Touch starts with yaw 10 lower.
window.GOTVR_HAND_DELTA = {touch: [0, 0, 0, 0, 0, 0], touch2: [0, -10, 0, 0, 0, 0], sense: [0, 0, 0, 0, 0, 0], frame: [0, 0, 0, 0, 0, 0], index: [28, 0, 0, 0, 0, 0], pimax: [0, 0, 0, 0, 0, 0]};
window.GOTVR_CATEGORIES = ['Picture', 'Graphics', 'HUD', 'Combat', 'VRIK / World', 'Audio', 'Controls', 'System', 'Recordings'];

// ---------------------------------------------------------------- the controls guide
// {X} placeholders are canonical controls, shown with the selected headset's own button names.
window.GOTVR_CONTROLS = [
  {id: 'basics', title: 'Getting started', intro: 'Movement follows where your headset looks. The face buttons keep the game\'s own jobs.', items: [
    ['VR tutorial', 'At the main menu, hold the button shown in your headset for one second (Y on Quest) to enter the practice room.'],
    ['Grab zones', 'Reach into the zone, then squeeze the grip. To move or resize a zone, open Settings › Combat › Edit grab zones. Your buttons stay the same.'],
    ['Move', 'Push {LS}. Movement goes where you look.'],
    ['Sprint', 'Click {LSC} while moving.'],
    ['Turn', 'Flick {RS} left or right to snap turn.'],
    ['Crouch', 'Click {RSC}.'],
    ['Jump · climb', 'Press {RA}.'],
    ['Dodge', 'Press {RB}.'],
    ['Interact · pick up', 'Pull {RT} (the game\'s R2).'],
    ['Focus (listen)', 'Hold {LT} with nothing in your hands.'],
    ['Pause menu', 'Press {LM}.'],
    ['Pause menu by button hold', 'With nothing in your hands, hold {LT} and {LY} together for two seconds. Turn it on under Settings › Controls.'],
    ['Recenter your view', '{RECENTER}. F11 on the keyboard also works.'],
  ]},
  {id: 'third-person', title: 'Third-person gamepad controls', items: [
    ['Switch camera', 'In gameplay, hold both controllers beside your headset and squeeze both triggers for three seconds. Both hands pulse each second. Release both triggers before using the same gesture to return.'],
    ['Move and orbit', 'Move with {LS}. Push {RS} left or right to orbit Jin. Look around by turning your head. A connected gamepad works with the same camera.'],
    ['Gamepad buttons', 'Use the four face buttons for X, Y, A and B. The grips act as LB and RB. The triggers and stick clicks keep their gamepad functions. Steam Frame also uses its physical D-pad, face buttons, View and Menu.'],
    ['D-pad and menus', 'On Touch-style controllers, tap {LM} for Start. Hold it and tilt {LS} for the D-pad, or hold it and press {LX} for View. On Vive wands and Windows Mixed Reality, use left grip plus left stick or pad click for the menu modifier. On Vive, click the center of a pad for X or A.'],
  ]},
  {id: 'items', title: 'Healing, items and gestures', items: [
    ['Heal', 'Tap {LX}.'],
    ['Item wheel', 'Hold {LX} and point {RS} up for Photo mode, right to Call horse, down for Game menu or left to Play flute. Let the stick return to centre while still holding {LX} to confirm.'],
    ['Assassinate', 'Press {LX} when Assassinate appears. Use {LY} only when Chain Assassinate appears. The assassination prompt takes priority over healing and the item wheel.'],
    ['Guiding wind', 'Raise your right hand to the side of your head and pull {RT}.'],
    ['Objective and HUD', 'Raise your left hand to the side of your head and pull {LT}.'],
  ]},
  {id: 'katana', title: 'Katana and defense', intro: 'The katana rides in its sheath on your left hip. The blade only cuts when you really swing it.', items: [
    ['Draw', 'Reach into the katana zone with your right hand, hold {RG} and pull. By default, the zone follows the hilt at your left hip. You’ll feel a light rumble as the blade slides out. You can steady the sheath with {LG}.'],
    ['Carry the sheath', 'As adult Jin, hold {LG} on the sheath at your left hip and double-tap {LT}. Keep {LG} held to carry it. Take the hilt with {RG} and draw from its new position. The same trigger combinations still activate unlocked mythical moves. Let go of {LG} to return the sheath to your belt.'],
    ['Shake the sword loose', 'With the sword seated and your right hand free, tip the sheath opening downward and give it a quick up-and-down bump. Squeeze {RG} around the loose hilt to catch it.'],
    ['Attack', 'Swing. Speed and follow-through count; the first centimetres above the guard do not cut.'],
    ['Heavy attack', 'With the katana out, hold {RT} and keep your hands still a moment to charge, then swing.'],
    ['Lunge', 'Swing at an enemy a few metres away and Jin steps in to meet them.'],
    ['Block', 'Hold the blade across the path of the enemy\'s strike.'],
    ['Parry · perfect parry', 'Move your sword across the incoming blade at an angle. Meet it just before impact to parry, or at the last instant for a perfect parry. Parallel blades slide past.'],
    ['Sheathe', 'Bring the tip to the sheath mouth at your left hip, line it up and push it home. A light buzz while it slides, a heavier one when it seats. Let go part-way and it slides home.'],
  ]},
  {id: 'mythic', title: 'Mythic moves, standoffs and stances', intro: 'Each move appears only once you have unlocked it in the game.', items: [
    ['Standoff', 'When the Standoff prompt appears, tap {LT} with your empty left hand. Hold {RG} in the katana zone and draw as the enemy attacks.'],
    ['Heavenly Strike', 'Once unlocked: with the katana sheathed, hold {RT} as you draw. Jin dashes to the enemy you face with an unblockable strike. Costs 1 resolve.'],
    ['Dance of Wrath', 'Once unlocked: with the katana sheathed, hold {LT} and {RT} together as you draw. Jin strikes the first enemy; each new swing dashes to the next, up to three. Costs 3 resolve.'],
    ['Ghost Stance', 'When the game\'s meter is full: click {LSC} and {RSC} together. Every katana blow kills, and the katana stays in your hand until it ends.'],
  ]},
  {id: 'bow', title: 'Bow and blowgun', items: [
    ['Take the bow', 'With your katana sheathed, reach into the bow zone and hold {LG}. The default is over your left shoulder.'],
    ['Take an arrow', 'While holding the bow, reach into the arrow zone and hold {RG}. The default is over your right shoulder.'],
    ['Nock, draw, release', 'Bring the arrow to the bow, pull back, and open your right hand ({RG}) to shoot.'],
    ['Concentration', 'With the bow raised, hold {LT} to slow time.'],
    ['Arrow type', 'With the bow raised, push {RS} toward an arrow type.'],
    ['Half bow ↔ long bow', 'With the bow raised, press {LY}.'],
    ['Bow ↔ blowgun', 'With a ranged weapon raised, press {LX}.'],
    ['Blowgun', 'Raise the blowgun to your mouth and fire with {RT}. Push {RS} to change darts.'],
  ]},
  {id: 'throw', title: 'Ghost weapons and throwables', intro: 'Use either free hand. Reach into the zone before squeezing the grip. Move either zone in Settings › Combat › Edit grab zones.', items: [
    ['Ghost weapons', 'By default, grab kunai, sticky bombs and smoke bombs at your right hip.'],
    ['Throwables', 'By default, grab wind chimes, firecrackers and black powder bombs from your back pouch. A pulse tells you when your hand enters the zone.'],
    ['Switch items', 'While holding an item, press {LX} for the previous item or {LY} for the next one in that zone.'],
    ['Throw or put away', 'Swing and release the grip to throw. Release without swinging to put the item back.'],
  ]},
  // A third entry names the setting that turns the move on: controls() shows it as on or off.
  {id: 'riding', title: 'Riding', intro: 'Steer with the left stick whether you are holding the reins or riding hands-free.', items: [
    ['Take the reins', 'You mount with the reins at the saddle. Reach for them and hold {LG}, {RG} or both. Release either grip to let go with that hand. Release both to put the reins back.'],
    ['Gallop motion to charge', 'While holding the reins with either hand or both, pump them in a quick, steady rhythm, up and down or forward and back. Two pumps start the charge. Keep pumping to keep charging. Gripping alone does not charge.'],
  ]},
  {id: 'calibration', title: 'Calibration', items: [
    ['Hand placement', 'Settings → VRIK / World moves Jin\'s unarmed hands on your controllers.'],
    ['Bow grip', 'With the bow in hand, Ctrl+Alt+I / K, J / L and U / O turn its grip 5° a press (saved to gotvr.ini); Ctrl+Alt+P resets it.'],
    ['Blowgun position', 'With the blowgun in hand, Ctrl+Alt with the arrow keys moves it (saved to gotvr.ini).'],
  ]},
];
})();
