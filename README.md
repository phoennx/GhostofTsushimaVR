<p align="center">
  <img src="docs/images/gotvr.png" width="96" alt="GoTVR">
</p>

# Ghost of Tsushima VR

[**Download GoTVR**](https://github.com/YouBungy/GhostofTsushimaVR/releases/latest) · [Discord](https://discord.gg/QJdPESdTY) · [Report a bug](https://github.com/YouBungy/GhostofTsushimaVR/issues) · [Build from source](docs/BUILDING.md)

GoTVR is an unofficial PC VR mod for **Ghost of Tsushima DIRECTOR'S CUT**. The goal is a **true-to-form VR port**, in the spirit of the official *Resident Evil* VR editions. Draw your katana from your hip, catch an incoming strike on your blade, or reach over your shoulder for an arrow.

> [!IMPORTANT]
> **Run the unmodded game once before installing GoTVR. Read the launcher's warnings before playing.** This is an alpha for single-player use only. Keep it out of Legends.

![Riding through the autumn forest at Jogaku Temple Lake in first person](docs/images/jogaku.png)

*Screenshot by LunchAndVR*

## What you can do

- **Fight as a samurai or a ghost.** Motion controls cover sword combat, standoffs, Mythic techniques and Ghost weapons. Lift the sheath from your hip, draw your katana and wipe blood off the blade on your left sleeve.
- **Shoot a bow in VR.** Reach for an arrow, nock it, draw the string and release.
- **Explore Tsushima and Iki Island.** Movement and traversal have been reworked for VR across the full story and DLC.
- **See your whole body.** Full-body VRIK follows your headset and controllers. Hands and swords collide with scenery, and a fast swing can break objects such as doors and pots.
- **Switch perspectives.** Play in first person with motion controls or in third person with gamepad-style controls.
- **Tune the experience.** The launcher includes graphics, performance, controls, comfort and gameplay settings.

Some missions still have VR-specific issues. The opening training fight against Lord Shimura uses a different combat backend and can feel less responsive than regular combat.

![A first-person duel with Yasumasa in a field of pampas grass](docs/images/duel.png)

*Screenshot by LunchAndVR*

## Install

You need the Steam version on Windows, a PC VR headset, motion controllers and an OpenXR runtime such as SteamVR or VDXR.

1. Launch the game normally, reach the main menu, then quit.
2. Choose **one** download from the [latest release](https://github.com/YouBungy/GhostofTsushimaVR/releases/latest).

   | Download | What to do |
   | --- | --- |
   | [**Launcher only**](https://github.com/YouBungy/GhostofTsushimaVR/releases/latest/download/GoTVRLauncher.exe) | Run `GoTVRLauncher.exe`, select your game folder and install. The launcher includes the mod. |
   | [**Launcher + manual install**](https://github.com/YouBungy/GhostofTsushimaVR/releases/latest/download/GoTVR-Manual.zip) | Extract the ZIP contents beside `GhostOfTsushima.exe`, then open `GoTVRLauncher.exe`. Keep your existing `GoTVR/gotvr.ini` when updating. |

3. Connect your headset and start your OpenXR runtime. Choose your combat style and VR timing difficulty, read **First steps** and start in **Native Stereo**. You can change both combat options later in **Settings → Combat**.
4. At the main menu, hold the button shown in your headset for one second (**Y** on Quest) to enter the VR tutorial.

The launcher can install WebView2 if needed. Internet access is required for that setup, updates and optional downloads. To remove GoTVR, open **Updates → Uninstall mod & launcher**.

## Combat setup

**Realism** asks you to meet the incoming weapon with your blade and move deliberately to parry. **Realism/arcade-y** keeps the more forgiving style from 0.4. The opening training fight uses its own combat system.

**VR combat timing difficulty** applies to both styles. Default keeps your current timings. Easy widens the timing windows by 25% and requires 5° less blade crossing. Hard shortens them by 20% and requires 5° more. This setting leaves the base game's difficulty alone.

## Graphics settings

Start with the shipped settings. **Make changes in the GoTVR launcher with the game closed.** If the headset goes black after a change, restart the game.

| Setting | Recommended | Why |
| --- | --- | --- |
| Rendering mode | **Native Stereo** | Best-tested image quality. Try alternate-eye rendering (AER) for performance. For AFW, try Quality first, then Balanced or Performance for more speed. |
| Display mode | **Windowed** | Lets the launcher set the headset render size. |
| Dynamic resolution | **Off** | Changing render size during play can break DLSS in VR. |
| VSync | **Off** | The headset controls frame timing. |
| Motion blur | **Off** | Reduces smearing when turning your head. |
| Ambient occlusion | **XeGTAO (experimental)** | Applies when no value is saved, including on upgrades. Switch it off if shading shows through your hands. |
| Screen-space shadows | **On** | Turning this off can bring back transparent arms. |
| Screen-space reflections | **Off** | Avoids incorrect reflections of your hands. |
| Depth of field | **Your choice** | Adjust the strength of the background blur in cutscenes. |
| Upscaling | **TAA, DLSS or FSR** | Choose in the launcher. DLSS requires an NVIDIA RTX card. |
| Graphics preset | **Custom** | Switching presets can override the settings above. |

In 0.2, open **Graphics** to select a **DLSS runtime override** and **DLSS transformer preset**. **Latest** bundles DLSS 4.5 (310.9.1). Try **Legacy** (3.7.0) if performance or image quality suffers. **Off** restores your original file. Choose DLSS as your upscaler separately to use Super Resolution. [Runtime details and licenses](DLSS/README.md)

Optional frame generation through OFXR Bridge works with Native Stereo. You can install OFXR Bridge and Cheeky Foveated DLSS from the launcher's **Updates** page.

## Controls

The launcher's **Controls** page shows your controller layout. These examples use Quest buttons.

| Action | Input |
| --- | --- |
| Move / sprint | Left stick / click left stick |
| Turn / crouch | Right stick / click right stick |
| Jump / dodge | A / B |
| Interact | Right trigger |
| Heal / item wheel | Tap X / hold X |
| Start a standoff | Press left trigger with an empty hand when the prompt appears |
| Switch perspective | Hold both controllers beside your headset and squeeze both triggers for three seconds |
| Recenter | F11 |
| Adjust hand position / rotation | F1–F3 / F4–F6. Hold Shift to reverse a step. Changes save automatically. |

![Crossed blades in the Tengu Demon duel beneath the red maples](docs/images/tengu.png)

*Screenshot by LunchAndVR*

## Report a bug

Before starting another session, open **Report a problem → Create report ZIP** in the launcher. Review the ZIP for personal information, then [open a GitHub issue](https://github.com/YouBungy/GhostofTsushimaVR/issues) with the logs, your headset and runtime, what happened, steps to reproduce it and a video if possible. If you found a fix, please share it so it can be included in the mod.

## Discord

For more information, setup help, a place to talk with other samurai or a way to send issues directly, [**join the GoTVR Discord**](https://discord.gg/QJdPESdTY).

## Credits

- **Sucker Punch Productions** for Ghost of Tsushima and **Nixxes Software** for the PC port.
- **bldbrne-vr**, **FRIK**, **BetterVR** and the **VR Modding Playbook** for full-body tracking and VR implementation references.
- **dariulone** for Cyberpunk VR contact code and **endynamoo** for collision code. Their original copyright and license notices are included.
- **[OFXR Bridge](https://github.com/tig3rmast3r/OFXR-Bridge)** and **[Cheeky Foveated DLSS](https://github.com/ClarkCheekyKent/CheekyFoveatedDLSS)** for optional rendering integrations.
- **Kenney** for Impact Sounds, **WebXR Input Profiles** for controller assets and **Shippori Mincho** for typography.
- Everyone testing across headsets, sharing recordings and tracking down bugs.

GoTVR is an independent fan project unaffiliated with Sony Interactive Entertainment, Sucker Punch Productions or Nixxes Software. You need your own copy of the game. See the [third-party notices](mod/licenses) and [source licenses](mod/src/third_party) for attribution and license terms.
