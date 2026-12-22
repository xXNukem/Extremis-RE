# EXT-LIGHT-001 · Surface light, blood and moving shadows

Historical record of the installation referred to as EXT-LIGHT-004. The [campaign audit](lighting-campaign.md) supersedes the SOL selection, SOL5 and SOL8 layouts, cache preparation and performance figures below.

This revision changes Vortex lighting only. [Selector and catalogue](lighting.md) and [power event](lighting-power.md) describe the retained configuration, animation and supply rules. The policy is **Adapted**. Results are **Port-tested** on CPU and Metal. This work adds no DOS findings.

## Audit and architecture

The previous build applied the lamp DAC blend to the assembled picture, even with spatial sources installed. SOL used small omnidirectional sources below the ceiling. Most of the visible energy stayed high. Luminous supports were represented by full-height cores, so the conservative floor guard could reject an entire neighbourhood. Other sprites had no shadow geometry. A single sample at an actor's anchor could lie at floor or ceiling height. The paint pass blended cached colours over already shaded surfaces. Dim surroundings made that error particularly visible.

The Wrath of Earth RE lighting adapter (`src/render/lighting/scene.cpp`) and VDL records (`docs/lighting/`) for v0.5.0 use stable sources, surface emitters and indexed billboard gains at three heights. Extremis has directed segments, free XY placement, moving leaves and RGB receivers. The shared Vortex field accepts both. Reusing the indexed game's cell topology would introduce fictitious blockers at open connections.

### Capability matrix

| Required capability | Existing Vortex API | Extremis integration | Vortex extension | Technical reason | Regression evidence |
|---|---|---|---|---|---|
| Local red and green light | `Light`, `Field`, `SpanLight` | Tag only the lamp request. Skip its final blend in Vortex. Use the actual OBJET positions, heights and red and green profiles. | None | A transient can have the same colour as a lamp. Provenance preserves damage, optics and white flashes. | `ambient_effects`, red, green, optics, actor-red, actor-lamp and controls without lamp energy |
| Ambient, power and animated materials | `RayLighting::setAmbient`, image revisions, `Pulses`, `Curve` | Supply selects normal or emergency RGB and gates installed sources. Retain the current ADALLE and sprite phases. | None | Temporal changes reuse cached visibility. The event, battery, HUD and weapon clocks already exist. | All 30 maps, screen phases, relay, post, outage, recovery, night vision and combat |
| Luminous ceiling materials | `Shape::Rectangle`, oriented aperture, exposure | Select measured SOL groups, dimensions and circuit state | `RayLighting::setPlaneEmission` on CPU and GPU | The ray plane needed an independent material response for powered texels. An oriented source supplies energy to the room. | Downward source assertion, matched captures with ceiling energy zero and texture response intact |
| Opaque objects and moving silhouettes | `perspective::Catalog`, two-sided quads, `Field` mask intersection, stable layout | Pass object and actor layers, object support masks and world actor angle | `RayLighting::setCasters`, `atlas()`, optional `Image::shadowMask` and `Instance::shadowYaw` | Stationary full-height segments cannot describe holes, caps, finite bodies or moving actors. | Synthetic holes and movement versus cold reconstruction, camera rotation, floor, wall and ceiling controls, multiple lights |
| Doors and architecture | Prepared static and dynamic ray segments, `RayHit`, `Field` | Use current shortened leaves and the real gap | Restrict the conservative XY guard to untextured partitions | The guard could obscure transparent or finite silhouettes. Solid partitions retain their leak protection. | Closed, 30/60, open and moving door, diagonal wall and pillar tests |
| Actors, objects and particles | `IndexedBillboardLight`, `SpanLight`, `Field::sample` via the ray adapter | Keep organic layers light receiving. Supply a peak threshold for powered objects. | Vertical RGB sampling, CPU and GPU row interpolation and `Instance::emissionPeak` | A single anchor missed head-to-foot variation. Whole-object emission lit the support too. | Gradient test, actor step, lamp, flash, blackout and particle captures |
| Persistent paint and decals | Decal pass, `SurfaceEffects`, wall hits, plane coordinates, resident `Map` | Keep the same stains, inks, depth, debris and persistence | Pass receiver coordinates through CPU and GPU paint. Resolve incident light before blending. | Cached premultiplied colours were independent of the receiver. A second full-screen exposure would shade the underlying wall twice. | Synthetic persistent tile recovery, GPU residency on consecutive draws and level 18 floor and wall paint, flash, shadow and restoration |
| Incremental work | Spatial index, cached contributions, `RenderWorkers`, dirty ranges, `SceneRenderer` | Keep stable IDs, mounted shapes and unchanged support masks | Bound rectangle reach per axis. Reuse receiver offsets across caster movement and check changed boxes individually. | Mobile nonreceivers retain their storage layout. Remote sources can keep their coefficients. | Moved versus rebuilt field, no recast on energy-only changes, serial comparison and paired workload timings |

**ARCH-013 and ARCH-014 self-review verdict — COMPLIANT** for the traced routes under the [versioned review](../README.md#architecture-review) and [engine contract](../../../VortexEngine/docs/architecture-contract.md). The game selects resources, semantic layers and temporal inputs. Vortex owns geometry conversion, visibility, attenuation, material response, publication, workers and CPU/GPU composition. The extensions stay in existing modules with no new backend, worker model, dependency or game data in the engine. ABI 5 requires rebuilding consumers together. Review used the local architecture audit, safe refactoring and regression validation skills, the engine architecture review and Wrath integration guidance. There was no independent reviewer.

## Ceiling fixtures

The [layout table](../../src/extremis/render/first_person/scene/world_lights.cpp) groups adjacent windows in each 128 × 128 SOL image. Coordinates and extents below are texture units. One repeat spans 400 world units. The centre must lie inside a level polygon. Current SOL ceiling tiles are fixed. ADALLE and OBJET remain driven by their displayed frames.

| SOL | Centre X, Y | Extent X × Y | Y period | Power factor |
|---|---|---|---:|---:|
| 1 | 31, 33 | 16 × 60 | 64 | 1 |
| 2 | 33, 31 | 53 × 78 | 128 | 1 |
| 3 | 32, 31 | 50 × 48 | 128 | 1 |
| 4 | 52, 19 | 90 × 28 | 128 | 1 |
| 5 | 33, 31 | 33 × 45 | 64 | 1 |
| 6 | 33, 96 | 38 × 47 | 128 | 1 |
| 7 | 32, 32 | 46 × 57 | 64 | 1 |
| 8 | 67, 27 and 123, 27 | 38 × 32 and 36 × 32 | 64 | 1 and .80 |
| 9 | 74, 36 and 117, 36 | 16 × 30 | 64 | .78 |
| 10 | 70, 49 | 10 × 9 | 128 | .35 |

- **Material emission** preserves the authored base of bright ceiling texels at a peak channel of 150 or higher, 205 for SOL10. The floor has no such threshold. Powered object emitters use 155. These thresholds approximate material masks and can include highlights. They never create sources.
- **Room illumination** uses a rectangle at Z 254 with pitch −π/2 and yaw zero. Its width follows world Y and its height follows X. RGB (.54, 1, .19), intensity .50, radius 445, falloff 1.65, side .65 and angular power 1.1 concentrate the light below the group. The field uses its existing closest-point and visibility model. Other lamps can still light the receiver.
- A supply cut sets installed power and electrical emission thresholds to zero. The emergency floor remains (.036, .042, .057). Weapon flash, flight and impact light remain active. Optics retains the original palette and pulse path. The power edge reads the latest animated material revision.

## Receivers and shadows

[WorldLights](../../src/extremis/render/first_person/scene/world_lights.cpp) submits all placed objects and posed enemies to `RayLighting` (see `docs/lighting.md` in Vortex). The adapter uses two intersecting finite planes with the instance dimensions, anchors, flips and world yaw. Each plane is two-sided. The visibility atlas follows nonzero image indices. Animated decorative patches can retain the base support silhouette so an electrical arc does not become opaque. Actual sprite substitutions change the mask. No sprite ID selects shadow geometry. The camera still determines how billboards are displayed. Turning the camera alone leaves their shadow geometry unchanged.

This is an approximation of volume. Thin details can soften or disappear at the 25-unit light sample spacing. Very oblique views can expose the crossed planes' approximation. The original geometry, ray hits, collision, actor logic and timing remain unchanged. Particle effects and projected impacts receive light without introducing solid obstacles.

The field computes visibility per source. A moved mask checks both its old and new extent. Above 128 changed boxes the field uses the conservative union. Layout or bank changes may require broader work. Unchanged energy and geometry skip publication. Brightness changes reuse cached coefficients. Lit sprites evaluate 6%, 50% and 94% of their height before raster work and interpolate by source row.

The [CPU paint pass](../../../VortexEngine/src/vortex/render/first_person/decals/decal_renderer.cpp) and [GPU surface effects](../../../VortexEngine/src/vortex/gpu/surface_effects.cpp) use the actual winning wall face and UV or plane XY. The lit cache stores straight ink. Each pass applies the receiver gain before premultiplication and blending. This leaves blood independent of a lamp's own material glow. The underlying stain and its alpha survive a power change. The normal scene uses the same resident light map and retains coverage, lens distortion, visor and HUD order.

Sustained Metal rendering exposed a defect that a single capture missed. Reusing an identical view treated both cached rows as the original width and doubled the paint column buffer on each draw. The corrected pass always indexes the receiver row from the depth count. [GPU residency](../../../VortexEngine/tests/vortex/scene_residency.cpp) checks for zero new frame, palette and tile uploads after changing only ambient with a visible stain. The initial incomplete timing pass was discarded.

## Matched visual validation

Run the [reproduction commands](lighting.md#reproduction) with the original installation. [lighting_validation](../../tools/lighting_validation.cpp) renders at the actual camera, uses native resources and HUD, repeats the mode sequence 0, 1, 2, 1, 0, 2, and compares repeated frames. Captures use a 1280 × 720 selection with 960 × 540 output. The same diagnostic was also linked against the frozen prior game and Vortex libraries. The 336 pre-change captures of the 56 inherited cases reproduce the preceding run byte for byte.

Local evidence in ignored `build/vdl4/` includes `Comparativa.html`, `visual.csv`, `survey.csv`, `measures`, `benchmarks.csv` and the paired logs. The gallery switches between CPU and Metal, the previous build, the two legacy modes and related phases. Its five additional CPU controls vary one input in separately linked diagnostics. They respectively remove masked blockers, zero ceiling energy while keeping material glow, zero red and green lamp energy, restore the previous ambient or select a lower ambient. Those controls are absent from the game binary. No decoded resources or captures are distributed.

The 80 cases include six additional actor shadow views and separate normal, dark, lit and recovery states. Poses, test impacts and door phases are reproducible inputs to the normal renderer. These captures are controlled comparisons, with no claim of a full campaign playthrough. The 30-zone resource and fixture sweep is separate. Zone 16 reached 445 initial sources and 37,282,208 reported field cache bytes, excluding atlas, index, temporary and GPU allocations.

### Exposure and source isolation

CPU luma is the mean of the RGB image converted to 8-bit L over rows 0–404. All test columns after the baseline use the new fixtures. The selected RGB (.198, .206, .235) leaves more definition in the level 12 room and the entrance than the low trial, while keeping the unlit portions of the corridor darker. The changes to lamp strength are independent of this setting.

| View | Previous build | Current fixtures with .242, .250, .275 | Selected | Low trial .157, .166, .195 |
|---|---:|---:|---:|---:|
| Level 1 corridor | 40.158 | 39.992 | 36.671 | 33.880 |
| Level 1 entrance | 74.249 | 74.249 | 65.416 | 57.051 |
| Level 12 room | 44.151 | 40.098 | 35.073 | 30.465 |
| Level 22 dark room | 21.840 | 22.407 | 20.526 | 18.789 |
| Level 1 during outage | 5.343 | 5.343 | 5.343 | 5.343 |

Crop coordinates below use an exclusive upper bound. Turning off only the ceiling rectangles produces the first column. This separates material glow from spatial light. The top 107 rows of the corridor retain 11,103 pixels with green at least 225, previously 11,141.

| Scene and crop | Zero ceiling energy, CPU | Normal CPU | Normal Metal |
|---|---:|---:|---:|
| Corridor floor (40,310)–(360,382) | 24.956 | 50.488 | 50.534 |
| Corridor wall (40,70)–(270,270) | 25.814 | 48.137 | 48.082 |
| Actor area (250,30)–(416,290) | 26.535 | 50.838 | 51.145 |
| Actor after step (420,30)–(550,290) | 23.449 | 35.135 | 35.566 |
| Blood area (320,340)–(570,401) | 24.540 | 31.632 | 31.561 |

Removing only red and green lamp energy drops mean luma in `actor-red` from 41.756 to 34.371 and in `actor-lamp` from 40.219 to 35.689. A wall view inside the old green tint box now stays dark. The instrument strip stays untinted. In the monitor case the adjacent wall (730,40)–(906,355) changes from 39.752 to 52.430 between phases 0 and 21. The level 3 electrical post changes its floor patch from 11.610 to 42.352.

### Windows SDR presentation

The Windows output is SDR. On the tested 10-bit HDR display Windows had an SDR white level of 276 nits. The user confirmed that disabling HDR on the same display restored the expected appearance. The second monitor was 8-bit SDR. Captures measure the rendered signal before desktop presentation. They cannot establish the brightness of either display. A future investigation should compare the same SDR signal and white level through the Windows compositor on both displays.

The following CPU references use 8-bit luminance, Vortex lighting and the same fixed cameras. The scene means exclude the HUD (rows 0–404 at 960 × 540). The corridor floor and wall use the historical crops.

| View | macOS reference | Windows before | Windows v0.5.3 |
|---|---:|---:|---:|
| Level 1 green corridor | 36.671 | 36.671 | 36.671 |
| Level 1 arrival | 65.416 | 68.917 | 68.917 |
| Level 12 room | 35.073 | 35.073 | 35.073 |
| Level 22 room | 20.526 | 22.485 | 21.965 |
| Corridor floor | 50.488 | 50.488 | 50.488 |
| Corridor wall | 48.137 | 48.137 | 48.137 |
| Power outage | 5.343 | 5.343 | 5.343 |

All three corridor references contain 11,103 pixels with G ≥ 225 in the first 107 rows. Correcting segment bounds changed 16,036 pixels inside x = 409–553, y = 227–404 in the level 22 room. It left the entire level 1 arrival frame unchanged. The remaining cross-platform differences need matched captures and source isolation on macOS. No changes were made to ambient light, emitters, exposure, gamma, contrast, palettes, blackout or night vision.

### Projection on receivers

Level 1 uses the same camera at (2870,2220), heading 2.52 radians, FOV 98°. The right impact is at (2545,2380,57), the left at (2500,2175,80). In the actor group the first native enemy pose replaces decorations in the diagnostic view. Moving it from (2500,2300) to (2500,2220) keeps the source fixed. For the yaw control only the camera turns to 2.25. The native test checks the invariant world field across a camera turn.

| Receiver and light | Without sprite shadows, CPU | With shadows, CPU | With shadows, Metal |
|---|---:|---:|---:|
| Post floor, right | 114.894 | 53.835 | 53.852 |
| Post floor, left | 149.632 | 148.000 | 148.017 |
| Post floor, both | 173.707 | 150.982 | 151.004 |
| Actor floor, right | 94.565 | 35.619 | 35.712 |
| Actor floor, left | 138.908 | 129.187 | 129.360 |
| Actor floor, both | 165.075 | 132.734 | 132.902 |
| Actor floor after movement, right | 83.349 | 53.910 | 54.278 |
| Actor wall, right | 33.746 | 29.404 | 29.461 |
| Actor wall after movement, right | 33.746 | 33.746 | 33.801 |

The floor crops are (240,310)–(280,331) and (220,318)–(270,345), respectively. The wall crop is (490,100)–(590,274). Raising the post impact from Z 25 to 195 changes the strongest 40 × 25 ceiling patch in the top row from a loss of 4.043 at X 160 to 18.043 at X 200. This is measured against the matching unblocked control at each height.

The bomb behind a closed leaf changes zero pixels in the world crop. At 30/60, the left jamb rises from 44.513 to 96.252 while the right remains at 51.825. At 60/60 the right rises from 37.722 to 80.584. Each phase has its own no-bomb reference. Other cases include diagonal columns, four green tubes, projectiles in a blackout, animated electrical discharges, 4∶3 flat planes at FOV 60° and 21∶9 fisheye at FOV 120°.

### Blood, power and composition

The level 18 test uses 45 enemy updates with enhanced gore, ten persistent marks and 146 particle instances. The camera is at (900,1210) looking along +Y. The `blood-clean` reference removes only surface marks. In the floor region above, select the 1,285 pixels where powered paint raises green by more than 18 compared with that reference. Reuse those same pixel locations throughout. These are frame measurements with particles present.

| Green channel | Previous CPU | Revised CPU | Revised Metal |
|---|---:|---:|---:|
| Powered | 75.85 | 59.09 | 58.94 |
| Outage | 70.85 | 6.88 | 6.86 |
| Flash during outage | 76.15 | 54.45 | 54.31 |
| Restored | 75.85 | 59.09 | 58.94 |
| Impact | 76.71 | 53.04 | 52.89 |
| Impact with actor in the light path | 76.71 | 44.78 | 44.61 |

Removing just the masked obstacles from the last case raises green to 53.45. Electricity restoration reproduces the initial blood and corridor frames exactly. Night vision at the same native 57% pulse retains the previous frame, with CPU luma 20.704. The presentation test compares the instrument area against Original, or against Off inside a lamp's proximity wash. The two lamp views require that exception. The separate HUD and cinematics regressions also ran.

## Performance and regressions

Apple M5, macOS 26.6.2 arm64, AppleClang 21, SDL3. Three paired Release runs per backend with candidate first on the second run. Each mode used 12 warm-up frames followed by 72 measured frames. The selection was 1920 × 1080 with a 1919 × 674 world, 1919 × 514 for fisheye, presented at 960 × 540 with sync disabled. CPU used eight render threads including the caller. Metal draw measures host work through submission. It does not time GPU completion.

The table reports the median of three per-run statistics for the previous and revised Vortex builds in milliseconds. First draw includes cold preparation. The actor stress case moves six posed enemies with twelve concurrent projectiles and impacts and a recurring muzzle pulse. The door traverses native phases 0 through 60. The gore case keeps paint and particles in view while the scene updates. The local CSV includes Off and Original and frame times through presentation.

| Path | Scene | Median | p95 | First draw |
|---|---|---:|---:|---:|
| CPU | Arrival | 4.41 → 4.46 | 4.91 → 4.91 | 44.90 → 44.24 |
| CPU | Combat | 6.11 → 6.20 | 6.71 → 6.79 | 43.47 → 38.80 |
| CPU | 21∶9 fisheye | 4.54 → 4.65 | 5.06 → 5.21 | 45.75 → 43.19 |
| CPU | Level 12 | 4.63 → 4.61 | 5.28 → 5.40 | 74.43 → 96.63 |
| CPU | Level 22 | 4.97 → 5.07 | 5.09 → 5.21 | 89.24 → 97.80 |
| CPU | Animated post | 4.84 → 4.81 | 5.20 → 5.26 | 58.27 → 54.83 |
| CPU | Outage | 4.69 → 4.61 | 4.95 → 5.07 | 36.59 → 36.11 |
| CPU | Six actors + combat | 6.26 → 9.05 | 7.08 → 9.48 | 33.78 → 35.66 |
| CPU | Paint and particles | 4.87 → 5.63 | 5.27 → 6.07 | 44.37 → 70.44 |
| CPU | Sliding leaf | 4.91 → 5.18 | 5.41 → 5.59 | 43.35 → 39.17 |
| Metal | Arrival | 1.60 → 1.97 | 2.90 → 3.31 | 54.61 → 51.80 |
| Metal | Combat | 4.77 → 4.67 | 6.57 → 6.41 | 58.46 → 50.04 |
| Metal | 21∶9 fisheye | 1.16 → 1.17 | 2.47 → 2.55 | 53.01 → 45.64 |
| Metal | Level 12 | 1.93 → 2.38 | 6.51 → 8.15 | 86.45 → 105.14 |
| Metal | Level 22 | 1.99 → 2.40 | 3.17 → 3.64 | 98.50 → 110.45 |
| Metal | Animated post | 1.90 → 2.99 | 5.09 → 6.45 | 66.50 → 62.60 |
| Metal | Outage | 1.65 → 1.68 | 2.09 → 2.08 | 49.70 → 47.36 |
| Metal | Six actors + combat | 4.96 → 5.32 | 6.76 → 5.91 | 42.67 → 50.53 |
| Metal | Paint and particles | 2.13 → 4.50 | 3.30 → 7.20 | 48.95 → 81.56 |
| Metal | Sliding leaf | 4.36 → 4.49 | 6.70 → 6.94 | 51.57 → 51.23 |

With presentation included, the six-actor sequence measured 8.10 → 9.53 ms on CPU and 8.34 → 8.24 ms on Metal. Moving occluders add real work on both paths. The Metal paint and particle draw median increased from 2.13 to 4.50 ms, though the median including presentation was 8.55 → 8.32 ms. Cold preparation can visibly stall a dense scene. The largest first-draw medians were 97.80 ms on CPU and 110.45 ms on Metal, both in level 22. The largest absolute change in a legacy draw median was 0.31 ms for Off and 0.18 ms for Original. Presentation cadence and system load limit inference about uncapped frame rates.

### Regression record

These are the earlier macOS results. See the [subsequent Windows regression checks](lighting-campaign.md#windows-regression-checks) for native Direct3D 12 and Vulkan coverage.

- Extremis CTest passed 148/148 Release, 149/149 Debug and 149/149 Debug with AddressSanitizer and UndefinedBehaviorSanitizer. Leak detection was disabled. The sanitized capture harness also completed both backends. Vortex passed 67/67 including the installed client and Metal residency. Wrath of Earth RE passed 111/111 with the same engine source. Only Extremis and Vortex source trees changed here.
- The 320 legacy comparisons match the preceding implementation byte for byte per backend. All 240 serial CPU files match the eight-thread CPU files. The largest mean absolute full-frame CPU versus Metal channel difference over 80 Vortex states was 1.323/255. The habitual Release matched all 480 candidate images. Returning to the first level reproduced the initial frame.
- The warning-enabled builds used `-Wall -Wextra -Wpedantic`. Clang-tidy ran on the 21 affected translation units including tests and the example. Visible diagnostics were confined to SDL headers. The 32 HLSL stage and define combinations compiled with glslang and passed SPIR-V validation. glslang warns about the DXC combined sampler attribute. This is a shader check only. Native Vulkan and Direct3D 12 requests returned `Requested renderer unavailable` on this host. Neither backend is verified.
- Workspace baselines were Extremis `465b43de4cc5891bc62a7447a33f496b2c972123` and Vortex `a84b1a3226d55921e0c0d722ff9718138e2528cb` with pre-existing local changes. Wrath was `2e05ee06dccdf8fcbd8e4520dfc026fa313ba751`. GAME.LAB matches the [installation hash](lighting.md#reproduction). The previous engine fingerprint was `bc9a22499a2cf3864c923d05f1f116325ce4500e9a4b8bdcffc05ba168c3ea99`. The current GPU-enabled engine source fingerprint is `f6f36c853f7b17ee5b974a8dabd364216cbf2d499fe421879e311ee7ec13c8c0`.
- The local manual binary is `build/release/EXTREMIS-RE`, SHA-256 `cf3df760670b15b61a892e6084c1173a50712d37696cec9115ac0cb03dcef400`. The local launcher `build/vdl4/Validar.command` supplies the original installation path. It leaves the saved graphics selection intact. See the [current backlog](../reference/known-differences.md#windows-and-lighting-backlog-2026-12-22) for manual acceptance and longer sessions.
