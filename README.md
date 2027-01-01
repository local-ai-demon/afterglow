<p align="center"><img src="docs/images/banner.jpg" alt="Afterglow: Fallout 4, brought into the modern era" width="100%"></p>

<h1 align="center">Afterglow</h1>

<p align="center"><b>Fallout 4 in the Modern Era</b></p>

<p align="center">
Neon signs reflect in puddles outside Goodneighbor. Clouds cast moving shadows over Sanctuary.<br>
One F4SE plugin brings ray-traced lighting and volumetric clouds to Fallout 4 on PC,<br>
with DLSS, FSR or XeSS upscaling, frame generation and fixes for high frame rates.
</p>

<p align="center">
<a href="https://github.com/local-ai-demon/afterglow/releases/latest"><img alt="version: 0.9.0" src="https://img.shields.io/badge/version-0.9.0-E8A33D?style=flat-square"></a>
<a href="#requirements"><img alt="game: Fallout 4 1.10.163 and 1.11.240" src="https://img.shields.io/badge/game-Fallout%204%201.10.163%20%7C%201.11.240-3B6EA5?style=flat-square"></a>
<a href="#how-it-works"><img alt="renderer: Direct3D 12 + DXR 1.1" src="https://img.shields.io/badge/renderer-Direct3D%2012%20+%20DXR%201.1-3B6EA5?style=flat-square"></a>
<a href="#licence"><img alt="licence: MIT and CC0" src="https://img.shields.io/badge/licence-MIT%20and%20CC0-4C9A5B?style=flat-square"></a>
</p>

<p align="center">
<a href="https://www.nexusmods.com/fallout4/mods/113483"><img alt="Download on Nexus Mods" height="48" src="https://img.shields.io/badge/Download%20on-Nexus%20Mods-E6832B?style=for-the-badge&labelColor=1D1D21"></a>
</p>

<p align="center"><b>Afterglow 0.9.0</b> &nbsp;·&nbsp; Choose the file that matches your game version</p>

<div align="center">

| Fallout 4 | F4SE | Download |
|---|---|---|
| **1.10.163** | 0.6.23 | [Afterglow v0.9.0 - 1.10.163.zip](https://github.com/local-ai-demon/afterglow/releases/download/v0.9.0/Afterglow.v0.9.0.-.1.10.163.zip) |
| **1.11.240** | 0.7.9 | [Afterglow v0.9.0 - 1.11.240.zip](https://github.com/local-ai-demon/afterglow/releases/download/v0.9.0/Afterglow.v0.9.0.-.1.11.240.zip) |

</div>

<p align="center"><a href="https://github.com/local-ai-demon/afterglow/releases/tag/v0.9.0">Release notes</a> &nbsp;·&nbsp; <a href="https://www.nexusmods.com/fallout4/mods/113483?tab=description">Nexus Mods</a></p>

<p align="center"><a href="https://www.youtube.com/watch?v=BrilCZIDieg"><img src="docs/images/trailer.jpg" alt="Watch the Afterglow trailer on YouTube: a nuclear blast reflected in a rain puddle" width="100%"></a></p>

<p align="center"><b><a href="https://www.youtube.com/watch?v=BrilCZIDieg">Watch the trailer on YouTube</a></b><br><sub>Two minutes in 4K HDR at 60 fps. The first seconds show the original game. Path tracing and DLSS 5 are experimental.</sub></p>

<p align="center">
<a href="https://www.youtube.com/watch?v=BrilCZIDieg"><b>Trailer</b></a> &nbsp;·&nbsp;
<a href="#side-by-side"><b>Screenshots</b></a> &nbsp;·&nbsp;
<a href="#boston-walk"><b>Comparison</b></a> &nbsp;·&nbsp;
<a href="#features"><b>Features</b></a> &nbsp;·&nbsp;
<a href="#performance"><b>Performance</b></a> &nbsp;·&nbsp;
<a href="#getting-started"><b>Getting started</b></a> &nbsp;·&nbsp;
<a href="#troubleshooting"><b>Troubleshooting</b></a> &nbsp;·&nbsp;
<a href="#credits"><b>Credits</b></a>
</p>

## Quick start

1. Install the matching [Fallout 4 Script Extender](https://f4se.silverlock.org) and add the Afterglow ZIP to your mod manager.
2. Launch your copy of Fallout 4 through `f4se_loader.exe`. The first start takes about 30 seconds longer while shaders are prepared.
3. Press **F10** to open Afterglow options. Each setting explains its effect and performance cost.

Ray tracing needs a **DXR 1.1** graphics card (GeForce RTX, Radeon RX 6000 or newer, or Intel Arc).
The [plugin](plugin/README.md) leaves `Fallout4.exe` untouched. To uninstall, remove Afterglow in your mod manager.

> [!IMPORTANT]
> 0.9.0 was tested on one PC with an AMD card under Linux and Proton, and a test version of it on a laptop with an NVIDIA RTX 3070 Ti under Windows 11.
> See [compatibility and testing](#compatibility-and-testing) for Windows, other graphics cards and other mods.

> [!NOTE]
> **Built on the work of others.** Afterglow continues
> [theSchizz92/Fallout4-RT](https://github.com/theSchizz92/Fallout4-RT), which made the Direct3D 12 renderer and the ray
> tracing, on top of [momusdigital/f4_decomp](https://github.com/momusdigital/f4_decomp), the decompilation of the game.
> Neither project is responsible for the changes made here. See [Credits](#credits) and [Licence](#licence).

## Side by side

**Vanilla on the left, Afterglow 0.6.0 on the right.** Each pair shows the same place, time of day and weather.
The Afterglow shots use FSR Quality at 1440p. Use the [comparison sliders on Nexus Mods](https://www.nexusmods.com/fallout4/mods/113483?tab=images) to inspect the details.

### Wet streets

At Trinity, the sky and sunlit buildings appear in the puddles. Outside Goodneighbor, the neon sign reflects in the street.
Raindrops ripple the surface as puddles fill, and the reflections fade as the ground dries.

![Trinity after rain, with the buildings reflected in the road beside a wrecked car on the right](docs/images/0.6.0/trinity.jpg)

![Goodneighbor at night, with the neon sign reflected in a puddle on the right](docs/images/0.6.0/goodneighbor.jpg)

### Fire in the rain

At Faneuil Hall, the flames light the haze above the wreckage and cast an orange reflection across the wet pavement.

![Faneuil Hall in the rain, with firelight spreading through the air and across the street on the right](docs/images/0.6.0/faneuil.jpg)

### Light and shadow

In Concord, bounced light reveals the rust on a shaded truck. In Diamond City, the market awning casts a shadow across the boards.
At Red Rocket, look for your own shadow at the bottom of the frame.

![A red pickup behind sandbags in Concord, with more detail in the shaded door on the right](docs/images/0.6.0/concord.jpg)

![Diamond City at night, with a deep shadow beneath the red awning at Power Noodles on the right](docs/images/0.6.0/diamondcity.jpg)

![The road by Red Rocket, with long tree shadows and the player's shadow on the right](docs/images/0.6.0/redrocket.jpg)

Nights and shaded areas can look darker than in vanilla. For brighter shade outdoors during the day, press **F10** and raise **Shade brightness**.

### Clouds and water

Three layers of clouds move with the weather. Waves break up the reflection of the pink sky on the lake.
Across the river in Sanctuary, cloud shadows fall over the houses.

![A lake framed by bare trees, with pink clouds reflected in rippling water on the right](docs/images/0.6.0/lake.jpg)

![A wooden bridge over the river, with clouds and brighter water on the right](docs/images/0.6.0/river.jpg)

![Sanctuary at sunset, with houses in shadow beneath a bank of clouds on the right](docs/images/0.6.0/sanctuary.jpg)

### Boston walk

This video and the measurements below come from an early build, before the updates to smoke, fire, explosions, water,
skin and hair, and before wet streets and volumetric clouds.

<p align="center"><a href="https://www.youtube.com/watch?v=wFfktHabR2Q"><img src="docs/images/comparison_preview.webp" alt="The same walk through Boston: vanilla on the left, Afterglow on the right" width="100%"></a></p>

<p align="center"><b><a href="https://www.youtube.com/watch?v=wFfktHabR2Q">Watch the full video on YouTube</a></b><br><sub>In 4K at 60 fps. Vanilla on the left, Afterglow on the right. <a href="docs/images/afterglow_comparison.jpg">Still picture</a></sub></p>

The table shows average frame rates and latency over the same 70-second walk through Boston.

| | FPS | FPS with frame generation | Latency |
|---|---|---|---|
| **3840 x 2160** | | | |
| Vanilla (Direct3D 11, TAA, native 4K) | 163 | - | 7.7 ms |
| Afterglow, ray-traced lighting (FSR, 1440p to 4K) | 67 | **134** | 31.0 ms |
| **2560 x 1440** | | | |
| Vanilla (Direct3D 11, TAA) | 158 | - | 7.0 ms |
| Afterglow, ray-traced lighting | 115 | **230** | 16.8 ms |
| Afterglow, with extra bounces and reflections | 100 | **200** | 21.9 ms |

<sub>Radeon RX 7900 XTX, Core i9-13900KF, Linux with Proton. Afterglow uses FSR 4 upscaling (Quality), FSR frame generation and
Anti-Lag 2 here. Latency is the time from the start of a frame, when input is read, to the finished picture, without mouse and
monitor: ray tracing and frame generation both add to it. The vanilla side also has the game speed and loading fixes, so that the
two walks match. One run each, characters frozen, nothing recorded; the live numbers in the video
come from these 4K runs.</sub>

## Features

**Version 0.9.0** about halves the mouse delay and the time at doors, brings DLSS 5 neural rendering to the NVIDIA cards that may run it, and cures crawling light and flickering hands with
DLSS Ray Reconstruction. Metal from mods looks right again, rooms of lighting mods too, and large texture mods no longer upset shadows. Tried with two big mod collections. [Everything in it](docs/release/RELEASE_NOTES_0.9.0.md).

**Version 0.8.3** brings Afterglow's own lighting, skin, hair and metal to game version 1.11.240, where nearly all of it was missing, adds RT Light Level (off at first) and fixes
the crash while the game closes, the haze over the sea, missing puddles and more. Most of it is by Zzyxz. [Everything in it](docs/release/RELEASE_NOTES_0.8.3.md).

**Version 0.8.2** fixes frame generation that lost pictures on their way to the screen, the crash when the Pip-Boy opens with upscaling on, the 60 FPS hold on fast displays
and dots in dark rooms. It adds Intel XeSS (upscaling and frame generation) and picture controls, and leaving a building loads much faster. [Everything in it](docs/release/RELEASE_NOTES_0.8.2.md).

**Version 0.8.1** is a hotfix: it fixes a crash after loading with some mod lists and calms the lamps' glow.

**Version 0.8.0** adds path tracing and DLSS 5 neural rendering on AMD cards, both experimental, and a new settings window.

**Version 0.6.0** adds wet streets, volumetric clouds, ground fog, rainbows, first-person shadows, HDR10 and NVIDIA Reflex.
That release also addressed endless loading on 1.11.240 and very low frame rates with frame generation.
Both fixes still need confirmation from affected players. If either problem persists, [save your log](#troubleshooting) before restarting.

| Area | What it does |
|---|---|
| **Lighting** | ReSTIR indirect light, extra light bounces and ray-traced reflections with much less noise. |
| **Volumetric smoke** | Smoke from fires has depth and is lit by ray-traced sunlight and by the fire. Its own toggle in the options window. [How it works](docs/port/smoke.md) |
| **Fire** | Flames are coloured by their heat, with a yellow core, and hide what is behind them. Fires light the ground and walls around them, with ray-traced shadows. Two toggles: "Hot flames" and "Firelight". |
| **Explosions** | A blast lights the street and the houses, and goes dark when its fire is gone. |
| **Shade sliders** | "Bounced light strength" and "Shade brightness" set how dark shaded streets are, while playing. |
| **Smoother frames** | Scene building off the main thread, steadier shadows and a video memory limit, from Fallout4-RT 1.2. |
| **Water** | Lakes, rivers and the sea mirror the shore, bridges, trees and the sky, ray-traced. Rolling waves, foam along shores and around posts and rocks, and a depth you can see. 0.5 to 0.7 ms where water is in view, free elsewhere. [How it works](docs/port/water.md#0-the-plugins-water) |
| **Wet streets and puddles** | In the rain asphalt, tiles and flat ground get wet and mirror the sky, buildings and lights. Puddles fill over about four minutes, ripple under the drops, and dry within about five when the rain is over. |
| **Clouds** | Clouds with volume in three layers that follow the weather, and their shadows on the land. [How it works](docs/port/clouds.md). |
| **Fog, light and rainbows** | Ground fog by weather, shafts from sun and moon, light in the air around lamps, a rainbow when the sun meets the rain. |
| **Path tracing (experimental)** | Off by default; may be slow, noisy or show faults. Light is followed over up to eight bounces instead of one, in rooms, streets and reflections. F10 > Path Tracing has 31 settings. About 2 to 4 ms a frame at 2560 x 1440 on an RX 7900 XTX. [How it works](docs/port/rt_path.md) |
| **Neural rendering (experimental)** | Off by default; may be slow or show faults. DLSS 5 neural rendering. On AMD cards through [Mochi](https://gitlab.com/mochizuki0323/DLSSNR-AMD), which is in the download (Linux: RX 7000 and RX 9000; Windows: RX 9000); on NVIDIA cards by NVIDIA's own software, on the cards it allows (announced: RTX 50). You add one file from NVIDIA yourself. **[Where to put the file](docs/neural_rendering.md)**. Inside Afterglow it has run on an RX 7900 XTX on Linux only so far. |
| **Metal** | Bare metal can reflect like metal, told apart from paint, rust and wood by the game's own material files. Off at first. From Fallout4-RT 1.3. [How it works](docs/port/materials.md) |
| **Upscaling** | NVIDIA DLSS with Ray Reconstruction on RTX cards, Intel XeSS on Intel Arc, AMD FSR on every other card. FSR and XeSS can be picked on any card (F10). The files of all three are in the download. |
| **Frame generation** | NVIDIA DLSS on RTX 40 and newer, Intel XeSS on Intel Arc, AMD FSR on every other card; FSR and XeSS can be picked on any card (F10). [How XeSS works here](docs/port/xess_fg.md). Output is held just under the display's refresh rate. On 90 to 130 Hz displays pictures are made whenever the game alone reaches less than about 85 % of the refresh rate; on 60 and 75 Hz only when it is slower than half of it. |
| **Shadows** | You cast a shadow in first person that walks, runs and aims with you, and sun and moon stand low enough for long shadows. |
| **Low latency** | AMD Anti-Lag 2, NVIDIA Reflex or Intel XeLL, by graphics card. |
| **HDR** | HDR10 output: lamps, fire and the sun go beyond white, up to what the display can show; the rest of the picture and the menus look as before. Switched on in the settings; HDR must be on for the display. [How it works](docs/port/hdr_output.md) |
| **Skin and hair** | Light spreads under the skin, ears and fingers glow with the light behind them, and hair shines strand by strand. [How it works](docs/port/skin_hair.md). |
| **Settings** | A window of its own with eight pages: Settings > Display > Afterglow options, or F10 while playing (the key can be changed there). It says what each setting does and costs. |
| **Distant land** | Buildings, roads and trees show much farther out (Off, Far, Farthest), without loading more cells. Off by default. |
| **High frame rates** | Game speed and jump height no longer change with the frame rate. With High FPS Physics Fix installed, Afterglow leaves this to that mod. |
| **Script extender** | An F4SE plugin: the game's program file stays as it is, and other F4SE plugins load beside it. [With other mods](plugin/README.md#with-other-mods) |
| **Card setup** | [`tools/get-gpu-files.sh`](tools/get-gpu-files.sh) finds the graphics card (Linux) and fetches the files its maker publishes for it. |

<details>
<summary><b>More screenshots of flames, puddles, evening light, water and smoke</b></summary>

![The same fires with the game's own flames (left) and Afterglow's (right)](docs/images/fire.jpg)
<sub>The game's own flames on the left, Afterglow's on the right. The light they throw on the street is Afterglow's in both.</sub>

![A street after the rain: puddles mirror the sky and the houses](docs/images/0.6.0/puddles.jpg)

![Sanctuary in the evening, with Afterglow's clouds](docs/images/0.6.0/evening.jpg)

![The same river: the game's own water (left) and Afterglow's (right)](docs/images/water.jpg)

![The same fire with flat smoke (left) and volumetric smoke (right), by day and at night](docs/images/smoke.jpg)

</details>

### Roadmap

- [x] Ray-traced lighting
- [x] Frame generation and low latency
- [x] Volumetric smoke
- [x] F4SE plugin in place of a changed executable
- [x] Better fire, and explosions that light their surroundings
- [x] Fallout 4 1.11.240 beside 1.10.163
- [x] Ray-traced water reflections
- [x] Better water: waves, foam and depth
- [x] Works beside Fallout 4 Community Shaders
- [x] Clouds, fog, long shadows and your own shadow
- [x] Wet streets and puddles that mirror, rainbows
- [x] HDR10 and NVIDIA Reflex
- [x] Path tracing (experimental)
- [x] DLSS 5 neural rendering on AMD cards, and on the NVIDIA cards that may run it (experimental)
- [ ] Fewer loading screens
- [x] Skin and hair
- [ ] 4K textures

### Compatibility and testing

- **Afterglow 0.9.0** was tested on both supported game versions with a Radeon RX 7900 XTX under Linux with Proton.
  A test version of it ran on a GeForce RTX 3070 Ti Laptop under Windows 11 with game version 1.10.163: DLSS, Ray Reconstruction and path tracing.
  Still untested: Intel cards, frame generation and Reflex on NVIDIA cards, and neural rendering on RTX 50 cards, on RX 9000 cards and on Windows.
- **Big mod lists:** two Nexus collections were installed and played through a tour of the city, its rooms, saves and menus: *A StoryWealth* (965 files) and *Vault Boy 101 Total Overhaul* (517 of its 521 mods).
- **[Fallout 4 Community Shaders 0.6.0](plugin/README.md#fallout-4-community-shaders)** takes priority for effects both mods provide.
  **High FPS Physics Fix** handles game timing when installed. **[Addictol](plugin/README.md#with-other-mods)** also works alongside Afterglow.
- **ENB and ReShade** are unlikely to work. Apart from Community Shaders, avoid combining Afterglow with another renderer, upscaler or frame generation mod.

## Performance

The following benchmarks come from the base project and predate Afterglow's changes. For the early Afterglow results, see the [Boston walk](#boston-walk).

### Ray tracing off and on

Radeon RX 7900 XTX, Core i9-13900KF, Linux with Proton, 2560 x 1440. Average frames a second:

| View | RT off | RT off + FSR | RT on | RT on + FSR |
|---|---|---|---|---|
| Diamond City market, night | 137 | 133 | 49 | **84** |
| The Prydwen, main deck | 242 | 237 | 116 | **150** |
| Faneuil Hall street, day | 108 | 104 | 103 | **124** |
| Faneuil Hall courtyard, day | 127 | 131 | 95 | **145** |
| The Third Rail entrance, Goodneighbor | 573 | 545 | 152 | **227** |

FSR is the Quality mode (drawn at 1707 x 960); without it the game is drawn at full size. Each number is the average of two runs
of 8 seconds with a still camera and no frame cap; the two differed by 10% at most. Expect less in motion and in fights. With ray tracing
off the graphics card is not the limit in these views, so FSR gains little or nothing. "RT off" is this renderer with its ray tracing switched off,
not the original game.

### Gallery

Left: ray tracing off. Right: on, at the default settings. Both with FSR Quality. FSR Ray Regeneration is not shown: it needs an
RDNA 4 card and has never been run.

**Diamond City market, night**

![Diamond City market, night: ray tracing off (left) and on (right)](docs/images/rt_market.jpg)

**The Prydwen, main deck**

![The Prydwen, main deck: ray tracing off (left) and on (right)](docs/images/rt_prydwen.jpg)

<details>
<summary><b>Three more views: Faneuil Hall street, Faneuil Hall courtyard and the Third Rail</b></summary>
<br>

**Faneuil Hall street, day**

![Faneuil Hall street, day: ray tracing off (left) and on (right)](docs/images/rt_street.jpg)

**Faneuil Hall courtyard, day**

![Faneuil Hall courtyard, day: ray tracing off (left) and on (right)](docs/images/rt_square.jpg)

**The Third Rail entrance, Goodneighbor**

![The Third Rail entrance, Goodneighbor: ray tracing off (left) and on (right)](docs/images/rt_rail.jpg)

</details>

<sub>Screenshots are of Fallout 4, a game by Bethesda; all rights in it are its owners'.</sub>

### RDNA 4

<details>
<summary><b>What to expect on RDNA 4 (an estimate, not a measurement)</b></summary>
<br>

RDNA 4 cards (Radeon RX 9000) have faster ray tracing hardware than RDNA 3 and can run AMD's FSR Ray Regeneration, a denoiser RDNA 3
cards cannot use. **This project has not been run on one.** Estimated averages for a Radeon RX 9070 XT, same settings, RT on + FSR:

| View | RX 7900 XTX, measured | RX 9070 XT, estimated |
|---|---|---|
| Diamond City market, night | 84 | 85 to 105 |
| The Prydwen, main deck | 150 | 150 to 170 |
| Faneuil Hall street, day | 124 | 125 to 140 |
| Faneuil Hall courtyard, day | 145 | 145 to 175 |
| The Third Rail entrance, Goodneighbor | 227 | 225 to 265 |

That is from about the same speed to about 25% faster than the RX 7900 XTX, with the most to gain where ray tracing takes most of the frame. It is
worked out from the time the RX 7900 XTX spent on ray tracing in each view, taking the RX 9070 XT as 5% to 35% faster in that part and 0% to 7%
slower in the rest, the range of [TechSpot's comparison of the two cards](https://www.techspot.com/review/3191-radeon-9070-xt-vs-radeon-7900-xtx/)
in other games. Drivers, the processor and the scene can move it outside this range.

Ray Regeneration support is in the code as an option, off by default (`F4RHI_RTDENOISE=fsr`), and covers the indirect light only. Its inputs pass
their offline tests, but it has never been run, so its picture and its cost are unknown and not part of the estimate. Results from RDNA 4 owners are welcome.

</details>

## How it works

This tree is the [f4_decomp](https://github.com/momusdigital/f4_decomp) decompilation of Fallout 4 (at its commit
`00cee10bb6d00c76f442f3a86f49d6588ce77835`) with a new renderer back end. The game's Direct3D 11 calls are carried
out in Direct3D 12 by a module of our own (source in [`rhi\`](rhi)), which an F4SE plugin ([`plugin\`](plugin/README.md)) brings into the
unchanged game by hooking the game's own functions in memory. On top of that:

- ray-traced sun shadows, lamp shadows, one bounce of indirect light and sun shafts (DXR 1.1 ray queries); metal
  reflections, which are off by default;
- DLSS Super Resolution and Ray Reconstruction, AMD FSR or Intel XeSS upscaling; NVIDIA Reflex; HDR10 output;
- GGX highlights in the deferred lights;
- work against hitches: pooled video memory and acceleration structures, scene work off the main thread, a pipeline
  cache, shorter loads;
- fixes for running above 60 frames a second and under a render scale (timer, loading screens, Pip-Boy, pause menu,
  VATS, sun glare);
- three rows of ours in the game's own Settings > Display menu; the third opens the options window.

### Documentation

[`docs\port\CHANGES.md`](docs/port/CHANGES.md) describes every change: what, how and why. [`docs\release\RELEASE_NOTES_1.0.md`](docs/release/RELEASE_NOTES_1.0.md) is the short
form: what 1.0 is, how to install it, the Display rows, known issues, how to go back.

### State of the base project

The original was developed and measured on one machine (RTX 5090, 3840 x 2160, Windows 11). The changes for AMD
cards were developed and measured on a Radeon RX 7900 XTX under Linux. Other hardware has not been tried.

<details>
<summary><b>What changed against f4_decomp</b></summary>
<br>

| Part | What |
|---|---|
| [`plugin\`](plugin) | the F4SE plugin: its entry points and the tool that makes our game functions work inside the unchanged game (new) |
| [`rhi\`](rhi) | the renderer module and its offline tests (new) |
| [`devtools\`](devtools) | build, test and shader tools (new) |
| [`docs\`](docs) | the write-up and the design documents (new) |
| `include\f4rhi_*.h` | small headers the game side uses to reach the module (new) |
| [`src\`](src) | files of the game edited: each edit looks an export of `f4rhi.dll` up and does what the game did when the module or the export is missing |
| [`build\units\`](build/units) | unit lists: the addresses of the names those edits refer to |
| [`README.md`](README.md), [`LICENSE-f4rhi.md`](LICENSE-f4rhi.md), [`.gitignore`](.gitignore) | ours; upstream's README is [`README_f4_decomp.md`](README_f4_decomp.md), upstream's [`LICENSE`](LICENSE) is untouched |

Without the plugin the game is as it was, on Direct3D 11. The same
changes without the upstream source exist as a change set (made by [`devtools\make_patchset.ps1`](devtools/make_patchset.ps1); its `MANIFEST.txt`
lists every path).

</details>

## Getting started

> [!IMPORTANT]
> **To play, use a download from the top of this page.** The repository itself is source only: no game files, no executables, no shader
> bytecode and no third-party SDK files. You need your own copy of the game. Read upstream's README
> ([`README_f4_decomp.md`](README_f4_decomp.md)) first: everything it says about what the decompilation is, and is not, applies here too.
> Read [`LICENSE-f4rhi.md`](LICENSE-f4rhi.md) for what is licensed and what is not.

### Requirements

| What | Where from |
|---|---|
| **Fallout 4 for PC, version 1.10.163 or 1.11.240** | your own copy. On any other version the plugin declines to load |
| **F4SE 0.6.23** for 1.10.163, **0.7.9** for 1.11.240 | [f4se.silverlock.org](https://f4se.silverlock.org) |
| **A graphics card with DXR 1.1** for the ray tracing | [minimum and recommended systems](docs/port/system_requirements.md) |
| **The card maker's files** for upscaling and frame generation | in the downloads. For a build of your own: [`tools/get-gpu-files.sh`](tools/get-gpu-files.sh) fetches them on Linux; otherwise from [AMD's FSR SDK 2.4](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK), `Kits/FidelityFX/signedbin` |

### Build

On Linux, in a container: [`devtools/linux/README.md`](devtools/linux/README.md). It needs Microsoft's C++ and Windows SDK headers and libraries, dxc and
AMD's FSR SDK, NVIDIA's DLSS SDK if you want DLSS, Intel's XeSS SDK if you want XeSS, each from its owner, and no game file. The result is `rhi/out/Afterglow.dll`. A Windows build of the plugin does not exist yet.

> [!NOTE]
> The plugin hooks the game's own functions in memory; nothing of the decompiled game is compiled into it any more.

### Install

| File | Goes to |
|---|---|
| `Afterglow.dll` | `Data\F4SE\Plugins\` |
| `amd_fidelityfx_*.dll` or the other files of your card's maker | `Data\F4SE\Plugins\Afterglow\` |

Or install the archive for your game version from the [0.9.0 release](https://github.com/local-ai-demon/afterglow/releases/tag/v0.9.0) with your mod manager; `plugin/package.sh` makes the same archives from your own build. To go back, remove the mod: nothing else was changed. Coming from an
earlier Afterglow: put your original `Fallout4.exe` back and delete `f4rhi.dll`.

<details>
<summary>Optional: grass distance and rebuilt shaders</summary>

- `f4rhi_grass.bin`, for the Display row "Grass distance" (without it the grass keeps the game's own distance), is made by
  [`devtools\build_grass.ps1`](devtools/build_grass.ps1) from your game data in about 10 minutes. It has not been run with the plugin yet.
- `f4rhi_shaders.bin`, the game's shaders rebuilt with `dxc`: [`devtools\shaders\README.md`](devtools/shaders/README.md).

Both belong in `Data\F4SE\Plugins\Afterglow\`, come from your game data, and must not be shared.
</details>

### Run and settings

Start the game with `f4se_loader.exe` (or from your mod manager). Nothing has to be set: the module starts in its play
configuration (native Direct3D 12, ray-traced shadows and lights, DLSS quality with Ray Reconstruction or, without DLSS, FSR quality, Reflex). Ray-traced reflections are off; the Display row "Reflections" switches them on.

- **Settings > Display** in the game shows three rows of ours; "Afterglow options" (or F10 while playing) opens the window with all of them. Rows marked "(restart)" take effect at the next start. Choices
  are saved in `Data\F4SE\Plugins\Afterglow\Afterglow.ini`; delete the file to return to the defaults.
- Every setting is also an environment variable of the same name (`F4RHI_DLSS=balanced`), which wins over the file.
  [`docs\port\release_defaults.md`](docs/port/release_defaults.md) lists the defaults; [`docs\port\integration_switches.md`](docs/port/integration_switches.md) and section 4 of
  [`docs\port\CHANGES.md`](docs/port/CHANGES.md) list every switch.
- `F4RHI_DEFAULTS=0` starts with everything off; `F4RHI_MODE=dx11` runs the original renderer through the module.
- The first run compiles pipelines as things are first seen and stutters for it; they are kept in
  `pipelines.bin*` in the same folder for the next run.
- Set the game itself to borderless at your display's resolution.

## Troubleshooting

**Copy `Data\F4SE\Plugins\Afterglow\Afterglow.log` before restarting the game.** Each launch overwrites it.
Check the copy for personal folder paths before sharing it. Include your graphics card, operating system, game version
and the log when [reporting a bug on Nexus Mods](https://www.nexusmods.com/fallout4/mods/113483?tab=bugs).

The [troubleshooting guide](docs/port/troubleshooting.md) explains how to read the log. Its first lines show the active renderer, graphics card and settings.

| Machine | What happens |
|---|---|
| No Afterglow.log at all | the plugin was not loaded: started without `f4se_loader.exe`, or another game version (see `f4se.log` in `Documents\My Games\Fallout4\F4SE`) |
| Mod Organizer 2 with Root Builder, and nothing of Afterglow shows | F4SE itself did not start: [how to check](plugin/README.md#mod-organizer-2-and-root-builder) |
| Few frames, and the log says `generated pictures are paused` or `waits for ... presents` | something outside limits the presents: vertical sync or a frame limit in the driver, or in another mod |
| Fallout 4 Community Shaders is installed | it wins where both do the same thing: [which parts](plugin/README.md#fallout-4-community-shaders) |
| Another mod changes the same function | the log names the address: [with other mods](plugin/README.md#with-other-mods) |
| No Direct3D 12 | one message box (shown once), then the original Direct3D 11 renderer; `native mode failed` in the log |
| Direct3D 12 without DXR 1.1 | the game's own shadows and lights; the log says the ray view could not be made |
| DLSS causes problems | Press **F10**, set **Upscaler** to **FSR**, then restart the game |
| No DLSS (not an NVIDIA card, or the DLL missing) | XeSS on an Intel card, FSR elsewhere; the line `upscaler: ...` names it |
| Neither DLSS, FSR nor XeSS | full resolution with the game's own anti-aliasing; `DLSS: ...` |
| No Ray Reconstruction DLL | DLSS Super Resolution with our own denoisers |
| HDR on Windows | Enable HDR in Windows first, switch on **HDR output** in Afterglow, then restart the game |

Only a person can check the Pip-Boy, VATS, the pause menu, scopes and workbenches; no test of ours sends input to the
game. Section 5 of [`docs\port\CHANGES.md`](docs/port/CHANGES.md) lists what is known and open.

## Tests

Offline, without the game: [`rhi\test_native.ps1`](rhi/test_native.ps1) (the Direct3D 11 layer), `rhi\rt\test\build.ps1 -Run` (the
ray-traced passes), `rhi\rt\test\build_rr.ps1 -Run` (Ray Reconstruction), and one script per feature folder. Several
need an NVIDIA card; some need files made from your game data in `.local\`.

## Credits

- [theSchizz92/Fallout4-RT](https://github.com/theSchizz92/Fallout4-RT), by theSchizz92 and the f4rhi contributors: the
  Direct3D 12 renderer, the ray tracing and everything else this version starts from, up to version 1.3.
- [momusdigital/f4_decomp](https://github.com/momusdigital/f4_decomp), by momusdigital and the contributors named in
  [`CREDITS.md`](CREDITS.md): the decompiled source.
- Zzyxz: the fixes for texture writes past a texture's end, water level with algae and the lamps' glow (0.8.1), for the crash when the Pip-Boy opens with upscaling on (0.8.2), and in 0.8.3 the light shaders for 1.11.240, RT Light Level, and fixes to the haze over water, puddles, fill lights, bounced light colour, path tracing and hair.
- iowispy, warny and StarMrGamer: the way out of buildings without a new load, and other changes taken over from Fallout4-RT 1.4.4 (0.8.2).
- StarMrGamer: the idea of one shared ray query for all rays of a shader (Fallout4-RT 1.3), used here in our own form.
- NVIDIA for DLSS and Reflex, AMD for FSR and Anti-Lag 2, Intel for XeSS and XeLL, and the F4SE team for the script extender.
  None of them sponsors or endorses Afterglow.

Afterglow's own code was written with Claude Code (Claude Opus 5.6). The screenshots and videos are game captures.
The mod contains no AI-generated textures, voices or models.

## Licence

- Our work ([`rhi\`](rhi), [`devtools\`](devtools), [`docs\`](docs), `include\f4rhi_*.h`, our edits): MIT, [`LICENSE-f4rhi.md`](LICENSE-f4rhi.md). Read its NOTICE.
- The f4_decomp source and tools: CC0 1.0 ([`LICENSE`](LICENSE)), as upstream states and with the limits upstream states: CC0
  grants no rights in Fallout 4, its code, its data, the libraries linked into it, or any trademark.
- [`third_party\zlib-1.2.7`](third_party/zlib-1.2.7): the zlib licence.
- NVIDIA's SDKs, AMD's FSR SDK and its DLLs, Intel's XeSS SDK and its DLLs, Microsoft's compilers and SDKs, f4_decomp_exe: not in this repository; theirs. The downloads carry AMD's, NVIDIA's and Intel's files with their licences.

<sub>Fallout, Fallout 4, Bethesda and ZeniMax are trademarks of ZeniMax Media Inc. This project is not affiliated with or
endorsed by them. Takedown requests for the decompiled source go to upstream's contact in <a href="README_f4_decomp.md">README_f4_decomp.md</a>; for
what this project added, open an issue on the repository this tree is published in.</sub>
