# Inside In Extremis: a field guide

Welcome to the slightly dusty engine room. This is a guide to what we've actually worked out about the original *In Extremis* DOS game, plus how **Extremis RE** puts those findings back together on modern hardware.

If you've ever wondered why an alien suddenly heads home, how a corridor becomes a different sector, or why an apparently ordinary wall is secretly an elevator door, you're in the right place.

No chronological "Step 204" reports here. Each chapter explains **one system**, with readable examples first and the byte-level details when they're useful.

## Pick a rabbit hole

| Topic | What you'll find |
| --- | --- |
| [Levels and GAME.LAB](systems/levels.md) | The 30 zones, sectors, geometry, routes, enemies and resource-bank IDs. Start here. |
| [Enemies](systems/enemies.md) | Behaviour modes, inter-sector navigation, sprites, hit masks and combat. |
| [Player and movement](systems/player.md) | Coordinates, controls, crouching, head movement, health and oxygen. |
| [Weapons and projectiles](systems/weapons.md) | Six weapon descriptors, shots, ammo, projectiles and hit testing. |
| [World, doors and elevators](systems/world.md) | What walls and connections really mean, and why opening a door wakes up aliens. |
| [Decorative objects](systems/decorations.md) | OBJET banks, drops, frame sequences, pixel patches and solid/ghost objects. |
| [Inventory and items](systems/items.md) | Fixed slots, cards, supplies, readers and the rather specific rules of picking things up. |
| [HUD, map and terminals](systems/interfaces.md) | The original 320×200 presentation, transfer terminals and modal interfaces. |
| [Audio](systems/audio.md) | DSS sound banks, channels, effects, and the odd business of timing. |
| [Rendering](systems/rendering.md) | DALLE walls, SOL floor/ceiling, sprites, palette and the software renderer. |
| [Lighting](systems/lighting.md) | Live selector, emitter catalogue, [exposure and animation](systems/lighting-revision.md), [power outages](systems/lighting-power.md), [surface emission, gore and actor shadows](systems/lighting-atmosphere.md), [campaign audit, ATILAHUN, CENTRAL7, architecture matrix and timings](systems/lighting-campaign.md). |
| [Shared C++17 guide](../../VortexEngine/docs/cpp17.md) | Source conventions, diagnostics and review workflow for the sibling checkouts |

## The reference shelf

| Reference | Why bother? |
| --- | --- |
| [File formats](reference/file-formats.md) | A quick map of the file structures we've identified. |
| [Reverse-engineering notes](reference/reverse-engineering.md) | How we separate an EXE fact from a good guess. |
| [Performance](reference/performance.md) | What was measured, on what machine, and where the time goes. |
| [Inventory validation](reference/inventory-validation.md) | Locker catalogue, state coverage, original-resource playback, screenshots and acceptance limits. |
| [Known differences](reference/known-differences.md) | The bits we haven't solved yet, including current test limitations. |

## A few rules for reading this

- **Original DOS** means evidence traced to the executable, its data or a controlled original-game observation.
- **Port** means the implementation visible in the repository's source code. A faithful result in one subsystem does not imply the whole game is finished.
- **Adaptation** means a deliberate practical substitute, often timing-related. We'll call it what it is.
- **Unknown** means we haven't proved it. That's better than shipping a confident-sounding guess.

All EXE offsets in these chapters are **file offsets** unless a note says otherwise. Sprite and sector indices are generally **zero-based**; player-facing level numbers are **1–30**. The original game uses its own units and 720 angular units per full turn in several records.

### Where did the old reports go?

The first rounds of investigation produced many overlapping, date-stamped notes. We folded their useful findings into these chapters and removed the old reports from the live documentation. Nothing has been erased from Git history: the original audits can still be found in earlier commits if you need to trace an old experiment.

This guide is meant to grow **with verified discoveries**, not with a fresh report for every command we run.

## Application startup and session

`src/app/main.cpp` owns SDL startup and teardown. The startup module parses the launch options, loads the initial level and coordinates credits, menu and the original introduction. Optional initial resources have individual fallback paths.

`PortMenuState` owns navigation, labels and selection. The SDL modal owns input, audio cues and display mode application. The painter and hit testing share the same menu layout.

`src/app/session` owns the active game state and runs the gameplay loop. A transition to another level prepares its destination separately before the elevator presentation and publication to the active session. Same-level elevator travel keeps the existing world. The communication and shuttle presentations return control to the loop, which resets its clock and decides whether to resume simulation.

Frame delivery clears the SDL target, draws the scene or map, applies the door fade, draws the Debug overlays and presents. The session samples frame timing after presentation and retains control of simulation and early exits.

## Input and audio boundaries

The session loop still decides which part of the game gets each event. The SDL survival adapter translates focus changes and diagnostic keys into survival actions, preserving logical Tab and physical function keys.

The port's `audio_data` decodes the original samples and adapts loop points for `Vortex::Audio`. The `sdl_audio` adapter submits samples and two-voice cinematic cues to `Vortex::AudioSDL`, which owns the device, callback and stream locks. `game_audio` selects effects and applies game rules.

## Using Vortex CPU independently

Configure the CPU target and its synthetic consumer without SDL or game resources.

```sh
cmake -S . -B build/vortex-cpu -DVORTEX_CPU_ONLY=ON -DBUILD_TESTING=ON -DEXTREMIS_VORTEX_SOURCE_DIR=../VortexEngine
cmake --build build/vortex-cpu
ctest --test-dir build/vortex-cpu --output-on-failure
```

A separate C++17 project can link the CPU component from a clean installation of the same Vortex checkout.

```cmake
find_package(Vortex CONFIG REQUIRED COMPONENTS CPU)
target_link_libraries(my_game PRIVATE Vortex::CPU)
```

The [installed room](../../VortexEngine/examples/room/room_view.h) builds a `RayWorld`, supplies textures, planes and sprite layers, then calls `first_person::render` with the prepared view and style. The lower-level APIs still accept ordered ray segments, wall columns, depth and coverage buffers. The port's [render adapter](../src/extremis/render/first_person/presentation/first_person_view.cpp) supplies camera conventions, SOL's 400-unit repeat, the optional fisheye settings `{5.0 / 6.0, 0.20}` and the HUD layout. The CPU and GPU paths share the opening state and scene inputs.

## Shared calculations

Vortex exposes `CameraPose` in `render/first_person/camera_pose.h`. The `core/graphics` headers own RGB colors, opaque `0xRRGGBBFF` packing and row-major texture validation. Walls, planes and sprites use the same shape check. Sprites also check transparency indices. Palette conversion in the HUD, map, interactions and original presentation uses the same packer after conversion to 8-bit channels.

The `core/geometry/point.h` header owns the two-dimensional point and determinant shared by raycasting, collision and doors. `core/math/constants.h` supplies the common double-precision value of π. Extremis resource code owns [sector vertex conversion](../include/extremis/resources/sector_coordinates.h), shared by doors, collision, camera selection, scene preparation, decorative placement and supply panels. The conversion is inline to avoid two external calls per wall in linear queries.

The determinant, column direction, texture shape check and palette packing are small caller-side primitives. The three rasterizers retain direct channel assembly in their pixel loops. In the Debug control, routing those operations through the shared packer increased median frame time by 1.32–3.76%, compared with 0.48–0.84% using direct expressions. The separate prepared-intersection shapes have their own measured exception in the [rendering notes](systems/rendering.md). Sprite clipping, DAC expansion and wall-animation shape checks use distinct numeric contracts.

Extremis selects aspect, DOS view width, PIT frequency, divisor and cinematic timing rules. Vortex carries the counter remainder, gates elapsed time on focus through `WindowClock` and computes the output rectangle with `centeredFrame`. The credits timeline supplies four title events. The fourth clears the title bands without copying a displaced title. Elevator destination checks live in `original_travel.cpp`.

The grid constructor, campaign victory handoff and SDL two-voice cue adapter use separate `.tpp` definitions. Each adapts caller-supplied types and preserves the existing call order with no per-ray or per-sample type erasure. Original intro and ending share the SDL two-voice mixer, with resource failures handled by their respective players.

## Build boundaries

The root CMake file selects the CPU-only build or assembles the port. `src/extremis/CMakeLists.txt` delegates resources, world, gameplay, audio, UI, cinematics and rendering to their directories. `src/platform/sdl/CMakeLists.txt` owns the device and input targets. `src/app/CMakeLists.txt` owns the executable and session coordination. `tools/CMakeLists.txt` owns diagnostics and benchmarks, and `tests/CMakeLists.txt` owns the port's regression suite. Vortex CPU defines its library and test in its own directories. Configure with `-DVORTEX_CPU_ONLY=ON` to build the CPU library and its test without SDL.

The resource layer reads GAME.LAB, ANM, SPR, texture and audio data. Enemy behavior uses the sprite resource and scene layer. The session interface library owns the inventory and map controllers and uses gameplay, original UI and SDL. The app combines startup, event routing, simulation, travel and frame delivery. SDL adapters operate devices, translate input and deliver frames. Vortex CPU operates on generic geometry, camera poses and pixel buffers.

The gameplay session owns the active level, collision world, doors and campaign UI state. Door control borrows the active level and the collision containers by reference. Travel prepares a destination before publishing it and assigns into the existing level storage so those references stay valid. Debug frame timing belongs to one running session. The renderer borrows that profiler, and the overlay reads its latest snapshot.


The production directories mirror these boundaries. Public contracts follow the same layout under `include/`, and private headers remain with their implementations.

```text
src/
  vortex/
    render/first_person/{raycast,walls,planes,sprites,postprocess}/
  extremis/
    world/
    gameplay/{player,enemies,items}/
    render/first_person/{camera,scene,materials,sprites,presentation}/
    audio/
    ui/
    resources/
    cinematics/
  platform/sdl/{audio,input,video}/
  app/{startup,session,diagnostics}/

include/vortex/
  core/{geometry,graphics,math}/
  render/first_person/{raycast,walls,planes,sprites,postprocess}/
```

## First-person rendering and original data

The readers in src/extremis/resources decode sprite banks, sector records, palettes and bounded executable text. World resolves sector coordinates and door geometry. Gameplay selects enemy profiles, animations, impacts and the original bomb damage rule. Original textures reach the renderer through versioned Vortex banks. The HUD selects helmet geometry, panel edge colors, content and transition tables in src/extremis/ui. GpuView binds those inputs to the public Vortex scene and overlay passes. The CPU presenter uses the corresponding overlay layout. Device staging, atlas updates, shader recording and retries live in Vortex. Application sessions retain the SDL window, presentation timing and sequence transitions.

The port defaults to the sibling checkout. The historical submodule predates the required ray lighting API. Select the matching sibling (`-DEXTREMIS_VORTEX_SOURCE_DIR=../VortexEngine`) or a package installed from it (`-DEXTREMIS_USE_INSTALLED_VORTEX=ON` and `-DCMAKE_PREFIX_PATH=/path/to/prefix`). Check the selected path in the build's `CMakeCache.txt`.

The [door controller](../src/extremis/world/door_control.cpp) publishes the Vortex opening geometry and uses directed sector crossings. [Weapon fire](../src/extremis/gameplay/player/weapon_fire.cpp) submits motion and contact policy to the stable ray slots. [Item presentation](../src/app/session/item_animation.cpp) consumes frame completion, and [ambient effects](../src/extremis/ui/ambient_effects.cpp) selects the original lamp color and attenuation. The [GPU view](../src/extremis/render/first_person/presentation/gpu_view.cpp) passes the resolved scene color to the engine compositor. The regression cases include `dos_door_states`, `door_interaction_collision`, `equipped_weapon_fire`, `original_ending`, `ambient_effects`, and the two `original_frame` cases with the level-23 references.

## C++17 maintenance

The [shared guide](../../VortexEngine/docs/cpp17.md) covers the compiler checks and review workflow. These port-specific contracts have dedicated regressions.

| Contract | Implementation and regression |
|---|---|
| Level geometry | The [LAB reader](../src/extremis/resources/game_lab.cpp) validates indices before traversal. [Sector coordinates](../include/extremis/resources/sector_coordinates.h) preserve wall order and convert to world coordinates. A panel can retain coincident endpoints, while a door or map marker needs a direction. See `game_lab_reader`, `closed_doors`, `original_items_inventory` and `enhanced_map`. |
| Input and timing | [Player input](../src/platform/sdl/input/player_input.cpp) updates mouse capture even when the camera is absent. [Movie playback](../src/extremis/cinematics/movie_player.h) keeps slot zero for stop and discards queued key repeats on a full startup skip. See `player_input_events`, `native_startup_skip` and `original_enemies`. |
| Elapsed time | The [countdown test](../tests/bomb_tests.cpp) covers replacement and updates that cross several clock thresholds in one step. See `placed_bomb_clock`. |
| Diagnostic builds | The CMake targets that own conditional class declarations propagate the Debug definition to their consumers. [Session tests](../tests/CMakeLists.txt) keep their diagnostic handlers available in Release. The menu and effect test executables keep their assertions enabled. See `survival_session`, `port_menu` and `vortex_enhanced_gore`. |

## Architecture review

Apply [ARCH-013 third-game acceptance](../../VortexEngine/docs/architecture-contract.md#third-game-acceptance-arch-020) in the selected sibling checkout, or the same section of the installed contract. The [ARCH-021 verification matrix](../../VortexEngine/docs/arch-021.md) lists the current production paths, the credit regression and the limits of device validation. The [ARCH-020 record](../../VortexEngine/docs/arch-020.md) documents the previous revision.

Resolve the source selected by [CMake](../CMakeLists.txt), including any override of the [sibling checkout](../../VortexEngine/docs/architecture-contract.md). Open its `docs/architecture-contract.md`. For an installed package use `Vortex_ARCHITECTURE_CONTRACT` and `Vortex_SOURCE_FINGERPRINT`. Read the selected VORTEX-ARCH-001 in full, through its final section. At entry, record its revision or fingerprint, local changes, the production caller and the owner of the whole mechanism and its coordination. At closure, trace each equivalent route to its executor and resource release. Cite the real calls, replaced or remaining code, focused tests and any scoped ARCH-014 exception. Report COMPLIANT, REQUIRES CORRECTION, INSUFFICIENT EVIDENCE, or REQUIRES STRUCTURAL DECISION. Report missing local instructions or broken references. This versioned entry also applies when private agent files are unavailable. Ordinary extensions in the established owner are part of an authorized feature.

## Level inspection

ARCH-022 builds `extremis_source` from [the host reader](../tools/level_source.cpp). The SDK's `extremis_levels` client accepts a path to GAME.LAB followed by a zero-based zone or `all`. Keep the matching DATA directory beside GAME.LAB. Configure `EXTREMIS_TEST_DATA_DIR` to run `extremis_world` and `extremis_catalog`. A separate consumer can link the provider target without any GAME.LAB headers.

The provider reads the bank table once, then loads each requested zone through the existing parser. Sector-local vertices and polygon waypoints become world points. Sector routes already use global coordinates. The snapshot keeps ordered vertices, polygon and sector links, directed portals, door state and faces, start, placements, actor records, decoded materials and masks. Placements retain their raw index even when the sprite program skips them. Heights and reflection flags for drawn objects come from the same scene builder. Input asset selection, behavior and the 720-unit turn remain host policy. The inspector reports the initial state.

The fallback camera now passes the sector polygons and obstacle segments to Vortex `interiorViewpoint`. The game chooses twenty divisions, strict minimum clearance and the original face order including connection walls. `longestSightline` samples 36 directions through the same prepared scene. Explicit starts still take precedence. CPU and Metal arrival frame comparisons use the existing render benchmark and the matching pre-change capture.

### External editing host

Build `extremis_source` against the canonical SDK with the VE-017 world extensions. Its build directory contains `extremis_source-Release.cmake` for a Release host. The adapter supplies the native start or the same fallback camera as the port, the wall scale and visible texture prefix, floor repeat, billboard placement and door state. An external host can use this descriptor and the original GAME.LAB installation. The provider only reads the installation. Game movement, connection updates and file interpretation remain here.

## Port-only level sessions

The ARCH-022 source in `tools/level_source.cpp` validates an optional Vortex trial by loading the requested zone and preparing edits against that zone's texture bank. Build the matching `InExtremisPort` executable with the source target. The launcher passes `--vortex-play <session-directory>`. The directory contains a source path, ordinal and changes. The port skips the startup sequence and uses a private settings file. `AppSession::loadInitialLevel` applies the same `extremis::applyTrial` before building collision, level doors, art and actors. Session control remains outside rendering.

Eligible edits include integral sector-local endpoints, ordinary wall slots, native placements, a start in a playable sector and connection phase/lock data. Angles resolve to 720 units per turn and movement phases to native steps. Connection geometry, shared object vertices and new records can require generic playback. This covers the initial level load. Leaving and reloading the level through game progression follows the port's own travel behavior. No new DOS findings are implied.

Self-review against ARCH-013 and ARCH-014 is **COMPLIANT**. World owns the request, the provider owns mapping and the existing application owns the loop. Validate with the original frame and catalog tests plus a downstream trial that moves a shared vertex, changes a finish, relocates a placement and initializes a door. Compare a first presentation against the direct zone loader under the same settings.

See [Original wall clocks and exported cycles](systems/image-cycles.md) for editor interchange and regression coverage.
