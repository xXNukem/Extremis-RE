# Lighting in Extremis RE

See [EXT-LIGHT-005](lighting-campaign.md) for the campaign audit, current matrix and measurements. [Atmosphere, actors and painted receivers](lighting-atmosphere.md) documents the preceding integration. The [power](lighting-power.md) and [exposure](lighting-revision.md) reports preserve the preceding revisions. The tables under *Historical validation* below describe the first integration.

Choose **Options → Graphics → Lighting** during play. The renderer reads the selection on the next world draw. The port default remains Original. Changing lighting leaves the device, campaign, gameplay clocks, hit detection, enemy decisions, damage, ammunition and save data alone.

| settings.ini | English | Español | Français | Result |
|---|---|---|---|---|
| `lighting=0` | Off | Desactivada | Désactivé | Previous coloured lights off. Retains the normal distance shading, power failures, damage effects and optics. |
| `lighting=1` | Original | Original | Original | Previous coloured lights on. Includes the existing sector-based red and green proximity tints. |
| `lighting=2` | Vortex | Vortex | Vortex | Local RGB lamps, darker ambient exposure and geometric shadows on the world. No proximity tint. |

The labels are Lighting, Iluminación and Éclairage. [User settings](../../src/app/startup/user_settings.cpp) accept legacy `colored_lights=0` or `1` when no valid `lighting` exists. A valid new value wins in either order. The next normal save writes the new key. [Menu tests](../../tests/port_menu_tests.cpp) cover migration, invalid values, precedence, navigation and persistence.

**Evidence.** The Vortex profiles, emission colours, radii, decay curves and sampling policy are **Adapted**. Resource selection uses the decoded banks and the current presentation poses. Original palette rules are inherited from the [existing lamp and optics investigation](../reference/exe/colored-lights.md). This work adds no new DOS claims. The tests below are **Port-tested**.

## Audit and ownership

The old [ambient effects](../../src/extremis/ui/ambient_effects.cpp) select the first qualifying OBJET1 lamp in the source sector using the existing square proximity rule. [AppSession](../../src/app/session/app_session.cpp) still samples it during movement. A transient has priority, optics bypasses the lamp and the original DAC treatment covers instruments as well as scenery. Only Original applies that proximity wash. Vortex uses the physical lamp positions and preserves transient effects. During a [power outage](lighting-power.md), Vortex uses the active surge to cut electrical emission and lower incident light. The black DAC pulse remains on the instrument panel. Optics retains the original full-frame treatment. A white blast can replace the pulse while the circuit remains off.

The integration follows Wrath of Earth RE v0.5.0, revision `2e05ee06dccdf8fcbd8e4520dfc026fa313ba751`. Its VDL notes in `docs/lighting/` cover reuse, continuous lighting, combat, the catalogue and validation. Both games supply semantic profiles and temporal inputs to Vortex Core lights, pulses and Render's spatial field. Both present the world before overlays and bypass enhanced light under infrared optics or an explicit inspector exposure.

| Concern | Wrath of Earth RE | Extremis RE |
|---|---|---|
| Geometry | Indexed grid, faces, panels and cutouts | Directed free segments, including diagonals, in the order of the prepared ray world. Sectors select placement and connections. An open connection has no extra opaque sector boundary. |
| Moving boundaries | Grid-specific door masks | The current opening geometry supplied to raycasting, including the shortened leaf. Both sides of the actual segment block light. |
| Base response | Existing indexed light selectors, environmental exposure and indexed resolve | Existing RGB distance shading and PAL effects. RayLighting selects the same exposure response with an ambient floor of (.198, .206, .235) on mains and (.036, .042, .057) during power loss. |
| Receivers | Indexed spans, panels and several samples per billboard | Continuous wall UV, SOL world XY and three vertically interpolated samples per lit sprite. Persistent paint uses its receiver coordinates. Self-lit projectile and bomb layers retain their source colours. |
| Cost and lifetime | Indexed renderer and level-specific caches | One field per bound ray world. Unchanged sources, leaves and sprite masks skip publication. Leaving Vortex releases the field. Re-entry has a cold cost. |

### Production path and engine changes

1. [Menu state](../../src/app/startup/port_menu_state.cpp) stores the mode in video preferences. The [session](../../src/app/session/app_session.cpp) advances presentation time only while simulation is active. Inputs include HUD firing and barrel signals, projectile images, placed object frames, the bomb scene, the active surge and the palette pulse. Rendering consumes them read-only.
2. [FirstPersonRenderer](../../src/extremis/render/first_person/presentation/first_person_view.cpp) prepares one view. [WorldLights](../../src/extremis/render/first_person/scene/world_lights.cpp) selects profiles and publishes stable IDs in separate ranges for fixtures, doors, objects, shots, bomb and muzzle. The static layout follows [RayWorld](../../src/extremis/render/first_person/scene/ray_scene.cpp). Material generation and revision, per-image revisions and supply gate texture measurements. Replacing the level resets the field and the pulse clock. An unbound diagnostic view builds its own field. An explicit exposure, provisional texture, optics or an empty world bypasses the field.
3. Vortex's [RayLighting](../../../VortexEngine/include/vortex/render/first_person/ray_lighting.h) adapts full-height opaque ray scenes to the existing [lighting field](../../../VortexEngine/docs/lighting.md). It uses the two faces of each wall, finite shadow-only masks for placed objects and actors, floor at 0, ceiling at 256, 200-unit plane tiles and 25-unit probe spacing here. The winning hit carries the ordinal of its fixed or moving segment. The public ambient setter lets the field reuse spatial data across a power change. The field owns occlusion, spatial indices, contribution reuse, temporal evaluation, combination, worker dispatch and dirty ranges. An optional conservative footprint guard blocks interpolation through oblique partitions. `Field::slice` alone would discard colour and receiver height.
4. CPU serial and worker rendering and GPU SceneRenderer sample the same map with the shared exposure response of SpanLight. The GPU creates lit wall and plane variants on first use and shares the resident buffer uploader with Perspective. A changed identity or skipped revision requires a full transfer. Adjacent revisions upload only changed ranges. Lit sprites carry vertical RGB gains and a material threshold. Lit paint reads the existing field before blending. Only diagnostics read frames back. Reuse the same RenderWorkers pool on CPU, create it lazily for GPU lighting, and honour `EXTREMIS_RENDER_WORKERS=1` for serial evaluation.
5. The world retains wall coverage, depth, paint order, projected sprites and fisheye. A missing plane bank uses the flat background on both paths. Installed ceiling fixtures can still illuminate walls. HUD, text, overlay borders and the original palette composition follow the world. The enhanced map and full-screen movies retain their separate paths. GPU buffers and pipelines belong to the scene renderer and die with it. Fixed materials keep their existing residency tokens.

ARCH-013 and ARCH-014 self-review verdict **COMPLIANT** for the traced routes and ordinary extensions to existing owners. No new backend, worker model, dependency or game-specific Vortex rule. No independent reviewer. Rebuild consumers against the same source and ABI 5. The older submodule and earlier installed SDKs lack this API.

## Emitter catalogue

All file image indices below start at zero. Banks use their file numbers. The [profile table and selectors](../../src/extremis/render/first_person/scene/world_lights.cpp) are the executable source of truth. RGB channels are unit gains. Intensity multiplies the radial weight `max(0, 1 − distance / radius)^falloff` in level units. Multiple contributions use the field's bounded screen blend. No noise oscillator or brightness threshold creates automatic emitters.

| Profile | RGB | Intensity | Radius | Falloff | Selection |
|---|---|---:|---:|---:|---|
| Ceiling | .54, 1, .19 | .50 | 445 | 1.65 | SOL lamps and rails below. SOL10 uses 35% power. |
| Amber | 1, .55, .15 | .25 | 335 | 1.8 | DALLE 0 and 1, including door strips, OBJET5 13 |
| Pilot | 1, .29, .07 | .32 | 275 | 1.8 | DALLE 23, 33, 43, 53 when present, with exceptions below |
| Indicator | .48, 1, .10 | .42 | 310 | 1.75 | DALLE 11, DALLE8 image 33, OBJET1 9 |
| Monitor | .19, 1, .44 | .60 | 430 | 1.65 | DALLE 12 |
| Warning | 1, .22, .055 | .53 | 415 | 1.65 | DALLE 13, OBJET1 15–17, OBJET2 18–20, OBJET8 20–21 |
| Strip | .30, 1, .065 | .30 | 310 | 1.7 | DALLE2 and 8 images 17, 27, 37, 47. DALLE5 images 17, 19, 27 |
| Red | 1, .105, .04 | .95 | 510 | 1.55 | OBJET1 2 |
| Green | .13, 1, .23 | .74 | 475 | 1.65 | OBJET1 3 |
| Tube | .46, 1, .16 | .45 | 390 | 1.7 | DALLE9 21 and 41, OBJET1 4–5, OBJET2 9–11, OBJET5 11–12, OBJET8 19 and 22 |
| Spark | 1, .38, .06 | .22 | 170 | 1.7 | BALLE0–2 |
| Fire | 1, .27, .045 | .49 | 330 | 1.6 | BALLE3 in flight |
| Plasma | .32, 1, .07 | .44 | 320 | 1.7 | BALLE4 and 5 in flight |
| Detonation | 1, .55, .19 | 1.24 | 485 | 1.6 | BALLE3 impact |
| Discharge | .46, 1, .14 | .88 | 430 | 1.7 | BALLE4 and 5 impact |
| Blast | 1, .45, .12 | 1.22 | 570 | 1.6 | BOMBE 1 or 2 |
| Flash | 1, .60, .18 | 1.04 | 680 | 1.55 | Weapons 0–3 |
| Arc | .38, 1, .08 | .75 | 645 | 1.55 | Weapons 4 and 5 |

- Wall fixtures sit one unit along the directed face's right normal at 55% wall height. The pilot rule keeps only 23 in bank 5, 23 and 43 in banks 6 and 9. Bank 8 substitutes the indicator for 33. Moving panel power scales with the remaining texture span. The open part remains clear.
- The [ADALLE compositor](../../src/extremis/render/first_person/materials/wall_animation.cpp) updates the actual wall textures. Image 11 measures all seven rows, 12 both independently timed patches and 13 the scanning band. The [signal calibration](lighting-revision.md#frame-driven-emission) also applies to moving faces. Unchanged patches retain the previous signal.
- SOL repeats every 400 units. Each [measured group of windows](lighting-campaign.md#ceiling-placement) uses a downward rectangle two units below the ceiling. Closed wall rings also supply coverage in sectors without navigation polygons. SOL4 and SOL8 retain visible half groups when the full centre falls outside. The material keeps a separate electrical emission threshold.
- Object positions use the current pose and image anchor, including vertical reflection. The cap of OBJET1 9 is at 14% of its height from the top. Luminous supports use measured mounting heights. All solid sprites use the same [masked shadow geometry](lighting-atmosphere.md#receivers-and-shadows). Other emitters use the midpoint. The decoded bank's per-image revision and the instance's actual displayed slot drive emission. Unlisted decorations, enemies and blood particles do not emit.
- The muzzle pulse starts at the eye when the firing signal rises or the firing barrel changes. The smooth one-shot track passes through 1, 0.68 and 0 at normalized times 0, 0.32 and 1 over 85 ms of presentation time. Flying projectiles use 70% power. Impact images 1–5 use 100%, 74%, 46%, 32% and 16% of the impact profile. Only the small sparks of weapons 0–2 expand the flight radius by 1.32. Only BALLE5 has all six frames. Bomb height controls intensity via `clamp(1.16 − height/600, 0.35, 1)`. Existing bomb visibility, shock and white flash remain authoritative.

## Reproduction

The audit used the original installation with GAME.LAB SHA-256 `acd5eb522ef45acdded0e062a5c94c6c78b69a93cf7c85d248cb1f7efcb61b2c`. Keep captures and decoded resources in ignored build directories. Run from the port root with `GAME` set to the installation directory. The explicit test data path enables native tests.

```sh
cmake -S . -B build/vdl/release -DCMAKE_BUILD_TYPE=Release \
  -DEXTREMIS_VORTEX_SOURCE_DIR=../VortexEngine -DVORTEX_ENABLE_GPU=ON \
  -DEXTREMIS_TEST_DATA_DIR="$GAME/DATA" -DCMAKE_CXX_FLAGS="-Wall -Wextra -Wpedantic"
cmake --build build/vdl/release -j4
cmake --build build/vdl/release --target lighting_validation -j4
ctest --test-dir build/vdl/release --output-on-failure
build/vdl/release/lighting_tests "$GAME/GAME.LAB" > build/vdl/survey.csv
for backend in cpu gpu
do
  build/vdl/release/lighting_validation "$GAME/GAME.LAB" "$backend" "build/vdl/$backend" 0
  build/vdl/release/lighting_validation "$GAME/GAME.LAB" "$backend" "build/vdl/$backend" 72 1920 1080
done
```

[Native lighting](../../tests/lighting_tests.cpp) loads the actual zone, doors, wall bank, overlays and object scene, prepares the field and verifies unchanged publication. The existing native resource tests also cover SOL and sprite data. Counts are published sources at the initial pose with closed doors, including the installed fixtures. They are independent of camera culling. The maximum reported field cache was 37,282,208 bytes in zone 16. This excludes atlases, acceleration structures, scratch memory and GPU allocations. The test also checks animation, power loss and recovery, green post shadows, pulse retirement, a moving-shot image changing to impact, simultaneous bomb and shot and restoration after removal.

| Zones | Initial source counts in order |
|---|---|
| 01–05 | 140, 152, 186, 70, 146 |
| 06–10 | 344, 71, 168, 121, 146 |
| 11–15 | 116, 371, 162, 131, 235 |
| 16–20 | 445, 79, 266, 170, 15 |
| 21–25 | 211, 431, 246, 103, 72 |
| 26–30 | 136, 170, 130, 296, 122 |

## Historical validation

These results are for the initial additive version of EXT-LIGHT-001. The [exposure revision](lighting-revision.md), [power revision](lighting-power.md) and [atmosphere revision](lighting-atmosphere.md) supersede these measurements, limitations and the visual observations that follow.

### Visual results

[Lighting validation](../../tools/lighting_validation.cpp) draws 21 deterministic states with the production first-person renderer, a 1280×720 selection and 960×540 SDL output. Each set uses the same camera, level, animation and poses across modes. File suffixes 0, 1 and 2 correspond to the table above. The sequence 0 → 1 → 2 → 1 → 0 → 2 compares returns in memory. Partial and open doors and the second screen pose compare a warmed update to reconstruction. A changed lower instrument strip, a lit flat background sample, a mismatch on return or an unexpected optics result fails the diagnostic.

- **Off and Original.** All 84 BMP files matched the preceding implementation byte for byte, comparing each backend with itself. This includes the red and green full-screen tints, optics, power loss and bomb flash. The control used the working tree before lighting edits, including prior local work, with the same diagnostic supplying the old boolean. CPU serial matched CPU with eight render threads on all 63 captures.
- **Vortex.** The corridor gains separate lime pools under the rails. The screen casts green on the adjacent wall and changes with ADALLE phases 0 and 21. A 57% black surge reduces this contribution. The mean absolute channel change from Original on CPU went from 24.125 at phase 21 to 4.595 during the surge, on a 0–255 scale. Dark areas in zone 22 remain visible with a mean change of 2.668. The original optics image remains identical. No additional light touched the instrument strip. The return to zone 1 after zones 12, 18, 22 and 29 matched the initial arrival in every mode.
- **Doors and combat.** Zone 1 covers closed, phase 30 and phase 60. Vortex's [geometric regression](../../../VortexEngine/tests/vortex/ray_lighting.cpp) checks direct points and planes through a moving aperture, a diagonal partition, a cold rebuild, coverage and pixel depth. An early diagonal interpolation leak now has a failing-before, passing-after case. Flash, 12 simultaneous projectile/impact poses and a BOMBE frame use controlled presentation inputs. Zone 18 ran the enhanced gore system with 10 decals and 146 particles. These are deterministic rendering checks, with synthetic combat poses and level rebinding. They do not constitute a full campaign playthrough.
- **Presentation.** The checks include FOV 60° at 4∶3 without floor/ceiling textures, 70° at 16∶9 and 120° at 21∶9 with fisheye. Visual review caught a missing Metal wall buffer binding and a lit GPU background when plane textures were disabled. Both were corrected. The latter reduced the flat-scene CPU versus Metal mean absolute RGB difference from 1.691 to 0.689. Across all Vortex captures the largest frame mean difference was 1.184. Individual edge pixels can differ by 255 across backends. Presentation and texel rounding differences already occur in the control.

### Build and regression record

Local validation on Apple M5, macOS 26.6.2 arm64, AppleClang 21.0.0. The port started at `465b43de4cc5891bc62a7447a33f496b2c972123` with pre-existing edits. The initial local diff SHA-256 was `b60ab2a8cbb1bf9783af7a791c10e2313c8790149c30e1286738377b0cc6a78a`. The control used Vortex `a84b1a3226d55921e0c0d722ff9718138e2528cb` with source fingerprint `68314b133809709a79522d11dc787a9616d7eb419f25b23cc4979af84d88e468`. The candidate used local engine changes with source fingerprint `ee5445c006f887ba55a1efc6e48fc377499a7d5720ba56011efdcaa98d8e21f7`.

| Build or check | Result |
|---|---|
| Extremis pre-change Release, GPU on | 146/146 |
| Extremis Release, GPU on | 148/148 |
| Extremis Debug, GPU on | 149/149 |
| Debug with address and undefined behaviour sanitizers, GPU on | 149/149, plus CPU and Metal capture passes. Leak detection disabled. |
| Standalone Vortex Release, GPU on | 67/67, including installed room clients and Metal |
| Wrath of Earth RE v0.5.0, Release, local Vortex override, FM and GPU on | 111/111, including dynamic lighting and GPU references |
| Compiler and static checks | Warnings enabled. clang-tidy checked the changed translation units, the installed client source and the GPU view. Reported diagnostics in SDL headers are external. |
| Other GPU routes | SDL could not create Vulkan or Direct3D 12 here. glslang 16.7.0 and spirv-val accepted 20 stage/branch combinations for walls, planes and sprites. glslang ignores the DXC-specific combined sampler attribute. DXC, DXIL, descriptor bindings on those devices, render output and timing remain unverified. |

### Paired Release measurements

Three runs per backend and build, control first in runs one and three, candidate first in run two. Each case drew 12 warm-up frames and 96 measured frames per mode. The table gives the median of run medians in milliseconds, plus the median of Vortex p95 values and the median first Vortex draw. The control columns use the old boolean. CPU used eight render threads including the caller. GPU measurements include CPU preparation and submission to Metal. They do not measure device completion.

The hidden SDL output was 960×540 with sync requested off, a 1920×1080 render selection and a 1919×674 world (1919×514 in the 21∶9 fisheye case). The timer covers clear, first-person draw, HUD and queuing. Animation changes every six frames and combat moves eight flying and four impact poses with a muzzle pulse every eight frames. The diagnostic updates poses and composes textures before the timer. No readback occurs inside a benchmark. Cold cost includes field construction and any lazy pipeline setup after the other two modes. Asset loading is outside the measurement.

| Backend and scene | Control off | Control on | Off | Original | Vortex | Vortex p95 | First Vortex |
|---|---:|---:|---:|---:|---:|---:|---:|
| CPU arrival | 2.89 | 3.04 | 2.94 | 3.05 | 4.14 | 4.55 | 29.17 |
| CPU combat | 3.29 | 2.96 | 3.05 | 2.73 | 5.98 | 6.61 | 32.12 |
| CPU wide | 3.45 | 3.33 | 3.09 | 3.12 | 4.32 | 4.73 | 34.33 |
| CPU zone 12 | 3.28 | 3.28 | 3.18 | 3.15 | 4.55 | 5.23 | 63.68 |
| CPU zone 22 | 3.27 | 2.88 | 2.75 | 3.14 | 4.86 | 5.11 | 72.15 |
| Metal arrival | 1.45 | 1.46 | 1.46 | 1.47 | 1.63 | 2.99 | 44.17 |
| Metal combat | 1.55 | 1.58 | 1.59 | 1.57 | 4.40 | 6.04 | 42.41 |
| Metal wide | 1.09 | 1.09 | 1.09 | 1.09 | 1.17 | 2.53 | 39.59 |
| Metal zone 12 | 1.67 | 1.68 | 1.69 | 1.69 | 2.00 | 6.32 | 73.58 |
| Metal zone 22 | 1.83 | 1.82 | 1.85 | 1.83 | 2.01 | 3.34 | 87.48 |

Including presentation, Vortex frame medians ranged from 8.09 to 8.64 ms. The output cadence clustered near 8.3 ms even with sync disabled. These measurements cannot establish unconstrained FPS. Legacy CPU medians varied in both directions. The largest increase was 0.26 ms in zone 22 Original, whose p95 dropped from 4.52 to 4.46 ms. Legacy Metal medians stayed within 0.04 ms of the control.

### Remaining limits

- On the densest level the first Vortex draw can pause visibly. Rebuilding after optics, mode changes or level replacement pays the cold cost again. Long sessions, other displays and low-end GPUs need direct measurements.
- Conservative plane sampling can darken edges. Narrow slits can fall between probes. Billboards use a single point and cast no moving silhouette. A muzzle source at the eye approximates the weapon position. These profiles preserve the game's existing high-contrast palette and intentionally avoid a global diffuse fill.
- All 30 maps were loaded. Visual inspection covered selected viewpoints in five zones. Real-time transitions, continuous combat and the remaining rooms still warrant a manual art pass. Native Vulkan and Direct3D 12 validation requires other hosts.
