// GoTVR shared-memory protocol between the game DLL (xinput1_4.dll) and GoTVRHost.exe.
// The host owns the OpenXR session in its own process (playbook ch09 out-of-process helper, ch07: keep
// the runtime out of a process full of overlays/interposers). The game shares its eye images as D3D12
// NT shared textures plus one shared fence; poses travel the other way through this block.
#pragma once
#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include <math.h>
#include <string.h>
#include "presentation_transition.h"
#include "world_spark_event.h"
#include "controller_prompts.h"

#define GV_MAGIC 0x52565447u /* 'GTVR' */
#define GV_WUI_N 16
#define GV_WUI_INVESTIGATE 16u   // kinds 12 through 15 are configured marker classes
// 54: append the final AFW render joints, with the lifetime of their source image.
// 55: append independent, short-lived wound and severance bursts.
// 56: tracked blade path under poseSeq. No replay of button events.
#define GV_VERSION 56u   // 33: 0.22.186 / host 0.18.61 R3-3 the grips each eye image's hands were posed from (GvSlotX::grip / gripOk; guide 4.7, rule 2's rigid move); 32: 32: 0.22.183 / host 0.18.55 R3-2 each eye image's raw XR pose and its world anchor (GvSlot::raw / ancO / ancL / ancOk - afwmotion.h); 31: 0.22.157 / host 0.18.32 W2 each eye image's motion vectors (mvOn, mvW/H/Frame, names _mv<i>, R16G16_FLOAT); 30: 30: 0.22.108 / host 0.18.27 the other eye's layer (GvLayer, Plan B transparents / the near pass); 29: 0.22.89 the world-UI element set holds 16 (GV_WUI_N)
#define GV_LAYCOUNT 3        /* v30: other-eye layer images (round-robin like the eye images), names Local\GoTVR_<pid>_g<gen>_lay<i> (RGBA16F) and _lzd<i> (R32F) */
#define GV_TEXCOUNT 6        /* 2 eyes x 3 buffers (game writes round-robin, never waits on the host) */
#define GV_UITEX 3           /* v8: UI-layer images, own size (the UI target's), names Local\GoTVR_<pid>_u<uiGen>_ui<i> */

// Names (wchar): Local\GoTVR_<pid>, Local\GoTVR_<pid>_g<gen>_tex<i> (new names per generation), Local\GoTVR_<pid>_fence
static inline void gvName(wchar_t *out, size_t n, uint32_t pid, const wchar_t *suffix) {
    _snwprintf(out, n, L"Local\\GoTVR_%u%ls", pid, suffix ? suffix : L"");
    out[n - 1] = 0;
}

static constexpr uint32_t GV_SLOT_PRACTICE_TITLE = 64u; // Only the authored, currently visible game title screen.
// AFW-only metadata. Keep v53's pair tags for consumers that cannot reconstruct.
static constexpr uint32_t GV_SLOT_CUT_VALID = 128u;
static constexpr uint32_t GV_SLOT_AFW_SECOND = 256u;
// The producer sampled both HDR boundaries of this exact depth capture.
// Unmarked images can still contain raw mantissa bits in their low nibble.
static constexpr uint32_t GV_SLOT_COVERBIT = 512u;
// Optional AFW flags for exactly one stationary grip. Legacy readers still
// see gripPad == 1 only for the original both-still decision. Neither flag
// (including pre-.239 producers) means there is no single-grip evidence.
static constexpr uint32_t GV_SLOT_QUIET_LEFT = 1024u;
static constexpr uint32_t GV_SLOT_QUIET_RIGHT = 2048u;
// AFW depth bit 6 carries slow, coherent motion in this exact image.
// Distinct from MOVEBIT. Legacy slots leave this capability clear.
static constexpr uint32_t GV_SLOT_FINE_MOTION = 4096u;
// AFW depth with no hero replay on this render. The original coherent
// motion marker in bit 5 survived intact. Never valid with either
// HEROBIT or FINE_MOTION, and never evidence of foreground ownership.
static constexpr uint32_t GV_SLOT_SCENE_MOTION = 8192u;
// Per-image AFW render grid with equal focal lengths and opposite centers.
// The flag follows the native image even after its display record is warped.
static constexpr uint32_t GV_SLOT_AFW_VIEW_GRID = 16384u;
struct GvPose { float q[4]; float p[3]; };   // OpenXR LOCAL space: x right, y up, -z forward, metres
// LOCAL transforms of the left/right wrists, upper torso, drawn item and
// elbows after the final render solve. A zero mask means no usable solve.
struct GvSurface {
    uint32_t frame, epoch;
    uint64_t rig;
    uint32_t mask, root;
    GvPose pose[6];
    float tip[3];
    // Low 32 bits of the AFW camera tick's QPC microseconds. Zero is
    // unknown. Valid independently of the render-joint mask.
    uint32_t renderUs;
};
static_assert(sizeof(GvSurface)==208 && offsetof(GvSurface,renderUs)==204, "AFW surface ABI");
// v12 canonical controller (one per hand). Buttons are physical roles, not game meanings:
//   PRIMARY = the lower face button (A on the right Touch, X on the left; Index A; WMR/Vive: trackpad click)
//   SECONDARY = the upper face button (B / Y; Index B; Vive / WMR: menu button)
//   MENU = the system-style menu button where a controller has a separate one (left Touch menu)
//   STICK = thumbstick click (Vive: trackpad click), TRIGGER / GRIP = digital versions of the analog values
enum : uint32_t { GV_BTN_PRIMARY = 1u, GV_BTN_SECONDARY = 2u, GV_BTN_MENU = 4u, GV_BTN_STICK = 8u, GV_BTN_TRIGGER = 16u, GV_BTN_GRIP = 32u, GV_BTN_THUMBREST = 64u,
                   GV_BTN_THUMBTOUCH = 128u, GV_BTN_TRIGTOUCH = 256u, GV_BTN_FRAME_PAD = 512u };   // v14+: the thumb resting on the stick / face buttons / thumb rest; the index on the trigger (VR fingers)
struct GvHand {
    GvPose grip, aim;                 // LOCAL space (grip = palm, for hands and held objects; aim = pointing ray)
    uint32_t poseValid;               // bits 1/2 = grip/aim valid; bits 4/8 = grip/aim actively tracked; bit 16 = squeeze action active
    float stick[2];                   // thumbstick (or trackpad) x right, y up, -1..1, raw (the game DLL applies deadzones)
    float trigger, squeeze;           // 0..1
    uint32_t buttons;                 // GV_BTN_*
};
// fov as OpenXR angles in radians: left (<0), right (>0), up (>0), down (<0)

enum GvHostState : int32_t { GV_HOST_STARTING = 0, GV_HOST_NO_RUNTIME = 1, GV_HOST_SESSION = 2, GV_HOST_RUNNING = 3, GV_HOST_FAILED = 4, GV_HOST_EXITED = 5 };
enum GvMode : uint32_t { GV_MODE_MONO = 1, GV_MODE_STEREO_AFR = 2, GV_MODE_TEST = 9 };

struct GvSlot {                 // one per eye and buffer, written by the game at Present (seqlock: odd = writing)
    volatile LONG seq;
    uint32_t tex;               // index into the shared textures (eye*3 + buffer)
    uint32_t gen;               // texture generation it belongs to
    // UI slots only. The former alignment gap carries the generation and
    // read/write ownership. Never copy a whole slot over a live HUD reader.
    volatile LONG uiAccess;
    uint64_t fence;             // shared fence value signalled after the copy
    uint32_t frame;             // game frame id (Reflex frame token)
    GvPose pose;                // the eye pose this image was rendered with (LOCAL space)
    float fov[4];               // the frustum this image was rendered with (angles)
    uint32_t flags;             // v5: GV_SLOT_* (flat context: show on the theatre screen instead of the projection layer)
    uint32_t ticket;            // v27 (0.22.58, docs/AFW_REVIEW_0_22_56.md 2.2): the host's pose packet (GvShared::poseFrame) this image was rendered with; 0 = none
    // v28 (0.22.73 / host 0.18.12, AFW rubric 3.2: GvShared::depthW / depthH / depthNear / depthFrame were written outside this seqlock and read
    // per texture index - a slot could pair with another frame's depth facts): the depth of image `tex` as published with it - the valid region
    // (dW x dH, top-left), the frame tag the depth belongs to (dFrame, 0 = none) and its near plane (dNear, metres)
    uint32_t dW, dH, dFrame; float dNear;
};
// v32 (0.22.183 / host 0.18.55, R3-2 - docs/AFW_DIRECTIVE_20261105.md, guide 4.5 / 8): the game camera per image, one per GvSlot (GvShared::slotX,
// at the block's end so every older field keeps its offset), written and read under that GvSlot's seqlock. raw = the XR eye pose the image was
// rendered with, never re-based (GvSlot::pose is re-based into the newest image's anchor when afw_anchor_rebase is on); ancO / ancL = the world
// anchor it was composed on (world = ancO + ancL * room, ancL row-major, columns = the room's unit axes in world units); ancOk 0 = none
// v45: depth-grid raster jitter travels under the same seqlock as color/depth/motion.
// v46: native camera-cut serial belongs to that same rendered image.
struct GvSlotX { GvPose raw; float ancO[3]; float ancL[9]; uint32_t ancOk; uint32_t rebFrame; GvPose grip[2]; uint32_t gripOk; uint32_t gripPad; uint32_t mvW, mvH, mvFrame; float guideMs; float guideJitter[2]; uint32_t guideJitterValid; uint64_t guideCutSerial; };   // v33 R3-3 (guide 4.7): grip[h] = the controller grip pose (LOCAL, the room of this image's anchor) the image's hands were posed from; gripOk bit h   // rebFrame: the frame whose anchor GvSlot::pose is in (its own until re-based)
enum : uint32_t { GV_SLOT_THEATER = 1u, GV_SLOT_CROP169 = 2u, GV_SLOT_FLAT = 4u, GV_SLOT_MOVEBIT = 8u, GV_SLOT_HEROBIT = 16u, GV_SLOT_NATIVE = 32u };   // 0.22.166 HEROBIT: bit 5 of this image's depth texels = a texel of Jin / what he holds that this eye sees (nhero.h, afw_native_hands)   // 0.22.75 MOVEBIT: bit 4 of this image's depth texels = moving (mvfix; AFW_MASTER_PLAN Phase 3)   // CROP169: a 16:9 video letterboxed in the frame; FLAT: a normal flat game frame (no eye pose)
// v30 (0.22.108 / host 0.18.27, docs/AFW_TRANSPARENCY_PLAN.md 4 Plan B, docs/AFW_VIDEOS_20261102_1318.md 3.2-3.3): the layer the game rendered this tick for
// the eye the host WARPS (eye B), written at Present right after the eye A image it belongs to, in the SAME copy list (fence = A's GvSlot::fence).
// Images: layer colour tex (RGBA16F) and layer depth tex (R32F), the eye images' size, the valid region w x h top-left (the render size, as the depth).
//   GV_LAYER_TRANS: colour = deltaB = what B's transparent passes (45 .. 56) added to the HDR scene (signed, before the tone map)
//   GV_LAYER_NEAR:  depth > 0 (reversed-Z, nearM / z, B's camera) marks B's near-pass texels; the colour there is their HDR colour (experimental)
struct GvLayer {
    volatile LONG seq;          // seqlock (odd = writing)
    uint32_t tex;               // layer image index (< GV_LAYCOUNT)
    uint64_t fence;             // = the GvSlot::fence of eye A's image this layer was rendered with (the same signal)
    uint32_t gen;               // texture generation
    uint32_t frameA;            // eye A's GvSlot::frame
    uint32_t eyeA, eyeB;        // the native eye (the one in the GvSlot) and the eye this layer is for
    GvPose poseB; float fovB[4]; // eye B's camera the game rendered the layer with (LOCAL space, angles)
    uint32_t w, h;              // valid region
    uint32_t flags;             // GV_LAYER_*
    float nearM;                // near plane (m) of the layer depth
};
enum : uint32_t { GV_LAYER_TRANS = 1u, GV_LAYER_NEAR = 2u, GV_LAYER_HERO = 4u };   // 0.22.166 HERO (nhero.h): colour .r = eye B's own depth of Jin / what he holds (B's game camera poseB / fovB, reversed-Z nearM / z), drawn natively this tick

// Physical XR samples only. These describe an interrupted blade path,
// never a request to repeat a game input. Same seqlock as displayTime.
enum : uint32_t { GV_BLADE_LEFT=1u, GV_BLADE_RIGHT=2u, GV_BLADE_VALID=4u };
inline constexpr uint32_t GV_BLADE_HISTORY=64;
struct GvBladeSample {
    int64_t time;                // XrTime of this grip and head, LOCAL
    GvPose grip[2],head;         // physical left, right, head
    uint32_t origin,epoch,center,flags;
    float squeeze[2],trigger;    // physical right trigger, no button edges
};
struct GvBladePath {
    uint32_t sequence,count;     // newest index (sequence-1u)%64, count may be zero
    GvBladeSample poses[GV_BLADE_HISTORY];
};
inline constexpr unsigned GV_COMBAT_BLOOD=3;
struct GvShared {
    uint32_t magic, version;
    uint32_t gamePid, hostPid;
    volatile LONG hostState;
    char hostMsg[160];
    volatile LONG64 gameBeat, hostBeat;  // GetTickCount64 of the last update on each side
    uint32_t mode;

    // host -> game: latest located views (seqlock)
    volatile LONG poseSeq;
    int64_t displayTime;
    GvPose head;                // VIEW in LOCAL
    GvPose eye[2];
    float fov[2][4];
    uint32_t poseValid;

    // game -> host
    volatile LONG texGen;       // bumped after all textures + fence exist under their names
    uint32_t texW, texH, texFmt;
    LUID gameLuid;              // adapter of the game's device (host must match)
    volatile LONG imagesOk;     // host: 1 once the current texture generation is open and its swapchains exist
    volatile LONG gameRefuse;   // game: non-zero = it stopped publishing (reason in the game log), e.g. frame generation on
    GvSlot slot[2][3];          // history: one entry per buffer; host picks the newest one whose fence completed

    // stats (diagnostics only)
    volatile LONG64 gamePublished, gameMismatch, hostCopied, hostReused, hostFrames;
    volatile LONG64 hostPairs;  // v4: host frames that switched to a newer complete stereo pair (xr=4)

    // v5 theatre screen (playbook ch04 HUD-002/003): game -> host settings, written once before the host starts
    float theaterDist, theaterWidth, theaterHeight;  // metres in front of you, screen width, centre height relative to your eyes
    uint32_t theaterBackdrop;                        // 0 = black room around the screen, 1 = the last game image behind it
    volatile LONG theaterRecenter;                   // game bumps it (F11) -> host re-places the screen in front of you
    volatile LONG64 hostTheater;                     // host frames shown as the theatre screen (diagnostics)

    // v7 UI layer (playbook ch04 "Get UI off the backbuffer", HUD-004): the game's UI render target, captured at full
    // resolution, on its own quad layer. slot.flags = GV_UI_*. On GV_UI_ACTIVITY only,
    // pose is the world UI plane in the image's LOCAL space, fov[0:2] its size in metres.
    // AFW UI slots only: fov[2] is the captured HUD angular width (degrees),
    // fov[3] the display aspect of this image. Zero selects live settings.
    // The source world transform stays under wui[tex].seq. No IPC layout change.
    GvSlot ui[GV_UITEX];              // slot.tex = UI image index, slot.gen = uiGen
    float hudDist, hudDeg, hudDown;   // HUD quad: metres in front, width in degrees, centre below eye level (degrees)
    uint32_t uiPremul;                // 1 = the UI image is premultiplied alpha
    volatile LONG uiOk;               // host: 1 once its UI-layer swapchain exists for the current generation
    // AFW lazy-follow command under uiPoseSeq. Former alignment padding,
    // zeroed at mapping creation. Serial 0 uses the original absolute yaw.
    uint8_t uiPanelSerial;
    uint8_t uiFollowLimit;             // 1 + quarter-ms of travel left (max 60 ms), 0 if locked
    int16_t uiFollowRate32;            // signed 1/32 degrees/s, 0 while locked
    volatile LONG64 hostUi;           // host frames that showed the UI layer (diagnostics)
    volatile LONG uiGen;              // v8: bumped after the UI images exist under their names
    uint32_t uiW, uiH, uiFmt;
    int32_t content[4];               // v8: x, y, w, h of the picture inside the eye images (the game letterboxes a 16:9
                                      // render inside a 16:10 window, for example); w == 0 -> the whole image
    // v9: where the room-fixed HUD panel is (the game DLL runs the lazy follow, HUD-002), LOCAL space (seqlock)
    volatile LONG uiPoseSeq;
    float uiPos[3];                   // panel centre
    float uiYaw;                      // panel faces you from this yaw (0 = straight ahead along -z)
    float uiWidth;                    // metres
    uint32_t uiPoseOk;
    // v10 (BUG-64): the headset render is square but the game lays out its UI, menus and flat frames for 16:9 (the mod tells
    // the game "16:9" while the image is square): every image is ANAMORPHIC - stretched vertically by dispAspect. The host shows
    // the UI image and theatre (flat) frames at this display aspect (width / height); 0 = the images' own pixel aspect.
    float dispAspect;
    // v11 (BUG-69: black edges / judder on fast head turns while the game itself keeps its frame rate). The image of a pair
    // reaches the display a whole pair (or more) after its pose was predicted, so the compositor warps it across that gap
    // and the frustum edge shows. The host predicts the pose for its display time PLUS the measured pipeline lag.
    float poseLeadCfgMs;              // game -> host: < 0 = automatic (measured), 0 = off, > 0 = fixed milliseconds
    volatile LONG poseLeadUs;         // host -> game: the lead in use (microseconds)
    volatile LONG poseLagUs;          // host -> game: how late new pairs reach the display relative to their prediction
    volatile LONG hostGpuPrio;        // host -> game: the host's GPU scheduling class (D3DKMT, -1 = could not set)
    // v12: VR controllers (playbook ch03 / INPUT-001: the host transports PHYSICAL controls of one canonical controller per
    // hand; the game DLL owns every game meaning). Each interaction profile (Touch, Touch Plus, Index, Vive, WMR, HP Reverb,
    // Pico, KHR simple) is bound onto the same canonical controls in GoTVRHost's profile table (xrinput.h).
    volatile LONG inSeq;              // seqlock over the input snapshot below
    uint32_t inActive;                // 1 = session focused and actions synced this frame (else: neutral)
    int64_t inTime;                   // XrTime the hand poses were located for (= the pose packet's display time)
    volatile LONG64 inSamples;        // snapshots written (diagnostics)
    GvHand hand[2];                   // 0 = left, 1 = right
    char inProfile[2][96];            // current interaction profile per hand ("" = none)
    // game -> host haptics
    float hapLevel[2];                // continuous rumble per hand 0..1 (the game's XInput motors: low -> left, high -> right)
    volatile LONG hapPulseSeq[2];     // bumped per one-shot pulse request
    float hapPulseAmp[2]; uint32_t hapPulseMs[2];
    // v13 overlay (game -> host, seqlock): GoTVRHost draws the item wheel at the hand and the head-gesture test indicator
    volatile LONG ovSeq;
    uint32_t ovWheelOpen; int32_t ovWheelSel; uint32_t ovWheelN; int32_t ovWheelHand; char ovWheelName[8][24];   // v14: up to 8 options
    uint32_t ovDebug;                 // 1 = show the head-gesture indicator (gameplay, [controls] gesture_indicator)
    uint32_t ovAtHead;                // bit 0 left hand, bit 1 right hand in the gesture zone
    uint32_t ovGestSeq[2]; char ovGestName[2][24];   // bumped per fired gesture, with its name
    // v15 (owner: "have the Meta controller reset position button properly call the reset view function in game"): host -> game,
    // published inside poseSeq with the valid pose packet after a LOCAL origin change (holding
    // the Meta / Oculus button, or Virtual Desktop's own reset); the game runs its own recenter (= F11) right after the change
    volatile LONG hostRecenterSeq;
    // v16 wrist HUD (docs/WRIST_HUD.md): game -> host, seqlock. Jin's health (hero+0x1974 / +0x1970) and resolve (0 / 0 until W0 finds
    // it), what changed (vit:: bits) and when, so the host can force the wrist panel on at low health and after a change
    volatile LONG vitSeq;
    float vitHp, vitHpMax, vitRes, vitResMax;
    uint32_t vitOk;                   // 1 = health read this tick (gameplay with a hero)
    uint32_t vitChangedSeq;           // bumped per change (vitChanged = its bits)
    uint32_t vitChanged;
    uint32_t wristHostOn;             // host -> game: 1 = the wrist panel is in use this frame (diagnostics)
    // v17 combat feedback (game -> host): bumped per event; kind 1 = block, 2 = parry; amp 0..1 (the host also watches vitHp for damage)
    volatile LONG fxSeq; uint32_t fxKind; float fxAmp;
    // v18 Jin's drawn LEFT forearm for the wrist HUD (game -> host, seqlock): elbow / wrist joint positions in tracking space (metres)
    // RELATIVE to the left grip position the game used; the host adds its live grip position
    volatile LONG armSeq; float armElbowD[3], armWristD[3]; uint32_t armOk;
    // v19 the depth layer (docs/RENDER_PLAN.md part 2; gotvr.ini xr_depth_layer): game -> host. One R32_FLOAT shared depth image per eye
    // image (same index, size and generation; names Local\GoTVR_<pid>_g<gen>_dep<i>), reversed-Z with an infinite far plane (1 at the
    // near plane, 0 at infinity). depthFrame[i] = the frame tag the depth in image i belongs to (0 = none: the frame had no depth),
    // depthNear[i] = its near plane in metres; both written before the slot that names image i is published
    volatile LONG depthOn;            // 1 = the depth images of this texture generation exist
    uint32_t depthFrame[GV_TEXCOUNT]; float depthNear[GV_TEXCOUNT];
    volatile LONG64 hostDepth;        // host frames that sent a depth layer (diagnostics)
    volatile LONG hostDepthOk;        // host: 1 = depth swapchains made and the runtime takes depth
    // v20 (owner: "the forearm HUD should also appear when two handing"): game -> host, 1 = the left hand holds the katana's hilt
    volatile LONG twoHandL;
    // v21 world-space UI (owner: "I want all pick ups / grappling / UI elements besides HUD to be in world space"; "make sure that world-space UI like
    // button prompts doesn't get rendered on the HUD as well"): game -> host, one set per UI image (the same index as ui[]), written with it.
    // Each element: a rectangle of that UI image (pixels) shown on its own quad at its world anchor (LOCAL space, metres), facing you, at the
    // size it has on the HUD panel (same angle) - and cut out of the HUD panel. kind 1 = prompt, 2 = enemy health bar, 3 = awareness marker.
    struct Wui { float pos[3]; float off[2]; float size[2]; int32_t px[4]; uint32_t kind; };
    struct WuiSet { volatile LONG seq; uint32_t frame, n; Wui e[GV_WUI_N]; };   // 0.22.89: 16 (was 8: the arc's 7 and the bow's 4 left one bar)
    WuiSet wui[GV_UITEX];
    uint32_t wuiOn;                   // game -> host: 1 = world-space UI on (world_ui)
    volatile LONG64 hostWui;          // host: elements shown (diagnostics)
    // v22 (owner: "make the forearm health hud always visible when I'm holding a sword"): game -> host, the tick (GetTickCount64, low 32 bits) your
    // katana was last seen out of its sheath in your hand (drawing, drawn, going back in); 0 = never. The host treats it as held while it is under 250 ms old
    volatile LONG swordHeldMs;
    // v23 (owner: "make sure the forearm HUD doesn't appear when holding the bow"): game -> host, the tick (GetTickCount64, low 32 bits) the bow
    // was last seen in your left hand; 0 = never. The host keeps the forearm panel off (and the room HUD whole) while it is under 250 ms old
    volatile LONG bowHeldMs;
    // v24 (owner: "Have the screen edge flash silver from the direction an enemy is coming to attack"): game -> host, bumped when a hostile
    // enemy begins an attack off your front (gotvr.ini fx_attack_flash); atkDirDeg = where it is from where your head looks (+ = left,
    // - = right, +-180 = behind), atkAmp 0..1
    volatile LONG atkSeq; volatile float atkDirDeg; volatile float atkAmp; // Live bearing. Sequence changes only on a new attacker/blow.
    // v25 (0.22.54, owner: "implement an AFW rendering mode"; PureDark's Alternate Frame Warping): game -> host. depthW / depthH[i] = the valid region
    // of depth image i (the depth is the render's own size, top-left of the image - smaller than the eye image under DLSS); depthLayer = 1: the host
    // may also hand the depth to the runtime (xr_depth_layer, only when the depth is the image's size). afwOn = 1: alternate-eye frames, every tick
    // simulated, each published eye image is its own moment - the host shows it in its eye and WARPS it (through its depth) into the other eye.
    // v26 (0.22.55 / host 0.18.0, the per-pixel warp): afwDebug = the warp's debug view (0 normal, 1 tint by source: other eye red, own eye green,
    // fill blue; 2 the other eye's image only; 3 this eye's own last image only), afwAgree = the relative depth difference under which the two
    // sources are the same surface (then this eye's own image is shown)
    uint32_t depthW[GV_TEXCOUNT], depthH[GV_TEXCOUNT]; volatile LONG depthLayer; volatile LONG afwOn; volatile LONG afwDebug; float afwAgree;
    volatile LONG64 hostAfwWarps, hostAfwSkips;   // host: frames whose other eye was warped / could not be (no depth for the newest image)
    // v26 host: per 10 s, sampled output pixels (1 in 16 x 16) taken from the other eye's image / this eye's own image / the background fill
    volatile LONG64 hostAfwPxOther, hostAfwPxOwn, hostAfwPxFill;
    // v27 (0.22.58 / host 0.18.4, docs/AFW_REVIEW_0_22_56.md 2.2): host -> game, +1 for every pose packet the host publishes (one per xrWaitFrame),
    // written inside poseSeq - the headset frame's ticket. The game copies the packet's number into the GvSlot (ticket) of the image rendered with it,
    // so the host can tell a missed headset frame (the ticket jumped) from a timed-out wait (the same ticket twice) and how old an image is when shown
    volatile LONG poseFrame;
    // v30 (0.22.108 / host 0.18.27): the other eye's layer. layerOn = 1: the layer images of this texture generation exist (game: afw_other_trans /
    // afw_near_pass 1); layer[] = the last GV_LAYCOUNT published (game -> host, each its own seqlock); host -> game: counts (diagnostics)
    volatile LONG layerOn;
    GvLayer layer[GV_LAYCOUNT];
    volatile LONG64 hostLayerDone, hostLayerMiss, hostLayerStale;
    // v31 (0.22.157 / host 0.18.32, docs/STEREO_MASTER_PLAN.md W2): game -> host. mvOn = 1: one R16G16_FLOAT image per eye image of this generation
    // (Local\GoTVR_<pid>_g<gen>_mv<i>) holds the game's motion vectors of that render (this - previous, UV, v down; top-left mvW x mvH, the depth's
    // size), mvFrame[i] = the frame tag of the image they belong to (== depthFrame when sent), mvSpan = the ticks they span (afw_temporal)
    volatile LONG mvOn; uint32_t mvW[GV_TEXCOUNT], mvH[GV_TEXCOUNT], mvFrame[GV_TEXCOUNT]; uint32_t mvFmt, mvSpan;
    GvSlotX slotX[2][3];   // v32 R3-2: per GvSlot (same indices), under that slot's seqlock
    volatile LONG nativeFgPace; // 0 off, 1 ticket pacing, 2 known 2x ticket pacing with stable display-rate floor
    alignas(8) volatile LONG64 imageLease[GV_TEXCOUNT + GV_LAYCOUNT]; // v36: borrowed until consumer GPU completion
    volatile LONG renderEpoch; uint32_t slotEpoch[2][3]; uint32_t handStill; // v37: capture-time camera/mode identity, under each slot seqlock
    // Under the corresponding wui[].seq; appended to preserve old field offsets.
    // worldMask identifies entries expressed in this captured game-world anchor.
    struct WuiSpace { uint32_t frame,epoch,valid,worldMask; float origin[3],basis[9]; };
    WuiSpace wuiSpace[GV_UITEX];
    uint32_t ovActivity; // v41 activity under ovSeq, low byte kind, bit 8 reversed bamboo row
    volatile LONG sceneFadeRequest,sceneFadeBlack,sceneFadeApplied; // v42 transition handshake
    alignas(8) volatile LONG64 nativeFgAccepted; // v43 epoch/frame pair, host acknowledges queued copies/guides
    // v44: measured XR refresh; optical 0 inactive, 1 active/unknown,
    // 2..4 configured factor (not proof of runtime delivery or loop-rate guesses).
    volatile LONG displayRefreshMilliHz, opticalFgMultiplier;
    // v47: captured LOCAL origin, under the corresponding slot/wui/uiPose/arm seqlock.
    uint32_t slotLocalOrigin[2][3], wuiLocalOrigin[GV_UITEX], uiPanelLocalOrigin, armLocalOrigin;
    // v48: game-thread-only presentation bridge; never changes image/guide identity.
    alignas(8) volatile LONG presentationSeq;
    presentation_transition::Record presentationTransition;
    // v49: uptime of the original request. Read with amplitude/duration under this hand's sequence.
    struct PulseClock { volatile LONG sequence; uint32_t issuedMs; } pulseClock[2];
    // v50: uptime of the last focused user-0 read, independent of the render heartbeat.
    alignas(8) volatile LONG64 padPollMs;
    // v51: confirmed environmental blade impact, no combat/native callback.
    alignas(8) volatile LONG worldSparkSeq;
    world_spark_event::Event worldSpark;
    volatile LONG promptSeq; // v52, written only on changes to the effective XR bindings.
    vrprompt::Map controllerPrompts;
    vrprompt::Localized controllerPromptNames;
    alignas(8) volatile LONG wipeDropletSeq;
    // Host capability/request in the former alignment hole. Zero = legacy
    // always-on publication. No existing field or v53 mapping size changes.
    volatile LONG motionRequest;
    world_spark_event::Event wipeDroplet;

    // Guarded by the corresponding slot[e][b].seq, like slotX.
    GvSurface surface[2][3];

    // Single simulation writer. A cut can follow a crawler strike before
    // its burst expires. Neither may replace a shield spark or a blade wipe.
    alignas(8) volatile LONG combatBloodSeq;
    volatile LONG combatBloodUntilMs; // low 32 bits, fast rejection only
    world_spark_event::Event combatBlood[GV_COMBAT_BLOOD];

    GvBladePath bladeHistory;
};
// Host writer inside poseSeq, immediately after the matching input commit.
// A reset discards the contiguous run without touching the write serial.
// Ignore old array entries outside [sequence-count, sequence).
inline void gvPublishBladeSample(GvShared& shared,bool tracked,uint32_t epoch,uint32_t center){
    auto& ring=shared.bladeHistory;
    const auto pose=[](const GvPose& p){
        float n=0;
        for(float x:p.q)n+=x*x;
        for(float x:p.p)if(!(fabsf(x)<10000.f))return false;
        return n>.98f && n<1.02f;
    };
    const auto live=[&](const GvHand& h){
        // Require a real position, actively tracked grip and active squeeze.
        // An inferred aim ray is never substituted for an occluded hand.
        if((h.poseValid&21u)!=21u || !pose(h.grip) || !(h.squeeze>=0 && h.squeeze<=1))return false;
        float d=0;
        for(int i=0;i<3;i++){float x=h.grip.p[i]-shared.head.p[i];d+=x*x;}
        return d<=2.5f*2.5f; // impossible controller jumps, independent of playspace origin
    };
    const auto& right=shared.hand[1];
    const auto& left=shared.hand[0];
    if(!tracked || !shared.poseValid || !shared.inActive || shared.inTime<=0 ||
       shared.inTime!=shared.displayTime || epoch!=uint32_t(shared.renderEpoch) ||
       center!=uint32_t(shared.theaterRecenter) || !pose(shared.head) ||
       !live(right) || !(right.trigger>=0 && right.trigger<=1)){
        ring.count=0;return;
    }
    GvBladeSample x{};
    x.time=shared.inTime;x.head=shared.head;
    x.origin=uint32_t(shared.hostRecenterSeq);x.epoch=epoch;x.center=center;
    x.flags=GV_BLADE_VALID|GV_BLADE_RIGHT;
    x.grip[1]=right.grip;x.squeeze[1]=right.squeeze;x.trigger=right.trigger;
    if(live(left)){
        x.flags|=GV_BLADE_LEFT;
        x.grip[0]=left.grip;x.squeeze[0]=left.squeeze;
    }
    if(ring.count){
        const auto& last=ring.poses[(ring.sequence-1u)%GV_BLADE_HISTORY];
        if(x.time<=last.time){
            // Turbo may republish the very same prediction. Different
            // data for one instant is ambiguous, never a second motion.
            if(x.time!=last.time || memcmp(&x,&last,sizeof x))ring.count=0;
            return;
        }
        if(x.origin!=last.origin || x.epoch!=last.epoch || x.center!=last.center ||
           x.flags!=last.flags || x.time-last.time>60000000)ring.count=0;
    }
    ring.poses[ring.sequence%GV_BLADE_HISTORY]=x;
    ++ring.sequence;
    if(ring.count<GV_BLADE_HISTORY)++ring.count;
}

// v30: the old fields keep their v29 offsets (host and DLL ship together, but a reordered field would still be read wrong by a stale tool)
#ifndef GV_NO_LAYOUT_ASSERT
static_assert(offsetof(GvShared,combatBloodSeq)==9920 && offsetof(GvShared,bladeHistory)==10096,
              "v56 appends after the entire v55 event queue");
static_assert(sizeof(GvBladeSample)==120 && offsetof(GvBladeSample,flags)==104 &&
              sizeof(GvBladePath)==7688 && sizeof(GvShared)==17784,"v56 blade path ABI");
static_assert(offsetof(GvShared,uiOk)==1328 && offsetof(GvShared,uiPanelSerial)==1332 &&
              offsetof(GvShared,uiFollowLimit)==1333 && offsetof(GvShared,uiFollowRate32)==1334 &&
              offsetof(GvShared,hostUi)==1336,
              "AFW panel command must fit the existing alignment gap");
static_assert(offsetof(GvSlot,uiAccess)==12 && offsetof(GvSlot,fence)==16 &&
              offsetof(GvSlot,frame)==24 && sizeof(GvSlot)==96,"v53 HUD ownership must fit the existing alignment gap");
static_assert(offsetof(GvShared,presentationSeq)==6640 && offsetof(GvShared,presentationTransition)==6648 && offsetof(GvShared,pulseClock)==6688 && offsetof(GvShared,padPollMs)==6704,"shared presentation and pulse offsets changed");
static_assert(offsetof(GvShared,worldSparkSeq)==6712&&offsetof(GvShared,worldSpark)==6720,"v51 append-only spark event");
static_assert(offsetof(GvShared,promptSeq)==6776 && offsetof(GvShared,controllerPrompts)==6780,"v52 controller prompts must append after v51");
static_assert(offsetof(GvShared,slotLocalOrigin)==offsetof(GvShared,opticalFgMultiplier)+sizeof(LONG),"origin fields must be appended");
static_assert(sizeof(((GvShared*)0)->slotLocalOrigin)==24 && sizeof(((GvShared*)0)->wuiLocalOrigin)==12,"v47 origin array sizes changed");
static_assert(offsetof(GvShared,wuiLocalOrigin)==offsetof(GvShared,slotLocalOrigin)+24 && offsetof(GvShared,uiPanelLocalOrigin)==offsetof(GvShared,slotLocalOrigin)+36 && offsetof(GvShared,armLocalOrigin)==offsetof(GvShared,slotLocalOrigin)+40,"v47 origin offsets changed");
static_assert(offsetof(GvShared, version) == 4 && offsetof(GvShared, poseSeq) == 204 && offsetof(GvShared, texGen) == 336 && offsetof(GvShared, slot) == 368, "GvShared v29 head moved");
static_assert(offsetof(GvShared, ui) == 1024 && offsetof(GvShared, inSeq) == 1424 && offsetof(GvShared, depthOn) == 2192 && offsetof(GvShared, wui) == 2264, "GvShared v29 middle moved");
static_assert(offsetof(GvShared, depthW) == 4636 && offsetof(GvShared, afwOn) == 4688 && offsetof(GvShared, hostAfwWarps) == 4704 && offsetof(GvShared, poseFrame) == 4744 && sizeof(GvSlot) == 96, "GvShared v29 tail moved");
static_assert(offsetof(GvShared, layerOn) >= 4748 && offsetof(GvShared, layer) % 8 == 0 && sizeof(GvLayer) % 8 == 0, "GvShared v30 layer block");
#endif

// The optional display overlays (hud_katana_v2, hud_ranged_v2, hud_sight_v2). This
// tail follows the last byte of GvShared in the same mapping and has its own magic,
// version and size. GvShared keeps version 56 and every offset, so nothing that reads
// it can tell the tail exists. The game fills the header only with an overlay turned
// on. A host that finds any other header draws no overlay and changes nothing else.
// Later additions go at the end, with a new GV_DISPLAY_VERSION on both sides.
static constexpr uint32_t GV_DISPLAY_MAGIC = 0x44565447u; /* 'GTVD' */
static constexpr uint32_t GV_DISPLAY_VERSION = 1u;
static constexpr uint32_t GV_DISPLAY_IMAGES = 16u;
enum : uint32_t {
    GV_DISPLAY_BLADE = 1u,   // guard / tip: the drawn blade in this image
    GV_DISPLAY_BOW   = 2u,   // bowHand / bowDirection: the bow or blowgun aim in this image
    GV_DISPLAY_DRAWN = 4u,   // an arrow is on the string and drawn far enough to be shot
    GV_DISPLAY_TUBE  = 8u    // the blowgun, whose flight is not measured
};
// One published eye image, found by its fence. The points are in the LOCAL space of
// that image's own raw pose. Both eyes of a same-frame pair share a record.
struct GvDisplayImage {
    volatile LONG seq;
    uint32_t mask;
    uint64_t fence;
    uint32_t generation, frame, epoch, localOrigin;
    float guard[3], tip[3];
    float bowHand[3], bowDirection[3];
    float bowPower;          // launch speed at this draw as a fraction of a full draw's
    float bowZeroM;          // bow_zero_m; 0 = the game chooses the distance
    float arrowZeroM;        // what an arrow let go at this draw is sighted in at: bow_zero_m at full draw, nearer at partial draw
    uint32_t reserved;
};
struct GvDisplayItem { int32_t kind, count, capacity; };   // count or capacity -1 = unknown
struct GvDisplayStatus {
    volatile LONG seq;
    uint32_t stampMs;        // GetTickCount64, low 32 bits
    int32_t stance;          // stn::Stance, -1 = unknown
    GvDisplayItem item[2];   // the hip's quick throw, the pouch's selection
};
struct GvDisplayTail {
    uint32_t magic, version, bytes, reserved;
    GvDisplayImage image[GV_DISPLAY_IMAGES];
    GvDisplayStatus status;
};
struct GvSharedBlock { GvShared base; GvDisplayTail display; };
static_assert(sizeof(GvDisplayImage)==96 && offsetof(GvDisplayImage,fence)==8 && sizeof(GvDisplayStatus)==36 &&
              offsetof(GvDisplayTail,image)==16 && offsetof(GvDisplayTail,status)==16+96*GV_DISPLAY_IMAGES,"display tail v1");
static_assert(offsetof(GvSharedBlock,display)==sizeof(GvShared),"the display tail must follow the whole shared block");
static inline bool gvDisplayReady(const GvDisplayTail *t) {
    return t && t->magic==GV_DISPLAY_MAGIC && t->version==GV_DISPLAY_VERSION && t->bytes==sizeof(GvDisplayTail);
}
// 0.22.58 / host 0.18.4 (docs/AFW_REVIEW_0_22_56.md 2.1): GvShared::depthLayer - bit 0 = xr_depth_layer (every image's depth to the runtime), bit 1 =
// vr_afw (the depth layer for AFW frames: without it the runtime's timewarp is rotation-only on AFW frames and the W1 wobble returns)
static inline long gvDepthLayerBits(int xrDepthLayer, int vrAfw) { return (xrDepthLayer ? 1L : 0L) | (vrAfw ? 2L : 0L); }
static inline bool gvDepthChains(long bits) { return (bits & 3) != 0; }   // the host makes the depth swapchains
static inline bool gvDepthSame(long bits) { return (bits & 1) != 0; }     // ... and also sends depth with non-AFW images
// 0.22.28 the attack flash's side on the head-locked vignette image (u right, v down): ahead = top, left = left, behind = bottom
static inline void gvAtkDirVec(float relDeg, float *du, float *dv) { const float r = relDeg * 0.0174532925f; *du = -sinf(r); *dv = -cosf(r); }

// head-locked HUD quad / world-locked panel / v9 FULL: the UI covers the whole view of each eye exactly like on the monitor
// (cinematics: letterbox bars, fades and subtitles at the screen edges) - one quad per eye on the frustum its image used
enum : uint32_t { GV_UI_HEAD = 1u, GV_UI_WORLD = 2u, GV_UI_FULL = 4u, GV_UI_NOPANEL = 8u, GV_UI_INTACT = 32u, GV_UI_SUBS = 16u /* 29 Nov: the game's subtitles are in this HUD image - the host neither cuts the wrist rectangle out of the panel nor shows it on the wrist (an older host ignores the bit) */ };   // 0.22.34 / host 0.16.8 NOPANEL: the panel itself not shown (its world-space pieces are)

// Older hosts still see WORLD | INTACT and keep the entire choice panel.
static constexpr uint32_t GV_UI_HAIKU = 64u, GV_UI_SPRING = 128u;
static constexpr uint32_t GV_UI_ACTIVITY = GV_UI_HAIKU | GV_UI_SPRING;
// A theatre-off pause menu in AFW still needs its opaque black pixels.
// Older hosts ignore this hint but honour INTACT. No layout change.
static constexpr uint32_t GV_UI_AFW_PAUSE = 256u;

// The room panel can still carry a letterboxed scene in first person. Its
// extraction policy belongs to this exact image, including between subtitle
// lines. Keep the slot layout and original HEAD / WORLD / FULL semantics.
static constexpr uint32_t gvUiPublishFlags(uint32_t flags, bool intact) {
    return intact && (flags & (GV_UI_HEAD | GV_UI_WORLD))
        ? (flags & ~GV_UI_NOPANEL) | GV_UI_INTACT : flags;
}

// v23: a GetTickCount64 stamp (low 32 bits, 0 = never) written by one process and read by the other is "fresh" while under ms old (wraps cleanly)
static inline bool gvTickFresh(LONG stamp, uint32_t now, uint32_t ms) { return stamp != 0 && (uint32_t)(now - (uint32_t)stamp) < ms; }

// seqlock helpers (single writer per field group)
static inline void gvWriteBegin(volatile LONG *s) { InterlockedIncrement(s); MemoryBarrier(); }
static inline void gvWriteEnd(volatile LONG *s) { MemoryBarrier(); InterlockedIncrement(s); }
// Keep the unique event ID, monotonic timestamps and shared layout unchanged.
// The sign bit in a completed pulse write flags a fresh environmental tap.
// Legacy readers already compare the whole even sequence and ignore its sign.
// Bit 30 marks a confirmed damage cue. It was already excluded from the
// counter. Older hosts continue to read an even sequence and the same fields.
static inline void gvPulseWriteEnd(volatile LONG *s,bool freshContact,bool confirmedHit=false) {
    const uint32_t finished=((uint32_t(*s)+1u)&0x3ffffffeu)|
        (confirmedHit?0x40000000u:freshContact?0x80000000u:0);
    MemoryBarrier();InterlockedExchange(s,(LONG)finished);
}
template <class F> static inline bool gvRead(volatile LONG *s, F copy) {
    for (int i = 0; i < 8; i++) {
        LONG a = *s; if (a & 1) { YieldProcessor(); continue; }
        MemoryBarrier(); copy(); MemoryBarrier();
        if (*s == a) return true;
    }
    return false;
}

// 0.22.91 (review BOMB_MODELS 6.3, the layer budget): which published world-UI elements get one of the AVAIL quad layers left. Kinds 6 / 7 (the bow's
// HUD panels, a 0.5 mm quad only so the panel is cut) and 8-10 drawn with no size get none. When there are more than AVAIL, the FARTHEST health
// bars / awareness markers (kinds 2 / 3) go first, then the last in the published order (prompts, bars, markers, icons, then the bow / arc).
// Out: the indices kept, in published order; *cut = how many were left out for want of layers.
static inline uint32_t gvWuiPick(const GvShared::Wui *e, uint32_t n, const float eye[3], uint32_t avail, uint32_t *idx, uint32_t *cut, bool keepCursor=false) {
    uint32_t k = 0; *cut = 0; bool keep[GV_WUI_N];
    for (uint32_t i = 0; i < n && i < GV_WUI_N; i++) { keep[i] = !(e[i].size[0] < 0.001f || e[i].size[1] < 0.001f); if (keep[i]) k++; }
    while (k > avail) { int drop = -1; float fd = -1.0f;
        for (uint32_t i = 0; i < n && i < GV_WUI_N; i++) if (keep[i] && (e[i].kind == 2 || e[i].kind == 3)) { const float dx = e[i].pos[0] - eye[0], dy = e[i].pos[1] - eye[1], dz = e[i].pos[2] - eye[2], d = dx * dx + dy * dy + dz * dz; if (d > fd) { fd = d; drop = (int)i; } }
        // AFW can have no backing panel. In a crowd preserve the visible
        // cursor, its companion and the endpoint before ordinary markers.
        if(drop<0 && keepCursor)for(int i=(int)(n<GV_WUI_N?n:GV_WUI_N)-1;i>=0;--i){
            const auto kind=e[i].kind;
            if(keep[i] && kind!=GV_WUI_INVESTIGATE && kind!=4 && kind!=5 && kind!=9 && kind!=10){
                drop=i;break;
            }
        }
        // The active investigation contains the prompt and any overlapping marker pixels.
        if (drop < 0) for (int i = (int)(n < GV_WUI_N ? n : GV_WUI_N) - 1; i >= 0; i--) if (keep[i] && e[i].kind != GV_WUI_INVESTIGATE) { drop = i; break; }
        if (drop < 0) for (int i = (int)(n < GV_WUI_N ? n : GV_WUI_N) - 1; i >= 0; i--) if (keep[i]) { drop = i; break; }
        if (drop < 0) break; keep[drop] = false; k--; (*cut)++; }
    uint32_t m = 0; for (uint32_t i = 0; i < n && i < GV_WUI_N; i++) if (keep[i]) idx[m++] = i; return m; }

#include "image_lease.h"
struct GvLeaseAtomic {
    volatile LONG64 *p;
    std::uint64_t load() const { return (std::uint64_t)InterlockedCompareExchange64(p,0,0); }
    bool compare_exchange_strong(std::uint64_t &expected, std::uint64_t value) {
        auto old=(std::uint64_t)InterlockedCompareExchange64(p,(LONG64)value,(LONG64)expected);
        if(old==expected) return true; expected=old; return false;
    }
};
inline void gvPublishWorldSpark(GvShared *shared,world_spark_event::Event event,uint32_t trackingOrigin){
    if(!shared)return;
    event.localOrigin=trackingOrigin;
    gvWriteBegin(&shared->worldSparkSeq);
    shared->worldSpark=event;
    gvWriteEnd(&shared->worldSparkSeq);
}
static_assert(offsetof(GvShared,wipeDropletSeq)==8608 && offsetof(GvShared,motionRequest)==8612 && offsetof(GvShared,wipeDroplet)==8616 && offsetof(GvShared,surface)==8672 &&
              offsetof(GvShared,combatBloodSeq)==8672+6*sizeof(GvSurface),
              "v53 blade wipe and v54 AFW surfaces must retain their layout");
static_assert(offsetof(GvShared,combatBlood)==9928 && offsetof(GvShared,bladeHistory)==10096,
              "v55 combat blood must follow all v54 fields");
// Use explicit signatures. An older host or unknown value retains the original copies.
static constexpr LONG GV_MOTION_DEMAND = 0x47564D01, GV_MOTION_CAPTURE = 0x47564D02;
// Resolve 3 never samples the temporal maps. Only a host that has actually
// drawn it on this texture generation can opt out of the two velocity copies.
// A resize, unknown request, or old host keeps the original publication path.
static inline LONG gvMotionForR3(LONG generation) {
    return generation>0 && generation<=0xffff ? 0x47570000L | generation : GV_MOTION_DEMAND;
}
static inline bool gvHostNeedsMotion(bool temporal, bool afw, bool guides, LONG request, LONG generation=0) {
    if (guides || !temporal) return guides;
    if (request==GV_MOTION_DEMAND) return afw;
    return request!=gvMotionForR3(generation);
}
inline void gvPublishWipeDroplets(GvShared *shared,const world_spark_event::Event &event){
    gvWriteBegin(&shared->wipeDropletSeq);
    shared->wipeDroplet=event;
    gvWriteEnd(&shared->wipeDropletSeq);
}
inline void gvPublishCombatBlood(GvShared *shared,const world_spark_event::Event &event){
    if(!shared || !event.id || !event.issuedMs)return;
    gvWriteBegin(&shared->combatBloodSeq);
    shared->combatBlood[(event.id-1)%GV_COMBAT_BLOOD]=event;
    shared->combatBloodUntilMs=LONG(event.issuedMs+world_spark_event::bloodDurationMs);
    gvWriteEnd(&shared->combatBloodSeq);
}
inline bool gvCombatBloodPending(const GvShared *shared,uint64_t now){
    // The host samples its display time before reading this field. Leave
    // room for a newer publication so an older live burst stays visible.
    // Only the full per-event 64-bit timestamps can admit a draw.
    return shared && shared->combatBloodSeq &&
           uint32_t(shared->combatBloodUntilMs)-uint32_t(now)-1u<world_spark_event::bloodDurationMs+500u;
}
struct GvWriteLease {
    GvShared *shared; int index=-1; uint32_t generation;
    explicit GvWriteLease(GvShared *s):shared(s),generation(s?(uint32_t)s->texGen:0) {}
    GvWriteLease(const GvWriteLease&)=delete;
    GvWriteLease& operator=(const GvWriteLease&)=delete;
    int reserve(uint32_t &next,int base,int count) {
        if(!shared || !generation) return -1;
        for(int i=0;i<count;i++) { int j=(int)((next+(uint32_t)i)%(uint32_t)count);
            GvLeaseAtomic a{&shared->imageLease[base+j]};
            if(image_lease::claim(a,generation,image_lease::Writer)) {
                index=base+j;next=(uint32_t)(j+1);return j;
            }
        } return -1;
    }
    ~GvWriteLease() { if(index>=0) { GvLeaseAtomic a{&shared->imageLease[index]};image_lease::release(a,generation,image_lease::Writer); } }
};
// Invalidate every alias before recording a new write. A reader that arrives
// after reservation release must see the NEW publication/fence, never old tags.
static inline void gvInvalidateImage(GvShared *s, uint32_t tex) {
    for(auto &eye:s->slot) for(auto &slot:eye) if(slot.tex==tex) {
        gvWriteBegin(&slot.seq);slot.fence=0;gvWriteEnd(&slot.seq);
    }
}
