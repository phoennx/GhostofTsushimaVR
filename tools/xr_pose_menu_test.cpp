// Actual host placement code. No runtime, headset, window or GPU is started.
#define wWinMain unusedHostEntry
#include "../mod/src/host.cpp"
#undef wWinMain
int main(){int failures=0;
 {
  // A stopped OBS consumer and a saved "hide UI" preference must not
  // change menu composition. Its counter is unsigned and can wrap.
  for(int rate:{24,30,36,40,45,48,50,54,60,72,75,80,90,96,100,120,144,165,180,240}){
   ObsConsumer source;
   for(int i=0;i<rate;++i)failures+=source.reading(1000+i*1000/rate,true,8);
   for(int i=0;i<2*rate;++i){
    const u64 t=i*1000/rate;
    failures+=!source.reading(2000+t,true,0xfffffffeu+u32(t/50));
   }
   failures+=source.reading(4400,true,0xfffffffeu+39);
   failures+=!source.reading(4500,true,50);
   failures+=source.reading(4510,false,0);
   failures+=source.reading(4520,true,55);
   failures+=source.reading(6010,true,80);
   failures+=source.reading(200,true,1);
  }
  // Recreate the reported 2902x3104 menu on a Quest via VDXR. Neither a
  // rotated screen nor the recorder may set the first layer's frustum.
  XrView eyes[2]{};eyes[0].pose.position={.03f,1.5f,.168f};eyes[1].pose.position={.03f,1.5f,.232f};
  eyes[0].pose.orientation.w=eyes[1].pose.orientation.w=1;
  const float rad=3.14159265f/180.f;
  eyes[0].fov={-54*rad,49.5f*rad,46.2f*rad,-57*rad};
  eyes[1].fov={-49.5f*rad,54*rad,46.2f*rad,-57*rad};
  XrCompositionLayerQuad panel{XR_TYPE_COMPOSITION_LAYER_QUAD};
  panel.space=(XrSpace)(uintptr_t)1;panel.pose.position={-3.f,1.65f,0};
  panel.pose.orientation={0,.70710678f,0,.70710678f};panel.size={3.2f,1.8f};
  panel.subImage={(XrSwapchain)(uintptr_t)1,{{0,0},{2902,3104}},0};
  const auto saved=panel;
  XrSwapchainSubImage image{(XrSwapchain)(uintptr_t)2,{{0,0},{2902,3104}},0};
  Chain back{};back.w=1766;back.h=1762;back.sc=(XrSwapchain)(uintptr_t)3;back.everReleased=true;
  XrCompositionLayerProjectionView pair[2]{};XrCompositionLayerQuad matte{};
  const XrSpace eyeSpace=(XrSpace)(uintptr_t)2;
  auto test=[&](bool ready=true,u32 limit=16){
   return obsTheatre(panel,image,eyes,eyeSpace,back,ready,limit,pair,matte);
  };
  failures+=!test();failures+=memcmp(&panel,&saved,sizeof panel)!=0;
  failures+=matte.space!=eyeSpace || matte.layerFlags || matte.eyeVisibility!=XR_EYE_VISIBILITY_BOTH ||
            matte.subImage.swapchain!=back.sc || matte.subImage.imageRect.extent.height!=1762 ||
            matte.pose.orientation.w!=1 || matte.pose.position.z>=0;
  for(int e=0;e<2;++e){
   const auto &p=pair[e];const auto &f=p.fov;
   failures+=p.next!=nullptr || p.subImage.swapchain!=image.swapchain || p.subImage.imageRect.extent.width!=2902;
   failures+=memcmp(&p.pose,&eyes[e].pose,sizeof p.pose)!=0 || memcmp(&f,&eyes[e].fov,sizeof f)!=0;
   for(float h:{f.angleLeft,f.angleRight})for(float v:{f.angleUp,f.angleDown}){
    failures+=fabsf(tanf(h)*matte.pose.position.z)+.05f>=matte.size.width*.5f;
    failures+=fabsf(tanf(v)*matte.pose.position.z)>=matte.size.height*.5f;
   }
  }
  const auto original=pair[0];const auto priorBlack=matte;
  failures+=test(false);failures+=test(true,3);
  eyes[0].pose.position.z=42;eyes[1].pose.position.x=NAN;failures+=test();eyes[1].pose.position.x=0;
  back.broken=true;failures+=test();back.broken=false;back.everReleased=false;failures+=test();back.everReleased=true;
  panel.layerFlags=XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;failures+=test();panel.layerFlags=0;
  image.swapchain=panel.subImage.swapchain;failures+=test();
  image.swapchain=XR_NULL_HANDLE;failures+=test();
  failures+=memcmp(&original,&pair[0],sizeof original)!=0 || memcmp(&priorBlack,&matte,sizeof matte)!=0;
  ObsScreenCopy cache{13,40,101,2,521,{}};
  Shown s{};s.valid=true;s.tex=2;s.frame=101;s.fence=521;s.epoch=40;s.flags=GV_SLOT_FLAT|GV_SLOT_THEATER;
  failures+=!cache.matches(s,13);failures+=cache.matches(s,12);
  ++s.epoch;failures+=cache.matches(s,13);--s.epoch;
  ++s.fence;failures+=cache.matches(s,13);--s.fence;
  ++s.frame;failures+=cache.matches(s,13);--s.frame;
  s.flags=GV_SLOT_NATIVE;failures+=cache.matches(s,13);
 }
 for(bool native:{false,true})for(bool afw:{false,true}) {
  failures+=menuBackgroundEnabled(0,native,afw)!=(native&&!afw);
  failures+=!menuBackgroundEnabled(1,native,afw);
  failures+=menuBackgroundEnabled(2,native,afw);
  failures+=!menuBackgroundEnabled(3,native,afw); // preserve legacy nonzero values
 }
 for(unsigned flags=0;flags<16;flags++){
  XrSpaceLocation p{XR_TYPE_SPACE_LOCATION};p.locationFlags=flags;
  XrViewState v{XR_TYPE_VIEW_STATE};v.viewStateFlags=flags;
  const bool both=(flags&3)==3;
  failures+=xr_pose_validity::space(XR_SUCCESS,p)!=both;
  failures+=xr_pose_validity::views(XR_SUCCESS,2,v)!=both;
  failures+=xr_pose_validity::space(XR_ERROR_RUNTIME_FAILURE,p);
  failures+=xr_pose_validity::views(XR_ERROR_RUNTIME_FAILURE,2,v);
  failures+=xr_pose_validity::views(XR_SUCCESS,1,v);
 }
 static GvShared shared{};S=&shared;S->theaterDist=3;S->theaterHeight=.1f;
 S->dispAspect=16.f/9.f;
 for(int w:{1920,2160,2902,3440})for(int h:{1080,2160,3104}){
  auto rect=screenRect(w,h,false);
  failures+=rect.offset.x || rect.offset.y || rect.extent.width!=w || rect.extent.height!=h;
  failures+=fabsf(theatreAspect(rect,GV_SLOT_FLAT|GV_SLOT_THEATER)-16.f/9.f)>1.e-6f;
 }
 // Native scene overscan must not enlarge cinematic bars/subtitles beyond the
 // lens. Both shared and per-eye UI paths use this actual host selector.
 Shown overscan{};overscan.valid=true;overscan.pose.q[3]=1;
 overscan.fov[0]=overscan.fov[3]=-1.f;overscan.fov[1]=overscan.fov[2]=1.f;
 XrView visible{XR_TYPE_VIEW};visible.pose.orientation.w=1;
 visible.pose.position.y=1.7f;visible.fov={-.75f,.75f,.7f,-.7f};
 XrPosef uiPose{};float uiFov[4]{};
 failures+=!fullUiView(overscan,visible,true,uiPose,uiFov);
 failures+=uiFov[0]!=-.75f||uiFov[2]!=.7f||uiPose.position.y!=1.7f;
 const float uiQ[4]={0,0,0,1},uiEyes[2][3]={{-.032f,1.7f,0},{.032f,1.7f,0}};
 float pairFov[2][4];memcpy(pairFov[0],uiFov,16);memcpy(pairFov[1],uiFov,16);
 float uiPos[3],uiW=0,uiH=0;
 failures+=!uiq::sharedFull(uiQ,uiEyes,pairFov,2.f,1.04f,uiPos,uiW,uiH);
 failures+=uiH<4.f*tanf(.7f)||uiH>=4.f*tanf(1.f); // covers visible fade; excludes oversized render margin
 failures+=!fullUiView(overscan,visible,false,uiPose,uiFov)||uiFov[2]!=1.f;
 overscan.flags=GV_SLOT_FLAT;failures+=fullUiView(overscan,visible,false,uiPose,uiFov);
 local=(XrSpace)(uintptr_t)1;viewSp=(XrSpace)(uintptr_t)2;
 XrCompositionLayerQuad q{XR_TYPE_COMPOSITION_LAYER_QUAD};XrPosef bad{};
 bad.orientation={NAN,NAN,NAN,NAN};bad.position={NAN,NAN,NAN};
 screenPose(q,false,bad,0);
 failures+=qPlaced||q.space!=viewSp||q.pose.orientation.w!=1||q.pose.position.z!=-3||!std::isfinite(q.pose.position.y);
 XrPosef good{{0,0,0,1},{4,1.7f,5}};screenPose(q,true,good,0);
 failures+=!qPlaced||q.space!=local||fabsf(q.pose.position.x-4)>.0001f||fabsf(q.pose.position.z-2)>.0001f;
 good.position.x=8;screenPose(q,true,good,0);failures+=fabsf(q.pose.position.x-4)>.0001f;
 screenPose(q,false,bad,0);failures+=qPlaced||q.space!=viewSp;
 screenPose(q,true,good,0);failures+=!qPlaced||q.space!=local||fabsf(q.pose.position.x-8)>.0001f;
 good.position.x=9;screenPose(q,true,good,0);failures+=fabsf(q.pose.position.x-8)>.0001f; // head movement does not re-anchor a visible screen
 good.position.x=10;screenPose(q,true,good,1);failures+=fabsf(q.pose.position.x-10)>.0001f;
 wPlaced=false;good.position.x=4;
 auto panel=worldPanelPose(good,2,0);failures+=fabsf(panel.position.x-4)>.0001f;
 // Calls may be separated by arbitrary stalls: only an explicit context reset
 // or recenter can move a world-locked panel to the current head position.
 good.position.x=8;panel=worldPanelPose(good,2,0);failures+=fabsf(panel.position.x-4)>.0001f;
 panel=worldPanelPose(good,2,1);failures+=fabsf(panel.position.x-8)>.0001f;
 wPlaced=false;good.position.x=10;panel=worldPanelPose(good,2,1);failures+=fabsf(panel.position.x-10)>.0001f;
 // Exercise the real effect scheduler with an existing uploaded image. A failed
 // acquisition must not consume the dirty signature, even at settled full black.
 fx::tried=true;fx::sc.sc=(XrSwapchain)(uintptr_t)1;
 for(auto &upload:fx::up)upload=(ID3D12Resource*)(uintptr_t)1;
 fx::haveImage=true;fx::on=false;fx::drawnFade=.5f;fx::drawnRequest=1;
 fx::lastDrawSig=5000;fx::transition={};
 S->sceneFadeRequest=1;S->sceneFadeApplied=0;
 fx::want(1000,false);
 for(int i=1;i<=5;i++)fx::want(1000+i*50,false);
 failures+=fx::fade!=1.f;
 failures+=!fx::want(1300,false); // previous want wasn't acquired/recorded
 failures+=fx::lastDrawSig!=5000;
 fx::drawnFade=1.f;fx::drawnRequest=1;
 failures+=!fx::blackReceipt();
 S->sceneFadeRequest=2;
 failures+=!fx::want(1350,false);
 failures+=fx::blackReceipt(); // old black image cannot acknowledge request 2
 // Reposition during the held phase without another flash. The old
 // combined dirty signature missed a 20 degree change by itself.
 fx::on=true;fx::transition={};fx::drawnRequest=0;fx::drawnFade=0;
 S->sceneFadeRequest=0;S->sceneFadeApplied=0;
 S->atkAmp=1.f;S->atkDirDeg=-80.f;++S->atkSeq;
 fx::want(2000,true);failures+=!fx::want(2060,true);
 failures+=fx::atkI!=1.f || fx::atkAt!=2000 || fx::atkDir!=-80.f;
 fx::lastDrawSig=fx::pendingDrawSig;fx::drawnAtkDir=fx::atkDir;fx::drawnAtkI=fx::atkI;
 failures+=fx::want(2065,true);
 S->atkDirDeg=-60.f;
 failures+=!fx::want(2080,true);
 failures+=fx::atkAt!=2000 || fx::atkDir!=-60.f || fx::atkI!=1.f;
 failures+=!fx::want(2090,true); // failed upload must retry
 S->atkAmp=0.f;fx::want(2100,true);failures+=fx::atkI!=0 || fx::atkAt!=0;
 S->atkAmp=1.f;fx::want(2130,true);failures+=fx::atkI!=0;
 ++S->atkSeq;fx::want(2200,true);fx::want(2250,true);failures+=fx::atkI!=1.f;
 fx::want(2270,false);fx::want(2300,true);failures+=fx::atkI!=0;
 for(auto &upload:fx::up)upload=nullptr;
 fx::sc.sc=XR_NULL_HANDLE;
 printf("OBS source and full-view theatre framing, XR validity flags, failed locate, inferred-valid poses, poisoned position, startup menu, loss/recovery/recenter: %d failures\n",failures);
 return failures?1:0;
}
