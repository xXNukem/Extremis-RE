# EXT-LIGHT-001 · Exposure, occlusion and animation

> Historical measurements for the exposure revision. [Power and light posts](lighting-power.md) updates the incident floor, ceiling power, supply policy, luminous supports and validation results.

Only **Vortex** changes. See [settings, profiles and reproduction](lighting.md). The design and values here are **Adapted**. Results are **Port-tested**. The pre-existing [lamp and optics evidence](../reference/exe/colored-lights.md) remains authoritative for the original game. No EXE investigation, new DOS claim or change to simulation, preferences or event order was involved.

## Diagnosis

Wrath of Earth RE v0.5.0 uses indexed receivers and exposure, environment policy and fixture tracks. The audit covered its VDL records and `src/render/lighting/{scene,environment,catalog}.cpp`, the Vortex [field and material contracts](../../../VortexEngine/docs/lighting.md) and both first-person render routes. Extremis has arbitrary directed segments, a common vertical span and real sliding segments. It supplies no room grid with an exposure value per cell. Imposing Wrath's grid would invent boundaries at connections.

- The original port's palette tints and distance shading remained visible even at zero additional irradiance. The initial ray adapter used zero field ambient **and additive resolve**. Zero therefore preserved the full base texel. Raising ambient would further reduce contrast. An isolated test applying a uniform CellLight of 145 also dulled the lamps and self-lit effects. In the top 107 rows of the corridor it left zero pixels with green ≥225, against 11,354 before. The revised response leaves 11,189.
- Occlusion was active. Direct light already used shadow rays, static segments, both sides of moving leaves and the XY footprint guard. In the original gate test a closed door admitted no change and a partial opening lit only the left reveal. Increasing sampling density cannot add missing blockers. In particular a billboard does not supply a shadow volume. The revised adapter accepts opaque segments outside ray hit order. There is no projected decal, baked shadow or screen darkening mask.
- The selected incident floor is RGB (.285, .295, .32), or gains (73, 75, 82) against neutral 128. This retains about 57%, 59% and 64% of each shaded channel in complete direct shadow. Local incident values above neutral use the existing bounded response. Green SOL emitters gain power near their centres and a steeper falloff. The original source-sector tint stays in its own composition pass.
- A 20-unit probe trial cost about 40 MiB of field cache at the largest map, against 27.3 MiB at 25. On identical final geometry, changing only the spacing changed the CPU wall and floor shadow frames by 0.238 and 0.241 mean absolute RGB codes. Keep 25 with 200-unit plane tiles. Local differences at hard edges can exceed the frame average.
- Whole-image averaging of a moving strip can conserve its total brightness. A positive lower clamp also made dark frames emit. Sampling the actual luminous regions, keeping zero-power mounts and using the selected image on each instance addresses these cases.

## Capability matrix

| Required capability | Existing Vortex API reused | Extremis adaptation | Vortex extension and reason | Regression |
|---|---|---|---|---|
| Ambient balance and material response | `Settings::ambient`, `IndexedRadiance::modulation`, `SpanLight::apply`, `Color` | Select the ambient floor and authored ceiling profile | Optional `RayLighting::Options::ambient` and `resolve`. The ray adapter hardwired additive output and could not darken an unlit receiver. The old constructor preserves that response. | `vortex_ray_lighting`, installed room, paired corridor, flat scene, self-lit gain |
| Propagation, visibility and wall shadows | `RayWorld::prepare`, `RayLighting::wall`, `lighting::Field`, `Surface::guardXY` | Existing static and diagonal walls, world-space SOL UVs | None | Diagonal tile guard, back wall, floor and ceiling, depth and coverage |
| Fixed column shadows | `Segment`, two-sided faces, `Surface::response`, field spatial index | Select actual opaque cores from placed objects | `Options::occluders` accepts nonreceiving static blockers. Adding them to visible walls would change ray hits and moving-face offsets. | Installed client, shadow on moving leaf, `native_lighting` visibility, control without columns |
| Dynamic boundaries | `OpeningStateView`, prepared dynamic surfaces, `RayLighting::update`, `Field` invalidation | Supply the current retracting segment and remaining luminous fraction | None. The wall lookup accounts for the extra fixed faces. | Closed, 30/60, 60/60, return to closed, partial reveal, warm vs cold |
| Static and animated emission | `Light`, `meanRgb`, `TextureBank::textureRevision`, `sprites::Bank::imageRevision`, `SpriteProgram` | Select regions, tints, power and actual displayed slots. Both render targets directly link the existing wall animation module. | None | All 30 maps, three ADALLE materials, 17 animated OBJET slots, relative phases and zero crossings |
| Electrical and combat events | `Light::energy`, `Pulses`, `Animation`, smooth one-shot `Curve` | Feed surge, firing edge, impact pose, projectile position and bomb height | None | Pause, decay, retirement, surge, 12 simultaneous moving poses, dark room |
| Coefficients and concurrency | `Geometry::key`, `Field::update`, stable layout, `RenderWorkers` | Keep IDs, positions and radii stable for colour or power changes. Skip unchanged publications, including a paused pulse. | None | Zero new rays for energy changes, incremental vs cold, serial vs eight threads |
| Map publication and CPU/GPU resolve | `Map::radiance`, changed word ranges, resident buffer, `SceneRenderer`, existing sprite gain | Bind the field to the existing view before HUD composition | Propagate the selected response to ray passes. Share the indexed shader arithmetic with walls, planes and sprites. Otherwise only CPU or only indexed receivers could apply exposure. No extra light texture or transfer. | 40 views per backend, Metal and Wrath references, 24 offline HLSL stage checks |
| Presentation, legacy modes and fallbacks | `PresentationSDL`, standard CPU and GPU view, existing optics bypass | Unchanged selection, post-world DAC, HUD, enhanced map, movies and menus | None | 160 unchanged legacy BMPs, optics, HUD, 4∶3, 16∶9, 21∶9 fisheye, gore and rebinding |

### Ownership and lifetime

ARCH-013/014 self-review **COMPLIANT** for the traced routes. No independent review or structural change. The [game adapter](../../src/extremis/render/first_person/scene/world_lights.cpp) supplies the catalogue, mount geometry and presentation state. [FirstPersonRenderer](../../src/extremis/render/first_person/presentation/first_person_view.cpp) binds one field per world. [RayLighting](../../../VortexEngine/src/vortex/render/first_person/ray_lighting.cpp) builds the receivers and forwards changes to the existing [Field](../../../VortexEngine/src/vortex/render/lighting.cpp). Vortex performs traversal, attenuation, temporal evaluation, shadow testing, combining, dirty range publication and worker dispatch. The game has no secondary field or visibility solver.

The [CPU renderer](../../../VortexEngine/src/vortex/render/first_person/scene_renderer.cpp) and [GPU renderer](../../../VortexEngine/src/vortex/gpu/scene_renderer.cpp) resolve identical gains. The GPU carries the response selector in existing frame or column data and calls the [shared shader function](../../../VortexEngine/src/vortex/gpu/light_response.inc). Indexed overlay arithmetic is unchanged. The asset catalogues keep their existing lifetime and residency tokens. GPU resources belong to the scene renderer. Mode changes, level rebinding and optics release the field. A new identity requires a full publication. On failure the view discards its field and reports the error. Diagnostics use the same path. The historical submodule predates this API. Use matching headers and libraries from the sibling or an installation of that source.

## Frame-driven emission

[WorldLights](../../src/extremis/render/first_person/scene/world_lights.cpp) contains the authoritative regions, RGB channels and low/high powers. Calibration inspected 128 composition steps in each relevant decoded bank. These are art parameters. For each changed slot Vortex measures mean RGB in its selected rectangle. The selected channel maps linearly between the two calibration endpoints with clamping. The tint mixes 70% catalogue colour and 30% peak-normalized measured colour. A black region has zero power. Output scales with electrical supply. Mount geometry is independent of the moving patch. There is no additional random or free-running flicker.

| Bank and zero-based slots | Visible input and authored power multiplier |
|---|---|
| DALLE 11 | All seven indicator rows in a 37×45 region. Red 54–87 maps to .08–1.15. |
| DALLE 12 | Both ADALLE patches, 41×17. Green 55.5–58.4 maps to .56–1.14. Periods 8 and 6 remain independent. |
| DALLE 13 | Scanning band, 38×10. Green 64–69 maps to .68–1.10. |
| OBJET1 4, 5 | Narrow windows on the rotating columns, .85–1.05 and .86–1.04. A whole-column average hid most motion. |
| OBJET1 15, 16, 17 | Composited warning panels, .48–1.04, .46–1.12 and .22–1.06. |
| OBJET2 9–11 | Three displayed globe images, .72–1.08. Each object's relative starting frame comes from its own pose. |
| OBJET2 18, 19, 20 | Composited indicators, .58–1.06, 0–.78 and .22–.66. The relay is dark on steps 6 and 7 of the eight-step cycle. |
| OBJET5 11, 12, 13 | Moving strip .85–1.05, electric discharge 0–1.60, amber lamp .32–1.08. The discharge reaches zero at steps 0 and 10 and peaks at step 5. |
| OBJET8 20, 21, 22 | Warm lamps .43–1.06 and 0–.80, rotating tube .84–1.05. |
| Static | SOL rails, wall strips and pilots, OBJET1 2, 3 and the cap of 9, OBJET8 19. Supply still affects these. Tiny alternating indicators on OBJET4 21 exchange colours and were left decorative. |

The [native test](../../tests/lighting_tests.cpp) drives the real compositor and relative image ranges. It checks colour and intensity changes for every listed animated slot, two independently timed monitor halves, fixed IDs and geometry, zero new coefficient rays and the on/off states. Shared image revisions share only the measured signal. There is no phase associated with a cached signal. A source at zero power stays in the field. Field visibility queries for moving billboards remain separate from the cached receiver coefficients.

### Geometry policy

Only opaque full-height cores of selected solid Entity A placements contribute extra fixed geometry. Four vertical sides follow the world vertex and visual half-width capped by the placement's native extent. Indices below are zero-based, followed by half-width in world units.

| OBJET | Slot and half-width |
|---|---|
| 1 | 10 (24), 19 (25) |
| 2 | 5 (25), 7 (35), 12 (12) |
| 4 | 7 (21) |
| 5 | 7 (19), 9 (28) |
| 6 | 7, 9, 23, 27 (28 each) |
| 7 | 6, 7 (21 each), 11, 18 (35 each) |
| 8 | 18 (42) |

These are fixed visual approximations. Hanging figures, plants, open frames, luminous tubes, movable actors and projectile sprites cast no new silhouette. Active walls and moving leaves retain their exact prepared endpoints. The controls below remove only the extra column segments. Collisions and visible sprite coverage remain unchanged.

## Visual evidence

[Capture tool](../../tools/lighting_validation.cpp) in Release, 1280×720 selection, 960×540 output. The same tool was compiled again against the frozen initial EXT-LIGHT-001 source headers and archives. The 126 frames shared with the earlier 21-state run reproduced exactly, covering both renderers and all three modes. Each new pair uses the same viewpoint, posture, door phase, animation and controlled presentation state. File names use the scene name and suffix 0, 1 or 2. Run the [commands](lighting.md#reproduction) on both versions with different output directories.

- Forty views on each of CPU and Metal, six mode selections per view. Re-entering each mode reproduced its first image. Warm door and animation updates matched a reconstruction. All 160 Off and Original BMP comparisons against the frozen version were byte-identical. CPU serial matched eight threads on 120 images. The usual Release build reproduced all 240 images of the validation build.
- The lower 135 output rows matched Original in all Vortex images. The optics image also matched over the entire frame. The largest Vortex frame mean absolute difference between CPU and Metal was 1.052 RGB codes out of 255. This is a frame average. The two backends still have individual edge differences.
- Coverage includes 4∶3 flat planes at FOV 60°, 16∶9 at 70°, 21∶9 fisheye at 120°, enhanced gore in zone 18 with 10 decals and 146 particles, zone 29 and return to zone 1. The return matched the initial image. The test rebinds levels and supplies combat poses. It does not simulate playing through the campaign.
- Brightness below is mean 8-bit image luma (Pillow RGB to L) over the first 405 rows on CPU. Screen phases 0 and 21 use the same camera. The last two rows use the same camera as the dark room.

| Scene | Previous Vortex | Revised Vortex |
|---|---:|---:|
| Corridor with green rails | 60.01 | 42.34 |
| Zone 12 room | 74.62 | 48.63 |
| Screen, phase 0 | 96.46 | 60.68 |
| Screen, phase 21 | 97.83 | 77.13 |
| Zone 3 discharge off / mid / on | 30.93 / 34.05 / 36.27 | 18.46 / 23.34 / 27.98 |
| Zone 22 dark room | 34.60 | 23.54 |
| Zone 22 muzzle | 39.37 | 27.92 |
| Zone 22 impact | 38.31 | 32.60 |

For the following controls, measure mean absolute RGB differences in rectangles (left, top, right, bottom) with exclusive right and bottom edges. All values use the same CPU backend.

| Pair and region | Result in RGB codes |
|---|---|
| Screen phases 0 and 21, adjacent wall (730,40,906,355) | 0.825 before, 9.094 after |
| Relay off and on, left wall (100,85,355,360) | 0 before, 7.094 after |
| Moving tube 0 and 62, left wall (0,0,220,375) | 0 before, 0.161 after. The rolling texture keeps most of its energy. |
| Indicator phases 0 and 1 (0,0,315,375) | 0.050 before, 0.903 after |
| Gate with and without blast, closed | 0 across the visible world |
| Half-open gate, left (200,25,325,380) and right (630,25,755,380) | 44.950 left, 0 right. Right becomes 36.871 at full opening. |
| Same revised lighting with and without column geometry, wall (470,60,562,278) | 21.068. Mean luma falls from 42.92 to 17.60. |
| Same control, floor (520,339,684,381) | 13.500. Mean luma falls from 69.31 to 55.09. |

The wall and floor controls used an isolated diagnostic build with the optional occluder list cleared. All geometry from the visible ray world and all sprites were otherwise identical between controls. The shadow cases omit enemy actors from both sides of the comparison so the receiving surfaces remain visible. Gate controls isolate local propagation by omitting the global white overlay. The separate bomb case tests that overlay.

## Regression record

Local Apple M5, macOS 26.6.2 arm64, AppleClang 21.0.0. The game used `465b43de4cc5891bc62a7447a33f496b2c972123` with pre-existing local changes including the initial EXT-LIGHT-001. The previous Release SHA-256 was `f81f914b32ad4747d9afd8d8600eefb732922f65d47b66d97fc43349be7a2ed2`. The usual rebuilt Release SHA-256 is `cf251a577173aa422c1a3b667bd7a9353bc924f3bd627eff166d6ecbe43ea204`.

The selected sibling Vortex source was `a84b1a3226d55921e0c0d722ff9718138e2528cb` with local changes, API 2, ABI 4. Source fingerprint before `ee5445c006f887ba55a1efc6e48fc377499a7d5720ba56011efdcaa98d8e21f7`, after `94ed04e8858e2641c0743a00319c7bee8e51f6633ac4825c3b107b3fba44d329`. Wrath used `2e05ee06dccdf8fcbd8e4520dfc026fa313ba751` with the same candidate engine through `FETCHCONTENT_SOURCE_DIR_VORTEX`. No Wrath source changed.

| Configuration | Current result |
|---|---|
| Extremis, GPU on with native resources | Release 148/148, Debug 149/149. All 30 maps load and publish 5,071 initial sources in total, including dark mounts. |
| Debug, GPU on, ASan and UBSan | 149/149 plus CPU and Metal image passes. Leak detection disabled. |
| Vortex standalone Release, GPU on | 67/67 including the installed client and ray lighting |
| Wrath Release with FM and GPU | 111/111 including Metal and dynamic lighting |
| Tooling | Warning-enabled builds and clang-tidy on the affected translation units and installed room case. Diagnostics limited to external SDL headers. |
| Vulkan and Direct3D 12 | Neither driver could be created here. glslang and spirv-val accepted 24 stage and branch combinations covering ordinary and lit walls and planes, sprites and overlay. glslang ignores the DXC combined-sampler annotation. Native DXC/DXIL compilation, bindings, pixels and timings remain unverified. |

## Paired performance

Three Release runs per version and backend, order reversed on the second run. Each mode receives 12 warm-up frames and 96 measured frames with the 1920×1080 selection. The hidden output is 960×540, with a 1919×674 world or 1919×514 in the wide case. The timer covers clear, world, HUD and queuing before presentation. Metal includes CPU preparation and submission. It does not wait for GPU completion. Animation composition and pose setup precede the timer. The post advances every three frames and ADALLE every six in the other cases. Combat advances eight projectiles and four impacts with repeated muzzle pulses. There are no benchmark readbacks.

Median across runs in milliseconds. Each drawing cell gives previous → revised p50. The last two columns give the paired drawing p95 and first Vortex draw. The first draw includes lazy pipeline and field initialization.

| Backend and scene | Off | Original | Vortex | Vortex p95 | First Vortex |
|---|---:|---:|---:|---:|---:|
| CPU entry | 2.96 → 2.92 | 3.02 → 3.06 | 4.14 → 4.09 | 4.58 → 4.66 | 32.72 → 35.65 |
| CPU combat | 2.94 → 3.23 | 2.94 → 3.19 | 5.92 → 6.12 | 6.50 → 6.70 | 31.86 → 32.66 |
| CPU 21∶9 | 3.07 → 3.08 | 3.15 → 3.15 | 4.37 → 4.28 | 4.84 → 4.74 | 31.16 → 36.29 |
| CPU zone 12 | 3.17 → 3.16 | 3.18 → 3.43 | 4.49 → 4.62 | 5.15 → 5.34 | 65.60 → 67.27 |
| CPU zone 22 | 3.21 → 3.11 | 3.29 → 3.29 | 4.81 → 4.99 | 4.95 → 5.13 | 73.31 → 76.32 |
| CPU electric post | 3.17 → 3.12 | 3.22 → 3.18 | 4.46 → 4.56 | 4.96 → 5.03 | 39.30 → 42.35 |
| Metal entry | 1.47 → 1.46 | 1.48 → 1.48 | 1.63 → 1.63 | 2.91 → 3.11 | 42.48 → 44.66 |
| Metal combat | 1.58 → 1.58 | 1.58 → 1.57 | 4.51 → 4.59 | 6.43 → 6.41 | 45.58 → 43.52 |
| Metal 21∶9 | 1.09 → 1.10 | 1.10 → 1.07 | 1.17 → 1.17 | 2.51 → 2.58 | 41.03 → 43.78 |
| Metal zone 12 | 1.70 → 1.70 | 1.70 → 1.69 | 1.96 → 1.99 | 6.49 → 6.53 | 75.89 → 81.56 |
| Metal zone 22 | 1.85 → 1.83 | 1.85 → 1.85 | 2.00 → 2.01 | 3.54 → 3.64 | 88.49 → 90.77 |
| Metal electric post | 1.65 → 1.65 | 1.64 → 1.64 | 1.95 → 1.98 | 4.15 → 5.15 | 44.56 → 50.16 |

Across these cases the Vortex median drawing delta ranged from −0.087 to +0.201 ms on CPU and +0.003 to +0.078 ms on Metal. With presentation the medians ranged from 8.16 to 8.50 ms in the revised version. The roughly 8.3 ms cadence persisted with sync requested off. These are not measurements of unconstrained frame rate. Off and Original CPU medians varied by up to 0.281 ms in either direction across pairs. The largest Metal increase for those modes was 0.012 ms.

The electric post on Metal has a higher drawing p95 (4.154 → 5.146 ms). Power changes still require receiver composition and publishing modified words, even with zero new coefficient rays. The first draw can still hitch when switching on Vortex or changing levels. Zone 22 had a median first draw of 90.77 ms on Metal. One of three Metal entry first draws took 151.78 ms. Neither cold cost nor the p95 should be inferred from the steady-state median.

## Remaining checks

- The column profiles approximate full-height cores. A sprite sampled inside its own core stays in shadow. There is no per-pixel sprite silhouette, moving actor shadow or partial-height furniture shadow. Very narrow openings and diagonal edges still depend on probe spacing and conservative guarding.
- Native Vulkan and Direct3D 12 drivers, sustained play on lower-end machines and a room-by-room art pass remain unverified. Keep captures and original assets local.
