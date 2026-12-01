# Liberty Pro Max: this build, its mods and how to reinstall it

Backup of the Mac setup as it was on 2026-12-01, before everything GTA IV was
deleted from the Mac. The same guide is in the Claude doc [Liberty Pro Max: GTA IV build, mods and
reinstall guide](https://claude.ai/artifact/LeS8pYheAkBzssfeFXZXSV).

## Where the backup lives

| Repo | Branch | What it holds |
| --- | --- | --- |
| [akash-mondal/liberty-pro-max](https://github.com/akash-mondal/liberty-pro-max/tree/liberty-mac-build-2026-12-01) | `liberty-mac-build-2026-12-01` | The port with every change below, this file, `backup/` (settings, saves, helper scripts), the renderer submodule pointing at the fork |
| [akash-mondal/x86recomp](https://github.com/akash-mondal/x86recomp/tree/liberty-mac-build-2026-12-01) | `liberty-mac-build-2026-12-01` (commit 869033e) | The renderer with every change below |

Upstream: [Awis13/liberty-pro-max](https://github.com/Awis13/liberty-pro-max), [Awis13/x86recomp](https://github.com/Awis13/x86recomp). Open PRs from earlier: Auto HDR (x86recomp #29, liberty-pro-max #108).

## What this build contains

| Feature | Where | Switch (environment variable; the launcher sets most) |
| --- | --- | --- |
| First Person Overhaul port: on foot, vehicles (look, lean, g-forces, crash jolts), aiming, melee, phone, ragdoll, trains, cinematics, car exit snaps to the head bone, in-game menu (Ctrl+F5 or L3+R3) | port `src/first_person*.{cpp,mm,h}`, 4 manifest hooks | `GTAIV_FIRST_PERSON`, `GTAIV_FIRST_PERSON_VEHICLES`; settings in `first_person.ini` |
| Steam achievements (unofficial, through the Steam client) | port `src/steam_achievements.*` | `GTAIV_STEAM_ACHIEVEMENTS`, `GTAIV_STEAM_NOTIFY` |
| Mods at a game path (e.g. map `.img` archives) replace the game's file instead of being added | port `src/mods.cpp`, `src/update_folder.cpp` | always |
| Native HDR: float back buffer, FusionFix-style output, the game's bright range lifted (white 2.5x, peak 8x) | x86recomp `metal_device.mm`, `auto_hdr.h` | `RECOMP_HDR=native` (launcher HDR: "Native"), `RECOMP_HDR_BOOST`, `RECOMP_HDR_KNEE`, `RECOMP_HDR_WHITE`, `RECOMP_HDR_PEAK`, `RECOMP_HDR_LOG=1` |
| Auto HDR (subtle / balanced / vivid) | x86recomp, launcher | `RECOMP_HDR=1` |
| Soft ray-traced sun shadows (0.35 deg, 8 rays) | x86recomp `rt_shadow.mm` | `RECOMP_RT_SUN_SOFTNESS` |
| Soft lamp shadows (0.15 m, 4 rays) | x86recomp `rt_shadow.mm`, `rt_many_lights.mm` | `RECOMP_RT_LAMP_SOFTNESS` (0 = hard) |
| Lamp lighting: the two strongest lights (no random pick) and the light averaged over frames | x86recomp `rt_many_lights.mm` | `RECOMP_RT_MANY_TEMPORAL=0` turns the averaging off |
| Rough ray-traced reflections (roads, pavements), blurred by roughness | x86recomp `rt_reflection.mm` | `RECOMP_RT_REFL_ROUGH=0` off |
| Ray-traced reflections on building glass | port `src/glass_tokens.h`, `shadows_lights.cpp` | with ray tracing = reflections |
| Ray-traced bounce lighting off by default (it left moving blotches) | port `main.cpp`, `shadows_lights.cpp` | `GTAIV_RT_BOUNCE=1` back on |
| Volumetric fog applied before the upscale (no jagged sky edges) | x86recomp `metal_device.mm` | `RECOMP_FOG=` (empty) off |
| Sharpening keeps HDR highlights | x86recomp `rcas.h` | always |
| Build fix for the 26.x SDK | x86recomp `rt_denoise.mm` | always |
| MetalFX frame generation (experimental, pacing unsolved on 48 Hz-floor displays) | x86recomp `metal_device.mm` | `RECOMP_FRAME_GEN=1`, off by default |

## Mods installed

All in `~/Library/Application Support/gtaiv/drive_c/mods/`, one folder per mod (files at the same path as the game's replace them; `update/` folders are FusionFix-style update folders).

| Folder | Mod | Source | Version | Size | How installed |
| --- | --- | --- | --- | --- | --- |
| City Textures (The Wil) | HQVT City Revitalization (full, not LITE) by 00TheWil00 | [Nexus 781](https://www.nexusmods.com/gta4/mods/781?tab=files): GTXD, MANHAT, EAST, JERSEY files | 1.3 / EAST 1.31 | 9.6 GB | Unpacked the four `.rar`s, merged their `pc/` folders into one mod folder (39 `.img` archives) |
| Story Characters HD (ERDEMMods) | GTA 4 All Story Mod Characters Upscaled | [Nexus 674](https://www.nexusmods.com/gta4/mods/674) | 2.0.1 | 2.5 GB | `pc/` folder copied (componentpeds.img, cutsprops.img) |
| Niko HD (ERDEMMods) | Niko Upscaled | [Nexus 658](https://www.nexusmods.com/gta4/mods/658) | 2.0.0 | 142 MB | `pc/` folder (playerped.rpf) |
| Various Fixes | GTAIV.EFLC.Various.Fixes | [GitHub releases](https://github.com/valentyn-l/GTAIV.EFLC.Various.Fixes/releases) | 2.5 | 2.1 GB | `update/` folder copied |
| Radio Restoration | Radio Restoration (GTA Downgraders) | [GitHub iv-latest](https://github.com/Tomasak/GTA-Downgraders/releases/tag/iv-latest) (Radio.Restoration.Mod.23-05-2025.rar) | 23-05-2025 | 1.1 GB | Built as a mod with the port's playlist support (`backup/tools/radiotool.swift`) |
| HD Misc | Higher Resolution Miscellaneous Pack (Ash_735) | [Nexus 357](https://www.nexusmods.com/gta4/mods/357) | 3.1 | 362 MB | `update/` folder |
| HD Weapons | HD Vanilla Weapons Mod | [Nexus 429](https://www.nexusmods.com/gta4/mods/429) | 1.9 | 216 MB | `update/` folder |
| HD Vehicles | Complete Edition Vehicle Pack (Ash_735) | [Nexus 282](https://www.nexusmods.com/gta4/mods/282) | 2.4 | 140 MB | `update/` folder |
| Weapon Sounds (Tactical) | Tactical Weapon Sounds | [Nexus 755](https://www.nexusmods.com/gta4/mods/755) | 1.1 | 85 MB | `pc/` with a rebuilt `resident.rpf` (RPF3 replace; key from the game exe) |
| Better Grass | Better Procedural Grass (+ long grasses option) | [Nexus 1489](https://www.nexusmods.com/gta4/mods/1489) | 2.6 | 28 MB | `update/` folder |
| UHD Map | UHD Vanilla Map and Radar | [Nexus 456](https://www.nexusmods.com/gta4/mods/456) | 1.0 | 6 MB | `update/` folder |
| HD HUD | HD HUD and Reticle | [Nexus 455](https://www.nexusmods.com/gta4/mods/455) | 1.0 | 0.7 MB | `update/` folder |

Disabled (in `drive_c/mods-off/`, so FusionFix's bundled Xbox 360 timecycle is used): Natural Timecycle by DayL ([Nexus 396](https://www.nexusmods.com/gta4/mods/396), 1.2.0) and Simple Weather ([Nexus 976](https://www.nexusmods.com/gta4/mods/976), 1.8).

FusionFix 5.1.2's data is bundled into the app by `backup/tools/install-app.sh` (from FusionFix's release zip, its `update/` folder); FusionFix's own shaders stay off.

## Settings in use

Launcher (`defaults read io.github.awis13.liberty-pro-max`, copy in `backup/launcher-defaults.plist`): anti-aliasing MetalFX temporal at Balanced (58%), sharpening Medium, console gamma Xbox 360, ray tracing Reflections, frame limit preset 2, bundled FusionFix on, extra streaming memory on, first person on (vehicles off), Steam achievements and notifications on, episodes on, alternative dialogue, death music, turn indicators (manual), route indicators, keep wheels turned, player full damage. HDR was last off (the Mac's display); "Native" on an HDR display.

Game: textures Very High. `first_person.ini` and `SETTINGS.CFG` are in `backup/`.

Saves: `backup/savegames/` (SGTA400, SGTA412; the safehouse save next to the fridge). They go in `~/Library/Application Support/gtaiv/drive_c/Documents and Settings/Player/Local Settings/Application Data/Rockstar Games/GTA IV/savegames/user_ee000000deadc0de/`.

## Reinstall from scratch

1. Game files: GTA IV The Complete Edition (Steam app 12210), downloaded with DepotDownloader into `~/Games/GTAIV-CE/GTAIV` (any copy of the PC game works; the port wants GTAIV.exe 1.0.8.0, the Builder downgrades a Complete Edition).
2. Build: `git clone -b liberty-mac-build-2026-12-01 --recurse-submodules https://github.com/akash-mondal/liberty-pro-max` then `./install.sh` (Apple's Command Line Tools; the 26.x SDK build fix is in). Then `backup/tools/install-app.sh` (edit its paths) installs `/Applications/Liberty Pro Max.app` with the FusionFix data; it also copies the runtime dylibs, which the bundle step misses after a renderer-only change.
3. Mods: download each from the table above, unpack each into its own folder under `~/Library/Application Support/gtaiv/drive_c/mods/` keeping the folder names (`pc/...` or `update/...` inside). For the HQVT pack, merge the four parts' `pc/` folders into one. For Weapon Sounds, rebuild `resident.rpf` as the mod's readme says. Radio Restoration: the Builder's "Restore the radio", or `radiotool`.
4. Settings: `defaults import io.github.awis13.liberty-pro-max backup/launcher-defaults.plist`; copy `first_person.ini` to `~/Library/Application Support/gtaiv/`, `SETTINGS.CFG` and the saves into the paths above.
5. Launch from /Applications; check `~/Library/Logs/gtaiv.log` (lines starting `mods:` list the replaced files).

## What was deleted from the Mac

On 2 Dec 2026, after both branches were confirmed on GitHub, about 40 GB was deleted (free space went from 59 to 99 GB).

| What | Where |
| --- | --- |
| Game files (Windows depot of the Complete Edition) | `~/Games/GTAIV-CE` (22 GB) |
| The port's checkout and build, the PR worktrees, reference repos | `~/Games/liberty-pro-max`, `~/Games/pr`, `~/Games/ref` |
| Helper tools, including DepotDownloader (the Windows Steam downloader) and the FusionFix data | `~/Games/tools` |
| DepotDownloader's saved Steam login | `~/Library/Application Support/IsolatedStorage/.../account.config` |
| The app | `/Applications/Liberty Pro Max.app` |
| Game data, mods, saves, settings | `~/Library/Application Support/gtaiv` (about 16 GB) |
| Shader caches, logs, launcher settings | `~/Library/Caches/x86recomp`, `~/Library/Logs/gtaiv*.log`, `io.github.awis13.liberty-pro-max` |
| Mod downloads | 16 archives in Downloads and `~/Games/mods-src` |

Kept: the Mac Steam app and its games (installed in March, used for other games), `steam.dmg` in Downloads (the Mac Steam installer, from 27 Nov), and the Homebrew build tools (cmake, ninja, sdl3, ffmpeg, llvm@22, glslang, spirv-cross).
