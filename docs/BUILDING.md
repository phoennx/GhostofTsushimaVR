# Building from a clean checkout

Builds do not launch or install the game. All outputs are ignored. The small MinHook
source and OpenXR headers are included under `deps/`, with their licenses. Neither
Windows game binaries nor third-party runtime programs are committed.

## Mod and host

On Windows install an x64 llvm-mingw toolchain and Python 3, then run:

```text
python tools/build.py --compiler "C:/toolchains/llvm-mingw/bin"
```

On Linux/WSL install MinGW-w64, then run:

```sh
sh mod/build.sh
# Or: python3 tools/build.py
```

Both produce `mod/build/xinput1_4.dll`, `mod/build/HID.DLL` and `mod/build/GoTVRHost.exe`. `MH` overrides
`deps/minhook`; `OXR` overrides `deps/openxr/include`. The shell build also accepts
`CC`, `CXX` and `STRIP`. The Python build accepts `--output` and compiler overrides.
Ordinary builds use the embedded AFW shader caches. After changing the shared
HLSL or the patches in `mod/src/afw_presets/`, regenerate the caches on Windows with
LLVM-MinGW and the x64 DirectX Shader Compiler (DXC 1.9.2609.5 for this cache).
Use the DXC distribution with its matching dxcompiler and dxil libraries.

```powershell
python tools/build_afw_shaders.py --compiler <path-to-clang++.exe>
python tools/build_afw_sm6.py --compiler <path-to-clang++.exe> --dxc <path-to-dxc.exe>
python tools/build_afw_presets.py --compiler <path-to-clang++.exe> --dxc <path-to-dxc.exe>
python tools/build_afw_hdr_presets.py --compiler <path-to-clang++.exe> --dxc <path-to-dxc.exe>
```

Append `--check` to each of the last three commands to compare regenerated
bytecode without writing it. The HDR generator derives all eight variants per
preset from the same sources as SDR, preserving HDR10 transfer and output handling.
The host reads `[gotvr] afw_preset` at startup. `quality` (default), `balanced`
and `performance` select siQual16, siBal18 and siPerf16 respectively. The input
signal determines which shader family to load. The launcher UI can be checked
with Playwright using `node launcher/tests/afw_preset.cjs`.

AFW checks the HLSL hash and shader model at startup. If the SM6 cache is stale,
the device lacks support, or pipeline creation fails, the host uses the SM5
vertex and pixel shaders together. No DXC installation is needed to play.

### Verify a retail update

On Windows, a developer build of the DLL with `GOTVR_SELFTEST` can validate the
actual game image and saved combat records offline. Run once per supported
executable, using your own local files.

```text
python tools/check_game_profile.py path/to/gotvr_selftest.dll path/to/GhostOfTsushima.exe --ini path/to/gotvr.ini
```

This maps the game without starting it and tests a copy of the optional INI. It
checks the executable identity, startup signatures, hook installation and removal,
and the native class used by saved combat hits. For a future Steam update,
compare code, calling conventions, data references and individual signature bytes
in both executables before adding its profile. The two supported retail hashes
are listed in [the target profile](TARGET_PROFILE.md).

## Launcher

On Windows, fetch the pinned WebView2 loader, then build the launcher and run its isolated tests.

```text
python tools/fetch_webview2.py
python tools/build_launcher.py --compiler "C:/toolchains/llvm-mingw/bin" --tests
```

For a release, build the single-file launcher - one `GoTVRLauncher.exe` with the UI, the
WebView2 loader, the mod and the Cheeky patch inside (it unpacks them on first start):

```text
python tools/build_launcher.py --compiler "C:/toolchains/llvm-mingw/bin" --payload <mod build dir> --cheeky-runtime <verified runtime> --single-exe <out>/GoTVRLauncher.exe
```

`--payload` is a directory with `xinput1_4.dll`, `HID.DLL` and `GoTVR/GoTVRHost.exe` (plus
`GoTVR/openxr_loader.dll` and `GoTVR/fonts/` when present). Attach the resulting exe to a
GitHub release; executables are never committed to the repository. Releases are normally
built and published by the workflow on every push to `main`: see `docs/RELEASES.md`
(`tools/ci_release.sh` does the whole build on Linux, including the pinned downloads).

This packages `launcher/ui/`, the current production UI. Tests use fake game folders, isolated launcher
state and a temporary test registry key; they do not change game settings.
The WebView2 setup fixture checks detection, failed installs, signature rejection
and timeout handling without installing the runtime. The launcher downloads and
installs Microsoft's signed Evergreen bootstrapper only when the runtime is missing.

Install Python 3 and MinGW-w64 (or set `CXX`/`WINDRES` to llvm-mingw equivalents).
Fetch the pinned WebView2 loader, verified against its package SHA-256:

```sh
python tools/fetch_webview2.py
sh launcher/build.sh
```

The loader is ignored, never committed. Its license remains beside it. See
`launcher/third_party/webview2/README.md`. Output is `launcher/dist/GoTVRLauncher/`.
To package a matching mod pair, set `PAYLOAD` to a directory containing
`xinput1_4.dll` and `GoTVR/GoTVRHost.exe`; optional runtime files are described in
the launcher build script. Use absolute payload paths when invoking from elsewhere.

An OpenXR loader is a runtime dependency, not a compile-time dependency: obtain an
x64 loader from the official Khronos OpenXR-SDK release/build, or your runtime's
supported distribution. Keep its license. Install it as `<GAME_DIR>/GoTVR/openxr_loader.dll`.
The user's chosen OpenXR runtime must also be installed and active. Optional Cheeky/OFXR
integrations require their own compatible runtime components; source adapters alone
are not those programs. Do not redistribute arbitrary copies from a game folder.

## Optional tests

`tools/build_combat_checks.py --compiler <llvm-mingw-bin> --deps deps` builds and runs
isolated checks without launching the game. The optional game-backed quick-test wrapper
`sh tools/qt.sh <test-names>` additionally requires Wine and `GOTVR_TEST_GAME_EXE`
set to the Windows/Wine path of an authorized local executable. It builds its own
MinHook objects and test runner. The AFW GPU harness documents its Linux/Wine dependencies
in `tools/afwscore/gpuharness.sh`; running a simulator requires separate authorization.

## Publication

Run `sh tools/check_publish.sh --all` to scan every indexed file, and
`sh tools/install_hooks.sh` to install the pre-push guard. New files must be staged
before checking. The gate checks the proposed tree, not ignored private evidence.
Old public history needs a separately approved rewrite; a clean tip does not erase it.
Publish compiled artifacts through a separately authorized GitHub Release with matching
commit identification and SHA-256 checksums, not as tracked files.

The optional `python tools/build_afw_row_checks.py --compiler <clang++.exe>`
checks wide foreground occluders against the actual AFW shader on a D3D11 GPU.
It verifies that background-only row continuation repairs otherwise black pixels,
preserves valid samples and agrees with the CPU reference. It opens no game or
VR session; it does not establish headset acceptance or game-scene performance.
