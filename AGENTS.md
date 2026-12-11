# AGENTS.md

## Fork context (read this first)

This repository is **my fork** of [`YouBungy/GhostofTsushimaVR`](https://github.com/YouBungy/GhostofTsushimaVR).
I plan to add or change things in it, and I may submit some of those changes back to the
original project as Pull Requests.

- `origin` → my fork (`phoennx/GhostofTsushimaVR`)
- `upstream` → the original project (`YouBungy/GhostofTsushimaVR`)

This `AGENTS.md` file exists **only** on my `main` (and therefore on `all-features`). It must never
appear in a `features/*` branch or in a PR to `upstream`.

## Branch workflow (mandatory)

```text
upstream/main ──┬── features/feature-a ──┐
                ├── features/feature-b ──┼──► all-features   (branch I test on my PC)
                └── features/feature-c ──┘
main (my fork) = upstream/main + AGENTS.md ──► also merged into all-features
```

1. **One branch per change**, always named `features/<short-kebab-case-name>`.
2. **`features/*` branches start from `upstream/main`, never from my `main`.** That way they never
   contain `AGENTS.md` and can become clean PRs to the original project as they are.

   ```sh
   git fetch upstream
   git switch -c features/<name> upstream/main
   # ... commits ...
   git push -u origin features/<name>
   ```

3. **Every feature is then merged into `all-features`**, where they are all combined.
   **This is the branch I test on my PC.**

   ```sh
   git switch all-features          # first time: git switch -c all-features main
   git merge --no-ff features/<name>
   git push origin all-features
   ```

   `all-features` also contains my `main` (and therefore `AGENTS.md`). To bring in the latest
   upstream changes: `git merge upstream/main`.
4. **Never** merge `all-features` or `main` into a `features/*` branch. If a feature needs the latest
   upstream code, rebase it: `git rebase upstream/main`.
5. **Never commit code changes directly to `main` or `all-features`.** `main` only adds `AGENTS.md`
   on top of upstream (and follows upstream via `git merge upstream/main`, see below).
6. A PR to upstream goes **from `features/<name>` to `YouBungy/GhostofTsushimaVR:main`**, and only
   when I ask for it:
   `gh pr create --repo YouBungy/GhostofTsushimaVR --base main --head phoennx:features/<name>`.
7. Before pushing a feature, check that it contains nothing but that change:
   `git diff --stat upstream/main...features/<name>` (must not list `AGENTS.md`).

## Syncing with upstream (when the original project gets an update)

When `upstream/main` has new commits:

1. Fetch and review what changed:

   ```sh
   git fetch upstream
   git log --oneline main..upstream/main
   git diff --stat main...upstream/main
   ```

2. **Compare the upstream changes with my features before merging.** For each existing
   `features/*` branch (`git branch -r --list 'origin/features/*'`), check whether the upstream
   commits implement the same thing (same files/functions touched, same setting, same behavior,
   similar commit message). Useful commands:

   ```sh
   git diff --stat upstream/main...origin/features/<name>   # what my feature touches
   git log --oneline main..upstream/main -- <those files>   # upstream commits on the same files
   git cherry upstream/main origin/features/<name>          # "-" = already upstream (identical patch)
   ```

3. **Tell me explicitly** if the modder added a feature (or fix) that overlaps with one I added in
   my fork: name the `features/*` branch, the upstream commit(s), and whether my branch is now
   redundant, partially redundant or conflicting. Do not delete my branch; let me decide.
4. Merge upstream into `main`, then into `all-features`, and push both:

   ```sh
   git switch main && git merge upstream/main && git push origin main
   git switch all-features && git merge upstream/main && git push origin all-features
   ```

5. Rebase each still-relevant `features/*` branch onto the new `upstream/main`
   (`git rebase upstream/main`, then `git push --force-with-lease`), and rebuild `all-features`
   if conflicts were resolved differently. Report any conflicts you could not resolve safely.

## Project overview

GoTVR is an unofficial PC VR mod for **Ghost of Tsushima DIRECTOR'S CUT** (Steam, Windows): motion
controls, stereo rendering, full-body VRIK, and a standalone launcher.

- `mod/` — the mod, in C++17 (MinGW / llvm-mingw). Produces `xinput1_4.dll` (loaded by the game),
  `HID.DLL` (early loader) and `GoTVRHost.exe` (owns the OpenXR session outside the game process).
  Entry point: `mod/src/gotvr.cpp`, which includes many header-only modules `mod/src/*.h` / `*.inc`.
  Default settings: `mod/gotvr.ini`.
- `launcher/` — `GoTVRLauncher.exe` (C++ with a WebView2 UI in `launcher/ui/`). Sources in
  `launcher/src/`, tests in `launcher/tests/` (`*_test.cpp` and `*.cjs` scripts).
- `tools/` — Python scripts for building, checking and analysis, plus their tests (`*_test.py`).
- `test/` — small Windows harnesses (self-test / quick-test against the game executable).
- `deps/` — vendored MinHook sources and OpenXR headers.
- `DLSS/` — signed NVIDIA DLSS runtime (the only DLL allowed in the repository).
- `docs/` — `BUILDING.md` (detailed build) and `RELEASES.md` (release pipeline).

## Build

Builds never launch or install the game; every output is git-ignored.

- Mod (Windows, x64 llvm-mingw + Python 3):
  `python tools/build.py --compiler "C:/toolchains/llvm-mingw/bin"`
- Mod (Linux/WSL, MinGW-w64): `sh mod/build.sh` (or `python3 tools/build.py`)
  → `mod/build/xinput1_4.dll`, `mod/build/HID.DLL`, `mod/build/GoTVRHost.exe`
- Launcher (Windows):
  ```text
  python tools/fetch_webview2.py
  python tools/build_launcher.py --compiler "C:/toolchains/llvm-mingw/bin" --tests
  ```
- Launcher (Linux): `python tools/fetch_webview2.py && sh launcher/build.sh`
- Full release build (Linux):
  `sh tools/ci_release.sh /tmp/gotvr-work /tmp/gotvr-out build-local "$(git rev-parse HEAD)"`
- If an AFW shader changes, regenerate its bytecode on Windows with `tools/build_afw_shaders.py`.

See `docs/BUILDING.md` for options (`MH`, `OXR`, `CC`, `CXX`, `STRIP`, `--payload`, etc.).

## Testing

- Launcher tests: `python tools/build_launcher.py --compiler <llvm-mingw-bin> --tests`
  (fake game folders, isolated state, temporary registry key; game settings are untouched).
- Isolated combat checks: `python tools/build_combat_checks.py --compiler <llvm-mingw-bin> --deps deps`
- Python tool tests: `python tools/<name>_test.py` (e.g. `python tools/alpha_defaults_test.py`).
- Game-backed quick tests (optional, Wine + `GOTVR_TEST_GAME_EXE`): `sh tools/qt.sh <tests>`.
- Never launch the game, a simulator or a VR session unless I explicitly ask: real testing is done
  by me, on my PC, with the `all-features` branch.
- When you drive the game yourself and need me (a question, a decision, an action on the headset),
  first bring the T3 Code window (process `T3 Code (Beta)`, local helper `build/autotest/focus_t3.ps1`)
  to the foreground: the game window has the focus while you send it keys, so I would not see your
  message otherwise.
- On Windows, `python3` may resolve to the Microsoft Store alias. If a script fails with
  "Python was not found", set `PYTHON` to a real interpreter (e.g. `PYTHON=python sh tools/check_publish.sh --all`).

### Launching the game yourself (when I ask for it, e.g. for performance tests)

The game folder is `gameDir` in `%LOCALAPPDATA%\GoTVR\Launcher\launcher.json`; the mod's files and logs
are in its `GoTVR\` subfolder (`gotvr.ini`, `gotvr.log`, `host.log`). Install the build you want to test
there first (keep a backup of the files you replace).

1. **Headset**: the OpenXR runtime is Virtual Desktop (Quest 3). VD must be running on the headset and
   connected, otherwise `host.log` shows `xrGetSystem -> XR_ERROR_FORM_FACTOR_UNAVAILABLE` / "waiting for
   headset" and the game only runs flat. If so, ask me (see the T3 Code rule above).
2. **Launch** like the launcher does: `Start-Process "steam://rungameid/2215430"`. Make sure
   `GhostOfTsushima` and `GoTVRHost` are not already running.
3. **Skip the intro**: once the game window exists, press **Esc** about once a second for ~25 s.
   The main menu then shows ~17 s after the window (~60 s without it); Esc on the main menu does nothing.
4. **Load the save**: press **Enter** ("CONTINUER" is selected by default); gameplay starts ~20 s later.
5. **Check**: `host.log` must show `system: Meta Quest 3` and `session state -> 5` (focused);
   take a screenshot of the game window to confirm where you are.

Keys must be sent as hardware scan codes (`SendInput` with `KEYEVENTF_SCANCODE`) after
`SetForegroundWindow` on the game window; the game ignores virtual-key-only input. Do not install
packages or virtual gamepads (ViGEm, vgamepad) for this. Local, git-ignored helpers in `build/autotest/`:
`launch_skip.ps1` (steps 2-5, `-NoContinue` stops at the menu), `gotkeys.ps1 -Keys Esc,Enter,wait1000
-Shot <png>` (keys + screenshot), `focus_t3.ps1`. Recreate them from these notes if they are missing.
While a test runs, the game window keeps the focus: I should not use the PC. Performance data is in
`gotvr.log` (`AFWTIME/s`, `AFWPACE/s`, `GPU LOAD` lines) and `host.log`.

### Benchmark protocol

- **Measure only the first 10 s of gameplay** after CONTINUER: a battle starts right after and makes the
  numbers random. `build/autotest/bench.ps1 -Label <name>` (launch, measure, quit) and
  `bench_parse.py <GoTVR dir> auto 10` (window = from the first stable "AFW on" second) do this;
  `bench_series.ps1` alternates builds (`build/perfopt/before|after`). Run-to-run noise is about ±3 %:
  always alternate before / after, at least 3 runs each.
- `bench_live.ps1` compares resolve-3 options in **one** session through `GoTVR\hostlive.txt`
  (`afw_live_keys=1`: `afw_resolve`, `afw_r3_grid`, `afw_r3_early_cpx` and the `afw_live_policy.h` keys).
- **Quit by killing `GoTVRHost` before the game.** A game killed under a live host is reported as a crash,
  the launcher opens on its Report page, and Steam then refuses the next launch ("no game window").
- Headless shader timing (no game): `tools/afw_thin_gpu_test.py --world-cost --baseline <old xrafw3.inc>
  --size 2208 2208`; it only times mode 0 (smooth). Mode 6 (rough depth) is closer to foliage.
- Windows' per-process GPU percentages (`GPU LOAD`, `\GPU Engine(*)`) are inflated by contention when
  the GPU is shared: use them to see who is busy, not as costs. The game runs on `graphics_1`, not `3d`.

### Performance findings (2026-12-11, RTX 5070 Ti, Quest 3 via VD at 120 Hz) - do not retest

Setup: `render_size=2208`, DLSS Quality preset 11 (~1472 px internal, 0.55x the 2688x2880 VD asks for),
`vr_afw=1`, resolve 3, game graphics already low (shadows / LOD / fog 1). The owner keeps **120 Hz**
(do not propose 90 Hz again). At 120 Hz the GPU is saturated: the game renders ~90 eye images/s at
the start of gameplay (77-83 later in battle), so 20-40 % of headset frames get no new image.
The blur is mostly the low internal resolution; NIS sharpening is already at 100 %.

| Tested | Result |
|---|---|
| `features/afw-warp-reuse` (warp cache hit on frames without a new image) | **kept**: 90.3 -> 98.8 renders/s, missed frames 30 -> 23 % (3 + 3 runs) |
| `features/afw-r3-thin-line` (headless) | bit-exact, rough depth 2.3 -> 1.6 ms; small share in game |
| `afw_r3_thin_world 0` (hostlive) | warp -0.6 ms (of ~1.9-2.3); quality risk on thin things, owner's call |
| `afw_r3_edge_refine 0` | warp -0.35 ms; quality risk |
| `afw_r3_grid 4` | seeds 0.30 -> 0.18 ms only |
| `afw_r3_world_detail 0`, `afw_r3_rescue_miss_only 1` | no measurable gain |
| `afw_resolve 1` | warp ~0.8-1.0 ms, renders 80 -> 104/s in one session; older quality, owner's call |
| `afw_depth_layer=0` + `xr_depth_layer=0` | no gain (98.5 vs 98.8) - keep the depth layer |
| Game window small (480x300) / minimized | no gain / minimized pauses the game (DWM's ~29 % is contention, not cost) |
| Half-size resolve 3 decisions (`afw-r3-half-res`, earlier) | slower (resolve ~3.2 ms): reverted |

Remaining costs and ideas not tried: the thin-world rescue is still ~55 % of the resolve 3 shader on
rough depth (a precomputed per-source "thin texel" mask could skip it exactly); VD Streamer itself
uses ~45 % compute + 32 % 3D + encode at its 2688x2880 quality (a lower VD quality is untested,
set on the headset by the owner); Steam's friends window and T3 Code take ~5 % GPU each.

### Native stereo findings (2026-12-11, same PC, VD at 90 Hz) - do not retest

Setup: `xr=4`, `vr_same_frame=1`, `vr_afw=0`, `render_size=2208`, DLSS Quality preset 11. The game makes
~75 pairs/s for 90 headset frames/s (~17 % of headset frames repeat the last pair).

- **CPU-bound, not GPU-bound**: `render_size=1600` (about half the pixels) only gives 75 -> 81 pairs/s.
- **The game's own frame is the limit**: the game thread runs a full tick per eye; ~41 % of its time
  is waits on the game's own job groups (exe+0x577699 frame slot, the frame-end job wait in both renders,
  ~1 ms each), ~18 % in the GPU driver (the game's own command recording), ~30 % game code. The 7
  workers are ~80 % idle (a serial job chain). Game-thread time the mod frees turns into waiting.
- **Mod overhead on the game thread** was ~5.5 %, now ~2.5-3.5 % (`features/native-stereo-cpu-trim`).
  The `occlights` table read the engine's light lists from write-combined GPU upload memory (~0.2 ms a
  render), and the research batch census ran on every draw batch. Result over 4 + 4 alternated runs:
  pairs/s unchanged (75.5 -> 75.7, noise), worst gap between images 17.9 -> 14.1 ms, per-second max gap
  11.4 -> 10.2 ms (better in 4/4). What is left: memory checks (`readable` + ~150 safe-copy faults/s
  through the exception dispatcher, ~3 %), `z0::hPEInner` ~0.9 %.
- Where the game thread's time goes (census=1, `Z0STEP/10s`): the right render ~6.2 ms a pair, of it step 42
  (0x59FA60, the main view's passes) 3.6 ms. Blocked ~3.2 ms a tick: ~1.9 ms job-group waits (exe+0x577699) and
  ~1.3 ms a **GPU fence wait** (exe+0x4F9B6E: SetEventOnCompletion + WaitForSingleObject). The CPU and the GPU
  take turns being the limit (two eye-frames in flight), so CPU time saved alone becomes waiting.
- Live A/B in one session (`live_ab.ps1`, 5 x 12 s windows each, ~72 pairs/s in a fight): `near.txt
  shadowowner 1` no gain (71.9 vs 71.8); `perf.txt lod 0.75` +1.6 % (73.0) - not worth the LOD loss.
- Bigger gains would mean skipping more of the game's right-eye work (quality risk, owner's call) or
  less GPU work that does not scale with resolution (DLSS output, shadows, VD's encode on the same GPU).
- `near.txt gputime 1` (GPU pass timer) crashed the game in `sl.dlss_g.dll` once, ~8 s after it was
  turned on: do not use it for benchmarks.
- Tools (local, `build/autotest/`): `bench_native.ps1 -Label <n> -Build <dir> [-IniSet k=v]` (installs
  a build + the saved `bench/gotvr.ini.native-user`, measures the first 10 s), `bench_native_series.ps1`
  (alternates `build/perfopt/na|nb`), `bench_native_parse.py`, `live_ab.ps1` + `live_ab_parse.py` (live variants in one session),
  `prof_native.ps1` (`near.txt modprof 1`,
  the sampling profiler; resolve GoTVR offsets with `nm` on the same build). PowerShell 5's `Tee-Object`
  writes UTF-16: re-run the parser on the saved logs to read the JSON.

## Code style

**Code must be simple and optimized.** Prefer the smallest, most readable change that solves the
problem; no speculative abstractions, no dead code, no unnecessary allocations or work in hot paths
(per-frame rendering, input, hooks). This is a real-time VR mod: frame time matters.

- C++17 without exceptions or RTTI (`-fno-exceptions -fno-rtti`), built with `-Wall`: do not
  introduce new warnings.
- Follow the existing style: header-only modules in `mod/src/`, short comments explaining the *why*
  (addresses, referenced bugs), fail-closed behavior (unknown game build → pure XInput passthrough,
  no hooks).
- Line endings: `*.sh`, `*.py`, `*.yml` use LF. `mod/gotvr.ini` and
  `launcher/ui/defaults/owner-defaults.ini` use **CRLF, byte for byte** (the launcher checks their
  SHA-256 in `launcher/src/services.h`): any change to these files must update the matching hash.
- Keep changes minimal and focused: each feature must stay a readable PR for the upstream maintainer.

## Publication and security

- The repository has a publication guard: `sh tools/check_publish.sh --all` (stage new files
  first). Install the pre-push hook with `sh tools/install_hooks.sh`.
- The guard rejects binaries (`.dll`, `.exe`, `.zip`, `.log`, ...), unapproved images, `*HANDOFF*`
  files, email addresses and personal Windows paths (user profile folder, Steam library). Never
  write a personal local path or an email address in tracked files.
- Never commit executables, game DLLs, captures or logs.
- `launcher/src/update.h` (`update::kRepo`) points to `YouBungy/GhostofTsushimaVR`: do not change
  it in a `features/*` branch meant for a PR.

## CI / releases

- `.github/workflows/release.yml` builds and **publishes a release** on every push to `main` that
  touches the mod, the launcher or the build (changes limited to `docs/` / `*.md` are ignored).
- On my fork, do not trigger releases (no manual workflow runs, no code of my own pushed to `main`).
  Pushes to `features/*` and `all-features` do not trigger this workflow.

## Commits and Pull Requests

- Commit messages in English, imperative mood, describing behavior (matching upstream style,
  e.g. "Keep GPU crash tracing buildable with older MinGW SDKs").
- Before a PR: mod and launcher build cleanly, relevant tests pass, `sh tools/check_publish.sh --all`
  passes, and the diff against `upstream/main` contains only the feature.
- Do not open a PR to upstream without my explicit request.
