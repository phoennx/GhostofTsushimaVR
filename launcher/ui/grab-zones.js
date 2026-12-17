// Settings > Combat. The dialog owns a temporary copy. Only Apply updates
// app.js's draft, which still goes through Review, Save and the INI revision check.
(() => {
  'use strict';
  const {targets,axes,key} = window.GOTVR_GRAB_ZONES;
  const clamp = (value,lo,hi) => Math.min(Math.max(value,lo),hi);
  const round = n => Math.round(n*1000)/1000;
  const half = n => Math.round(n*2)/2;
  const number = text => /^[-+]?(?:\d+\.?\d*|\.\d+)(?:e[-+]?\d+)?$/i.test(String(text??'').trim()) ? Number(text) : NaN;
  const equal = (a,b) => a.custom===b.custom && axes.every(axis=>a[axis.id]===b[axis.id]);
  const zoneKeys = new Set(targets.flatMap(t=>axes.map(axis=>key(t.id,axis.id))));
  const fieldNumber = text => String(text).length<63 ? number(text) : NaN;
  // A tiny correction can make an invalid sphere usable. Compare exact numbers
  // for these fields only, leaving the launcher's other comparisons unchanged.
  function sameField(id,a,b) {
    if (zoneKeys.has(id)) return fieldNumber(a)===fieldNumber(b);
  }
  function custom(values,id) {
    return axes.every(axis=>{
      const v=fieldNumber(values[key(id,axis.id)]);
      return v>=axis.min && v<=axis.max;
    });
  }
  function readZone(data,id,original) {
    if (!custom(data,id)) return original;
    const zone = {custom:true};
    for (const axis of axes) zone[axis.id]=number(data[key(id,axis.id)]);
    return zone;
  }
  // The unedited hilt follows the character. The hip and pouch can be a
  // capsule and a box. Their circles are only starting points for fitting.
  function originals(read) {
    const cm = (name,fallback,min,max) => {
      const n=number(read(name));
      return Number.isFinite(n) ? round(clamp(n*100,min,max)) : fallback;
    };
    const box = !(number(read('throw_pouch_box'))<=.5);
    const hilt=number(read('sword_hilt_grab_cm','gotvr'));
    const sphere=(x,y,z,radius)=>({x,y,z,radius,custom:false});
    return {
      katana:sphere(-20,-65,15,Number.isFinite(hilt)?clamp(hilt,2,60):10),
      bow:sphere(-17,-8,-10,cm('bow_grab_m',32,8,60)),
      arrow:sphere(17,-8,-10,cm('bow_arrow_grab_m',32,8,60)),
      hip:sphere(cm('throw_hip_side_m',24,0,50),-cm('throw_hip_down_m',65,10,120),
        -cm('throw_hip_back_m',8,-30,40),cm('throw_grab_m',22,4,60)),
      pouch:sphere(0,-cm('throw_pouch_down_m',55,10,120),
        box?-(cm('throw_pouch_back_min_m',15,-20,40)+60)/2:-cm('throw_pouch_back_m',20,0,60),
        box?cm('throw_pouch_half_w_m',25,5,60):cm('throw_pouch_grab_m',15,4,50)),
    };
  }
  function edits(initial,zones,saved) {
    const changed={};
    for (const {id} of targets) {
      const zone=zones[id];
      if (equal(zone,initial[id])) continue;
      // Clearing an override only disables its radius. Discard any staged
      // coordinates for that item, keeping the file's own values untouched.
      for (const axis of axes) {
        const k=key(id,axis.id);
        changed[k]=zone.custom ? String(zone[axis.id])
          : axis.id==='radius' && custom(saved,id) ? '0' : saved[k];
      }
    }
    return changed;
  }

  const paths = {
    katana:'M7 16 Q17 11 21 3 Q14 10 5 14 M4 12 L10 18 M7 15 L2 20 M3 21 L8 16',
    bow:'M4 4 Q8 5 11 4 Q20 4 20 13 Q19 16 20 20 L4 4 M5 19 L18 6 M4 16 L8 20',
    arrow:'M4 20 L20 4 M14 5 L21 3 L19 10 M4 14 L9 15 L10 20 M3 17 L6 18 L7 21',
    hip:'M12 2 L16 7 L22 6 L19 12 L22 18 L16 17 L12 22 L8 17 L2 18 L5 12 L2 6 L8 7 Z M12 9 L15 12 L12 15 L9 12 Z',
    pouch:'M9 8 L6 3 L11 4 L13 2 L18 3 L15 8 M8 8 H16 M9 9 C2 13 2 21 10 21 H14 C22 21 22 13 15 9 M15 8 L21 10 M12 12 V17 M10 15 H14',
    undo:'M8 4 L3 9 L8 14 M3 9 H15 A5.5 5.5 0 0 1 15 20 H10',
    redo:'M16 4 L21 9 L16 14 M21 9 H9 A5.5 5.5 0 0 0 9 20 H14',
    reset:'M4 10 A8 8 0 1 1 6 18 M4 4 V10 H10',
    orbit:'M6 8 C-2 10 0 16 12 16 C24 16 26 10 18 8 M8 12 L12 16 L8 20 M16 9 A4 4 0 1 1 8 9 A4 4 0 1 1 16 9',
  };
  const icon=id=>`<svg viewBox="0 0 24 24" width="20" height="20" fill="none" stroke="currentColor" stroke-width="1.55" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="${paths[id]}"/></svg>`;
  const views = [
    ['3D',-22,7], ['Front',0,0], ['Right',90,0], ['Back',180,0], ['Left',-90,0]
  ];
  const markup=()=>`
    <div class="gz-header">
      <h2 id="gz-title">Grab zones</h2>
      <p class="gz-note">Original circles are approximate. Editing one replaces that zone with a sphere.</p>
      <div class="gz-history">
        <button data-gz="undo" aria-keyshortcuts="Control+Z" title="Undo (Ctrl+Z)">${icon('undo')}Undo</button>
        <button data-gz="redo" aria-keyshortcuts="Control+Y" title="Redo (Ctrl+Y)">${icon('redo')}Redo</button>
      </div>
    </div>
    <div class="gz-main">
      <section class="gz-view" aria-label="Body diagram">
        <div class="gz-views" role="group" aria-label="View angle">
          ${views.map(([name])=>`<button data-view="${name}" aria-pressed="false">${name}</button>`).join('')}
        </div>
        <div class="gz-stage" tabindex="0" role="group" aria-label="3D grab zones" aria-describedby="gz-instructions gz-keys">
          <svg class="gz-ground" aria-hidden="true"></svg>
          <canvas class="gz-body" aria-hidden="true"></canvas>
          <svg class="gz-overlay" aria-hidden="true"></svg>
        </div>
        <p id="gz-instructions">${icon('orbit')}<span>Drag a circle to move it or its diamond to resize. Drag empty space to rotate. Use a side view to adjust depth.</span></p>
        <p id="gz-keys">Arrows to move · Page Up / Down for depth · + / − for radius · Shift for larger steps</p>
      </section>
      <section class="gz-panel" aria-label="Zone settings">
        <div class="gz-zones" role="group" aria-label="Choose a zone">
          ${targets.map(({id,label})=>`<button data-zone="${id}" aria-pressed="false">${icon(id)}<span>${label}</span><small></small></button>`).join('')}
        </div>
        <p class="gz-hint" aria-live="polite"></p>
        <div class="gz-heading"><span class="eyebrow">FROM YOUR HEADSET</span><span class="gz-mode"></span></div>
        <div class="gz-fields">
          ${axes.map(({id,start,end,min,max})=>`<div class="gz-axis">
            <div class="gz-track">
              <label for="gz-${id}"><span>${end?'− ':''}${start}</span>${end?`<span>+ ${end}</span>`:''}</label>
              <input type="range" min="${min}" max="${max}" step=".5" data-axis="${id}" aria-label="${start}${end?' to '+end:''} slider">
            </div>
            <div class="gz-number">
              <input type="number" id="gz-${id}" aria-label="${start}${end?' to '+end:''} in centimetres" step="any" min="${min}" max="${max}" data-axis="${id}" required><span>cm</span>
            </div>
          </div>`).join('')}
        </div>
        <p class="gz-error" role="alert" hidden></p>
        <button data-gz="reset">${icon('reset')}Reset this zone</button>
      </section>
    </div>
    <div class="dialog-actions">
      <p>Choose <b>Save settings</b> after applying. Changes take effect next launch.</p>
      <button data-gz="cancel">Cancel</button>
      <button data-gz="apply" class="primary">Apply changes</button>
    </div>`;

  // A level body frame with positive X on the wearer's right. The face-on
  // view therefore puts positive X on the left of the screen. The first two
  // rows of this rotation also unproject a drag at constant camera depth.
  function camera(yaw,pitch) {
    const a=yaw*Math.PI/180, b=pitch*Math.PI/180;
    const c=Math.cos(a), s=Math.sin(a), t=Math.cos(b), u=Math.sin(b);
    return {
      project(x,y,z) {
        const d=x*s+z*c;
        return {x:-x*c+z*s,y:-y*t+d*u,depth:d*t+y*u};
      },
      move(dx,dy) { return {x:-dx*c+dy*s*u,y:-dy*t,z:dx*s+dy*c*u}; },
    };
  }

  // Fit all five spheres, including extreme but valid custom profiles. Freeze
  // the scale during a gesture so the point under the cursor never drifts.
  function fit(width,height,cam,zones) {
    let extent=55, top=Infinity, bottom=-Infinity;
    function include(point,r) {
      extent=Math.max(extent,Math.abs(point.x)+r);
      top=Math.min(top,point.y-r);
      bottom=Math.max(bottom,point.y+r);
    }
    for (const {x,y,z,radius} of Object.values(zones)) include(cam.project(x,y,z),radius);
    for (const x of [-20,20]) for (const z of [-10,10]) {
      include(cam.project(x,-163,z),4);
      include(cam.project(x,11,z),3);
    }
    const scale=Math.max(.1,Math.min((width-(width>485?184:50))/(extent*2),(height-42)/(bottom-top)));
    const tx=width/2, ty=height/2-(top+bottom)/2*scale;
    return {scale,tx,ty};
  }
  function layout(width,height,cam,frame,zones,selected) {
    const {scale,tx,ty}=frame;
    const project=(x,y,z)=>{
      const p=cam.project(x,y,z);
      return {x:tx+p.x*scale,y:ty+p.y*scale,depth:p.depth};
    };
    const items=targets.map(({id,label})=>{
      const zone=zones[id], {x,y,depth}=project(zone.x,zone.y,zone.z);
      const side=x<width/2?-1:1;
      const r=zone.radius*scale;
      return {id,label,x,y,r,depth,side,active:selected===id};
    });
    // Keep leaders legible when the player stacks targets in a side view.
    const compact=width<325;
    for (const side of [-1,1]) {
      const column=items.filter(i=>i.side===side).sort((a,b)=>a.y-b.y);
      let row=16;
      for (const item of column) {
        item.row=Math.max(row,item.y);
        row=item.row+34;
      }
      row=height-47;
      for (const item of column.reverse()) {
        item.row=Math.min(item.row,row);
        item.end=side<0?16:width-16;
        row=item.row-34;
      }
    }
    const ordered=items.sort((a,b)=>+a.active-+b.active || a.depth-b.depth);
    const current=items.find(i=>i.active);
    const distance=Math.max(26,current.r), dir=current.side;
    // A diagonal drag handle stays clear of the centre and horizontal leader.
    const vertical=current.y<height/2?1:-1;
    const handle={x:current.x+dir*distance*.7071,y:current.y+vertical*distance*.7071};
    return {project,ordered,handle,current,compact};
  }

  function diagram({ordered,current,compact,handle}) {
    const spheres=ordered.map(i=>`
      <g data-move="${i.id}" class="gz-sphere ${i.active?'is-active':''}">
        <circle cx="${i.x}" cy="${i.y}" r="${i.r}"/>
        ${i.active?`<ellipse cx="${i.x}" cy="${i.y}" rx="${i.r}" ry="${i.r*.31}" transform="rotate(-22 ${i.x} ${i.y})"/>`:''}
      </g>`).join('');
    const labels=ordered.map(i=>{
      const label=compact?({hip:'Ghost',pouch:'Pouch'}[i.id]||i.label):i.label;
      const align=i.side<0?'start':'end', elbow=i.end-i.side*(Math.max(45,label.length*7+5));
      return `<g data-move="${i.id}" class="gz-label ${i.active?'is-active':''}">
        <path d="M${i.x} ${i.y} L${elbow} ${i.row+9} H${i.end}"/>
        <text x="${i.end}" y="${i.row+2}" text-anchor="${align}">${label}</text>
      </g>`;
    }).join('');
    const pins=ordered.map(i=>{
      const size=Math.min(i.active?10:8,Math.max(1.7,i.r*.56));
      return `<g data-move="${i.id}" class="gz-pin ${i.active?'is-active':''}" transform="translate(${i.x} ${i.y})">
        <circle r="13" class="gz-hit"/><circle r="${size}"/>
        ${size<5?'':i.active?`<path d="M${-size/2} 0 h${size} M0 ${-size/2} v${size}"/>`:'<circle r="2.8"/>'}
      </g>`;
    }).join('');
    const {x,y}=handle;
    return spheres+labels+pins+`
      <g class="gz-resize" data-resize="${current.id}">
        <path d="M${current.x} ${current.y} L${x} ${y}"/>
        <circle cx="${x}" cy="${y}" r="13" class="gz-hit"/>
        <path transform="translate(${x} ${y})" d="M0 -8 L8 0 L0 8 L-8 0 Z"/>
      </g>`;
  }

  function ground(width,height,project,scale) {
    const foot=project(0,-161,0);
    const axis=project(25,0,0).x-project(0,0,0).x;
    const direction=Math.abs(axis)>.7*25*scale?(axis>0?['LEFT','RIGHT']:['RIGHT','LEFT'])
      :project(0,0,1).x>width/2?['BACK','FRONT']:['FRONT','BACK'];
    const cm=scale<1.6?40:20, bar=cm*scale, y=height-24;
    return `<g class="gz-ground-lines">
      <path d="M${width/2} 8 V${foot.y}"/>
      <ellipse cx="${foot.x}" cy="${foot.y}" rx="${44*scale}" ry="${6*scale}"/>
      <ellipse cx="${foot.x}" cy="${foot.y}" rx="${38*scale}" ry="${5*scale}"/>
      </g>
      <text x="16" y="${y}">YOUR ${direction[0]}</text><text text-anchor="end" x="${width-16}" y="${y}">YOUR ${direction[1]}</text>
      <path class="gz-scale" d="M16 ${y+7} v5 h${bar} v-5"/>
      <text x="${24+bar}" y="${y+15}">${cm} cm</text>`;
  }

  function open(draft,saved,read,apply) {
    const dialog=document.getElementById('grab-zones');
    if (dialog.open) return;
    dialog.innerHTML=markup();
    const get=selector=>dialog.querySelector(selector);
    const stage=get('.gz-stage'), overlay=get('.gz-overlay'), body=get('.gz-body');
    const panel=get('.gz-panel'), buttons=[...dialog.querySelectorAll('[data-zone]')];
    const fields=[...panel.querySelectorAll('input')];
    const source=originals(read);
    const hints=Object.fromEntries(targets.map(t=>[t.id,t.hint]));
    // Match the mod's optional legacy item grouping and feature switches.
    const disabled=key=>Number.parseInt(read(key),10)===0;
    if (disabled('throw_quick_at_hip')) {
      hints.hip='Either grip for kunai.';
      hints.pouch='Either grip for your other ghost weapons and throwables.';
    }
    if (disabled('throw_gadgets')) {
      hints.hip='Either grip for kunai.';
      hints.pouch='The pouch is off in your control settings.';
    }
    if (disabled('throw')) hints.hip=hints.pouch='Throwing is off in your control settings.';
    if (disabled('bow')) hints.bow=hints.arrow='Archery is off in your control settings.';
    const initial=Object.fromEntries(targets.map(({id})=>[id,readZone(draft,id,source[id])]));
    let zones={...initial}, selected='katana';
    let yaw=views[0][1],pitch=views[0][2],frame,scene,gesture,bodyView='';
    const history=[],future=[];
    const snapshot=()=>({zones,selected});
    const different=before=>targets.some(({id})=>!equal(before[id],zones[id]));
    const pending=()=>different(initial);
    function record(before) {
      if (!different(before.zones)) return;
      history.push(before);
      if (history.length>100) history.shift();
      future.length=0;
    }
    function restore(from,to) {
      if (!from.length) return;
      to.push(snapshot());
      ({zones,selected}=from.pop());
      refresh();
    }
    function setZone(next) {
      zones={...zones,[selected]:next};
    }
    function change(values) {
      const next={...zones[selected],custom:true};
      for (const {id,min,max} of axes) if (Object.hasOwn(values,id)) next[id]=clamp(values[id],min,max);
      if (!initial[selected].custom && equal({...next,custom:false},source[selected])) next.custom=false;
      setZone(next);
    }
    function draw() {
      const width=stage.clientWidth,height=stage.clientHeight;
      if (!width || !height) return;
      const cam=camera(yaw,pitch);
      if (!gesture || gesture.kind==='orbit') frame=fit(width,height,cam,zones);
      scene=layout(width,height,cam,frame,zones,selected);
      const view=[width,height,frame.tx,frame.ty,frame.scale,yaw,pitch,devicePixelRatio].join('/');
      if (view!==bodyView) {
        window.drawGoTVRMannequin(body,scene.project,frame.scale);
        get('.gz-ground').innerHTML=ground(width,height,scene.project,frame.scale);
        bodyView=view;
      }
      overlay.innerHTML=diagram(scene);
      for (const [name,a,b] of views) get(`[data-view="${name}"]`).setAttribute('aria-pressed',yaw===a&&pitch===b);
    }
    function refresh(active) {
      const zone=zones[selected];
      dialog.dataset.selected=selected;
      for (const button of buttons) {
        const id=button.dataset.zone;
        button.setAttribute('aria-pressed',id===selected);
        button.querySelector('small').textContent=zones[id].custom?'Custom':'';
      }
      if (get('.gz-hint').textContent!==hints[selected]) get('.gz-hint').textContent=hints[selected];
      get('.gz-mode').textContent=zone.custom?'Custom sphere':'Original zone';
      for (const input of fields) {
        const id=input.dataset.axis;
        if (active!==input) input.value=zone[id];
        if (input.type==='range') input.setAttribute('aria-valuetext',zone[id]+' cm');
      }
      const invalid=fields.find(input=>!input.validity.valid);
      const error=get('.gz-error');
      error.hidden=!invalid;
      if (invalid) error.textContent=`Enter a value from ${invalid.min} to ${invalid.max} cm.`;
      get('[data-gz="apply"]').disabled=!pending() || !!invalid;
      get('[data-gz="reset"]').disabled=!zone.custom;
      get('[data-gz="undo"]').disabled=history.length===0;
      get('[data-gz="redo"]').disabled=future.length===0;
      // Disabling the focused Reset/Undo/Redo button can move focus to the
      // page body. Keep keyboard shortcuts inside the modal in that case.
      if (dialog.open && (document.activeElement.disabled || !dialog.contains(document.activeElement))) get(`[data-zone="${selected}"]`).focus({preventScroll:true});
      draw();
    }

    // Sliders and numeric fields share one change per gesture for Undo.
    let fieldEdit;
    function fieldEnd(e) {
      if (!e.target.dataset.axis || !fieldEdit) return;
      if (e.target.validity.valid) record(fieldEdit);
      else zones=fieldEdit.zones;
      fieldEdit=null;
      refresh();
    }
    panel.addEventListener('input',e=>{
      const input=e.target, id=input.dataset.axis;
      if (!id) return;
      fieldEdit??=snapshot();
      if (input.validity.valid) change({[id]:input.valueAsNumber});
      refresh(input);
    });
    panel.addEventListener('change',fieldEnd);
    panel.addEventListener('focusout',fieldEnd);
    get('.gz-main').addEventListener('click',e=>{
      const button=e.target.closest('button');
      if (!button || gesture) return;
      const {view,zone,gz}=button.dataset;
      if (view) {
        [,yaw,pitch]=views.find(([name])=>view===name);
      } else if (zone) selected=zone;
      else if (gz==='reset') {
        const before=snapshot();
        setZone(source[selected]);
        record(before);
      }
      refresh();
    });
    get('[data-gz="undo"]').onclick=()=>restore(history,future);
    get('[data-gz="redo"]').onclick=()=>restore(future,history);
    get('[data-gz="cancel"]').onclick=()=>dialog.close();
    get('[data-gz="apply"]').onclick=()=>{
      const changes=edits(initial,zones,saved);
      dialog.close();
      apply(changes);
    };

    stage.onpointerdown=e=>{
      if (gesture || !e.isPrimary || e.button!==0) return;
      e.preventDefault();
      stage.focus({preventScroll:true});
      const hit=e.target.closest('[data-move],[data-resize]');
      const kind=!hit?'orbit':hit.dataset.resize?'resize':'move';
      if (hit) selected=hit.dataset.move||hit.dataset.resize;
      refresh();
      const rect=stage.getBoundingClientRect();
      const cx=rect.left+scene.current.x,cy=rect.top+scene.current.y;
      gesture={kind,id:e.pointerId,startX:e.clientX,startY:e.clientY,cx,cy,
        distance:Math.hypot(e.clientX-cx,e.clientY-cy),before:snapshot(),yaw,pitch};
      stage.dataset.drag=kind;
      stage.setPointerCapture(e.pointerId);
    };
    stage.onpointermove=e=>{
      const g=gesture;
      if (!g || e.pointerId!==g.id) return;
      const dx=e.clientX-g.startX,dy=e.clientY-g.startY;
      const zone=g.before.zones[selected];
      if (Math.hypot(dx,dy)<2 && !g.moved) return;
      g.moved=true;
      if (g.kind==='orbit') {
        yaw=(g.yaw-dx*.6)%360;
        pitch=clamp(g.pitch+dy*.35,-36,36);
        draw();
        return;
      }
      if (g.kind==='resize') {
        const distance=Math.hypot(e.clientX-g.cx,e.clientY-g.cy);
        change({radius:half(zone.radius+(distance-g.distance)/frame.scale)});
      } else {
        const delta=camera(yaw,pitch).move(dx/frame.scale,dy/frame.scale);
        const values={};
        for (const axis of ['x','y','z']) {
          const step=half(delta[axis]);
          values[axis]=step?round(zone[axis]+step):zone[axis];
        }
        change(values);
      }
      refresh();
    };
    function finishPointer(e) {
      if (!gesture || gesture.id!==e.pointerId) return;
      if (e.type==='pointerup') record(gesture.before);
      else zones=gesture.before.zones;
      gesture=null;
      delete stage.dataset.drag;
      refresh();
    }
    stage.onpointerup=stage.onpointercancel=stage.onlostpointercapture=finishPointer;
    dialog.onkeydown=e=>{
      if (gesture || e.target.matches('input[type="number"]')) return;
      if (e.ctrlKey && ['z','y'].includes(e.key.toLowerCase())) {
        e.preventDefault();
        if (e.key.toLowerCase()==='z' && !e.shiftKey) restore(history,future);
        else restore(future,history);
        return;
      }
      if (e.target!==stage) return;
      const step=e.shiftKey?5:1;
      const {move}=camera(yaw,pitch);
      const directions={ArrowLeft:move(-step,0),ArrowRight:move(step,0),ArrowUp:move(0,-step),
        ArrowDown:move(0,step),PageUp:{z:step},PageDown:{z:-step},'+':{radius:step},'=':{radius:step},'-':{radius:-step}};
      if (!Object.hasOwn(directions,e.key)) return;
      e.preventDefault();
      const before=snapshot(), values={};
      for (const [axis,delta] of Object.entries(directions[e.key])) {
        if (Math.abs(delta)>1e-6) values[axis]=round(zones[selected][axis]+delta);
      }
      change(values);
      record(before);
      refresh();
    };
    const observer=new ResizeObserver(draw);
    dialog.onclose=()=>{
      observer.disconnect();
      dialog.onkeydown=dialog.onclose=null;
      dialog.replaceChildren();
    };
    dialog.showModal();
    observer.observe(stage);
    refresh();
    get('[data-view="3D"]').focus({preventScroll:true});
  }
  window.GoTVRGrabEditor={open,custom,sameField};
})();
