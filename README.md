<div align="center">

<img src="docs/images/extremis-re-title.png" alt="Extremis RE" width="100%">

<br>

[![C++17](https://img.shields.io/badge/C%2B%2B-17-0b140d?style=for-the-badge&labelColor=173b26&color=48de78)](https://isocpp.org/)
[![SDL3](https://img.shields.io/badge/SDL-3-0b140d?style=for-the-badge&labelColor=173b26&color=48de78)](https://www.libsdl.org/)
![Public Beta](https://img.shields.io/badge/STATUS-BETA-151515?style=for-the-badge&labelColor=173b26&color=f5c451)

</div>

---

<div align="center">

## Support the project

If you'd like to support development:

<a href="https://ko-fi.com/xxnukem"><img src="https://ko-fi.com/img/githubbutton_sm.svg" alt="Support xXNukem on Ko-fi" height="48"></a>

**[ko-fi.com/xxnukem](https://ko-fi.com/xxnukem)**

</div>

---

## About Extremis RE

**Extremis RE** is an independent, unofficial C++17/SDL3 reconstruction and port of *In Extremis* (1993) for modern systems.

The project uses the original DOS executable and game data as references for gameplay, rendering, audio and interface behaviour. It aims to preserve the original game rather than redesign it. Players must supply their own game files.

## About Vortex Engine

<div align="center">
  <img src="docs/images/vortex-engine-logo.png" alt="Vortex Engine" width="280">
</div>

[Vortex Engine](https://github.com/xXNukem/Vortex-Engine) is an independent, modular C++17 and SDL3 engine originally developed for Extremis RE. It now provides reusable software and hardware-accelerated rendering backends, particle systems, persistent surface effects and postprocessing.

Its purpose is to restore classic and largely forgotten first-person shooters, making them playable on modern systems while preserving their original gameplay, appearance and behaviour.

The idea is to build a versatile engine that adapts to each game, rather than forcing games to adapt to the engine. Different approaches to rendering, geometry, physics and game logic should be supported according to the needs of each original title.

*In Extremis* is the first game reconstructed using Vortex Engine. The engine is also being used in the development of Wrath of Earth RE.

## Development progress

**Porting progress: 100% — Public Beta.** The initial port is complete. This milestone does not imply that every level has been fully tested or that all remaining bugs have been resolved.

**🟩🟩🟩🟩🟩🟩🟩🟩🟩🟩🟩🟩🟩🟩🟩🟩🟩🟩🟩🟩 &nbsp; 100%**

**Extremis RE has reached 100% of its initial porting milestone and is now available as a public beta for macOS and Windows x64.**

The original game's main systems have been reconstructed, including its 30-level campaign data, rendering, combat, enemies, survival mechanics, interfaces, audio and cinematics.

The project has now entered its **public testing phase**. Community feedback will help identify remaining bugs, compatibility issues and differences from the DOS original.

Future development will also explore **gameplay improvements**, including more advanced enemy AI and many other potential enhancements. These features are not yet defined or scheduled and will be planned separately from beta bug fixes.

### New in v0.5.4

You can exchange partially used bottles, store compatible items in empty lockers and see the DAM10 on the HUD. The update also fixes injector selection and protects weapon ammunition when switching modes. See the [release notes](.github/release-notes/v0.5.4.md).

### New in v0.5.3

Automatic weapons keep their cadence as frame times vary. This update also fixes light leaking through obstacles onto sprites on Windows and incorrect floor and ceiling texels on the GPU. See the [release notes](.github/release-notes/v0.5.3.md) for testing and HDR display limitations.

### New in v0.5.2

- **Vortex lighting** — Select Off, Original or Vortex under Graphics. Ceiling lights, animated displays, weapon flashes, projectiles and explosions illuminate nearby surfaces. Blackouts affect electrical lights while night vision remains available.
- **Dynamic shadows** — Scenery and moving enemies cast shadows. Sprites, particles and persistent blood respond to nearby lights. Lighting preparation has been optimized in crowded scenes, including level 23.
- **Consumables and HUD** — Full-screen oxygen and injector sequences pause play. The suit flashes when you take damage. Oxygen swaps preserve the remaining supply and require a fuller reserve. The inventory shows its charge. Using an injector at full health no longer consumes a dose.
- **Simplified names** — The optional Gameplay setting uses consistent numbers for all 30 levels and explains the uses of 28 cards. English, Spanish and French are supported.

### New in v0.2.0-beta.5

- **Adjustable field of view (60°–120°):** configurable from the video menu, with 70° as the original reference, including ultrawide and CPU/GPU support.
- **Optional multiple weapon slots:** six selectable weapons with independent ammunition and DOS continuation-code loadout compatibility.
- **Optional enhanced map:** full-level geometry, directional player arrow, elevators, lockers and terminals, localized collision-aware markers and full legends in the original font.
- **Quality-of-life controls:** Tab opens the map; F8 opens the Debug menu in Debug builds. FOV menu controls have been unified.

### New in v0.2.0

- **Hardware-accelerated rendering:** Vortex GPU, powered by SDL3 GPU, with Metal, Direct3D 12 and Vulkan backends.
- **Hybrid rendering:** choose Automatic, Vortex CPU or Vortex GPU directly from the video menu.
- **Real-time backend switching:** change renderers without restarting the game or losing the current game state.
- **Automatic CPU fallback:** continue playing when GPU initialization fails.
- **Enhanced alien gore:** optional particle effects, blood splashes and persistent surface painting.
- **Graphics settings:** dedicated options for fisheye, floor and ceiling rendering, [lighting](docs/systems/lighting.md) (Off, Original or Vortex) and enhanced gore.
- **GPU-accelerated postprocessing:** fisheye and surface effects designed to scale more efficiently at high resolutions.
- **Modular engine architecture:** reusable public interfaces, independent CPU/GPU builds and shared shader tooling.

Enhanced gore is disabled by default to preserve the original experience. Both rendering backends support the graphical enhancements, although Vortex GPU is recommended for optimal performance.

Metal has been validated natively on macOS. Native Direct3D 12 testing identified storage buffer and window presentation incompatibilities addressed in beta.2 and beta.3.


### Feature status

| Area | Status | Notes |
|:--|:--|:--|
| Original game data and 30 levels | Implemented | All level definitions load; complete campaign playthrough remains |
| Vortex Engine and 3D renderer | Functional | Multithreaded CPU rendering, GPU acceleration, live backend switching, widescreen and scalable resolution |
| Lighting and visual effects | Functional | Original proximity lamps, optional Vortex RGB lighting, floor/ceiling rendering, infrared optics, fisheye and optional enhanced gore |
| Player controls and survival | Functional | Modern and classic controls, health, oxygen, running and collision |
| Enemies and combat | Functional | Weapons, enemy AI, radar and generators; remaining edge cases require testing |
| Doors, terminals and level travel | Functional | Access cards, elevators, shuttle and inter-level persistence |
| Inventory and pickups | Functional | [Compare charges, exchange items and deposit supplies or spare weapons](docs/systems/items.md#locker-operations) |
| HUD and map | Functional | Original DOS presentation and widescreen HUD extension |
| Audio | Functional | Original sound effects and working persistent master volume |
| Original cinematics | Implemented | Introduction, credits, elevator travel, communication, death and ending sequences |
| Bombs and nests | Functional | Placement, explosions, enemy generators and destroyed-nest persistence |
| Password continuation | Implemented | All 16 DOS passwords, LOAD GAME and arrival notifications |
| Port menu and settings | Implemented | Video, graphics, audio, controls, gameplay and persistent settings.ini |
| Localization | Functional | English, Spanish and French; three ambiguous narrative passages remain in English |
| Full campaign | Beta testing | Initial port complete; full end-to-end campaign verification remains |
| Platform support and releases | Public beta | macOS and Windows x64 beta packages published; native Windows gameplay testing ongoing |

**Automated regression tests:** CTest covers gameplay and engine systems. Passing these tests does not establish complete DOS fidelity or full-campaign verification.

### Implemented so far

- Original 30-level data, textures, sprites, enemy resources and audio loading.
- Vortex Engine hybrid CPU/GPU rendering with widescreen, configurable resolutions, multithreading and live backend switching.
- Optional enhanced alien gore with particles, decals and persistent surface painting.
- Original colored lighting, infrared optics, radar and electrical power fluctuations.
- Player survival, combat, enemy AI, interactive objects and destructible nests.
- Doors, access cards, terminals, inventory, elevators and shuttle transitions.
- Inter-level state persistence and original password-based continuation.
- Original introduction, death sequences, communication events and final cinematic.
- Persistent audio, video and control preferences, including classic keyboard gameplay.
- English, Spanish and French localization of menus, gameplay interfaces and most narrative sequences.
- Original-style localized inventory graphics composed without modifying DOS assets.
- Automated regression tests and extensive executable-based reverse-engineering documentation.

### Public beta testing and future development

- Collect public feedback and fix bugs discovered during beta testing.
- Verify the complete 30-level campaign, including progression and ending.
- Continue native Windows compatibility testing and DOS fidelity checks.
- Refine audiovisual details, localization and remaining gameplay edge cases.
- Plan future gameplay enhancements, particularly improved enemy AI and more sophisticated enemy behaviour.
- Evaluate further gameplay, interface and quality-of-life improvements based on community feedback.
- Consider optional modern save functionality alongside original password continuation.

**Future enhancements are proposals, not implemented features or confirmed development commitments.** Their scope and priorities will be established after beta testing.

## Download

Public beta releases target **macOS** and **Windows x64**.

Release packages are available from [GitHub Releases](https://github.com/xXNukem/Extremis-RE/releases):

- `Extremis-RE-macOS.zip` — macOS application with SDL3 bundled.
- `Extremis-RE-Windows.zip` — Windows x64 executable with SDL3.dll.

**Original game files are not included.** You must provide your own `GAME.LAB`, `EXTREMIS.EXE` and `DATA` directory.

For installation and troubleshooting, see the [distribution instructions](docs/distribution.md).

This is a beta release. Complete campaign verification and native Windows gameplay testing remain outstanding.

## Original DOS continuation passwords

Select **LOAD GAME** in the main menu and enter one of the following **eight-character** passwords. These are the 16 original DOS continuation checkpoints (not a password for every individual level). They restore predefined equipment and status, rather than a saved game in progress.

| Level | Password | Level | Password |
|---:|:---|---:|:---|
| 3 | `ATILAHUN` | 18 | `EPSILON4` |
| 5 | `ZENDOR56` | 21 | `RUBISCOP` |
| 6 | `STRADIUS` | 22 | `NEAREND1` |
| 8 | `TERRAC12` | 23 | `CENTRAL7` |
| 10 | `CARTOON0` | 26 | `ARKETYPE` |
| 11 | `GOREXZ73` | 27 | `PRACTIX4` |
| 12 | `ALTEA117` | 29 | `ANTARES5` |
| 15 | `RAMDAC38` | 30 | `CLEENEND` |

**Note:** Six-letter access codes used at in-game terminals are a different system. For the original tables, implementation and code research, see [password continuation](docs/reference/exe/password-continuation.md) and [code terminals](docs/reference/exe/code-terminals.md).

## Build and run

### Requirements

- CMake **3.21+**
- A C++17-capable compiler
- **SDL3 3.2+** for CPU-only builds; **SDL3 3.4+** for GPU-enabled builds
- DXC with SPIR-V support for Windows GPU builds
- Your own legally obtained copy of *In Extremis*

```sh
git submodule update --init --recursive
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release -DVORTEX_ENABLE_GPU=ON -DEXTREMIS_VORTEX_SOURCE_DIR=external/Vortex-Engine
cmake --build build/release -j4
ctest --test-dir build/release --output-on-failure
```

Release builds use the pinned Vortex submodule. The default development path is `../VortexEngine`. If using an installed SDK, build it from the matching revision (API 2, ABI 5) and configure with `-DEXTREMIS_USE_INSTALLED_VORTEX=ON`. Run `build/release/extremis_levels /path/to/GAME.LAB all` with the matching `DATA` directory next to the file.

For a CPU-only build, configure CMake with `-DVORTEX_ENABLE_GPU=OFF`.

For platform-specific packaging instructions, see [distribution](docs/distribution.md).

For a distribution, place the original `GAME.LAB`, `EXTREMIS.EXE` and
`DATA` beside the executable or in a subfolder, then launch without arguments.
The macOS package also accepts these files beside the `.app`. See the
[distribution instructions](docs/distribution.md).

For development, an explicit path is still supported:

```sh
./build/release/EXTREMIS-RE "/path/to/In_Extremis/GAME.LAB"
```

The original `DATA` directory must be alongside `GAME.LAB`. Original game assets are **not** included in this repository.

Earlier macOS testing covered CPU, Metal, live backend switching and automatic fallback. The [Windows regression checks](docs/systems/lighting-campaign.md#windows-regression-checks) cover CPU, Direct3D 12 and Vulkan. Complete campaign testing remains outstanding.

### Level tool integration

The optional source adapter publishes the closed portal with the two
original material bindings, state index, door word and lock flag. Its World
drive uses a continuous approximation of the PIT half-tick stroke. DOS
visibility, passage at phase 61 and refresh at phase 64 still run through
the game's existing opening and collision code. Rebuild the adapter with
the same Vortex SDK as its host when the public World records change.

## Technical documentation

The [technical field guide](docs/README.md) describes the file formats, implementation and reverse-engineering findings. Confirmed original behaviour, port-specific adaptations and unresolved questions are distinguished in the notes.

| System | Documentation |
|:--|:--|
| Levels and sectors | [Levels](docs/systems/levels.md) |
| Enemies and weapons | [Enemies](docs/systems/enemies.md) · [Weapons](docs/systems/weapons.md) |
| Doors, elevators and objects | [World](docs/systems/world.md) · [Decorations](docs/systems/decorations.md) |
| Player and inventory | [Player](docs/systems/player.md) · [Items](docs/systems/items.md) |
| HUD, map and terminals | [Interfaces](docs/systems/interfaces.md) |
| Audio and graphics | [Audio](docs/systems/audio.md) · [Rendering](docs/systems/rendering.md) |
| Original introduction | [Introduction research](docs/reference/exe/introduction.md) |
| Death sequences | [Death sequence research](docs/reference/exe/player-death.md) |
| Known differences | [Technical limitations](docs/reference/known-differences.md) |

Development uses Ghidra, AI-assisted tools, handwritten C++ code, original DOS data, automated tests and manual gameplay checks.

### AI assistance disclosure

AI has been used to assist with reverse engineering and to optimize the generation of technical documentation.

## Credits and rights

**Port, reverse engineering and maintenance:** Carlos de la Barrera Pérez (xXNukem).

Extremis RE is an independent, unofficial, non-commercial project. *In Extremis* and its original intellectual property belong to their respective rights holders. The original game and its assets are not distributed here.

The source-code license is in [LICENSE](LICENSE); attribution information is in [NOTICE](NOTICE).

Bug reports and corrections to the technical documentation are welcome. Please do not upload copyrighted original game assets to issues or pull requests.

The local ARCH-022 build uses the canonical sibling `../VortexEngine`. For another checkout set `EXTREMIS_VORTEX_SOURCE_DIR`. For the installed SDK set `EXTREMIS_USE_INSTALLED_VORTEX=ON` and `Vortex_DIR` to its CMake package directory. The release workflow builds against the pinned external/Vortex-Engine submodule. See [level inspection](docs/README.md#level-inspection).
