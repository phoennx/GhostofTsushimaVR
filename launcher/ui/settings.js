/* Player-facing catalog. Owner baseline overrides example values below. Never write these examples to an INI. */
window.GOTVR_SETTINGS = [
  {key:'render_size',label:'Resolution per eye',category:'Picture',type:'select',value:'2816',options:[['0','Use game size'],['1536','1536 × 1536'],['2048','2048 × 2048'],['2304','2304 × 2304'],['2560','2560 × 2560'],['2816','2816 × 2816'],['3072','3072 × 3072'],['4096','4096 × 4096']],help:'Output size for each eye. Higher is sharper and costs more GPU time. Windowed mode required.',source:'mod/gotvr.ini:59; mod/src/gotvr.cpp / rsz'},
  {key:'vr_aa',label:'Anti-aliasing',category:'Picture',type:'select',value:'DLSS',options:[['DLSS','NVIDIA DLSS'],['TAA','TAA · no upscaling']],help:'DLSS needs a compatible NVIDIA GPU. Quality is configured separately.',source:'mod/src/gotvr.cpp / regov::early'},
  {key:'dlss_quality',label:'DLSS quality',category:'Picture',type:'select',value:'quality',options:[['game','Use game setting'],['quality','Quality'],['balanced','Balanced'],['performance','Performance'],['ultra_performance','Ultra performance'],['dlaa','DLAA · native resolution']],help:'Quality preserves detail; Performance reduces rendering cost. Applies at next launch.',source:'mod/src/gotvr.cpp / regov::choose'},
  {key:'render_size_dynamic',label:'Adaptive resolution',category:'Picture',type:'toggle',value:'1',help:'Let the mod lower the render size under sustained load. The selected resolution is its ceiling.',source:'mod/src/gotvr.cpp / DRES'},
  {key:'foveated_rendering',label:'Fixed foveated shading',category:'Graphics',type:'select',value:'2',options:[['0','Off'],['1','Light'],['2','Medium'],['3','Strong']],help:'Reduce shading work near the edges. This is separate from Cheeky foveated DLSS.',source:'mod/gotvr.ini:139'},
  {key:'head_position',label:'Positional head tracking',category:'Comfort',type:'toggle',value:'1',help:'Use physical head movement in addition to rotation.',source:'mod/gotvr.ini:44'},
  {key:'level_camera',label:'Level camera',category:'Comfort',type:'toggle',value:'1',help:'Let your headset own pitch and roll instead of inheriting the game camera.',source:'mod/gotvr.ini:46'},
  {key:'fx_vignette',label:'Combat vignette',category:'Comfort',type:'toggle',value:'1',help:'Show the mod’s combat edge effects.',source:'mod/gotvr.ini:187'},
  {key:'fx_low_health',label:'Low-health warning',category:'Comfort',type:'toggle',value:'1',help:'Show the low-health visual warning.',source:'mod/gotvr.ini:190'},
  {key:'world_ui',label:'World-space prompts',category:'HUD & audio',type:'toggle',value:'1',help:'Place interaction prompts and enemy markers in the world.',source:'mod/gotvr.ini:200'},
  {key:'world_ui_health',label:'Enemy health bars',category:'HUD & audio',type:'toggle',value:'1',help:'Show world-space enemy health bars when world-space UI is enabled.',source:'mod/gotvr.ini:201'},
  {key:'wrist_hud',label:'Wrist HUD',category:'HUD & audio',type:'toggle',value:'1',help:'Show health and resolve at your wrist.',source:'mod/gotvr.ini:175'},
  {key:'fx_sound_volume',label:'Effect sound volume',category:'HUD & audio',type:'select',value:'0',options:[['0','Muted'],['0.25','25%'],['0.5','50%'],['0.75','75%'],['1','100%']],help:'Volume of the mod’s effect sounds. Does not change the game’s master volume.',source:'mod/gotvr.ini:186'},
  {key:'vr_runtime',label:'OpenXR runtime',category:'System',type:'select',value:'auto',options:[['auto','System default'],['steamvr','SteamVR'],['virtualdesktop','Virtual Desktop / VDXR'],['oculus','Meta / Oculus'],['custom','Custom manifest…']],help:'Select the runtime for GoTVRHost only. Does not change the system default.',source:'mod/src/render_config.h / Settings::read; mod/src/host.cpp'},
  {key:'xr_runtime_json',label:'Custom runtime manifest',category:'System',type:'text',value:'',help:'Used only with Custom runtime. Select a valid OpenXR runtime JSON file in the real launcher.',source:'mod/src/render_config.h / Settings::read'},
  {key:'xr_display_hz',label:'Headset refresh rate',category:'System',type:'select',value:'0',options:[['0','Runtime default'],['72','72 Hz · configured']],help:'Configured refresh rate. Runtime support has not been checked.',source:'mod/gotvr.ini:51; mod/src/host.cpp'}
];
window.GOTVR_MODES = {
  native:{label:'Native stereo',keys:{xr:'4',vr_same_frame:'1',vr_afw:'0'}},
  aer:{label:'Alternate-eye stereo',keys:{xr:'4',vr_same_frame:'0',vr_afw:'0'}},
  afw:{label:'AFW · experimental',keys:{xr:'4',vr_same_frame:'0',vr_afw:'1'}}
};
for(const setting of window.GOTVR_SETTINGS){
  const owner=window.GOTVR_OWNER_DEFAULTS.values;
  if(Object.hasOwn(owner,setting.key))setting.value=owner[setting.key];
  if(setting.options&&!setting.options.some(([v])=>v===setting.value))setting.options.push([setting.value,setting.value+' · owner value']);
}
