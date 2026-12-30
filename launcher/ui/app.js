(() => {
  'use strict';
  // GoTVR launcher UI, wired to GoTVRLauncher.exe through native.js.
  // Every value shown comes from the live files it belongs to (gotvr.ini, Cheeky's and OFXR's INIs); the owner profile only when
  // gotvr.ini does not exist. Nothing is written except by Save, and Save sends only the values the player changed.
  const $ = (s, el=document) => el.querySelector(s);
  const $$ = (s, el=document) => [...el.querySelectorAll(s)];
  const esc = s => String(s ?? '').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
  const N = window.GoTVRNative;
  const schema=window.GOTVR_SETTINGS, modes=window.GOTVR_MODES, HS=window.GOTVR_HEADSETS, HS_ORDER=window.GOTVR_HEADSET_ORDER, SCHEMES=window.GOTVR_SCHEMES;
  const owner=window.GOTVR_OWNER_DEFAULTS.values;
  const MODE_KEYS=['xr','vr_same_frame','vr_afw'];
  const SETTING_FILES=['gotvr','cheeky','ofxr','ofxr-profile','ofxr-host','game'];
  const UPSCALING_KEYS=['vr_aa','dlss_quality','fsr_quality'];
  const {ok:customSizeOk,on:customSizeOn}=window.GOTVR_CUSTOM_SIZE;
  const FILE_LABEL={gotvr:'gotvr.ini',cheeky:'CheekyFoveatedDLSS.ini',ofxr:'OFXR ofxr_bridge.ini','ofxr-profile':'OFXR profile','ofxr-host':'OFXR GoTVRHost profile',game:'the game\'s graphics settings'};

  let inst=null, bootError='', booting=true, busy='';
  let saved={}, draft={}, inherited=new Set(), page='play', renderedPage='', category='Picture', query='', toastTimer;
  // Detected by the launcher (never assumed): companions, OpenXR runtimes, headset, the INI files.
  let comps=null, rtScan=null, probeRes=null, probing=false, rel={}, relBusy={}, prog=null, det=null, detRaw=null;
  let probeKey="", probePending=null, probeAgainAt=0, launchingUntil=0;
  let iniList=null, iniId='gotvr', iniData={}, rawDraft={};
  let settingsReading=false,settingsEpoch=0;const externalChanges=new Set();
  // The launcher's own release on GitHub (update.h) and the two notices at the top of every page.
  let upd=null, updErr='', updChecking=false, updBusy=false, updProg=null, updLater=false, modLater=false, buildLater=false, gpuLater=false;
  const ofxrOn=()=>!!comps?.ofxr?.installed, cheekyOn=()=>!!comps?.cheeky?.installed;
  const RAW='All INI files';

  // ---------------------------------------------------------------- launcher-owned preferences (not any INI)
  function pref(k,def){try{return localStorage.getItem('gotvr.'+k)??def;}catch{return def;}}
  function setPref(k,v){try{localStorage.setItem('gotvr.'+k,v);}catch{}}
  const headsetChoice=()=>pref('headset','auto');
  const headsetId=()=>{const c=headsetChoice();return c!=='auto'&&HS[c]?c:(det?.id||'');};
  const headset=()=>HS[headsetId()]||null;
  const beyondLayout=()=>window.GOTVR_BEYOND_SCHEME(pref('beyondControllers','auto'),detRaw?.lastSession);
  const scheme=()=>SCHEMES[headsetId()==='beyond2'?beyondLayout():(headset()||HS.quest3).scheme];
  const isBank=id=>Boolean(HS[id])||/^beyond2_(index|vive|touch)$/.test(id);

  // ---------------------------------------------------------------- values from the live files
  const installed=()=>!!inst?.installation?.modInstalled;
  const lc=s=>String(s||'').toLowerCase();
  function val(file,section,key){const d=iniData[file];if(!d?.exists)return undefined;const e=d.entries.find(x=>lc(x.section)===lc(section)&&lc(x.key)===lc(key));return e?e.value:undefined;}
  const fileOk=f=>!!iniData[f]?.exists;
  // A fresh Cheeky package can have no INI until its first run. Only the center
  // preset may create it on Save. A failed inspection has no resolved path.
  const canCreateCenter=def=>def.id==='cheeky_center_preset'&&fileOk('gotvr')&&
    iniData.cheeky?.exists===false&&!!iniData.cheeky.path&&cheekyOn()&&!comps.cheeky.settings;
  function ofxrTargets(){
    const t=[];for(const f of ['ofxr','ofxr-profile'])if(fileOk(f))t.push({file:f,section:'ofxr',key:'triple_frame_gen'});
    if(fileOk('ofxr-host')){t.push({file:'ofxr-host',section:'ofxr',key:'triple_frame_gen'});
      for(const e of iniData['ofxr-host'].entries)if(lc(e.section).startsWith('route.')&&lc(e.key)==='triple_frame_gen')t.push({file:'ofxr-host',section:e.section,key:'triple_frame_gen'});}
    return t;
  }
  function readSetting(def){
    if(def.composite==='ofxr_triple'){const t=ofxrTargets()[0];return t?(val(t.file,t.section,t.key)??'0'):undefined;}
    let v=val(def.file,def.section,def.key);
    if(v===undefined&&def.id==='cheeky_center_preset'&&!fileOk('cheeky'))v=def.fallback;
    if(v===undefined&&def.id==='environment_collisions'&&fileOk(def.file)){
      const legacy=['hand_collisions','weapon_collisions'].map(key=>val(def.file,def.section,key)).filter(x=>x!==undefined);
      if(legacy.length)v=legacy.some(x=>Number.parseInt(x,10)>0)?'1':'0';
    }
    if(v===undefined&&def.file==='gotvr'&&!fileOk('gotvr'))v=owner[def.key];
    if(v===undefined&&(def.id==='dlss_latest_override'||def.id==='vr_ambient_occlusion'||def.id==='combat_style'||def.id==='failed_defense_protection'||def.id==='afw_preset'||def.id==='hud_menu_mips')&&!fileOk('gotvr'))v=def.fallback;
    if(v===undefined&&fileOk(def.file)){inherited.add(def.id);v=def.fallback;}
    if(def.aliases&&Object.hasOwn(def.aliases,lc(v)))v=def.aliases[lc(v)];
    // INI enum values are case-insensitive to the mod. Match the UI's option
    // spelling without rewriting the file or disabling DLSS/FSR controls.
    if(v!==undefined&&def.options){const option=def.options.find(([x])=>lc(x)===lc(v));if(option)v=option[0];}
    return v;
  }
  function gameUpscaling(s){
    const method=s.g_UpscaleMethod,aa=s.g_AA,q=s.g_UpscaleQuality;
    if(method===''||method==null||aa===''||aa==null)return {};
    const quality=q===''||q==null?undefined:['ultra_performance','performance','balanced','quality','game','game'][+q];
    if(method==='1'&&quality)return {vr_aa:'DLSS',dlss_quality:quality};
    if(method==='2'&&quality)return {vr_aa:'FSR',fsr_quality:quality};
    if(method==='0'&&aa==='4')return {vr_aa:'DLSS',dlss_quality:'dlaa'};
    if(method==='0'&&aa==='5')return {vr_aa:'FSR',fsr_quality:'native'};
    if(method==='0'&&['0','1','2','3'].includes(aa))return {vr_aa:'TAA'};
    return {}; // Do not mislabel unsupported or incomplete native settings.
  }
  function restoredDesktopGraphics(s){
    if(s.xr!=='4'||lc(s.play_mode)==='flat'||!fileOk('gotvr'))return false;
    const native=gameUpscaling(s),up=lc(val('gotvr','gotvr','vr_aa'));
    if(!up||!native.vr_aa)return false;
    // A game exit can reset just the upscaler. Keep an explicitly saved VR
    // preset when the desktop changes to native AA, even with frame gen off.
    if(['dlss','fsr'].includes(up)&&(native.dlss_quality==='dlaa'||native.fsr_quality==='native')){
      const q=lc(val('gotvr','gotvr',up+'_quality'));
      if(['quality','balanced','performance','ultra_performance'].includes(q))return true;
    }
    // Desktop frame generation and lighting together also indicate a profile reset.
    return up!==lc(native.vr_aa)&&['dlss','fsr','taa'].includes(up)&&+s.g_FrameGen>0&&
      ((+s.g_AmbientOcclusionQuality>0&&+s.g_AmbientOcclusionQuality!==+s.vr_ambient_occlusion)||+s.g_ScreenSpaceReflections>0);
  }
  function desktopUpscalingNote(){
    if(!restoredDesktopGraphics({...saved,play_mode:draft.play_mode})||UPSCALING_KEYS.some(k=>!same(saved[k],draft[k])))return '';
    const choice=gameUpscaling(saved),quality=choice.dlss_quality||choice.fsr_quality;
    const native=quality==='dlaa'?'DLAA':choice.vr_aa+(quality?' '+quality.replaceAll('_',' '):'');
    return 'The game saved '+native+'. Your VR preset is selected. Choose '+native+' here to use it in VR.';
  }
  function buildSaved(displayMode){
    inherited=new Set();const s={};
    for(const def of schema)s[def.id]=readSetting(def)??'';
    const g=k=>{const v=val('gotvr','gotvr',k);return v!==undefined?v:fileOk('gotvr')?'':(owner[k]??'');};
    for(const k of ['play_mode',...MODE_KEYS])s[k]=g(k);
    s.mode=Object.keys(modes).find(m=>Object.entries(modes[m].keys).every(([k,v])=>s[k]===v))||'custom';
    // The original launcher and the game own these same graphics choices.
    // Show their current saved choice in BOTH graphics and Picture/Play controls.
    // Mirroring to the VR INI waits for an explicit Save or Save & play.
    if(!restoredDesktopGraphics({...s,play_mode:displayMode??s.play_mode}))Object.assign(s,gameUpscaling(s));
    return s;
  }
  function applyConfig(){saved=buildSaved();draft={...saved};externalChanges.clear();}
  async function loadSettingsFiles(keepRawDraft=true){
    ++settingsEpoch;
    for(const f of SETTING_FILES){try{iniData[f]=await N.call('readIni',{id:f});}catch{iniData[f]={exists:false};}if(!keepRawDraft||!rawDraft[f])rawDraft[f]={};}
    applyConfig();
  }
  async function syncSettings(){
    if(booting||busy||settingsReading||document.hidden||!installed()||!N.available)return;
    settingsReading=true;const folder=inst.installation.dir,epoch=settingsEpoch;
    try{
      const current=await N.call('settingsSnapshot');
      if(busy||epoch!==settingsEpoch||folder!==inst?.installation?.dir||!current.files)return;
      const edits=Object.fromEntries(Object.entries(draft).filter(([k,v])=>!same(saved[k],v,k)));
      const protectedFiles=new Set(patchList().filter(p=>Object.hasOwn(edits,p.id)).map(p=>p.file));
      // A zone edit stays local to its dialog until Apply. Retain its source
      // revision so an external profile change still goes through conflict checks.
      if($('#grab-zones')?.open)protectedFiles.add('gotvr');
      for(const f of Object.keys(rawDraft))if(rawChanges(f).length)protectedFiles.add(f);
      const profileChanged=inst.installation.profile&&current.profile!==inst.installation.profile;
      let changed=inst.gameRunning!==current.gameRunning;
      inst.gameRunning=current.gameRunning;
      if(profileChanged&&protectedFiles.size){externalChanges.add('gotvr');render();return;}
      inst.installation.profile=current.profile;
      for(const [f,fresh] of Object.entries(current.files)){
        const old=iniData[f];
        if(old?.exists===fresh.exists&&old?.revision===fresh.revision&&old?.path===fresh.path)continue;
        if(protectedFiles.has(f)){externalChanges.add(f);changed=true;continue;}
        iniData[f]=fresh;externalChanges.delete(f);changed=true;
      }
      if(changed){
        // A quality edit also protects its upscaler selection from an external
        // change while the user is editing. Neither half may be silently lost.
        if(UPSCALING_KEYS.some(k=>Object.hasOwn(edits,k)))for(const k of UPSCALING_KEYS)edits[k]=draft[k];
        saved=buildSaved(edits.play_mode);draft={...saved,...edits};render();
      }
      return true;
    }catch{/* A transient read error must not replace live values with defaults. */}
    finally{settingsReading=false;}
  }
  // The edits Save would write: [{file, section, key, value, id}]
  function patchList(reconcileNative=false){
    const out=[],linked=gameUpscaling(saved);
    const editUpscaler=UPSCALING_KEYS.some(k=>!same(saved[k],draft[k]));
    const adoptNative=reconcileNative&&lc(draft.play_mode)!=='flat'&&!restoredDesktopGraphics({...saved,play_mode:draft.play_mode});
    for(const def of schema){
      const a=saved[def.id],b=draft[def.id];
      const stored=Object.hasOwn(linked,def.id)?readSetting(def):undefined;
      // Save only explicitly edited settings. On Play we can also reconcile
      // an external native edit without pinning "Use game setting" to one quality.
      const sync=(editUpscaler&&def.id==='vr_aa'&&val('gotvr','gotvr','vr_aa')===undefined)||
        stored!==undefined&&!same(stored,b)&&(editUpscaler||(adoptNative&&lc(stored)!=='game'));
      if(b===undefined||b===''||(same(a,b,def.id)&&!sync))continue;
      if(def.composite==='ofxr_triple'){for(const t of ofxrTargets())if(val(t.file,t.section,t.key)!==b)out.push({...t,value:b,id:def.id});continue;}
      if(!fileOk(def.file)&&!canCreateCenter(def))continue;
      out.push({file:def.file,section:def.section,key:def.key,value:b,id:def.id});
    }
    if(draft.play_mode!==saved.play_mode&&draft.play_mode)out.push({file:'gotvr',section:'gotvr',key:'play_mode',value:draft.play_mode,id:'play_mode'});
    if(draft.mode!==saved.mode&&draft.mode!=='custom')for(const [k,v] of Object.entries(modes[draft.mode].keys))if(saved[k]!==v)out.push({file:'gotvr',section:'gotvr',key:k,value:v,id:'mode'});
    return out;
  }
  const dirty=()=>patchList().length>0;
  const dirtyFiles=()=>new Set(patchList().map(p=>p.file));
  const ctx=()=>({...draft,$ofxr:ofxrOn(),$cheeky:cheekyOn()});
  const lockOf=def=>def.locked?def.locked(ctx()):'';

  // ---------------------------------------------------------------- headset-dependent choices
  // Save the chosen reference with the steps. Automatic detection can then
  // change the offered sizes without silently reshaping the current launch.
  function stepBasis(){
    const match=/^(\d{3,4})x(\d{3,4})$/.exec(draft.render_step_aspect);
    if(!match)return null;
    const dims=[+match[1],+match[2]];
    return dims.every(customSizeOk)&&Math.max(...dims)<=2*Math.min(...dims)?dims:null;
  }
  function stepLabel(side){
    const basis=stepBasis();
    if(!basis)return side+' × '+side;
    const longest=Math.max(...basis);
    // Keep the automatic label consistent with StepAspect::size. Custom
    // dimensions are displayed separately and are always used verbatim.
    const aligned=side%8===0&&lc(draft.play_mode)!=='flat'&&
      (draft.mode==='afw'||(draft.mode==='custom'&&draft.xr==='4'&&draft.vr_same_frame==='0'&&draft.vr_afw==='1'));
    return basis.map(n=>{
      const even=Math.max(512,Math.round(side*n/(2*longest))*2);
      return n===longest?side:aligned?Math.ceil(even/8)*8:even;
    }).join(' × ');
  }
  function resolutionField(select,disabled){
    const basis=headset()?.lens||headset()?.panel;
    const square=!stepBasis();
    const lock=disabled||(!basis&&square);
    const hint=!basis&&square?'Choose a headset to use its proportions.':'Applies to listed steps. Custom dimensions take priority.';
    return `<div class="eye-resolution">${select}<label class="eye-shape" title="${hint}"><input type="checkbox" id="f-render_step_aspect" data-key="render_step_aspect" ${square?'checked':''} ${lock?'disabled':''}>Square per eye</label></div>`;
  }
  function resolutionOptions(cur){
    const h=headset(),o=[['0','Use the game\'s size']];
    // Steps are a percentage of the size that is 1:1 with the panel through the lens (h.lens) where it is known; otherwise of the panel.
    const basis=stepBasis()||h?.lens||h?.panel;
    if(basis){const base=Math.max(...basis),seen=new Set();
      for(const pct of [50,60,70,80,90,100,110,120,130,140,150,175,200,null]){let v=pct===null?4096:Math.round(base*pct/100/32)*32;if(v>4096)v=4096;if(v<512||seen.has(v))continue;seen.add(v);
        o.push([String(v),`${stepLabel(v)} · ${Math.round(v*100/base)}%${pct===100&&basis.join('x')===(h?.lens||h?.panel)?.join('x')?' · '+h.name+(h.lens?' native through the lens':' panel'):''}${v===4096?' · largest preset':''}`]);}}
    else for(const v of [1536,2048,2304,2560,2816,3072,3584,4096])o.push([String(v),`${v} × ${v}`]);
    if(cur&&!o.some(([v])=>v===cur)){const base=basis?Math.max(...basis):0;o.push([cur,`${stepLabel(cur)}${base&&+cur?` · ${Math.round(+cur*100/base)}%`:''} · from your INI`]);o.sort((a,b)=>+a[0]-+b[0]);}
    // Custom: any width and height, entered in a box (customSizeBox). While one is in use it is the selected entry, with a second entry to change it.
    if(customSizeOn(draft)){o.push(['custom',`Custom · ${+draft.render_width} × ${+draft.render_height}`]);o.push(['custom-edit','Change the custom size…']);}
    else o.push(['custom','Custom · 512–8192 per side…']);
    return o;
  }
  function refreshOptions(cur){
    const h=headset(),o=[['0','Runtime default']];
    for(const hz of (h?.hz||[72,80,90,120,144]))o.push([String(hz),`${hz} Hz`]);
    if(cur&&!o.some(([v])=>v===cur))o.push([cur,`${cur} Hz · from your INI${h?.hz?' · not a '+h.name+' rate':''}`]);
    return o;
  }
  function optionsOf(def){
    const cur=draft[def.id];
    if(def.dynamicOptions==='resolution')return resolutionOptions(cur);
    if(def.dynamicOptions==='refresh')return refreshOptions(cur);
    const o=typeof def.dynamicOptions==='function'?def.dynamicOptions(draft,def.options):[...(def.options||[])];
    if(cur&&!o.some(([v])=>same(v,cur)))o.push([cur,cur+(def.file==='game'?' · from your game settings':' · from your INI')]);return o;
  }

  // ---------------------------------------------------------------- small UI helpers
  // ---------------------------------------------------------------- hand placement per headset (owner, 16 Nov: "the default hand tracking settings should
  // change when the user changes their selected headset, but their values should be saved for each respective headset and never overwritten (unless
  // changed manually in game via hotkeys)"). gotvr.ini holds fp_hand_headset (whose values the live fp_hand_* are) and fp_hand_set_<headset> per headset.
  // Switching: the live values are stored as the old headset's, the new headset's stored values become live - or, the first time, starting values from
  // the Quest 3 calibration plus that controller's known difference (catalog.js GOTVR_HAND_DELTA). Returns '' (nothing switched), 'saved' or 'start'.
  const HAND_KEYS=window.GOTVR_HAND_KEYS, HAND_DELTA=window.GOTVR_HAND_DELTA;
  const handParse=s=>{const a=String(s??'').trim().split(/\s+/).map(Number);return a.length===6&&a.every(Number.isFinite)?a:null;};
  const handFmt=a=>a.map(x=>String(+(+x).toFixed(2))).join(' ');
  // Keep detection and selection separate from editing. Previewing a newly
  // detected headset must not dirty the previous headset's calibration.
  function activeHandBank(cur){
    let id=headsetId()||'quest3';
    if(headsetChoice()==='auto'&&!det?.strong)id=isBank(cur)?cur:'quest3';
    if(id==='beyond2'){
      const layout=beyondLayout();
      if(layout==='steamvr')return '';
      id='beyond2_'+layout;
    }
    return isBank(id)?id:'';
  }
  function handPlan(){
    if(!fileOk('gotvr')||!HAND_KEYS)return null;
    const cur=draft.fp_hand_headset||'',id=activeHandBank(cur);
    const now=handParse(HAND_KEYS.map(k=>draft[k]).join(' '));
    if(!now||!id)return null;
    if(cur===id)return {id,from:id,now,next:now,how:''}; // Live hotkey edits win.
    const ownerSet=handParse(HAND_KEYS.map(k=>owner[k]).join(' '))||now;
    const from=isBank(cur)?cur:(handFmt(now)===handFmt(ownerSet)?'quest3':id);
    if(from===id)return {id,from,now,next:now,how:''};
    let next=handParse(draft['fp_hand_set_'+id]),how='saved';
    if(!next&&id==='beyond2_index')next=handParse(draft.fp_hand_set_index);
    if(!next){
      const layout=HS[id]?.scheme||id.slice('beyond2_'.length);
      const base=from==='quest3'?now:handParse(draft.fp_hand_set_quest3)||ownerSet;
      const delta=HAND_DELTA[layout]||[0,0,0,0,0,0];
      next=base.map((v,i)=>v+delta[i]);how='start';
    }
    return {id,from,now,next,how};
  }
  function syncHandSet(){
    const plan=handPlan();
    if(!plan)return '';
    const {id,from,now,next,how}=plan;
    if(from!==id){
      draft['fp_hand_set_'+from]=handFmt(now);
      HAND_KEYS.forEach((k,i)=>{draft[k]=String(+next[i].toFixed(2));});
    }
    draft['fp_hand_set_'+id]=handFmt(next);
    draft.fp_hand_headset=id;
    return how;
  }
  function handValue(key){
    const i=HAND_KEYS.indexOf(key);
    if(i<0)return draft[key];
    const plan=handPlan();
    return plan&&plan.from!==plan.id?String(+plan.next[i].toFixed(2)):draft[key];
  }
  function editHand(key,value){
    syncHandSet();
    draft[key]=value;
    syncHandSet();
  }
  function pimaxPitch(index){
    const stored=val('gotvr','gotvr','grip_base_pitch_deg');
    const ref=stored!==undefined&&stored.trim()!==''&&Number.isFinite(+stored)&&Math.abs(+stored)<=180?+stored:20;
    const pitch=ref+(index?HAND_DELTA.index[0]:0);
    return String(+(pitch>180?pitch-360:pitch).toFixed(2));
  }
  function pimaxPanel(){
    if(HS[activeHandBank(draft.fp_hand_headset)]?.scheme!=='pimax'||!fileOk('gotvr'))return '';
    const preset=(name,index)=>`<button data-action="pimax-pitch" data-preset="${index?'index':'native'}" ${busy?'disabled':''}>${name} (${pimaxPitch(index)}&deg;)</button>`;
    return `<div class="setting-row"><div><h4>Pimax grip pitch</h4>
      <p>For the supplied controllers, try Pimax first. Older versions added the Index tilt to every Pimax headset.
      These buttons change pitch only. Your other five adjustments stay the same.</p>
      <p>Use F1&ndash;F3 for position and F4&ndash;F6 for pitch, yaw and roll in VR. Hold Shift to reverse.</p></div>
      <div class="actions">${preset('Pimax',false)} ${preset('Valve Index',true)}</div></div>`;
  }
  function same(a,b,id){
    if(a===b)return true;
    const zoneEqual=window.GoTVRGrabEditor?.sameField(id,a,b);
    return zoneEqual??(a!==''&&b!==''&&a!=null&&b!=null&&!isNaN(+a)&&!isNaN(+b)&&Math.abs(+a-+b)<1e-5);   // 0.550000012 (Cheeky's float) is 0.55
  }
  const opts=(items,value)=>{const hit=items.find(([v])=>v===value)?value:(items.find(([v])=>same(v,value))||[])[0];return items.map(([v,l])=>`<option value="${esc(v)}" ${v===hit?'selected':''}>${esc(l)}</option>`).join('');};
  function sel(id,items,value,disabled=false){return `<select id="f-${id}" data-key="${id}" ${disabled?'disabled':''}>${opts(items,value)}</select>`;}
  function field(id,label,items,value,help='',disabled=false){return `<div class="field"><label for="f-${id}">${label}</label>${sel(id,items,value,disabled)}${help?`<small>${help}</small>`:''}</div>`;}
  function input(def,extraDisabled=false){
    const lock=lockOf(def),shown=lock&&def.showsWhenLocked?def.showsWhenLocked(ctx()):null,v=def.id==='render_size'&&customSizeOn(draft)?'custom':shown??handValue(def.id)??'',dis=!!busy||!!lock||extraDisabled||(def.file&&!fileOk(def.file)&&!def.composite&&!canCreateCenter(def))||(def.composite&&!ofxrTargets().length);
    if(def.id==='render_size')return resolutionField(sel(def.id,optionsOf(def),v,dis),dis);
    if(def.type==='select')return sel(def.id,optionsOf(def),v,dis);
    if(def.type==='display')return `<span class="num"><input type="text" id="f-${def.id}" value="${esc(shownValue(def,v))}" disabled></span>`;   // shown only, never written
    if(def.type==='toggle')return `<input type="checkbox" id="f-${def.id}" data-key="${def.id}" ${v==='1'?'checked':''} ${dis?'disabled':''}>`;
    if(def.type==='range') {
      const value=v===''?def.min:v, caption=v===''?'Unavailable':esc(Number((+value/(def.displayDivisor||1)).toFixed(3)))+esc(def.unit||'');
      return `<span class="setting-range"><input id="f-${def.id}" type="range" data-key="${def.id}" min="${def.min}" max="${def.max}" step="${def.step}" value="${esc(value)}" aria-valuetext="${caption}" ${dis?'disabled':''}><output for="f-${def.id}">${caption}</output></span>`;
    }
    if(def.type==='number')return `<span class="num"><input type="number" id="f-${def.id}" data-key="${def.id}" value="${esc(v)}" ${def.min!==undefined?`min="${def.min}"`:''} ${def.max!==undefined?`max="${def.max}"`:''} step="${def.step||'any'}" ${dis?'disabled':''}>${def.unit?`<em>${esc(def.unit)}</em>`:''}</span>`;
    return `<input type="text" id="f-${def.id}" data-key="${def.id}" value="${esc(v)}" ${dis?'disabled':''} spellcheck="false">`;
  }
  const def=id=>schema.find(s=>s.id===id);
  // Native float sliders are saved as integer thousandths, not float bit patterns.
  function shownValue(d,v){if(v===''||v===undefined)return 'not set';const n=Number(v);if(n===0)return 'Off (0%)';return Number.isInteger(n)&&n>=0&&n<=1000?`${n/10}%`:String(v);}
  function notify(text){$('#toast').textContent=text;$('#toast').classList.add('visible');clearTimeout(toastTimer);toastTimer=setTimeout(()=>$('#toast').classList.remove('visible'),5000);}
  function modal(title,body,confirmLabel,action){$('#dialog-body').innerHTML=`<h2 id="dialog-title">${title}</h2>${body}`;const b=$('#dialog-confirm');b.hidden=!confirmLabel;b.textContent=confirmLabel||'';b.onclick=()=>{$('#dialog').close();action?.();};$('#dialog').showModal();}
  function failModal(title,e){modal(esc(title),`<p>${esc(e?.message||String(e))}</p>`);}
  $('#dialog-close').onclick=()=>$('#dialog').close();
  $('#appearance').onclick=()=>{const mono=document.body.classList.toggle('mono');$('#appearance').textContent=mono?'◐   Color':'◐   Black and white';};
  const header=(kicker,title,desc)=>`<div class="page-header">${kicker?`<div class="eyebrow">${kicker}</div>`:''}<h1>${title}</h1><p>${desc}</p></div>`;
  const shortPath=p=>{p=String(p||'');return p.length>46?'…'+p.slice(-45):p;};
  const kb=n=>n>=1048576?(n/1048576).toFixed(1)+' MB':Math.max(1,Math.round(n/1024))+' KB';
  const modeItems=()=>{const m=Object.entries(modes).map(([k,v])=>[k,v.label]);if(saved.mode==='custom')m.push(['custom',`Custom · xr=${saved.xr||'?'} same_frame=${saved.vr_same_frame||'?'} afw=${saved.vr_afw||'?'}`]);return m;};
  async function withBusy(label,fn){++settingsEpoch;busy=label;render();try{return await fn();}finally{busy='';render();}}

  // ---------------------------------------------------------------- services
  async function refresh(){inst=await N.call('inspect');if(installed())await loadSettingsFiles();}
  async function loadDetections(){
    if(!inst?.installation?.dir)return;
    if(installed()){try{comps=await N.call('companions');}catch{}}
    try{rtScan=await N.call('scanRuntime');}catch{}
    await detectNow(false);
    render();
  }
  const PROFILES={
    '/interaction_profiles/oculus/touch_controller':'Touch controllers',
    '/interaction_profiles/meta/touch_controller_quest_2':'Quest 2 Touch controllers',
    '/interaction_profiles/meta/touch_plus_controller':'Touch Plus controllers',
    '/interaction_profiles/meta/touch_pro_controller':'Touch Pro controllers',
    '/interaction_profiles/meta/touch_controller_plus':'Touch Plus controllers',
    '/interaction_profiles/facebook/touch_controller_pro':'Touch Pro controllers',
    '/interaction_profiles/valve/index_controller':'Index controllers',
    '/interaction_profiles/valve/frame_controller_valve':'Steam Frame controllers',
    '/interaction_profiles/htc/vive_controller':'Vive wands',
    '/interaction_profiles/microsoft/motion_controller':'Windows Mixed Reality controllers',
    '/interaction_profiles/khr/simple_controller':'Simple controller',
    '/interaction_profiles/bytedance/pico4_controller':'Pico 4 controllers',
    '/interaction_profiles/hp/mixed_reality_controller':'HP Reverb G2 controllers'
  };
  const profileName=p=>p && p!=='(none)'?(PROFILES[p]||p):'controllers not reported';
  const nameToId=window.GOTVR_HEADSET_FROM_NAME;
  // Some runtimes emulate Touch or Index for unrelated controllers. Only a
  // named headset changes its saved hand placement automatically.
  const VENDOR_OF={quest3:'meta',quest3s:'meta',quest2:'meta',index:'valve',frame:'valve',psvr2:'sony'};
  const runtimeChoice=()=>draft.vr_runtime||'auto';
  const selectedRuntime=()=>rtScan?.runtime?.choices?.[runtimeChoice()];
  function headsetCheckKey(raw){
    const runtime=selectedRuntime();
    return JSON.stringify([inst?.installation?.dir||'',runtimeChoice(),runtime?.manifest||'',
      runtime?.vdxr ? raw?.lastVirtualDesktop?.connection||'' : '']);
  }
  function decide(raw){
    if(probeKey===headsetCheckKey(raw)&&probeRes?.headset){const id=nameToId(probeRes.headset);if(id)return {id,strong:true,evidence:`headset check: ${probeRes.headset}`};}
    const devs=raw?.devices||[];
    for(const d of devs){const id=nameToId(d.name);if(id&&((d.vendor&&VENDOR_OF[id]===d.vendor)||id==='beyond2'))return {id,strong:true,evidence:`connected: ${d.name}`};}
    const remembered=raw?.lastVirtualDesktop;
    if(selectedRuntime()?.vdxr&&remembered?.model){
      const id=nameToId(remembered.model);
      if(id)return {id,remembered:true,evidence:'Last headset connected to Virtual Desktop: '+HS[id].name};
    }
    const ls=raw?.lastSession;
    if(ls?.found&&ls.system){const id=nameToId(ls.system);if(id)return {id,strong:true,evidence:`last GoTVR session: ${ls.system}`};}
    for(const d of devs){const id=nameToId(d.name);if(id&&id!=='psvr2')return {id,evidence:`connected (by name): ${d.name}`};}
    if((raw?.services||[]).includes('steamvr')&&raw?.steamvrLog?.model&&(raw.steamvrLog.ageSec==null||raw.steamvrLog.ageSec<3600)){const id=nameToId(raw.steamvrLog.model);if(id)return {id,evidence:`SteamVR (running) reports ${raw.steamvrLog.model}`};}
    return null;
  }
  async function detectNow(announce){
    try{detRaw=await N.call('detectHeadset');}catch{return;}
    const key=headsetCheckKey(detRaw);
    if(key!==probeKey){probeRes=null;probeAgainAt=0;}
    updateHeadset(announce);
    // VDXR can identify a wireless HMD before the first game session. Only its
    // selected manifest is eligible for an automatic check; other runtimes may start a compositor.
    if(installed()&&!preparingLaunch&&!probePending&&selectedRuntime()?.vdxr&&headsetChoice()==='auto'&&
       detRaw?.services?.includes('virtualdesktop')&&!detRaw.services.includes('steamvr')&&!inst?.gameRunning&&!document.hidden&&
       Date.now()>=Math.max(probeAgainAt,launchingUntil)){
      void probeHeadset(true);
    }
  }
  function updateHeadset(announce){
    const d=decide(detRaw),modelChanged=(d?.id||'')!==(det?.id||'');
    const changed=modelChanged||d?.evidence!==det?.evidence;
    det=d;
    if(changed&&announce&&headsetChoice()==='auto'){
      if(modelChanged&&!d?.remembered)notify(d?HS[d.id].name+' detected: controls and resolution steps now follow it.':'No headset detected.');
      if(!(page==='settings'&&category===RAW)&&!$('#dialog').open)render();
    }
  }
  function runtimeLabel(){const c=rtScan?.runtime?.choices?.[draft.vr_runtime||'auto'];return !rtScan?'checking…':c?.present?(c.name||'found'):'not installed';}
  function headsetLabel(){const h=headset();if(!h)return detRaw?'not detected':'checking…';return h.name+(headsetChoice()==='auto'?(det?.remembered?' (last connected)':' (detected)'):' (chosen)');}
  async function rescan(){try{rtScan=await N.call('scanRuntime');comps=await N.call('companions');await detectNow(false);render();notify('Runtimes, headset and companions checked again.');}catch(e){failModal('Scan failed',e);}}
  async function probeHeadset(wireless=false){
    if(probePending)return probePending;
    const key=headsetCheckKey(detRaw),runtime=runtimeChoice();
    probeKey=key;probing=true;
    if(!wireless)render();
    probePending=(async()=>{
      let result;
      try{result=await N.call('probeHeadset',{runtime,wireless});}
      catch(e){result={error:e.message};}
      if(key!==headsetCheckKey(detRaw))return;
      probeRes=result;
      probeAgainAt=Date.now()+(result?.headset?90000:30000);
      updateHeadset(wireless);
      if(!wireless)notify(result?.headset?'Headset found: '+result.headset+'.':'No headset reported: '+(result?.error||'unknown reason'));
    })();
    try{await probePending;}
    finally{probing=false;probePending=null;if(!wireless||page==='system')render();}
  }
  function headsetPanel(){
    const devs=detRaw?.devices||[],svc=detRaw?.services||[];
    return `<section class="report-files runtime-panel"><div class="section-heading"><h3>Headset</h3><button data-action="rescan">Scan again</button></div>
      <dl class="facts"><dt>Using</dt><dd>${esc(headsetLabel())}</dd><dt>Why</dt><dd>${esc(headsetChoice()==='auto'?(det?.evidence||'nothing detected yet'):'chosen by you on the Play page')}</dd>
      <dt>VR devices Windows sees</dt><dd>${devs.length?devs.map(d=>esc(d.name)).join('<br>'):'none'}</dd><dt>VR software running</dt><dd>${svc.length?svc.map(esc).join(', '):'none'}</dd></dl>
      <p class="report-help">Checked every few seconds while the launcher is open: plug in or wake a headset and the controller guide and resolution steps follow it.</p></section>`;
  }
  function runtimePanel(){
    if(!rtScan)return '<p class="note">Looking for OpenXR runtimes…</p>';
    const r=rtScan.runtime,ls=rtScan.lastSession,ch=r.choices;
    const row=(k,label)=>{const c=ch[k]||{};return `<div class="report-file"><span>${label}${k===(draft.vr_runtime||'auto')?' <span class="badge">SELECTED FOR GOTVR</span>':''}<small class="path">${esc(c.manifest||'no manifest path')}</small></span><span class="file-state ${c.present?'ok-text':'bad-text'}">${c.present?esc(c.name||'Installed'):'Not found'}</span></div>`;};
    const layers=(r.implicitLayers||[]).filter(l=>l.present&&!l.disabled);
    return `<section class="report-files runtime-panel"><div class="section-heading"><h3>VR runtime and headset</h3><button data-action="rescan">Scan again</button></div>
      <dl class="facts"><dt>Windows OpenXR runtime</dt><dd>${r.active.present?esc(r.active.name||r.active.manifest):'none set'}</dd>
      <dt>Last GoTVR session</dt><dd>${ls?.found?`${esc(ls.system||'headset not reported')} · ${esc(ls.runtime||'runtime not reported')} · ${esc(profileName(ls.leftProfile))}<br><small>${esc(ls.modified)} · ${esc(ls.host)}</small>`:'GoTVRHost has not run yet'}</dd>
      <dt>Headset check</dt><dd>${probing?'Asking the runtime…':probeRes?(probeRes.error?`<span class="bad-text">${esc(probeRes.error)}</span>`:`${esc(probeRes.headset)} · ${esc(probeRes.runtime||'')} ${esc(probeRes.runtimeVersion||'')}${probeRes.maxWidth?` · up to ${probeRes.maxWidth}×${probeRes.maxHeight} per eye`:''}`):'Not run yet'}</dd></dl>
      ${row('auto','System default')}${row('steamvr','SteamVR')}${row('virtualdesktop','Virtual Desktop (VDXR)')}${row('oculus','Meta / Oculus')}${(draft.vr_runtime==='custom')?row('custom','Custom manifest'):''}
      <div class="setup-actions"><button data-action="probe" ${probing||inst?.gameRunning?'disabled':''}>${probing?'Asking the runtime…':'Check headset now'}</button></div>
      <p class="report-help">Asks the runtime selected for GoTVR which headset is connected, from a separate process: no game, no picture. SteamVR may start when asked.</p>
      ${layers.length?`<div class="section-heading" style="margin-top:18px"><h3>OpenXR layers every VR app loads</h3></div>${layers.map(l=>`<div class="report-file"><span>${esc(l.name||'unnamed layer')}<small class="path">${esc(l.manifest)}</small></span><span class="file-state">${esc(l.scope)}</span></div>`).join('')}<p class="report-help">GoTVRHost switches OFXR's own global layer off for itself and loads its private copy in GoTVR\\OFXR instead.</p>`:''}</section>`;
  }

  // ---------------------------------------------------------------- companions from their GitHub releases
  window.addEventListener('gotvr-progress',e=>{prog=e.detail;const el=$('#companion-progress-'+prog.package);if(el)el.innerHTML=progressHtml();});
  function progressHtml(){if(!prog)return '';const pct=prog.total?Math.min(100,Math.round(prog.got*100/prog.total)):0;const label={download:'Downloading',verify:'Checking the SHA-256 checksum',unpack:'Unpacking',install:'Installing'}[prog.phase]||prog.phase;return `<p class="busy-line">${label}${prog.phase==='download'&&prog.total?` · ${kb(prog.got)} of ${kb(prog.total)}`:''}</p><div class="progress-track"><span style="width:${prog.phase==='download'?pct:100}%"></span></div>`;}
  const COMP = {
    ofxr: {name:'OFXR Bridge', what:'Frame generation for native stereo.', ini:'ofxr'},
    cheeky: {name:'Cheeky Foveated DLSS', what:'Higher detail in the center of each eye when using DLSS.', ini:'cheeky'}
  };
  const releaseErrors = {};

  function ofxrWarning() {
    if(!ofxrOn())return '';
    if(comps.ofxr.steamAboveMedium || comps.ofxr.launcherAboveMedium || probeRes?.ofxrDiscovery==='restricted')
      return 'OpenXR can ignore OFXR when running as administrator. Close Steam and the launcher, then start both and the game normally.';
    if(['missing','path'].includes(probeRes?.ofxrDiscovery))
      return 'OFXR files are installed, but the headset check could not find the OpenXR layer. Check the OFXR installation and run Steam and the game without administrator privileges.';
    return '';
  }
  function companionState(id) {
    const c = comps?.[id];
    if (!c) return 'Checking installation';
    if (c.installed) return c.version ? 'Installed · '+c.version : 'Installed';
    if (id === 'ofxr' && c.manualRegistered)
      return c.manualReady ? 'Manual install found' : 'Incomplete manual install';
    return 'Not installed';
  }

  function sameRelease(id, c, release) {
    if (!c?.installed) return false;
    if (id === 'cheeky') return c.installedTag === release.tag;
    const version = String(c.version || '').replace(/^v/i,'');
    return Boolean(version && ((release.build && version === release.build) ||
      version === String(release.tag).replace(/^v/i,'')));
  }

  function versionRow(id, c, release) {
    const current = sameRelease(id, c, release);
    const reason = !release.asset.sha256 ? 'Checksum unavailable' : inst?.gameRunning ? 'Close the game to install' : '';
    const label = current ? 'Installed' : reason || (c?.installed ? 'Switch to this version' : 'Install');
    const roles = [release.approved && 'GoTVR approved', release.latest && 'Latest upstream'].filter(Boolean);
    return `<div class="release-row${current?' release-installed':''}"><div>
      <strong>${esc(release.title || release.tag)}</strong>
      <small>${esc(roles.join(' · '))}${release.prerelease?' · Prerelease':''}</small>
      <small>${esc(release.tag)} · ${kb(release.asset.size)}</small>
      ${release.notes?`<details><summary>Release notes</summary><pre class="notes">${esc(release.notes)}</pre></details>`:''}
      </div><button class="${current?'install-done':release.approved?'primary':''}" data-action="comp-install" data-id="${id}" data-tag="${esc(release.tag)}" ${current || prog || reason ? 'disabled' : ''}>${esc(label)}</button></div>`;
  }

  function companionCard(id) {
    const c = comps?.[id], info = COMP[id], result = rel[id];
    const installed = Boolean(c?.installed), running = Boolean(inst?.gameRunning), pending = Boolean(prog);
    const rows = result?.releases.map(r => versionRow(id,c,r)).join('') || '';
    const lookup = `<button data-action="comp-check" data-id="${id}" ${relBusy[id] || pending ? 'disabled':''}>${relBusy[id]?'Checking versions…':result?'Refresh versions':installed?'Choose another version':'Find download'}</button>`;
    const patch = id === 'cheeky' && installed;
    const listedCurrent = result?.releases.some(r => sameRelease(id,c,r));
    return `<section class="update-card companion" id="companion-${id}" tabindex="-1" aria-labelledby="heading-${id}">
      <div class="companion-heading"><h2 id="heading-${id}">${info.name}</h2><span class="status">${esc(companionState(id))}</span></div>
      <p>${info.what}</p>
      ${id==='ofxr' && ofxrWarning()?'<p role="status">'+esc(ofxrWarning())+'</p>':''}
      <div class="update-actions">${installed && !listedCurrent?'<button class="install-done" disabled>Installed</button>':''}
        ${id==='ofxr' && c?.manualReady && !installed ? `<button class="primary" data-action="ofxr-manual" ${running||pending?'disabled':''}>Use my installed OFXR</button>` : ''}
        ${!result || installed || result.warning || releaseErrors[id] ? lookup : ''}
        ${patch ? (c.currentPatch ? '<span class="companion-patch-state">GoTVR patch applied</span>' : `<button data-action="cheeky-patch" ${running||pending?'disabled':''}>Apply GoTVR patch</button>`) : ''}
      </div>
      ${result?.warning ? `<p class="note">${esc(result.warning)}</p>` : ''}
      ${releaseErrors[id] ? `<p role="status" class="note">Couldn’t check versions. ${esc(releaseErrors[id])}</p>` : ''}
      <div id="companion-progress-${id}" role="status">${prog?.package===id?progressHtml():''}</div>
      ${rows}
      ${c?.manualRegistered && !c.manualReady && !installed && c.manualReason ? `<p class="report-help">${esc(c.manualReason)}</p>` : ''}
      ${id==='cheeky'&&!installed?'<p class="report-help">The download includes the compatible v0.6.3 runtime. The launcher applies the GoTVR patch during installation.</p>':''}
      ${installed ? `<details class="companion-tools"><summary>Setup and files</summary><div class="update-actions">
        ${id==='cheeky'?'<button data-action="cheeky-setup">Set up the Cheeky OpenXR layer</button>':''}
        <button data-action="ini-open" data-file="${info.ini}">Edit settings file</button>
        <button data-action="comp-restore" data-id="${id}" ${pending||running?'disabled':''}>Restore previous files</button></div></details>` : ''}
      </section>`;
  }

  async function compCheck(id) {
    if (!COMP[id] || relBusy[id]) return;
    relBusy[id] = true;
    delete releaseErrors[id];
    render();
    try { rel[id] = await N.call('companionReleases',{id}); }
    catch (e) { releaseErrors[id] = e?.message || String(e); }
    finally { relBusy[id] = false; render(); }
  }

  function companionLink(id, label, controlId) {
    return `<button type="button" ${controlId?`id="f-${controlId}"`:''} class="companion-link" aria-label="${esc(label)}" data-action="companions" data-id="${id}">${esc(label)} <span aria-hidden="true">→</span></button>`;
  }

  async function refreshCompanionSettings() {
    const edits = Object.fromEntries(Object.entries(draft).filter(([k,v]) => !same(saved[k],v,k)));
    comps = await N.call('companions');
    iniList = null;
    await loadSettingsFiles();
    Object.assign(draft, edits);
  }

  async function compInstall(id,tag,confirmed){
    const r=rel[id]?.releases.find(x=>x.tag===tag),c=comps?.[id];if(!r)return;
    if (sameRelease(id,c,r) || prog || inst?.gameRunning || !r.asset.sha256) return;
    if (!confirmed) {
      const text = id === 'cheeky'
        ? 'The launcher installs v0.6.3 and applies the GoTVR patch. Your foveation settings are kept.'
        : 'The launcher installs the bridge for GoTVR. Your OFXR profiles and settings are kept.';
      const button = c?.installed ? 'Switch version' : 'Download and install';
      modal(button+' '+esc(COMP[id].name)+'?',`<p><b>${esc(r.title||tag)}</b> · ${kb(r.asset.size)}</p>
        <p>${text}</p><details><summary>Download details</summary><p>${esc(rel[id].repo)}<br>${esc(r.asset.name)}</p>
        <p class="path">SHA-256 ${esc(r.asset.sha256)}</p></details>`,button,()=>compInstall(id,tag,true));
      return;
    }
    prog={package:id,phase:'download',got:0,total:r.asset.size};render();
    try{
      const res=await N.call('installCompanion',{id,tag,confirmReplaceGotvrBuild:!!c?.gotvrAfwBuild});
      prog=null;await refreshCompanionSettings();render();
      const needsPatch=id==='cheeky' && !comps?.cheeky?.currentPatch;
      const message=needsPatch?'Cheeky was installed. Its GoTVR patch still needs attention.':
        id==='cheeky'?'Cheeky is installed with the GoTVR patch.':'OFXR is ready. Select a frame-generation mode on Play.';
      const details=(res.notes||[]).filter(Boolean).map(n=>`<li>${esc(n)}</li>`).join('');
      modal(needsPatch?'Cheeky patch needs attention':esc(COMP[id].name)+' installed',
        `<p>${message}</p>${details?`<details><summary>Installation details</summary><ul class="plain">${details}</ul></details>`:''}`,
        needsPatch?'Apply GoTVR patch':res.cheekySetupReady?'Set up OpenXR':'Return to Play',
        needsPatch?cheekyPatch:res.cheekySetupReady?cheekySetup:()=>{location.hash='play';});
    }catch(e){prog=null;render();failModal('Not installed',e);}
  }
  function compRestore(id){modal('Restore previous files?',`<p>Puts back the ${esc(COMP[id].name)} files from the most recent launcher backup in GoTVR\\backups. The files being replaced are backed up again first. Settings files are not touched.</p>`,'Restore',async()=>{try{const r=await N.call('restoreCompanion',{id});comps=await N.call('companions');render();modal('Restored',`<p>${r.written.length} file${r.written.length===1?'':'s'} restored from</p><p class="path">${esc(r.restoredFrom)}</p>`);}catch(e){failModal('Not restored',e);}});}
  // Patches the installed Cheeky v0.6.3 (or an older GoTVR build of it) with GoTVR's extension for AFW and native stereo.
  function cheekyPatch(){modal('Patch Cheeky for GoT?','<p>Patches the installed Cheeky Foveated DLSS v0.6.3 with GoTVR\'s extension, so Cheeky\'s sharp region sits where each eye looks straight ahead - in AFW and in native stereo. An older GoTVR build of it (AFW only) is updated the same way. Files it replaces are copied to GoTVR\\backups first; <b>Restore previous files</b> puts them back.</p>','Patch Cheeky',async()=>{try{const r=await N.call('patchCheeky');if(r?.state)comps={...comps,cheeky:r.state};render();notify('Cheeky patched for GoT.');}catch(e){failModal('Cheeky not patched',e);}});}
  function cheekySetup(){
    modal('Set up the Cheeky OpenXR layer?','<p>The launcher verifies the official v0.6.3 installer and downloads it if needed. Windows may ask for permission to register the shared VR layer.</p>','Run setup',async()=>{
      try{await withBusy('Preparing Cheeky OpenXR setup...',()=>N.call('runCheekySetup'));notify('Cheeky OpenXR setup started.');}
      catch(e){failModal('Setup could not start',e);}
    });
  }

  // ---------------------------------------------------------------- every INI file, every key
  const CAL=/^(grip_base_|fp_hand_|cbt_rec_)/i;
  const rawKey=e=>e.section+'::'+e.key;
  async function loadIniList(){iniList=await N.call('listIni');if(!iniList.find(f=>f.id===iniId&&f.exists))iniId=(iniList.find(f=>f.exists)||{}).id||'gotvr';}
  async function loadIni(id,keepDraft){iniData[id]=await N.call('readIni',{id});if(!keepDraft||!rawDraft[id])rawDraft[id]={};}
  async function openRaw(id){try{if(!iniList)await loadIniList();if(id)iniId=id;if(!iniData[iniId])await loadIni(iniId);}catch(e){failModal('Could not read the INI files',e);}render();}
  function rawChanges(id){const d=rawDraft[id]||{},data=iniData[id];if(!data?.entries)return[];return data.entries.filter(e=>rawKey(e)in d&&d[rawKey(e)]!==e.value).map(e=>({section:e.section,key:e.key,value:d[rawKey(e)]}));}
  function iniEditor(){
    if(!iniList)return '<p class="busy-line">Reading the INI files…</p>';
    const files=iniList.filter(f=>f.exists),data=iniData[iniId];
    const tabs=`<div class="tabs file-tabs" aria-label="INI files">${files.map(f=>`<button data-ini="${f.id}" aria-pressed="${f.id===iniId}">${esc(f.label)}${rawChanges(f.id).length?' ●':''}</button>`).join('')}</div>`;
    if(!data)return tabs+'<p class="busy-line">Reading…</p>';
    if(!data.exists)return tabs+`<p class="note">${esc(data.path)} does not exist.</p>`;
    const q=query.toLowerCase(),d=rawDraft[iniId]||{};
    const groups=[];let g=null;
    for(const e of data.entries){
      const v=rawKey(e)in d?d[rawKey(e)]:e.value;
      if(q&&!`${e.key} ${v} ${e.comment} ${e.topic} ${e.section}`.toLowerCase().includes(q))continue;
      const t=`[${e.section}]${e.topic?' · '+e.topic:''}`;
      if(!g||g.t!==t){g={t,rows:[]};groups.push(g);}g.rows.push(e);
    }
    const row=e=>{const k=rawKey(e),v=k in d?d[k]:e.value,changed=k in d&&d[k]!==e.value,dup=e.count>1;
      return `<div class="ini-row${changed?' changed':''}"><div><label class="ini-key" for="ini-${esc(k)}">${esc(e.key)}</label>${e.comment?`<p class="ini-help">${esc(e.comment)}</p>`:''}${dup?`<p class="bad-text ini-help">Listed ${e.count} times in [${esc(e.section)}]; the first is used. Remove the extra lines by hand to edit it here.</p>`:''}${CAL.test(e.key)?'<span class="key">saved calibration / recording · change with care</span>':''}</div><input type="text" class="ini-input" id="ini-${esc(k)}" data-ini-key="${esc(k)}" value="${esc(v)}" spellcheck="false" autocomplete="off" ${dup?'disabled':''}></div>`;};
    const body=groups.length?groups.map((gr,i)=>`<details class="ini-group" ${q||groups.length<4||i===0?'open':''}><summary>${esc(gr.t)} <small>${gr.rows.length} key${gr.rows.length===1?'':'s'}</small></summary>${gr.rows.map(row).join('')}</details>`).join(''):'<p class="empty">No matching keys.</p>';
    return `${tabs}<p class="note"><span class="path">${esc(data.path)}</span><br>Every key in this file with the comment written above it, grouped by the file's own headings. Saving changes only the values you edit: comments, order and every other line stay exactly as they are, and the previous file is kept as a .bak beside it.</p>${body}${iniSavebar()}`;
  }
  function iniSavebar(){const n=rawChanges(iniId).length,block=dirtyFiles().has(iniId),label=(iniList?.find(f=>f.id===iniId)||{}).label||'';return `<div class="savebar" id="ini-savebar"><p><strong>${n?`${n} unsaved change${n>1?'s':''} · ${esc(label)}`:'No changes'}</strong>${block?'Save or discard the settings changed on the other tabs first.':busy?esc(busy):'Changes apply on next launch.'}</p><button data-action="ini-discard" ${!n?'disabled':''}>Discard</button><button data-action="ini-review" ${!n?'disabled':''}>Review</button><button class="primary" data-action="ini-save" ${!n||block||busy?'disabled':''}>Save file</button></div>`;}
  async function iniSave(){
    const ch=rawChanges(iniId),bad=ch.find(c=>/[^\x20-\x7e]/.test(c.value)||/^\s|\s$/.test(c.value));
    if(bad){modal('Value not accepted',`<p>${esc(bad.key)}: values must be plain ASCII text without spaces at the start or end.</p>`);return;}
    try{
      const r=await withBusy('Saving…',()=>N.call('saveIni',{id:iniId,changes:ch,revision:iniData[iniId].revision}));
      iniData[iniId]=r.file;rawDraft[iniId]={};
      if(SETTING_FILES.includes(iniId))applyConfig();
      render();notify(`Saved ${ch.length} value${ch.length>1?'s':''}. The previous file was kept as a backup beside it.`);
    }catch(e){if(e.code==='changed')modal('File changed',`<p>${esc(e.message)}</p><p>Reloading discards the unsaved values for this file.</p>`,'Reload the file',async()=>{await loadIni(iniId);render();});else failModal('Not saved',e);}
  }
  async function save(reconcileNative=false){
    if(!fileOk('gotvr')){modal('No settings file','<p>GoTVR\\gotvr.ini was not found, so there is nothing to save into. It is created when GoTVR is installed.</p>');return false;}
    if(draft.vr_runtime==='custom'&&!String(draft.xr_runtime_json||'').trim()){modal('Choose a runtime manifest','<p>Custom runtime needs a JSON manifest path. Add it under Settings → System, or choose System default.</p>');return false;}
    const edits=patchList(reconcileNative);
    const bad=edits.find(p=>/[^\x20-\x7e]/.test(p.value)||/^\s|\s$/.test(p.value));
    if(bad){modal('Value not accepted',`<p>${esc(bad.key)}: values must be plain text without spaces at the start or end.</p>`);return false;}
    for(const p of edits){const d=def(p.id);if((d?.type==='number'||d?.type==='range')&&(isNaN(+p.value)||(d.min!==undefined&&+p.value<d.min)||(d.max!==undefined&&+p.value>d.max))){modal('Value out of range',`<p>${esc(d.label)} must be a number from ${d.min} to ${d.max}.</p>`);return false;}}
    const byFile={};for(const p of edits)(byFile[p.file]??=[]).push({section:p.section,key:p.key,value:p.value});
    const blocked=Object.keys(byFile).find(f=>rawChanges(f).length);
    if(blocked){modal('Unsaved edits in All INI files',`<p>${esc(FILE_LABEL[blocked])} also has unsaved edits under Settings → All INI files. Save or discard those first.</p>`);return false;}
    const done=[],hasPreviousIni=Object.keys(byFile).some(f=>f!=='game'&&fileOk(f));
    try{
      // A saved DLSS/FSR choice also updates its native startup values. Save
      // ordinary game graphics first so their revision is not made stale by it.
      await withBusy('Saving…',async()=>{for(const f of Object.keys(byFile).sort((a,b)=>a==='game'?-1:b==='game'?1:0)){
        const r=await N.call('saveIni',{id:f,changes:byFile[f],revision:iniData[f].revision??'',graphicsRevision:iniData.game?.revision});
        if(r?.file)iniData[f]=r.file;done.push(f);
      }await loadSettingsFiles();});render();
      const n=Object.values(byFile).reduce((a,c)=>a+c.length,0);
      notify(`Saved ${n} value${n>1?'s':''} to ${done.map(f=>FILE_LABEL[f]).join(', ')}. ${done.includes('game')?'The previous game graphics values were backed up in %LOCALAPPDATA%\\GoTVR\\Launcher\\backups. ':''}${hasPreviousIni?'Each previous INI was kept as a backup beside it.':''}`);
      return true;
    }catch(e){
      const savedNote=done.length?`<p>Already saved: ${done.map(f=>esc(FILE_LABEL[f])).join(', ')}.</p>`:'';
      if(e.code==='changed')modal('A settings file changed',`<p>${esc(e.message)}</p>${savedNote}<p>Reload to see the files as they are now. Your other unsaved changes in this window will be discarded.</p>`,'Reload the files',async()=>{try{await loadSettingsFiles(false);render();notify('Settings reloaded.');}catch(err){failModal('Could not reload',err);}});
      else {modal('Settings not saved',`<p>${esc(e.message)}</p>${savedNote}`);if(done.length){await loadSettingsFiles();render();}}
      return false;
    }
  }
  // AFW does its own frame warping, so the runtime's reprojection must be off or the two warps fight (double images, wobble).
  // None of these can be switched from here: Virtual Desktop's SSW is a setting in the headset app, Meta's ASW lives in the
  // Meta runtime, SteamVR's Motion Smoothing and Pimax's Smart Smoothing in their own settings, so the launcher warns instead.
  const afwOn=()=>draft.mode==='afw'||(draft.mode==='custom'&&draft.vr_afw==='1');
  let sswAcked=false;
  const SSW_BODY=`<p>AFW warps frames itself. Turn off your runtime's own reprojection before playing, or the two warps fight (double images, wobble):</p>
    <ul><li><b>Virtual Desktop</b>: in the headset app, Streaming tab → Synchronous Spacewarp → <b>Disabled</b>.</li>
    <li><b>Meta Quest Link / Air Link</b>: Asynchronous Spacewarp (ASW) → <b>Disabled</b> in the Oculus Debug Tool (it resets when the Meta runtime restarts).</li>
    <li><b>SteamVR</b> (Index, Steam Frame, PS VR2, Pimax through SteamVR): Settings → Video → <b>Motion Smoothing off</b>, globally or for Ghost of Tsushima.</li>
    <li><b>Pimax Play</b>: <b>Smart Smoothing off</b>.</li></ul>
    <p>The launcher cannot change these for you.</p>`;
  function sswWarning(then){modal('Turn off SSW / ASW / Motion Smoothing',SSW_BODY,then?'They are off · launch':'',()=>{sswAcked=true;then?.();});}
  let preparingLaunch=false;
  async function launch(){
    if(preparingLaunch||busy)return;
    preparingLaunch=true;
    try{await launchOnce();}finally{preparingLaunch=false;}
  }
  async function launchOnce(){
    if(afwOn()&&!sswAcked){sswWarning(launch);return;}
    // An early Play click can coincide with wireless discovery. Let the bounded
    // query release its runtime instance before GoTVRHost takes ownership.
    launchingUntil=Date.now()+30000;
    if(probePending)await probePending;
    // A failed wireless probe is cached for 30s. A headset can wake between
    // that probe and Play, even with an unchanged VD connection timestamp.
    // Only probe the selected wireless runtime. The host can still wait
    // for a headset that wakes after the game starts.
    if(installed() && !inst.gameRunning && draft.play_mode!=='flat' &&
       headsetChoice()==='auto' && selectedRuntime()?.vdxr) {
      await withBusy('Checking Virtual Desktop for your headset...',async()=>{
        await detectNow(false);
        if(!probeRes?.headset && detRaw?.services?.includes('virtualdesktop') &&
           !detRaw.services.includes('steamvr') && !inst.gameRunning && selectedRuntime()?.vdxr)
          await probeHeadset(true);
      });
    }
    launchingUntil=Date.now()+30000;
    syncHandSet();   // the hand values of the headset in use (a detected headset can differ from last time)
    if(patchList(true).length&&!(await save(true)))return;
    try{const sv=(draft.vr_runtime||'')==='steamvr';const r=await withBusy(sv?'Starting SteamVR if it is not running, then asking Steam…':'Checking DLSS and launching…',()=>N.call('launch'));
      notify((r&&r.dlssNotice?r.dlssNotice+' ':'')+(r&&r.steamvr==='requested'?'SteamVR was asked to start. ':r&&r.steamvr==='failed'?'SteamVR could not be started from here. ':'')+'Launch requested through Steam. GoTVR starts with the game.');}
    catch(e){failModal('Could not launch',e);}
  }

  // ---------------------------------------------------------------- the launcher's own updates
  const modBehind=()=>{const i=inst?.installation;return !!(i?.modInstalled&&!i.matchesPackage&&inst?.payload?.complete);};
  // A test build of the mod reads GoTVR-vr-test and nothing else; the native side then loads and saves every settings file there (profile.h).
  const testBuild=()=>!!inst?.installation?.testBuild;
  // The mod only switches on for the game build it was made for; with another version the game starts flat (the mod's log says UNSUPPORTED BUILD).
  const otherGameBuild=()=>inst?.installation?.gameBuild==='other';
  // DLSS (and DLSS frame generation) only run on NVIDIA RTX cards, and GoTVR's starting settings use DLSS.
  const noDlssGpu=()=>!!(inst?.gpu?.known&&!inst.gpu.dlss&&draft&&(draft.vr_aa||'').toUpperCase()==='DLSS'&&(draft.play_mode||'')!=='flat');
  const profileDir=()=>inst?.installation?.profile||'GoTVR';
  const relName=x=>x?.tag?esc(x.tag)+(x.commit?' · '+esc(x.commit.slice(0,7)):''):'';
  async function checkUpdate(manual){
    if(!N.available||updChecking)return;
    updChecking=true;if(manual)render();
    try{upd=await N.call('checkUpdate');updErr='';if(manual){updLater=false;if(!upd.updateAvailable)notify(upd.releaseOlder?'This launcher is newer than the newest release on GitHub.':'This launcher is the newest release.');}}
    catch(e){updErr=e.message;if(manual)notify(e.message);}
    updChecking=false;render();
  }
  window.addEventListener('gotvr-update-progress',e=>{updProg=e.detail;$$('.upd-progress').forEach(el=>{el.innerHTML=updProgressHtml();});});
  function updProgressHtml(){if(!updProg)return updBusy?'<p class="busy-line">Asking GitHub…</p>':'';const pct=updProg.total?Math.min(100,Math.round(updProg.got*100/updProg.total)):0;const label={download:'Downloading the new launcher',verify:'Checking its SHA-256 checksum',install:'Putting it in place'}[updProg.phase]||updProg.phase;return `<p class="busy-line">${esc(label)}${updProg.phase==='download'?` · ${pct}% of ${kb(updProg.total)}`:''}…</p>`;}
  function applyUpdate(){
    if(updBusy||!upd?.canUpdate)return;
    if(dirty()||Object.keys(iniData).some(id=>rawChanges(id).length)){modal('Save your settings first','<p>You have settings changes that are not saved. Save or discard them, then update: the launcher restarts when the update is in place.</p>');return;}
    modal('Update the launcher?',`<p>Downloads GoTVRLauncher.exe <b>${relName(upd.latest)}</b> (${kb(upd.latest.size)}) from the GoTVR releases on GitHub, checks it against the release's SHA-256 checksum, puts it in this launcher's place and restarts.</p><p>Your game folder and settings are not touched. After the restart the launcher offers the new mod files.</p>`,'Update and restart',async()=>{
      updBusy=true;updProg=null;render();
      try{await N.call('applyUpdate');notify('Updated. Restarting…');}
      catch(e){updBusy=false;updProg=null;render();failModal('Launcher not updated',e);}
    });
  }
  function notices(){
    if(booting)return '';
    let h='';
    if(externalChanges.size)h+=`<div class="report-status notice-bar"><div><h2>Saved settings changed</h2><p>${[...externalChanges].map(f=>esc(FILE_LABEL[f]||f)).join(', ')} changed outside the launcher. Your unsaved edits are still here.</p><button data-action="settings-reload">Reload saved settings</button></div></div>`;
    if(otherGameBuild()&&!buildLater)h+=`<div class="report-status notice-bar"><span class="report-symbol" aria-hidden="true">!</span><div><h2>This version of the game is not the one GoTVR supports</h2><p>GoTVR switches on only for the game build it was made for. The GhostOfTsushima.exe in your game folder is a different version, so the mod stays off: the game starts on your monitor with nothing in the headset, and its log says UNSUPPORTED BUILD. Check Updates for a GoTVR release made for your version of the game.</p><div class="setup-actions"><button data-action="build-later">OK</button></div></div></div>`;
    if(installed()&&noDlssGpu()&&!gpuLater)h+=`<div class="report-status notice-bar"><span class="report-symbol" aria-hidden="true">!</span><div><h2>DLSS needs an NVIDIA RTX graphics card</h2><p>Windows reports ${esc((inst.gpu.adapters||[]).map(a=>a.name).join(', ')||'no RTX card')}. Anti-aliasing is set to NVIDIA DLSS, which this card cannot run, so the picture would not be what GoTVR expects. AMD FSR 3 upscales on every card; TAA renders at full size${draft.vr_frame_generation==='2'?'. DLSS frame generation is switched off with either':''}.</p><div class="setup-actions"><button class="primary" data-action="gpu-fsr">Switch to FSR</button><button data-action="gpu-taa">Switch to TAA</button><button data-action="gpu-later">Keep DLSS</button></div></div></div>`;
    if(upd?.updateAvailable&&(!updLater||updBusy))h+=`<div class="report-status notice-bar"><span class="report-symbol" aria-hidden="true">↻</span><div><h2>A new GoTVR release is out</h2><p>${relName(upd.latest)}${upd.latest.title?' — '+esc(upd.latest.title):''}${upd.latest.published?' · '+esc(upd.latest.published.slice(0,10)):''}</p>${upd.canUpdate?'':`<p>This is the folder version of the launcher, which does not replace itself. Get the new GoTVRLauncher.exe from <span class="path">${esc(upd.page)}</span>.</p>`}<div class="upd-progress">${updProgressHtml()}</div><div class="setup-actions">${upd.canUpdate?`<button class="primary" data-action="upd-apply" ${updBusy?'disabled':''}>${updBusy?'Updating…':'Update now'}</button>`:''}<button data-action="upd-later" ${updBusy?'disabled':''}>Later</button></div></div></div>`;
    else if(testBuild()&&!modLater&&page!=='setup')h+=`<div class="report-status notice-bar"><span class="report-symbol" aria-hidden="true">◇</span><div><h2>A test build of the mod is installed</h2><p>This build reads its settings from <span class="path">${esc(profileDir())}</span>, so that is the folder this launcher now shows and saves to (gotvr.ini and the OFXR profile). The release build inside this launcher uses <span class="path">GoTVR</span> instead: installing it from Setup replaces the test build and switches to those settings.</p><div class="setup-actions"><button data-action="mod-later">OK</button></div></div></div>`;
    else if(modBehind()&&!modLater&&page!=='setup')h+=`<div class="report-status notice-bar"><span class="report-symbol" aria-hidden="true">◇</span><div><h2>Your game folder has a different GoTVR build</h2><p>The mod files in the game folder are not the ones in this launcher. Install this launcher's files to update the mod; the files they replace are kept in GoTVR\\backups and your settings stay as they are.</p><div class="setup-actions"><button class="primary" data-action="install" ${busy||inst?.gameRunning?'disabled':''}>${busy?esc(busy):inst?.gameRunning?'Close the game first':'Install this launcher’s mod'}</button><button data-action="mod-later">Not now</button></div></div></div>`;
    return h;
  }
  function selfCard(){
    const c=upd?.current,l=upd?.latest;
    const mine=c?(c.tag?`This launcher: <b>${relName(c)}</b>`:'This launcher: a build that is not a GitHub release')+(c.singleFile?'':' (folder version)'):'';
    const state=!N.available?'':updChecking?'Asking GitHub…':updErr?esc(updErr):!upd?'Not checked yet.':upd.updateAvailable?`Newest release: <b>${relName(l)}</b>${l.title?' — '+esc(l.title):''} · ${esc((l.published||'').slice(0,10))} · ${kb(l.size)}`:upd.releaseOlder?`This launcher is newer than the newest release on GitHub (<b>${relName(l)}</b> · ${esc((l.published||'').slice(0,10))}), so nothing is offered.`:'This is the newest release.';
    return `<section class="update-card"><span class="badge">${upd?.updateAvailable?'UPDATE AVAILABLE':'GOTVR'}</span><h2>GoTVR itself</h2><p>The launcher carries the mod. A new release replaces the launcher, and the launcher then offers its mod files for your game folder.</p>${mine?`<p class="report-help">${mine}</p>`:''}<p class="report-help">${state}</p>${testBuild()?`<p class="report-help">A test build of the mod is in your game folder; its settings are in ${esc(profileDir())}.</p>`:modBehind()?'<p class="report-help">The mod files in your game folder are not the ones in this launcher.</p>':''}<div class="upd-progress">${updProgressHtml()}</div>
      <div class="update-actions"><button data-action="upd-check" ${updChecking||updBusy?'disabled':''}>Check for updates</button>${upd?.canUpdate?`<button class="primary" data-action="upd-apply" ${updBusy?'disabled':''}>${updBusy?'Updating…':'Update now'}</button>`:''}${modBehind()?`<button data-action="install" ${busy||inst?.gameRunning?'disabled':''}>Install this launcher’s mod</button>`:''}</div></section>`;
  }

  // ---------------------------------------------------------------- setup: choose the game folder, install
  function setup(){
    const i=inst?.installation, p=inst?.payload, run=inst?.gameRunning;
    const cands=(inst?.candidates||[]).filter(c=>!i||c.dir.toLowerCase()!==i.dir.toLowerCase());
    let status;
    if(bootError)status=`<div class="report-status problem"><span class="report-symbol" aria-hidden="true">◇</span><div><h2>Launcher service not connected</h2><p>${esc(bootError)}</p></div></div>`;
    else if(!i)status=`<div class="report-status"><span class="report-symbol" aria-hidden="true">◇</span><div><h2>Choose your game folder</h2><p>Ghost of Tsushima DIRECTOR’S CUT was not found automatically. Choose the folder that contains <b>GhostOfTsushima.exe</b>.</p></div></div>`;
    else status=`<div class="report-status ${i.modInstalled?'ready':''}"><span class="report-symbol" aria-hidden="true">${i.modInstalled?'◆':'◇'}</span><div><h2>${i.modInstalled?'GoTVR is installed here':'Game folder'}</h2><p class="path">${esc(i.dir)}</p><p>${i.source==='steam'?'Found through your Steam library.':i.source==='saved'?'The folder you chose last time.':i.source==='registry'?'Found through Windows.':'The folder you chose.'} <span class="ok-text">GhostOfTsushima.exe found.</span></p></div></div>`;
    const files=(p?.files||[]).map(f=>`<div class="report-file"><span>${esc(f.path)}<small>${/^GoTVR\\/i.test(f.path)?'Into the GoTVR folder beside the game':'Into the game folder, next to GhostOfTsushima.exe'}</small></span><span class="file-state">${kb(f.size)}</span></div>`).join('');
    const iniState=!i?'Chosen after the folder':i.ini?.present?'Kept exactly as it is':'Owner profile written';
    const reasons=[];
    if(bootError)reasons.push('The launcher service is not connected.');
    if(!i)reasons.push('Choose your game folder first.');
    if(run)reasons.push('Close Ghost of Tsushima and GoTVRHost first.');
    if(p&&!p.complete)reasons.push('This launcher package has no mod files (payload folder), so it cannot install.');
    if(i&&!i.ini?.present&&p&&!p.ownerDefaults)reasons.push('The owner settings profile is missing from this package.');
    const canInstall=!reasons.length&&!busy;
    return header('','Choose your game folder','The folder where Ghost of Tsushima DIRECTOR’S CUT is installed. GoTVR puts its files beside the game.')+`<div class="page-body"><div class="report-layout"><section>${status}
      <div class="setup-actions">${i&&!i.modInstalled?`<button class="primary" data-action="install" ${canInstall?'':'disabled'}>${busy?esc(busy):'Install GoTVR here'} <span aria-hidden="true">↗</span></button>`:''}${i?.modInstalled&&modBehind()?`<button class="primary" data-action="install" ${canInstall?'':'disabled'}>${busy?esc(busy):'Install this launcher’s mod'} <span aria-hidden="true">↗</span></button>`:''}${i?.modInstalled?`<button ${modBehind()?'':'class="primary"'} data-action="continue">Continue to Play ↗</button>`:''}<button ${i?'':'class="primary"'} data-action="pick" ${busy||bootError?'disabled':''}>${i?'Choose a different folder…':'Choose game folder…'}</button></div>
      ${testBuild()?`<p class="report-help">A test build of the mod is in this game folder. It reads <span class="path">${esc(profileDir())}</span>, and this launcher saves there. Installing this launcher's files replaces it with the release build, which reads <span class="path">GoTVR</span> (its own gotvr.ini and OFXR profile); the files replaced go to ${esc(profileDir())}\\backups.</p>`:modBehind()?'<p class="report-help">The mod files in this game folder are not the ones in this launcher. Installing replaces them (the old ones go to GoTVR\\backups) and keeps your settings.</p>':''}
      ${reasons.length&&i&&(!i.modInstalled||modBehind())?`<p class="report-help">${reasons.map(esc).join(' ')}</p>`:''}
      ${cands.length?`<section class="report-files"><div class="section-heading"><h3>Also found on this PC</h3></div>${cands.map(c=>`<div class="candidate"><span class="path">${esc(c.dir)}<small>${c.modInstalled?'GoTVR installed':'GoTVR not installed'}</small></span><button data-action="use" data-dir="${esc(c.dir)}">Use this folder</button></div>`).join('')}</section>`:''}
      <section class="report-files"><div class="section-heading"><h3>${i?.modInstalled?'Reinstall would place':'What will be installed'}</h3><span class="badge">${p?.complete?'FROM THIS LAUNCHER':'NO MOD FILES IN PACKAGE'}</span></div>${files||'<div class="report-file"><span>Mod files<small>None packaged with this launcher</small></span><span class="file-state">Missing</span></div>'}
      <div class="report-file"><span>Your settings<small>GoTVR\\gotvr.ini · settings, grips and calibration</small></span><span class="file-state">${iniState}</span></div></section>
</section>
      <aside><section class="paper-panel report-paper"><div class="eyebrow" style="color:#8b3427">BEFORE INSTALLING</div><h3>Close the game.<br>Keep a way back.</h3><p>Any file the installer replaces is copied to GoTVR\\backups first. An existing gotvr.ini is never overwritten.</p></section>
      <section class="report-guide"><h3>Three steps</h3><ol><li>Choose the folder that contains GhostOfTsushima.exe.</li><li>Install GoTVR.</li><li>Start the game from the Play page.</li></ol><p>Steam usually keeps it in steamapps\\common\\Ghost of Tsushima DIRECTOR’S CUT.</p></section></aside></div></div>`;
  }
  async function pick(){
    try{
      const r=await N.call('pickFolder');
      if(r.cancelled)return;
      if(!r.valid){modal('Not a Ghost of Tsushima folder',`<p class="path">${esc(r.dir)}</p><p>${esc(r.reason)}</p>`);return;}
      await useFolder(r.dir);
    }catch(e){failModal('Folder not chosen',e);}
  }
  // The automatic guide needs a selected profile. Don't consume its one
  // appearance on the setup screen, where a style can't yet be saved.
  function firstSteps(freshInstall=false){
    if(!installed() || !window.GOTVR_GUIDE)return;
    const payload=inst.payload;
    // The single-file launcher unpacks by package hash, even for equal-size
    // updates. Folder builds keep the existing payload fingerprint.
    const hash=payload?.dir?.match(/[\\/]package[\\/]([a-f0-9]{16})[\\/]payload[\\/]?$/i)?.[1];
    const signature=hash||(payload?.files||[]).map(f=>f.path+':'+f.size).sort().join('|');
    const style=def('combat_style'),timing=def('vr_combat_difficulty'),file=iniData.gotvr;
    const initialStyle=saved[style.id],initialTiming=saved[timing.id];
    // Save the chosen keys together against the revision the player saw.
    window.GOTVR_GUIDE.maybeShow(signature, {
      value:initialStyle, options:style.options, writable:!!file?.exists,
      timing:{value:initialTiming, options:timing.options},
      async save(value,difficulty){
        const edits=[[style,value,initialStyle],[timing,difficulty,initialTiming]]
          .filter(([,next,previous])=>next!==previous);
        if(!edits.length)return;
        if(!file?.exists || edits.some(([field,next])=>!field.options.some(([v])=>v===next)))
          throw Error('Choose a listed combat option.');
        if(file.path!==iniData.gotvr?.path || file.revision!==iniData.gotvr?.revision ||
           rawChanges(style.file).length || [style,timing].some(field=>draft[field.id]!==saved[field.id]))
          throw Error('Your settings changed. Skip this step and choose your combat settings in Settings.');
        const changes=edits.map(([{section,key},value])=>({section,key,value}));
        await withBusy('Saving combat settings…',async()=>{
          const result=await N.call('saveIni',{id:style.file,revision:file.revision,changes});
          if(!result?.file?.exists)throw Error('Could not verify the saved combat settings.');
          iniData[style.file]=result.file;
          for(const [field] of edits){
            inherited.delete(field.id);
            saved[field.id]=draft[field.id]=readSetting(field);
          }
          if(edits.some(([field,next])=>saved[field.id]!==next))
            throw Error('The saved combat settings do not match your choices.');
        });
      }
    },freshInstall);
  }
  function pendingSettings(){
    if(!installed() || !(dirty() || Object.keys(iniData).some(id=>rawChanges(id).length)))return false;
    modal('Save your settings first','<p>Save or discard your unsaved edits before installing or switching game folders.</p>');
    return true;
  }
  async function useFolder(dir){
    if(pendingSettings())return;
    try{const r=await N.call('useFolder',{dir});inst={...inst,...r};comps=null;rtScan=null;det=null;iniList=null;iniData={};rawDraft={};if(installed())await loadSettingsFiles(false);render();loadDetections();firstSteps();}
    catch(e){failModal('Folder not used',e);}
  }
  async function install(){
    try{
      if(pendingSettings())return;
      const firstInstall=!installed(), beforeProfile=profileDir();
      const r=await withBusy('Installing…',()=>N.call('install'));
      await refresh();loadDetections();
      const changed=r.files.filter(f=>!f.unchanged).length;
      $('#dialog').addEventListener('close',()=>firstSteps(firstInstall||r.ini==='created'||profileDir()!==beforeProfile),{once:true});
      modal('GoTVR is installed',`<dl class="facts"><dt>Game folder</dt><dd>${esc(r.dir)}</dd><dt>Files</dt><dd>${changed} written${r.files.length-changed?`, ${r.files.length-changed} already identical`:''}</dd><dt>Settings</dt><dd>${r.ini==='created'?'gotvr.ini created from the owner profile':'Your existing gotvr.ini was kept unchanged'}</dd>${r.backupDir?`<dt>Backups</dt><dd>${esc(r.backupDir)}</dd>`:''}</dl>`,'Continue to Play',()=>{location.hash='play';go();});
      render();
    }catch(e){failModal('Not installed',e);try{await refresh();}catch{}render();}
  }

  // ---------------------------------------------------------------- pages
  function savebar(){return `<div class="savebar"><p><strong>${dirty()?'Unsaved changes':'Settings'}</strong>${busy?esc(busy):'Changes apply on next launch.'}</p><button data-action="discard" ${!dirty()||busy?'disabled':''}>Discard</button><button data-action="review">Review changes</button><button class="primary" data-action="save" ${!dirty()||busy?'disabled':''}>Save settings</button></div>`;}
  function statusStrip(){
    const i=inst?.installation,g=iniData.gotvr;
    const item=(ready,label,value,title='')=>`<span class="${ready?'ready':''}" title="${esc(title)}"><b>${ready?'◆':'◇'}</b> ${label} · ${esc(value)}</span>`;
    return `<div class="status-strip">${item(!!i,'Game',i?shortPath(i.dir):'not found',i?.dir)}${item(installed(),'GoTVR',installed()?'installed':'not installed')}${item(!!g?.exists,'Settings',g?.exists?'gotvr.ini loaded':'no gotvr.ini',g?.path)}${item(!!rtScan?.runtime?.choices?.[draft.vr_runtime||'auto']?.present,'Runtime',runtimeLabel())}${item(!!headset(),'Headset',headsetLabel(),det?.evidence)}<button class="link-button" data-action="details">Setup details ↗</button></div>`;
  }
  function headsetItems(){return [['auto',`Auto-detect · ${det?HS[det.id].name:'nothing detected yet'}`],...HS_ORDER.map(k=>[k,HS[k].name])];}
  function headsetField(help){return field('headset','Headset',headsetItems(),headsetChoice(),help);}
  function steamFrameWarning(){
    if(headsetId()!=='frame')return '';
    return '<p class="note warn" role="status"><strong>Steam Frame hand tracking (VRIK)</strong> · In SteamVR, open <b>Now Playing → VR Controller Settings</b> and switch from <b>Gamepad</b> to <b>VR controllers</b>. You can also change this in the game’s Steam Input settings. Close the SteamVR dashboard completely to return control to the game.</p>';
  }
  function play(){
    const d=draft, experience=String(d.play_mode||'vr').toLowerCase();
    const flat=experience==='flat', third=experience==='vr_third';
    const afwDef=def('afw_preset'), afwLock=lockOf(afwDef);
    const presetDisabled=!!afwLock || !!busy || !fileOk('gotvr');
    const presetKnown=afwDef.options.some(([v])=>v===d.afw_preset);
    return `
    <section class="hero" aria-label="Castle Shimura. Ghost of Tsushima concept art by Ian Jun Wei Chiew."><div class="hero-copy"><div class="eyebrow">VR MOD · DIRECTOR’S CUT</div><h1><span>GHOST OF</span>TSUSHIMA</h1><p class="subhead">${flat?'Play on your monitor.':third?'Third person, in VR.':'First person, in VR.'}</p><button class="primary play-button" data-action="launch" ${busy||inst?.gameRunning?'disabled':''}>${busy?esc(busy):inst?.gameRunning?'Game is running':dirty()?'Save & play':flat?'Play on flat screen':'Play in VR'} <span>↗</span></button><span class="play-caption">${flat?'Flat':third?'Virtual Reality (Third Person)':'Virtual Reality'} &nbsp; / &nbsp; ${flat?'Original game controls':esc(saved.mode==='custom'&&d.mode==='custom'?'Custom rendering':modes[d.mode].label)}${headset()&&!flat?' &nbsp; / &nbsp; '+esc(headset().name):''}</span></div></section>
    <div class="body-content"><div class="section-heading"><div><h2>Quick settings</h2></div><button class="link-button" data-action="settings">All settings ↗</button></div>
    ${steamFrameWarning()}
    <div class="setup-grid"><div class="field play-mode"><label>Play mode</label>
      <div class="segmented" role="group" aria-label="Play mode">
        <button data-experience="vr" aria-pressed="${!flat&&!third}">Virtual Reality</button>
        <button data-experience="vr_third" aria-pressed="${third}">Virtual Reality (Third Person)</button>
        <button data-experience="flat" aria-pressed="${flat}">Flat</button>
      </div>
      <small>${flat?'VR choices are kept for your next VR session.':third?'Start behind Jin. Use your VR controllers or a gamepad.':'Motion controls and headset tracking.'}</small>
    </div>
    ${headsetField(det&&headsetChoice()==='auto'?esc(det.evidence):'Controls and resolution steps follow it.')}
    ${field('mode','VR rendering',modeItems(),d.mode,d.mode==='afw'?'Experimental · visual artifacts may occur.':d.mode==='custom'?'Your INI uses a combination outside these presets. It is kept unless you pick one.':'How the two eye images are drawn.',flat)}
    <div class="field afw-choices">
      <span class="afw-label" id="afw-choice-label">AFW preset</span>
      <div class="segmented" role="group" aria-labelledby="afw-choice-label" aria-describedby="help-afw_preset">
        ${afwDef.options.map(([v,name])=>`<button type="button" data-afw-preset="${v}" aria-pressed="${d.afw_preset===v}" ${presetDisabled?'disabled':''}>${name}</button>`).join('')}
      </div>
      <small id="help-afw_preset">${afwLock?'Select AFW under VR rendering to use a preset.':!presetKnown?'Custom INI value · '+esc(d.afw_preset):'SDR and HDR · Applies on next launch.'}</small>
    </div>
    <div class="field"><label for="f-render_size">Resolution · per eye</label>${input(def('render_size'),flat)}<small>${headset()?.panel?`Steps of the ${esc(headset().name)} panel (${headset().panel.join(' × ')} per eye).`:'Choose your headset for its own steps.'}</small></div>
    ${field('quick_dlss','Upscaling',[['off','Off · use TAA'],...def('dlss_quality').options.map(([v,l])=>['dlss:'+v,'DLSS · '+l]),...def('fsr_quality').options.map(([v,l])=>['fsr:'+v,'FSR · '+l])],d.vr_aa==='FSR'?'fsr:'+(d.fsr_quality||'quality'):d.vr_aa==='TAA'?'off':'dlss:'+d.dlss_quality,desktopUpscalingNote()||'DLSS needs an NVIDIA RTX card; FSR runs on every card.',flat)}
    <div class="field"><label for="f-vr_runtime">OpenXR runtime</label>${input(def('vr_runtime'),flat)}<small>For this game only.</small></div>
    </div>
    ${d.vr_runtime==='custom'&&!flat?'<p class="note">Custom runtime selected. Add its manifest under <a class="inline-link" href="#settings" data-system>Settings → System</a>.</p>':''}
    <details class="addons"><summary>Frame generation and foveated DLSS <small>OFXR &amp; CheekyDLSS · optional</small></summary><div class="addon-grid">
    <section class="addon-card"><h3>OFXR <span class="status">${esc(companionState('ofxr'))}</span></h3>
      <p>Frame generation for native stereo.</p>
      ${ofxrWarning()?'<p role="status">'+esc(ofxrWarning())+'</p>':''}<label class="eyebrow" for="f-vr_frame_generation">Frame generation</label>
      ${comps&&!ofxrOn()?companionLink('ofxr',comps.ofxr?.manualReady?'Set up detected OFXR':'Get OFXR Bridge','vr_frame_generation'):
        input(def('vr_frame_generation'),flat||!comps)}
      ${ofxrOn()?`<label class="eyebrow" for="f-ofxr_multiplier">Multiplier</label>${input(def('ofxr_multiplier'),flat)}
        ${d.mode!=='native'&&!flat?'<small>Choose Native stereo to use frame generation.</small>':''}
        ${companionLink('ofxr','Manage OFXR')}`:''}</section>
    <section class="addon-card"><h3>CheekyDLSS <span class="status">${esc(companionState('cheeky'))}</span></h3>
      <p>Foveated rendering for DLSS.</p>
      ${comps&&!cheekyOn()?companionLink('cheeky','Get Cheeky Foveated DLSS','foveated_dlss'):
        `<label class="checkline">${input(def('foveated_dlss'),flat||!comps)} Enable foveated DLSS</label>`}
      ${cheekyOn()?`<button data-action="settings-picture">Fovea size and more</button> ${companionLink('cheeky','Manage CheekyDLSS')}`:''}</section></div></details>
    ${statusStrip()}${dirty()?savebar():''}</div>`;}
  function settingRow(s){
    if(s===window.GOTVR_GRAB_ZONES){
      const count=s.targets.filter(t=>window.GoTVRGrabEditor.custom(draft,t.id)).length;
      const note=fileOk('gotvr')?(count?count+' custom · '+(s.targets.length-count)+' original':'All zones use their original positions'):'Install GoTVR to edit grab zones.';
      return `<div class="setting-row"><div><label for="f-grab-zones">${s.label}</label><p id="help-grab-zones">${s.help}</p><span class="key">${note}</span></div><button id="f-grab-zones" data-action="grab-zones" aria-haspopup="dialog" aria-describedby="help-grab-zones" ${busy||!fileOk('gotvr')?'disabled':''}>Edit grab zones ↗</button></div>`;
    }
    const lock=lockOf(s),warn=s.warn?s.warn(ctx()):'',missing=s.composite?!ofxrTargets().length:(s.file&&!fileOk(s.file));
    const where=s.composite?'triple_frame_gen · OFXR settings':`${s.key} · ${FILE_LABEL[s.file]}${s.file!=='gotvr'?' ['+s.section+']':''}`;
    const notes=[];
    if(s.id==='vr_aa'&&desktopUpscalingNote())notes.push(desktopUpscalingNote());
    if(s.pending)notes.push('saved for a coming build: the mod does not read it yet');
    if(s.calibration)notes.push('your calibration · change with care');
    if(inherited.has(s.id)&&!s.pending&&s.file==='game')notes.push('not in your game settings yet');
    else if(inherited.has(s.id)&&!s.pending)notes.push(`not in your INI yet${s.fallback!==undefined?`: the mod's built-in value is ${s.fallback}`:''}`);
    if(missing)notes.push(canCreateCenter(s)?'Saving a center preset will create this file.':`${FILE_LABEL[s.file]||'its file'} not found`);
    return `<div class="setting-row"><div><label for="f-${s.id}">${s.label}</label><p id="help-${s.id}">${s.help}</p>${lock?`<p class="lock-note">${esc(lock)}</p>`:''}${warn?`<p class="lock-note">${esc(warn)}</p>`:''}<span class="key">${esc(where)}${notes.length?` <span class="inherited">· ${esc(notes.join(' · '))}</span>`:''}</span></div>${input(s)}</div>`;
  }
  function rowsHtml(rows){
    let html='',grp=null;
    for(const s of rows){const g=query?s.category:(s.group||'');if(g!==grp){grp=g;if(g)html+=`<h3 class="setting-group">${esc(g)}</h3>`;}if(s.id==='grip_relative')html+=pimaxPanel();html+=settingRow(s);}
    return html;
  }
  function settingRows(){
    if(category===RAW)return iniEditor();
    const q=query.toLowerCase();
    const catalog=[...schema],grabZones=window.GOTVR_GRAB_ZONES;
    catalog.splice(catalog.findIndex(s=>s.category===grabZones.category),0,grabZones);
    const rows=catalog.filter(s=>s.hidden?false:q?`${s.label} ${s.key||''} ${s.help} ${s.category} ${s.group||''} ${s.keywords||''}`.toLowerCase().includes(q):s.category===category);
    const gx=iniData.game,gNote=`<p class="note">GoTVR saves VR rendering, DLSS runtime and preset, and VR ambient occlusion in gotvr.ini. Other graphics settings come from the game (${esc(gx?.path||'the registry')}). Save backs up and updates only the values you change.${inst?.gameRunning?' <b>Close the game before saving to prevent it from overwriting your changes.</b>':''}${gx&&!gx.exists?' <b>Start the game once and open its Graphics menu to load its settings.</b>':''}</p>`;
    const panel=!q&&category==='System'?headsetPanel()+runtimePanel():'';
    if(!q&&category==='Graphics')return gNote+rowsHtml(rows);
    if(!rows.length)return panel+'<p class="empty">No matching settings. Try “DLSS”, “hands”, or “runtime”.</p>';
    return rowsHtml(rows)+panel;
  }
  function settings(){
    const g=iniData.gotvr;
    const dups=Object.entries(iniData).flatMap(([f,d])=>(d?.entries||[]).filter(e=>e.count>1).map(e=>`${e.key} (${FILE_LABEL[f]||f})`));
    const dup=dups.length?`<p class="note">These are listed more than once in their file and cannot be saved here until the extra lines are removed: ${dups.slice(0,8).map(esc).join(', ')}${dups.length>8?'…':''}.</p>`:'';
    const src=g?.exists?`<p class="note">Showing your live settings from gotvr.ini, Cheeky's and OFXR's settings files. Saving changes only the values you edit; everything else in each file stays exactly as it is.</p>`:'<p class="note">No gotvr.ini was found, so these are the owner profile values. Install GoTVR to create the file.</p>';
    return header('','Settings','Search by name or INI key. Every key of every settings file is under All INI files.')+`<div class="page-body">${src}${dup}<div class="toolbar"><input class="search" id="search" aria-label="Search settings" placeholder="${category===RAW?'Search keys, values and comments…':'Search settings or INI keys…'}" value="${esc(query)}"><span class="badge">NEXT-LAUNCH SETTINGS</span></div><div class="tabs" aria-label="Setting categories">${[...window.GOTVR_CATEGORIES,RAW].map(c=>`<button data-category="${c}" aria-pressed="${c===category&&(!query||c===RAW)}">${c}</button>`).join('')}</div><div id="setting-rows">${settingRows()}</div>${category===RAW?'':savebar()}</div>`;}

  // ---------------------------------------------------------------- controls
  const DIAGRAM_JOBS={LX:'Heal · item wheel',LY:'Chain assassinate',LM:'Pause menu',RA:'Jump',RB:'Dodge',LT:'Focus · standoff',RT:'Interact · heavy attack',LG:'Grab (bow, sheath)',RG:'Grab (katana, arrows)',LS:'Move · click: sprint',RS:'Turn · click: crouch'};
  function controllerDiagram(sc){
    const L=sc.labels;
    const ctl=(x,mirror)=>`<g transform="translate(${x} 70)${mirror?' scale(-1 1) translate(-150 0)':''}"><ellipse cx="75" cy="70" rx="70" ry="74" stroke="#bcb79b" stroke-width="3" fill="none"/><path d="M33 88 Q22 66 40 51 Q70 32 108 55 Q124 74 112 99 L100 245 Q78 278 52 250Z" fill="url(#cg)" stroke="#a0ad8c" stroke-width="1.4"/><ellipse cx="68" cy="80" rx="18" ry="20" fill="#111b15" stroke="#a0ad8c"/><circle cx="96" cy="112" r="9" fill="#1b251d" stroke="#a0ad8c"/><circle cx="66" cy="126" r="9" fill="#1b251d" stroke="#a0ad8c"/><rect x="40" y="56" width="10" height="6" rx="3" fill="#1b251d" stroke="#a0ad8c"/><path d="M44 155L50 212M104 150L99 192" stroke="#c7b784" stroke-width="4"/></g>`;
    // feature points of the art (left controller at x 170; the right one mirrored at 440): [x, y, control]
    const left=[[215,129,'LM'],[238,150,'LS'],[266,182,'LY'],[236,196,'LX'],[271,241,'LG'],[217,253,'LT']];
    const right=[[522,150,'RS'],[494,182,'RB'],[524,196,'RA'],[489,241,'RG'],[543,253,'RT']];
    const call=(side)=>([x,y,k],i,arr)=>{const ty=78+i*(270/(arr.length-1||1)),tx=side?744:16,ex=side?604:156,a=side?'end':'start';
      return `<path d="M${x} ${y} L${ex} ${ty}" stroke="#c8af7a" stroke-width="1" opacity=".75"/><circle cx="${x}" cy="${y}" r="4" fill="#c8af7a"/><text x="${tx}" y="${ty-3}" text-anchor="${a}" class="d-key">${esc(L[k].replace(/ \(.*\)$/,''))}</text><text x="${tx}" y="${ty+13}" text-anchor="${a}" class="d-job">${esc(DIAGRAM_JOBS[k])}</text>`;};
    return `<svg viewBox="0 0 760 400" class="ctl-diagram" role="img" aria-label="${esc(sc.name)}: ${Object.keys(DIAGRAM_JOBS).map(k=>esc(L[k]+' '+DIAGRAM_JOBS[k])).join(', ')}"><defs><linearGradient id="cg" x2="1" y2="1"><stop stop-color="#53604b"/><stop offset="1" stop-color="#1b261e"/></linearGradient></defs>${ctl(170,false)}${ctl(440,true)}${left.map(call(false)).join('')}${right.map(call(true)).join('')}<text x="245" y="392" text-anchor="middle" class="d-hand">LEFT HAND</text><text x="515" y="392" text-anchor="middle" class="d-hand">RIGHT HAND</text></svg>`;
  }
  function fill(text,sc){return esc(text).replace(/\{([A-Z]+)\}/g,(m,k)=>sc.labels[k]?`<kbd>${esc(sc.labels[k])}</kbd>`:m);}
  function controls(){
    const h=headset(),sc=scheme(),hostOld=sc.needsNewHost&&inst?.installation&&!inst.installation.hostFrameLayout;
    const jobs=Object.entries(window.GOTVR_BUTTON_JOBS).map(([k,j])=>`<div class="control-row"><p><kbd>${esc(sc.labels[k])}</kbd></p><p>${esc(j)}</p></div>`).join('')+`<div class="control-row"><p><kbd>${esc(sc.labels.LSC)}</kbd> + <kbd>${esc(sc.labels.RSC)}</kbd></p><p>Ghost Stance (when the meter is full)</p></div>`;
    const beyond=headsetId()==='beyond2';
    const selector=beyond?field('beyondControllers','Paired SteamVR controllers',[['auto','Automatic (last Beyond session)'],['index','Valve Index controllers'],['vive','HTC Vive wands']],pref('beyondControllers','auto')):'';
    const sections=window.GOTVR_CONTROLS.map(sec=>`<details class="addons guide" ${sec.id==='basics'?'open':''}><summary>${esc(sec.title)} <small>${sec.items.length} ${sec.items.length===1?'move':'moves'}</small></summary>${sec.intro?`<p class="guide-intro">${esc(sec.intro)}</p>`:''}${sec.items.map(([t,d,key])=>{const opt=key||(/^Pause menu by button hold/.test(t)?'menu_gesture':''),o=opt&&def(opt),st=o?` <span class="badge">${(draft[opt]||'0')!=='1'||lockOf(o)?'OFF':o.fallback==='1'&&val(o.file,o.section,o.key)===undefined?'ON BY DEFAULT':'ON IN YOUR INI'}</span>`:'';return `<div class="control-row guide-row"><p><b>${esc(t)}</b>${st}</p><p>${fill(d,sc)}</p></div>`;}).join('')}</details>`).join('');
    return header('','Controls','Every control, shown with the buttons of your headset.')+`<div class="page-body"><div class="toolbar">${headsetField('')}${selector}<span class="badge">${esc(sc.name.toUpperCase())}</span>${headsetChoice()==='auto'&&det?`<span class="badge" title="${esc(det.evidence)}">DETECTED</span>`:''}</div>
      ${steamFrameWarning()}
      ${h?'':'<p class="note">No headset detected yet. Showing the Meta Touch layout; choose your headset above.</p>'}
      <p class="note">${esc(sc.note)}</p>${hostOld?'<p class="note warn">Your installed GoTVRHost predates this layout. Until the next mod build is installed, SteamVR\'s own mapping applies: the Index trackpad press does not open the menu yet, and the Steam Frame controller works through SteamVR\'s Touch emulation.</p>':''}
      ${beyond?'':`<div class="controller-layout single"><div class="controller-art"><span class="eyebrow">${esc(h?h.name.toUpperCase():'META TOUCH')}</span>${controllerDiagram(sc)}</div></div>`}
      <section class="paper-panel"><div class="eyebrow" style="color:#8b3427">EVERY BUTTON</div><h3>What each control does</h3><div class="jobs">${jobs}</div></section>
      ${sections}</div>`;
  }
  function updates(){const i=inst?.installation;const f=x=>x?.present?`modified ${esc(x.modified)} · ${kb(x.size)}${x.sha256?' · sha256 '+esc(x.sha256.slice(0,12)):''}`:'not found';return header('','Updates','New releases, the optional add-ons (OFXR, CheekyDLSS), your installed files and uninstall.')+`<div class="page-body"><div class="updates-grid"><div class="companion-stack">${selfCard()}${companionCard('ofxr')}${companionCard('cheeky')}</div><aside class="support-grid"><section><h3>Your installation</h3><dl class="facts"><dt>Game folder</dt><dd>${esc(i?.dir||'not found')}</dd><dt>Mod (xinput1_4.dll)</dt><dd>${f(i?.dll)}</dd><dt>VR host</dt><dd>${f(i?.host)}</dd></dl><button data-action="details">Installation details</button> <button data-action="open-mod" ${installed()?'':'disabled'}>Open GoTVR folder</button></section>${uninstallCard()}<section><h3>A way back</h3><p>Every file the launcher replaces is kept in GoTVR\\backups, and every saved INI keeps a .bak beside it. Companions have <b>Restore previous files</b> on their cards.</p><button data-action="open-mod" ${installed()?'':'disabled'}>Open GoTVR folder</button></section></aside></div></div>`;}
  function uninstallCard(){return `<section><h3>Uninstall GoTVR</h3><p>Remove the mod and this launcher. Keep your game, saves and other mods.</p><button data-action="uninstall" ${inst?.gameRunning?'disabled':''}>Uninstall mod &amp; launcher</button></section>`;}
  async function reviewUninstall(){
    try{
      const plan=await withBusy('Preparing uninstall…',()=>N.call('previewUninstall'));
      modal('Uninstall GoTVR and its launcher?',`<p>GoTVR will be removed from your game folder and this launcher will close and remove itself.</p><p>Your game, saves, other mods, VR runtimes and WebView2 stay installed. Your GoTVR settings, captures, logs and backups will be preserved here:</p><p class="note">${esc(plan.backupDir)}</p><details><summary>Files and folders to remove</summary><ul>${plan.paths.map(p=>`<li>${esc(p)}</li>`).join('')}</ul></details>`,'Uninstall GoTVR',async()=>{
        try{await withBusy('Closing and uninstalling…',()=>N.call('uninstall',{revision:plan.revision}));}
        catch(e){notify(e.message,true);}
      });
    }catch(e){notify(e.message,true);}
  }
  function loading(){return header('','Starting…','Looking for Ghost of Tsushima and GoTVR on this PC.')+'<div class="page-body"><p class="busy-line">Checking your Steam libraries…</p></div>';}
  function detailsModal(){
    const i=inst?.installation;
    if(!i){modal('Installation details','<p>No Ghost of Tsushima folder has been found or chosen yet.</p>','Choose game folder',()=>{location.hash='setup';});return;}
    const f=x=>x?.present?`${esc(x.modified)} · ${kb(x.size)}${x.sha256?`<br>sha256 ${esc(x.sha256)}`:''}`:'<span class="bad-text">not found</span>';
    modal('Installation details',`<dl class="facts"><dt>Game folder</dt><dd>${esc(i.dir)}</dd><dt>Found by</dt><dd>${esc(i.source)}</dd><dt>xinput1_4.dll</dt><dd>${f(i.dll)}</dd><dt>GoTVRHost.exe</dt><dd>${f(i.host)}${i.host?.present?`<br>${i.hostFrameLayout?'has':'predates'} the Steam Frame / Index menu controller layout`:''}</dd><dt>openxr_loader.dll</dt><dd>${f(i.loader)}</dd><dt>gotvr.ini</dt><dd>${i.ini?.present?esc(i.ini.modified)+(iniData.gotvr?.exists?` · ${iniData.gotvr.entries.length} settings`:''):'<span class="bad-text">not found</span>'}</dd><dt>Game running</dt><dd>${inst.gameRunning?'yes':'no'}</dd></dl><dl class="facts"><dt>VR runtime</dt><dd>${esc(runtimeLabel())}</dd><dt>Headset</dt><dd>${esc(headsetLabel())}</dd><dt>OFXR</dt><dd>${esc(companionState('ofxr').toLowerCase())}</dd><dt>Cheeky</dt><dd>${esc(companionState('cheeky').toLowerCase())}</dd></dl>`,'Change game folder',()=>{location.hash='setup';});
  }

  // ---------------------------------------------------------------- routing / rendering
  function render(){
    const samePage=renderedPage===page,openD=samePage?$$('details').map(d=>d.open):null,focusKey=samePage&&document.activeElement?.dataset?.key,focusAction=samePage&&document.activeElement?.dataset?.action;
    const renderers={play,settings,controls,updates,setup,crash:window.renderCrashReport};
    $('#content').innerHTML=booting?loading():notices()+renderers[page]();renderedPage=page;
    if(!samePage)window.scrollTo(0,0);   // a different page starts at its top
    if(openD)$$('details').forEach((d,i)=>{if(i<openD.length)d.open=openD[i];});
    if(focusKey)$(`[data-key="${focusKey}"]`)?.focus({preventScroll:true});else if(focusAction)$(`[data-action="${focusAction}"]`)?.focus({preventScroll:true});
    $('#breadcrumb').textContent=page.toUpperCase();
    $$('nav a').forEach(a=>{if(a.dataset.page===page||(page==='setup'&&a.dataset.page==='play'))a.setAttribute('aria-current','page');else a.removeAttribute('aria-current');});
    $$('[data-key]').forEach(el=>{if($('#help-'+el.dataset.key))el.setAttribute('aria-describedby','help-'+el.dataset.key);});
  }
  function go(){
    const [next,addon]=location.hash.slice(1).split('/');
    page=['play','settings','controls','updates','crash','setup'].includes(next)?next:'play';
    if(!booting&&!installed()&&['play','settings','updates'].includes(page))page='setup';
    clearTimeout(toastTimer);$('#toast').classList.remove('visible');render();
    if(page==='updates' && Object.hasOwn(COMP,addon)){
      const id=addon;
      requestAnimationFrame(()=>{
        const card=document.getElementById('companion-'+id);
        if(card){card.focus({preventScroll:true});card.scrollIntoView({block:'start'});}
      });
      if(!rel[id] && !relBusy[id])compCheck(id);
    }
    if(page==='crash')loadReport();   // fresh every time the page is opened: the logs change with every session
    syncSettings();
  }
  // ---------------------------------------------------------------- the Report page (crash-report.js draws it; report.h does the work)
  const R=window.GOTVR_REPORT;
  async function loadReport(){
    if(!N.available||R.loading)return;
    R.loading=true;R.error='';if(page==='crash')render();
    try{R.session=await N.call('reportSession');}catch(err){R.session=null;R.error=err.message;}
    R.loading=false;if(page==='crash')render();
  }
  async function createReport(){
    if(R.busy)return;
    R.busy=true;R.result=null;render();
    try{R.result=await N.call('createReport',{description:R.description,includeSettings:!!R.includeSettings});notify('Report saved.');}
    catch(err){if(err.code!=='cancelled')failModal('Report not saved',err);}
    R.busy=false;if(page==='crash')render();
  }
  document.addEventListener('change',e=>{if(e.target.id==='report-settings'){R.includeSettings=e.target.checked;if(page==='crash')render();}});
  // GoTVRHost saw the game end badly and started the launcher again: an open launcher is told so and turns to the Report page
  window.addEventListener('gotvr-crash',()=>{R.result=null;if(location.hash==='#crash'){go();}else location.hash='crash';});
  window.addEventListener('hashchange',go);
  function applyChange(key,value){
    if(HAND_KEYS.includes(key)){editHand(key,value);render();return;}
    if(key==='beyondControllers'){setPref(key,value);syncHandSet();render();return;}
    if(key==='headset'){setPref('headset',value);const how=syncHandSet();
      const basis=headset()?.lens||headset()?.panel;
      if(stepBasis()&&basis)draft.render_step_aspect=basis.join('x');
      render();const hn=(headset()||HS.quest3).name;
      const hand=how==='saved'?` Hand placement: your saved values for ${hn} are loaded.`:how==='start'?` Hand placement: starting values for ${hn} are set (from the Quest 3 calibration${(HAND_DELTA[(headset()||HS.quest3).scheme]||[]).some(x=>x)?', adjusted for these controllers':''}); adjust them in the headset with F1–F3 / F4–F6 and they are kept for this headset.`:'';
      if(value!=='auto'||hand)notify(`${hn}: controls and resolution steps follow it.${hand}${hand?' Saved when you press Play or Save.':''}`);return;}
    let message='';
    if(key==='play_mode'&&!UPSCALING_KEYS.some(k=>!same(saved[k],draft[k]))){
      // A Flat launch uses the game's current choice. Restore the saved headset
      // preset on the way back, without treating a view change as an edit.
      const projected=buildSaved(value);
      for(const k of UPSCALING_KEYS)saved[k]=draft[k]=projected[k];
    }
    if(key==='quick_dlss'){const [up,q]=value.split(':');draft.vr_aa=up==='fsr'?'FSR':up==='dlss'?'DLSS':'TAA';if(up==='dlss')draft.dlss_quality=q;if(up==='fsr')draft.fsr_quality=q;}else draft[key]=value;
    if((key==='mode'&&value!=='native')||(key==='play_mode'&&value==='flat')){if(draft.vr_frame_generation!=='0'){message='Frame generation turned off for this mode.';draft.vr_frame_generation='0';}}
    if(leavesDlss(key,value))draft.foveated_dlss='0';
    render();if(message)notify(message);
    if(key==='mode'&&value==='afw')sswWarning();
  }
  const leavesDlss=(key,value)=>(key==='quick_dlss'&&!value.startsWith('dlss:'))||(key==='vr_aa'&&value!=='DLSS');   // Cheeky's foveated DLSS needs DLSS
  const EVEN_PACING_BODY=`<p><b>Use this if frames feel uneven.</b></p><p>With it on, the game runs at your headset's refresh rate while it can keep up, and at exactly half that rate while it cannot, instead of an uneven rate in between.</p>
    <p><b>Turn on your headset's motion smoothing with it</b> (SteamVR Motion Smoothing, Pimax Smart Smoothing, Virtual Desktop SSW, Meta ASW), so the half-rate moments are filled in.</p>
    <p>Off by default. Not used with frame generation. Nothing is written until you save; it applies at the next launch.</p>`;
  // Custom resolution per eye (owner, 29 Nov: "have it be a drop down in resolution per eye, and then when the user selects that, a pop-up opens to
  // input width and height"). Nothing is written until Save.
  function customSizeBox(note='',w0,h0){
    const basis=stepBasis(),side=Math.min(4096,Math.max(512,+draft.render_size||2304)),r16=x=>Math.round(x/16)*16;
    const w=w0??(customSizeOk(draft.render_width)?+draft.render_width:basis?r16(side*basis[0]/Math.max(...basis)):side);
    const h=h0??(customSizeOk(draft.render_height)?+draft.render_height:basis?r16(side*basis[1]/Math.max(...basis)):side);
    modal('Custom resolution per eye',`<p>The width and height of each eye's image, in pixels. Each from 512 to 8192.</p>${note?`<p class="lock-note">${esc(note)}</p>`:''}
      <p style="display:flex;gap:12px;align-items:center;flex-wrap:wrap"><label>Width <span class="num"><input type="number" id="cs-w" min="512" max="8192" step="16" value="${esc(String(w))}" style="width:7em"></span></label><span aria-hidden="true">×</span><label>Height <span class="num"><input type="number" id="cs-h" min="512" max="8192" step="16" value="${esc(String(h))}" style="width:7em"></span></label></p>
      <p class="note">Higher is sharper and costs more GPU time. Sizes above 4096 are untested. Adaptive resolution is not used with a custom size. To go back, choose any listed size. Nothing is written until you save; it applies at the next launch.</p>`,
      'Use this size',()=>{
        const nw=Math.round(+$('#cs-w').value),nh=Math.round(+$('#cs-h').value);
        if(!customSizeOk(nw)||!customSizeOk(nh)){customSizeBox('Both must be numbers from 512 to 8192.',$('#cs-w').value,$('#cs-h').value);return;}
        draft.render_width=String(nw);draft.render_height=String(nh);
        if(!(+draft.render_size>=512&&+draft.render_size<=4096))draft.render_size=String(Math.min(4096,Math.max(512,Math.round(Math.max(nw,nh)/32)*32)));   // the mod uses a custom size only with a headset size chosen
        render();notify(`Custom resolution ${nw} × ${nh} per eye. Saved when you press Play or Save.`);
      });
  }
  function change(key,value){
    if(key==='render_step_aspect'){
      const basis=headset()?.lens||headset()?.panel;
      if(value==='1'||basis)draft.render_step_aspect=value==='1'?'square':basis.join('x');
      render();
      return;
    }
    const disablesFG=((key==='mode'&&value!=='native')||(key==='play_mode'&&value==='flat'))&&draft.vr_frame_generation!=='0'&&ofxrOn();
    const disablesCheeky=leavesDlss(key,value)&&draft.foveated_dlss!=='0'&&cheekyOn();
    if(key==='render_size'&&(value==='custom'||value==='custom-edit')){render();customSizeBox();return;}   // the list goes back to what is set; the box decides
    if(key==='render_size'&&(+draft.render_width||+draft.render_height)){draft.render_width='0';draft.render_height='0';}   // a listed size: the custom one is off
    if(key==='xr_even_pacing'&&value==='1'&&draft.xr_even_pacing!=='1'){applyChange(key,value);modal('Even pacing',EVEN_PACING_BODY);return;}
    if(disablesFG||disablesCheeky){render();modal('Review related setting change','<p>This selection also turns off '+(disablesFG?'OFXR frame generation (vr_frame_generation=0)':'Cheeky foveated DLSS (foveated_dlss=0)')+'. Nothing is written until you save. Apply both changes?</p>','Apply both changes',()=>applyChange(key,value));return;}
    applyChange(key,value);
  }
  document.addEventListener('change',e=>{
    const el=e.target;
    if(!el.dataset.key)return;
    const keepFocus=el.type==='range'&&document.activeElement===el;
    change(el.dataset.key,el.type==='checkbox'?(el.checked?'1':'0'):el.value.trim());
    if(keepFocus)document.getElementById(el.id)?.focus({preventScroll:true});
  });
  document.addEventListener('input',e=>{
    if(e.target.type==='range'&&e.target.dataset.key){
      const setting=def(e.target.dataset.key);
      const caption=String(Number((+e.target.value/(setting.displayDivisor||1)).toFixed(3)))+(setting.unit||'');
      e.target.nextElementSibling.value=caption;
      e.target.setAttribute('aria-valuetext',caption);
    }
    const k=e.target.dataset?.iniKey;
    if(k!==undefined){(rawDraft[iniId]??={})[k]=e.target.value;const orig=iniData[iniId]?.entries.find(x=>rawKey(x)===k)?.value;e.target.closest('.ini-row')?.classList.toggle('changed',e.target.value!==orig);const sb=$('#ini-savebar');if(sb)sb.outerHTML=iniSavebar();return;}
    if(e.target.id==='search'){query=e.target.value;$('#setting-rows').innerHTML=settingRows();$$('[data-category]').forEach(b=>b.setAttribute('aria-pressed',String(b.dataset.category===category&&(!query||category===RAW))));}});
  document.addEventListener('click',e=>{const el=e.target.closest('button,a');if(!el)return;
    if(el.dataset.experience){change('play_mode',el.dataset.experience);return;}
    if(el.dataset.afwPreset){
      const preset=el.dataset.afwPreset, setting=def('afw_preset');
      if(busy || !fileOk('gotvr') || lockOf(setting) || !setting.options.some(([key])=>key===preset))return;
      change('afw_preset',preset);
      document.querySelector(`[data-afw-preset="${preset}"]`)?.focus({preventScroll:true});
      return;
    }
    if(el.dataset.category){category=el.dataset.category;query='';render();window.scrollTo(0,0);if(category===RAW)openRaw();return;}
    if(el.dataset.ini){iniId=el.dataset.ini;if(!iniData[iniId]?.entries)openRaw(iniId);else render();return;}
    if(el.hasAttribute('data-system')){category='System';query='';}
    const action=el.dataset.action;if(!action)return;
    if(action==='pimax-pitch'){
      if(HS[activeHandBank(draft.fp_hand_headset)]?.scheme!=='pimax'||!fileOk('gotvr')||busy)return;
      applyChange('fp_hand_pitch_deg',pimaxPitch(el.dataset.preset==='index'));
      notify('Pitch adjusted. Press Save or Play to keep it.');return;
    }
    if(action==='settings-reload'){modal('Reload saved settings?','<p>This discards your unsaved edits and reads the current game and mod settings.</p>','Reload',async()=>{try{await loadSettingsFiles(false);render();syncSettings();}catch(err){failModal('Could not reload',err);}});return;}
    if(action==='pick'){pick();return;}
    if(action==='upd-check'){checkUpdate(true);return;}
    if(action==='upd-apply'){applyUpdate();return;}
    if(action==='upd-later'){updLater=true;render();return;}
    if(action==='mod-later'){modLater=true;render();return;}
    if(action==='build-later'){buildLater=true;render();return;}
    if(action==='gpu-later'){gpuLater=true;render();return;}
    if(action==='gpu-taa'||action==='gpu-fsr'){const fg=draft.vr_frame_generation==='2',to=action==='gpu-fsr'?'FSR':'TAA';applyChange('vr_aa',to);if(fg)draft.vr_frame_generation='0';render();notify('Anti-aliasing set to '+(to==='FSR'?'AMD FSR 3 ('+(draft.fsr_quality||'quality')+')':'TAA')+(fg?', DLSS frame generation off':'')+'. Saved when you press Play or Save.');return;}
    if(action==='rescan'){rescan();return;}
    if(action==='probe'){probeHeadset();return;}
    if(action==='uninstall'){reviewUninstall();return;}
    if(action==='companions'){location.hash=Object.hasOwn(COMP,el.dataset.id)?'updates/'+el.dataset.id:'updates';return;}
    if(action==='settings-picture'){category='Picture';query='';location.hash='settings';return;}
    if(action==='comp-check'){compCheck(el.dataset.id);return;}
    if(action==='ofxr-manual'){
      modal('Use your OFXR installation?', '<p>Prepare the detected 64-bit runtime in the game folder. You can then choose a frame-generation mode.</p>', 'Prepare for GoTVR',async()=>{
        try{await N.call('useManualOfxr');await refreshCompanionSettings();render();notify('OFXR is ready. Choose a frame-generation mode in Picture.');}
        catch(e){failModal('OFXR setup failed',e);}
      });return;
    }
    if(action==='comp-install'){compInstall(el.dataset.id,el.dataset.tag,false);return;}
    if(action==='comp-restore'){compRestore(el.dataset.id);return;}
    if(action==='cheeky-setup'){cheekySetup();return;}
    if(action==='cheeky-patch'){cheekyPatch();return;}
    if(action==='ini-open'){category=RAW;query='';location.hash='settings';openRaw(el.dataset.file);return;}
    if(action==='ini-save'){iniSave();return;}
    if(action==='ini-discard'){modal('Discard changes?','<p>Return to the values in the file. The file is unchanged.</p>','Discard changes',()=>{rawDraft[iniId]={};render();});return;}
    if(action==='ini-review'){const lines=rawChanges(iniId).map(c=>`[${c.section}] ${c.key}=${c.value}`).join('\n');modal('Review changes',`<p>Saving changes only these values. Every other line stays exactly as it is.</p><pre>${esc(lines)}</pre>`);return;}
    if(action==='use'){useFolder(el.dataset.dir);return;}
    if(action==='install'){install();return;}
    if(action==='continue'){location.hash='play';go();return;}
    if(action==='details'){detailsModal();return;}
    if(action==='open-mod'){N.call('openFolder',{which:'mod'}).catch(err=>failModal('Folder not opened',err));return;}
    if(action==='create-report'){createReport();return;}
    if(action==='report-reveal'){N.call('revealReport').catch(err=>failModal('File not shown',err));return;}
    if(action==='report-issues'){N.call('openIssues').catch(err=>failModal('GitHub not opened',err));return;}
    if(action==='settings'){location.hash='settings';return;}
    if(action==='grab-zones'){
      window.GoTVRGrabEditor.open(draft,saved,(key,section='controls')=>val('gotvr',section,key),changes=>{
        Object.assign(draft,changes);
        render();
        $('#f-grab-zones')?.focus({preventScroll:true});
        notify(dirty()?'Grab zones updated. Choose Save settings to keep your changes.':'Grab zones match your saved settings.');
      });
      return;
    }
    if(action==='save'){save();return;}
    if(action==='discard'){modal('Discard changes?','<p>Return to the values in your settings files. Nothing is changed.</p>','Discard changes',()=>{saved=buildSaved();draft={...saved};render();});return;}
    if(action==='review'){const p=patchList(),byFile={};for(const x of p)(byFile[x.file]??=[]).push(`[${x.section}] ${x.key}=${x.value}`);modal('Review changes',p.length?`<p>Saving changes only these lines. Every other line, comment and calibration stays exactly as it is, and each previous file is kept as a backup.</p>${Object.entries(byFile).map(([f,l])=>`<h3>${esc(FILE_LABEL[f])}</h3><pre>${esc(l.join('\n'))}</pre>`).join('')}`:'<p>No changes. Your settings files match what is shown.</p>');return;}
    if(action==='launch'){launch();return;}
  });
  window.addEventListener('beforeunload',e=>{if(dirty()||Object.keys(iniData).some(id=>rawChanges(id).length)){e.preventDefault();e.returnValue='';}});
  window.addEventListener('focus',syncSettings);
  document.addEventListener('visibilitychange',()=>{if(!document.hidden)syncSettings();});

  // ---------------------------------------------------------------- start: read-only inspection, zero writes
  applyConfig();
  go();
  (async()=>{
    try{await refresh();}catch(e){bootError=e.message;}
    booting=false;go();
    firstSteps();
    checkUpdate(false);   // one request to GitHub for the newest release's description; nothing is downloaded until you ask
    await loadDetections();
    // The settings snapshot also reports game/host exit. Leave automatic
    // device and process enumeration idle during play. Manual rescan and
    // pre-launch discovery are independent of this timer.
    setInterval(async()=>{
      const current=await syncSettings();
      if(inst?.installation?.dir && !document.hidden && !probing && !preparingLaunch &&
         !settingsReading && (!installed() || (current && !inst.gameRunning)))await detectNow(true);
    },5000);
  })();
})();
