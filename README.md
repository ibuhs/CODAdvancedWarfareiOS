# CODAdvancedWarfareiOS

**Call of Duty: Advanced Warfare for Xbox 360, statically recompiled to native ARM64 for iOS with direct Metal rendering.**

ReXGlue translates the game's executable. The app reads levels, movies and sound from the player's own disc images. This repository contains the build scripts, host code and patches. Keep the images, generated sources, compiled app, signing material and shader recordings private.

The game is also in [Xenith](https://github.com/ibuhs/Xenith), one app for all of these ports.

## Contents

[Status](#status) · [How it works](#how-it-works) · [What you need](#what-you-need) · [Build](#build) · [Install and run](#install-and-run) · [Controls](#controls-hud-and-settings) · [Performance](#performance) · [Technical notes](#technical-notes) · [Repository layout](#repository-layout) · [License](#license)

## Status

| Area | Observed behavior |
| --- | --- |
| macOS | Title, first-run settings, menus, New Game, the drop pod and the first mission in Seoul, a failed quick-time prompt, Last Checkpoint, Restart Mission and Resume Game after a restart. All 15 other campaign maps were opened with the engine's own `map` command and played by script for about 3 minutes each in one 65-minute session. The renderer paused and resumed |
| iPhone (Duo, own app) | Version 3: 11.5 minutes of play at 60 FPS, with two trips out of the app and back. Version 2: 15 minutes from the title into the first mission in Seoul, with two trips out of the app and back. Version 1 ended itself near the end of the first launch's shader build (see [The hang watchdog](#the-hang-watchdog)) |
| Multiplayer and Exo Survival | Not supported. They are a separate executable on the disc (`default_mp.xex`); choosing either closes the game |
| Install disc | Its two packages are installed by the app at the first launch. Xenith's import takes the game disc and cuts both packages out of the install disc |
| Xenith on macOS | Started twice in one process with Assassin's Creed III in between. Each start returned to the library |
| Disc | The executables' hashes verified |

### Known issues

- The first launch on the Mac ended once without a crash report or error line, while the first mission restarted after a failed prompt. The same failure, Last Checkpoint and Restart Mission did not end the game afterwards. The cause is not known.
- No mission has been played to its end. The scripted play reached the first minutes of each map, so the recorded shaders cover those parts.

## How it works

```mermaid
flowchart LR
  ISO[Game disc] --> V[Verify and stage]
  V --> X[default.xex]
  X --> R[ReXGlue] --> C[C++] --> A[ARM64 app]
  ISO --> A
  D2[Install disc packages] --> A
  A --> M[XeniOS Metal renderer]
```

| Component | Role |
| --- | --- |
| CPU | ReXGlue 0.13.1 translates PowerPC functions ahead of time |
| GPU | The Metal driver translates Xbox 360 shaders and records pipelines |
| System | The patched runtime handles guest memory, files, content packages and input. RemoteIO plays sound on iOS |

## What you need

Use an Apple Silicon Mac with Xcode, the iPhoneOS SDK, CMake 3.25 or later, Ninja, Python 3, the ReXGlue 0.13.1 ARM64 SDK, MoltenVK and a Release Ninja build of XeniOS. The Metal driver requires iOS 26 or later. Use your own development signing identity and provisioning profile.

You need both discs: the game disc and the install disc, whose two packages hold the campaign's texture packs and loading movies.

### Verified disc revision

| Disc | Title ID | Media ID | Version |
| --- | --- | --- | --- |
| Game disc | 41560914 | 4FA17C64 | 0.0.0.10 |
| Install disc | 41560914 | 4469A909 | 0.0.0.7 |

[disc-manifest.json](disc-manifest.json) pins the game disc's executables. [extract_install_content.py](tools/extract_install_content.py) checks each package's size and SHA-256 as it copies it.

## Build

Run from the project root. Use a private working directory under `local/`.

### 1. Translate the game code

```sh
rexglue_sdk='/path/to/extracted/rexglue-sdk'
iso='/path/to/Call of Duty Advanced Warfare.iso'
python3 stage.py "$iso"
(cd local && "$rexglue_sdk/bin/rexglue" codegen codaw_manifest.toml)
```

`stage.py` verifies the disc and extracts `default.xex`. Codegen translates the campaign executable into 224 C++ files.

### 2. Copy the install disc's packages

```sh
python3 tools/extract_install_content.py '/path/to/Call of Duty Advanced Warfare Disc 2.iso' local/hd
```

This writes `4156091407406280` (1.98 GB) and `41560914051BF3C0` (2.13 GB).

### 3. Build the iOS runtime

The released ReXGlue 0.13.1 libraries target macOS, so the runtime is built from source with the [runtime patches](runtime-patches) applied. Set `moltenvk_ios` to the full path of `static/MoltenVK.xcframework/ios-arm64/libMoltenVK.a` in the MoltenVK package.

```sh
git clone --branch v0.13.1 --recurse-submodules \
  https://github.com/rexglue/rexglue-sdk.git local/rexglue-source
for patch in runtime-patches/*.patch; do
  git -C local/rexglue-source apply "$PWD/$patch" || exit 1
done
moltenvk_ios='/path/to/ios-arm64/libMoltenVK.a'
ios_sdk=$(xcrun --sdk iphoneos --show-sdk-path)
cmake -S local/rexglue-source -B local/rexglue-source/out/build/ios-arm64 -G Ninja \
  -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphoneos \
  -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=18.0 \
  -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY -DCMAKE_MACOSX_BUNDLE=OFF \
  -DCMAKE_BUILD_TYPE=Release -DREXGLUE_BUILD_TESTS=OFF -DREXGLUE_ENABLE_TRACY=OFF \
  -DIconv_IS_BUILT_IN=OFF -DIconv_LIBRARY="$ios_sdk/usr/lib/libiconv.tbd" \
  -DREXGLUE_IOS_MOLTENVK_LIBRARY="$moltenvk_ios"
cmake --build local/rexglue-source/out/build/ios-arm64 --parallel 8 --target \
  rexapp rexxam rexxbdm rexfilesystem rexapu rexhid rexui rexgpu-xenos-vulkan \
  rexapu-sdl3 rexhid-sdl3 rexui-sdl3
```

The app expects the finished `.dylib` files in `local/rexglue-source/out/ios-arm64`.

### 4. Build the Metal driver

Build XeniOS for iOS first. The driver applies the [renderer patches](metal-driver/patches) to local copies of the affected source files. When Xcode has replaced the SDK version the XeniOS build was configured with, the scripts use the installed SDK.

```sh
XENIOS_SOURCE='/path/to/XeniOS' \
XENIOS_BUILD='/path/to/XeniOS/ios-release-build' \
REXGLUE_SDK="$rexglue_sdk" \
  metal-driver/build-ios.sh
```

The result is `local/xenios-gpu/ios/librexgpu-xenos-metal.dylib`.

### 5. Build the app

```sh
cmake -S ios-app -B local/build-ios -G Ninja \
  -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphoneos \
  -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=18.0 \
  -DCMAKE_BUILD_TYPE=Release -DREXGLUE_RECOMP_OPTIMIZATION=O1 \
  -DREXGLUE_SDK="$rexglue_sdk" -DREXGLUE_IOS_SOURCE="$PWD/local/rexglue-source" \
  -DCODAW_METAL_DRIVER="$PWD/local/xenios-gpu/ios/librexgpu-xenos-metal.dylib"
cmake --build local/build-ios --parallel 8
```

Place your own recorded `41560914.xsh` and `41560914.metal.xpso` in `local/shader-store/` before configuring to bundle them. Without recordings the app builds each pipeline on first use. See [Shader compilation](#shader-compilation).

### Windowed macOS build for testing

Build XeniOS for macOS with Ninja and LTO disabled. Set `XENIOS_SOURCE` and `XENIOS_BUILD` to the source and Mac build directories, respectively.

```sh
REXGLUE_SDK="$rexglue_sdk" sh metal-driver/build-mac.sh
cmake -S local -B local/build-mac -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES=arm64 -DREXGLUE_RECOMP_OPTIMIZATION=O1 \
  -Drexglue_DIR="$rexglue_sdk/lib/cmake/rexglue"
cmake --build local/build-mac --parallel 8
cp local/xenios-gpu/librexgpu-xenos-metal.dylib local/build-mac/
mkdir -p local/mac-run && cp -c local/hd/* local/mac-run/
local/build-mac/codaw --app.root="$PWD/local/mac-run" --title.game_root="$iso" \
  --gpu.driver=metal --apu.mute=true --ui.fullscreen=false --hid.shared_pads=true \
  --kernel.headless=true --runtime.title_memory_mb=0
```

The first launch installs the packages from the app root and deletes them there; `cp -c` makes clones, which take no extra space on APFS.

`CODAW_INPUT=<file>` attaches a scripted gamepad that plays the commands written to that file ([input_script.cpp](mac-app/input_script.cpp)). A `cmd <text>` line runs one of the engine's console commands, for example `cmd map lagos` ([game_fixes.cpp](game_fixes.cpp)).

## Install and run

Sign the libraries in `local/build-ios/codaw.app/Frameworks` first. Embed a development profile for `org.codawrecomp.ios` and sign the app with matching entitlements. Install the signed app on the provisioned device. Use Finder file sharing to put these in the app's Documents folder:

- the game disc as `Call of Duty Advanced Warfare.iso` (keep the spaces);
- the two packages from step 2, under their own names.

The first launch installs both packages, which takes about half a minute, and then deletes the copies in Documents.

## Controls, HUD and settings

Use a gamepad or the touch controls. Press Start at the title, then A. The first launch asks for brightness and the screen's safe area. In the campaign, the game shows its own prompts for quick-time actions (tap X to pull a lever, the triggers to release a harness, a right-stick click to open a hatch). The overlay includes a movable control layout, Fit and Fill modes, frame rate, memory and thermal status.

In Settings, **Frame Rate** chooses 60 FPS (the game's own) or 30 FPS, at once. At 30 the game does about half its work each second (see [Performance](#performance)), so a hot phone keeps a steady rate and stays cooler. The runtime's Frame Rate Limit is not offered: it only presented fewer pictures while the game went on making 60.

In Settings, **Background shader compilation** takes effect after fully closing and reopening the game. It defaults to off. Turning it on can reduce pauses when new effects appear, but some draws still have to wait and effects can briefly look wrong. Both modes prebuild recorded pipelines at launch.

## Performance

On an Apple Silicon Mac, muted, the game presents at 60 frames per second. In 8 minutes of scripted play in the first mission, in Seoul, 43 of 102 windows of 300 frames measured 59.9 FPS or more and 95 measured 56 or more. The lowest, 45.7 FPS, held 50 new shader builds.

A 65-minute session opened the 15 other campaign maps one after another and played each by script for about 3 minutes. Of 724 windows of 300 frames, 537 measured 59.9 FPS or more and 688 measured 55 or more. The slower windows hold the map loads and the first use of new shaders; the lowest measured 30.0 FPS. The GPU was at most 32% busy, at heat 0, and the process used at most 3.9 GB.

On the iPhone Duo, in the game's own app (version 2), one 15-minute session from the title into the first mission in Seoul, with the phone hot (heat level 2) from the start: the menus held 57.0–60.0 FPS. In 11 minutes of play, 47 of 136 windows of 300 frames measured 59.5 FPS or more, and the mean was 55.2 FPS. The 80 windows that built new shaders averaged 52.9 FPS, with pauses up to 0.9 seconds. The 56 windows without new shaders averaged 58.4, and the slowest of those, 48.7–55 FPS, had the GPU 62–65% busy while 4.1–4.2 processor cores were busy and the fast cores were held at 1.44 GHz. The process used at most 1.9 GB, with 1.5 GB left. On that launch the recorded store was built in 21.3 seconds. The session recorded 1,115 pipelines and 422 shaders that the store lacked; from version 3 the store holds 7,663 pipelines and 3,215 shaders.

Version 3, with that larger store, one 11.5-minute session at the default 60 FPS, the phone going from cool (heat level 0) to hot (level 2) after 7.5 minutes: the store was seeded in 45 ms and built in 1.2 seconds. In play, 38 of 121 windows of 300 frames measured 59.5 FPS or more, 95 measured 55 or more, and the mean was 56.8 FPS (57.4 in the 79 windows without new shaders). The lowest window measured 41.4 FPS and the longest frame took 1.1 seconds; 174 new pipelines were built during play, and the slow windows were busy scenes with the GPU up to 83% busy and 3.5–4.1 processor cores busy. The last two minutes, hot, held 59.8 FPS on average (lowest 58.4) with the GPU 38–89% busy, 1.9 cores busy and the fast cores at 2.97 GHz. The process used at most 1.9 GB, with 1.5 GB left. That session recorded 333 pipelines and 142 shaders the store lacked.

The **Frame Rate** setting was measured on the Mac, standing in the café at the start of the mission in Greece, in windows of 300 frames:

| Frame rate | GPU busy | Busy time of the game's threads |
| --- | --- | --- |
| 60 FPS | 31–36% | 118–164% of a core |
| 30 FPS (`com_maxfps 30`) | 16–17% | 65–87% of a core |
| Runtime's Frame Rate Limit at 30 | 19–33% (the game still made 60 frames a second) | 167–203% of a core |

The engine's own shadow and depth-of-field settings (`sm_enable`, `r_dof_enable`) saved about 15% of GPU time each in the same place, and are not offered.

## Technical notes

The [manifest](codaw_manifest.toml) maps the C runtime's register save and restore (`setjmp` at `0x826D7240`, `longjmp` at `0x826D6ED0`, found by their `r13` store and load, as in Call of Duty: Ghosts) and translates `vexptefp` exactly. [game_fixes.cpp](game_fixes.cpp) holds one hook, for the hang watchdog below. The hosts start it with `--runtime.title_memory_mb=0`, as Ghosts needed, and with `--kernel.headless=true`.

### The install disc

The second disc is an install disc. It holds two content packages in `content/0000000000000000/41560914/00000002/`, with the campaign's texture packs (`imagefile*.pak`) and loading movies. The game looks for them as installed content. [install_content.h](install_content.h) installs each package from the app's folder into the user's content folder at the first launch, through the runtime's content manager, and deletes the source. On the Mac this took 11.4 and 14.6 seconds.

### Leaving for Multiplayer

The main menu offers Campaign, Multiplayer and Exo Survival. The last two live in `default_mp.xex`, which this port does not translate. Choosing them makes the game end itself and ask the system to start that executable. The runtime then waits on a "Title exited" prompt, which a headless app cancels, so the picture stood still. Both hosts override `OnTitleExit` and close the game instead.

### Opening any map on the Mac

The retail executable keeps the engine's command system: `Cbuf_Execute` (`sub_8240A1F8`), which the main loop calls every frame, splits the command buffer into lines and hands each to `Cmd_ExecuteSingleCommand` (`sub_82409FD8`). The app hooks the first; on the Mac, `cmd <text>` in the input script queues lines that it runs through the second on the game's main thread. The campaign maps are `seoul`, `recovery`, `lagos`, `fusion`, `detroit`, `greece`, `betrayal`, `irons_estate`, `crash`, `lab`, `sanfran`, `sanfran_b`, `df_fly`, `captured`, `finale` and `df_baghdad`.

### The hang watchdog

The engine runs a watchdog thread (`sub_8241F040`). Every 40 seconds it checks a word that the main loop sets on each pass (`sub_8241F0E8`). If the word was not set, the watchdog suspends the game's threads and writes to address 0 on purpose, to end a hung console game with a crash report. On the iPhone the first launch builds every recorded shader before the first draw. On the Duo that held the main loop for more than 40 seconds, and the game ended near the end of the **Preparing shaders** screen. The Mac builds the same store in seconds, so it never tripped there. [game_fixes.cpp](game_fixes.cpp) replaces the thread with a copy that makes the same checks and only logs a `Watchdog:` line. On the Mac, holding the main loop for 100 seconds at the title ended the game with its own watchdog. With the copy, the same test logged the stall and the game went on at 60 FPS.

### The frame rate

The engine caps itself with `com_maxfps`, registered with 60 as its default, a range of 0 to 1000 and no cheat flag. [game_fixes.cpp](game_fixes.cpp) hooks `Cbuf_Execute` on both hosts. When the **Frame Rate** setting changes, it runs `com_maxfps 30` or `com_maxfps 60` through `Cmd_ExecuteSingleCommand`. At 30 it runs the command again every 600 frames, as a level load can set the value back. On the Mac a 30 FPS cap held through a map load and came back within 20 seconds after the value was set to 60 by hand. The engine waits 33 ms per frame, so the game shows 30.3 frames a second. `CODAW_FRAME_RATE=30` sets it on the Mac.

### Shader compilation

The app merges bundled recordings into its cache and displays **Preparing shaders** while Metal builds stored pipelines. A previously unseen shader can pause the game on first use. On macOS the store is under `~/Library/Caches/rexgpu-xenos-metal/shaders/shareable/`. Use [the merge tool](tools/merge_shader_store.py) with only this title's recordings. Keep the files private because they contain game code.

### Leaving the app

On iOS the app asks the Metal driver to finish its work and stop (`RexMetalSetPaused`) when it loses the foreground, and resumes it on return. On the Mac the scripted gamepad makes the same call: pauses of 5 s, 0.2 s, 0.1 s and 45 s each reported the GPU idle, and play went on at 60.0 FPS afterwards.

### Runtime patches

| Patch | Purpose |
| --- | --- |
| [0001](runtime-patches/0001-darwin-vm-region.patch) | Memory region queries on Darwin |
| [0002](runtime-patches/0002-ios-runtime-build.patch) | Build the runtime libraries for iPhoneOS |
| [0003](runtime-patches/0003-ios-metal-presentation.patch) | Present through the UIKit window's Metal layer |
| [0004](runtime-patches/0004-ios-guest-memory.patch) | Guest memory backing on iOS |
| [0005](runtime-patches/0005-stream-large-disc-images.patch) | Read large disc images in chunks when a whole-file mapping fails |
| [0006](runtime-patches/0006-ios-gpu-timing.patch) | GPU timing for the HUD |
| [0007](runtime-patches/0007-sdl-display-pixel-density.patch) | Selectable output pixel density |
| [0008](runtime-patches/0008-integer-resolve-destinations.patch) | Correct integer-format render-target copies |
| [0009](runtime-patches/0009-readback-size-limit.patch) | `gpu.xenos.readback_resolve_max_kb` |
| [0010](runtime-patches/0010-idle-yield-sleep.patch) | Idle workers sleep instead of spinning |
| [0011](runtime-patches/0011-guest-memory-uploads-at-submission-start.patch) | `gpu.vulkan.upload_guest_memory_at_submission_start` |
| [0012](runtime-patches/0012-pause-gpu-while-inactive.patch) | Stop GPU work while the app is not active |
| [0013](runtime-patches/0013-resolve-to-texture.patch) | `gpu.xenos.resolve_to_texture` |
| [0014](runtime-patches/0014-no-placeholder-pipelines.patch) | No render-thread stalls for shader compilation |
| [0015](runtime-patches/0015-reset-gpu-ring-on-initialization.patch) | Reset both GPU ring positions when a ring is initialized again |
| [0016](runtime-patches/0016-memexport-readback-changed-words.patch) | Copy back only the words a shader export changed |
| [0017](runtime-patches/0017-stream-large-packages.patch) | Read large STFS packages in chunks when a whole-file mapping fails |

Patches 0008, 0009 and 0011–0016 apply to the Vulkan fallback. On Metal, the app calls `RexMetalSetPaused` when it loses foreground access.

## Repository layout

| Path | Contents |
| --- | --- |
| `ios-app/`, `ios-cpu/` | UIKit host, controls, audio and CPU build |
| `mac-app/` | Windowed test host, scripted SDL gamepad and console commands |
| `metal-driver/` | Renderer adapter, patches and build scripts |
| `tools/`, `templates/` | Disc verification, package extraction, shader merging and registration template |
| `install_content.h` | Installs the install disc's packages at the first launch |
| `local/` | Ignored private build files |

## License

The runtime patches and registration template retain the [ReXGlue license](third-party/ReXGlue-LICENSE). The driver headers mirror XeniOS and Xenia interfaces and retain their [license notice](third-party/XeniOS-LICENSE). The game and its assets belong to their respective owners.
