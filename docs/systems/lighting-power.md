# EXT-LIGHT-001 · Power outages and light post shadows

Historical record. The [atmosphere revision](lighting-atmosphere.md) supersedes the powered exposure, ceiling profile, post cores, sprite response and measurements below. The supply event and night vision rules remain in force.

Only the Vortex mode changes. The [lighting guide](lighting.md) covers configuration and reproduction. The [preceding revision](lighting-revision.md) records the segment adapter, moving doors, SOL alignment and frame-driven calibration. The policy below is **Adapted**. Its checks are **Port-tested**. This pass makes no new DOS claims. The [original surge investigation](../reference/exe/power-surging.md) remains the evidence for the event.

## Supply and exposure

The former renderer inferred supply from the final DAC percentage. Every black pulse left a fraction of the fixtures powered, including the green ceiling. A white blast could replace the pulse, and the final transform also darkened independent effects. The active event itself is a better input.

1. [PowerSurge](../../src/extremis/ui/ambient_effects.cpp) attaches its existing active result to the pulse. It includes the last active update before rearming. The PIT accumulator, random sequence, priority, alarm, battery, travel and pause rules are unchanged. [AppSession](../../src/app/session/app_session.cpp) still advances the event once. [Presentation](../../src/app/session/session_frame.cpp) carries its state through a white blast and through palette suppression.
2. [WorldLights](../../src/extremis/render/first_person/scene/world_lights.cpp) selects normal RGB (.242, .250, .275), down from (.285, .295, .320). In complete shadow the gains are about (62, 64, 70) against neutral 128. SOL power rises from .48 to .52 to preserve the bright lime bands. On a cut the floor falls to (.036, .042, .057), about (9, 11, 15). All installed lamps, monitor and panel patches, door strips, SOL fixtures and placed emitters lose power together. The original art can still reflect light. Muzzle pulses, BALLE flight and impacts and BOMBE remain independent.
3. Fixture IDs stay live at zero intensity. An unpowered monitor skips image measurements. The supply edge reads the latest composed frames even if an animation changed during the cut. Native door motion and new shot positions continue to update the field. The power change itself casts zero new rays. Normal service resumes on the first quiet update.
4. [FirstPersonRenderer](../../src/extremis/render/first_person/presentation/first_person_view.cpp) keeps the original DAC pulse on the instrument panel and its extended edges using Vortex channel tables. During an ordinary Vortex outage the world follows the light field, and the weapon and reticle retain their own brightness. A white bomb flash still covers the frame. Optics always uses the existing green full-frame path and its original pulse. Switching it off while the event is active prepares the dark field again. Off and Original keep their existing full-frame behaviour.

## Light posts

The level 1 supports are placed OBJET billboards with a collision footprint. The ray renderer has no wall segment for their opaque core. The previous shadow list covered solid nonluminous columns and skipped luminous ones. Both plane paths were already using the visibility field. A point light at the sprite anchor would be trapped by a new closed core.

The wider green fitting at (2500, 2300) in sector 4 is OBJET1 image 4. It spans about 64 × 255 level units. Its anchor is at row 83 of 87. The luminous window spans approximately rows 12–46. Moving the source from the midpoint to 33% from the top raises it from Z 116 to 159. The four thin tubes in sector 6 at X 2000/2200 and Y 1700/1900 use image 5, about 11 × 255. These coordinates identify validation views only.

The placement survey over all 30 levels found 105 solid fittings with type prefix 0x5. The shared catalogue selects a fixed square core by bank and image, capped by the native object extent. Mount fractions are measured from the top of the displayed image, with the usual anchor and flip conventions.

| OBJET bank | Image | Placements | Core half-width | Mount |
|---|---:|---:|---:|---:|
| 1 | 4 | 17 | 22 | .33 |
| 1 | 5 | 31 | 4 | .50 |
| 1 | 15 | 8 | 16 | .47 |
| 1 | 16 | 7 | 20 | .32 |
| 2 | 18 | 9 | 18 | .44 |
| 5 | 11 | 18 | 23 | .48 |
| 8 | 20 | 12 | 16 | .35 |
| 8 | 22 | 3 | 18 | .33 |

Each core supplies four two-sided shadow segments for the lifetime of the level, including during an outage. The original visible sprite and collision remain untouched. Each mount retains one omnidirectional light and the existing animation signal. Pitch π/2, softness 1 and width and height 3.2 times the half-width place Vortex's four visibility samples in XY just outside the corners (offset 1.12 times the half-width). A 1.8 intensity scale compensates for shielding of the opposite samples. A powered mount marks its own presentation instance self-lit so the central anchor inside the opaque volume cannot black out the sprite. A cut removes that flag. A reusable copy keeps the gameplay poses unchanged.

This is a full-height approximation. The original sprite including its stand shares one self-lit flag. Very thin supports can produce broader shadows at the 25-unit sampling pitch with the conservative XY guard. Open frames, low lamps, moving characters and cutout silhouettes are outside this approximation.

## Capability matrix

| Requirement | Existing Vortex API | Extremis integration | Vortex extension | Reason | Regression |
|---|---|---|---|---|---|
| Ambient exposure | `Settings::ambient`, `SpanLight`, `Field::update` | Select powered and outage RGB | [RayLighting::setAmbient](../../../VortexEngine/include/vortex/render/first_person/ray_lighting.h) | The ray adapter previously exposed ambient only at construction. Rebuilding would discard spatial coefficients. The setter invalidates the unchanged-source shortcut on an actual change. | [Ray regression](../../../VortexEngine/tests/vortex/ray_lighting.cpp), range, repeated value, restoration, lit point, zero rays, [installed room](../../../VortexEngine/examples/room/cases.cpp) |
| Outage and recovery | `Light::energy`, texture and image revisions | Gate installed sources from the original event, retain IDs and recover the displayed frame | None | Existing energy evaluation supports zero | [Ambient tests](../../tests/ambient_effects_tests.cpp), [native lighting](../../tests/lighting_tests.cpp) in 30 zones, screen phase change |
| Propagation and shadows | `RayLighting::Options::occluders`, `Field::visible`, `guardXY`, `plane`, soft source geometry | Place opaque cores and configure mounts | None | The missing geometry belongs to the game catalogue | Two green post types, moving impact, floor samples, comparison with cores removed |
| Dynamic geometry and effects | `RayWorld`, opening geometry, `Pulses`, `Curve`, `Light` | Keep leaf, muzzle, flight, impact and explosion inputs live | None | Shared visibility and lifetime tracking already apply | Three apertures, flash decay, simultaneous bomb and hit |
| Material response and optics | `Instance::selfLit`, channel tables, overlay border | Powered fittings, instrument pulse and optics bypass | None | Existing presentation layers separate the world and instruments | CPU and Metal, optics, instrument strip, white blast, mode returns |
| Cache, workers and publication | `Geometry::key`, `Field`, `RenderWorkers`, `Map`, `SceneRenderer` | Keep mounts stable, skip fixture measurements while unpowered | None | Existing dirty range upload and spatial caches handle changes | Cold versus warm, unchanged revisions, serial versus parallel, GPU captures and Wrath references |

**ARCH-013 and ARCH-014 self-review — COMPLIANT.** The selected sibling contract SHA-256 was `e300a063516535b6b0a49266144a158b87f7382a4024f362277b21aec071acdb`. The [engine adapter](../../../VortexEngine/src/vortex/render/first_person/ray_lighting.cpp) delegates recomposition to the field. Wrath of Earth RE v0.5.0 uses indexed geometry and shares the underlying field. The ray consumer retains the [production paths and resource lifetimes](lighting.md#production-path-and-engine-changes) for CPU and GPU. No extra light field, shader, worker pool, readback or per-game engine rule was added. The new nonvirtual setter leaves class layout and ABI 4 unchanged. Build against the matching headers and library. Review used vortex-architecture-audit, vortex-safe-refactor, vortex-regression-validation, vortex-architecture-review and woe-vortex-integration. No independent review.

## Paired visual validation

[lighting_validation](../../tools/lighting_validation.cpp) uses the same diagnostic source with the preceding and revised Release headers and libraries. It renders 56 fixed states per backend at 1280 × 720 selection and 960 × 540 output. Camera, FOV, posture, art and animation inputs match across builds. The 40 previously recorded states reproduced all 240 prior captures. The 16 new states cover the two sets of supports and the same corridor before, during and after a cut, with optics and with combat. The circuit steps to zero, then advances 13 units one at a time for the 57% reference pulse. Advancing 628 and then zero exercises rearm and the next quiet update. The renderer also compares live transitions against a fresh field. Combat and door poses are controlled diagnostic inputs.

Mean display luma in CPU rows 0–404, scale 0–255, including the weapon. The lower 135 rows are excluded. Luma here measures the encoded image.

| Same camera and pose | Previous | Revised |
|---|---:|---:|
| Level 1 green corridor, powered and restored | 42.34 | 40.16 |
| Corridor during the cut | 12.71 | 5.34 |
| Optics during the cut | 20.70 | 20.70 |
| Muzzle flash during the cut | 14.79 | 12.06 |
| Plasma in flight during the cut | 13.13 | 6.57 |
| Impact during the cut | 19.75 | 25.41 |
| Monitor at phase 21 | 77.13 | 73.40 |
| Same monitor during the cut | 18.57 | 6.07 |
| Level 12, dense fixtures | 48.63 | 44.15 |
| Level 22, dark room | 23.54 | 21.84 |
| Level 29, organic room | 28.54 | 26.68 |

In the top 107 corridor rows the count of pixels with green ≥225 changed from 11,189 to 11,141. The wall to the right of the monitor still responds to phases 0 and 21 (mean 38.85 to 51.76). The closed door blocks the bomb completely. At 30/60 the left reveal brightens and the right stays unchanged. At 60/60 both sides receive light.

A separate CPU control removed only the new luminous cores, keeping the revised ambient, mounts and light samples. For the wide support the floor rectangle [240,280) × [310,331) measured 50.11 without cores and 41.65 with them. With the impact to the right these values were 115.81 and 44.06 (Metal 44.08). With the impact to the left they were 149.89 and 138.80. For the thin tubes [520,560) × [352,373) changed from 92.06 to 30.46 (Metal 30.45) with just the installed lights. The native test checks the underlying visibility and moves one impact from X 2500 to 2650. A previously blocked floor sample at (2500,2350) then receives light. Its neighbour at (2575,2350) already received the first impact.

## Regression record

Apple M5, macOS 26.6.2 arm64, AppleClang 21.0.0, GPU enabled. The control froze the working trees including the user's existing changes at Extremis `465b43de4cc5891bc62a7447a33f496b2c972123` and Vortex `a84b1a3226d55921e0c0d722ff9718138e2528cb`. Its Vortex source fingerprint was `94ed04e8858e2641c0743a00319c7bee8e51f6633ac4825c3b107b3fba44d329`. The updated standalone engine, both consumers and the usual local Release use `bc9a22499a2cf3864c923d05f1f116325ce4500e9a4b8bdcffc05ba168c3ea99`.

| Check | Result |
|---|---|
| Extremis RE | Release 148/148, Debug 149/149, Debug ASan and UBSan 149/149. Sanitized capture runs completed on CPU and Metal with leak detection disabled. |
| Standalone Vortex | 67/67 Release including the installed room, Metal, light field and ray lighting |
| Wrath of Earth RE | 111/111 Release at `2e05ee06dccdf8fcbd8e4520dfc026fa313ba751` with local Vortex override, FM and GPU enabled. Includes lighting sequence and dynamic GPU tests. |
| Legacy modes | 224/224 BMP files identical byte for byte to the control, paired by mode and backend |
| Parallelism | 168/168 serial CPU files identical to eight render threads including the caller |
| Vortex output | The corridor before and after the event matches exactly. Normal and outage optics match Original and the prior version. Instrument rows match Original for every scene. Maximum frame mean absolute difference between CPU and Metal is 1.352 RGB codes on a 0–255 scale. Individual pixels may differ. |
| Other coverage | Flat planes, FOV 60°, 70°, 98° and 120°, 4∶3, 16∶9, 21∶9 fisheye, animated materials and objects, enhanced gore, mode cycling and level rebinding |
| Resources | All 30 maps load. Level 22 retains 431 emitters with the largest measured field cache at 28,620,816 bytes. The survey excludes textures, scratch buffers and device memory. |
| Compiler and static analysis | Warnings enabled, clang-tidy on 11 affected translation units and the room client. No project diagnostics. External SDL header diagnostics remain. |
| Vulkan and Direct3D 12 | Neither backend was available through SDL on this Mac. The unchanged HLSL passed 24 glslang stage and branch combinations with spirv-val validation. glslang ignores the DXC combined sampler attribute. DXIL and native rendering and timing on those platforms remain unverified. |

The usual local Release (`build/release/EXTREMIS-RE`, SHA-256 `a75a28a59dcb676415c128c57e274cb9b5412cb0c7133f9da04f1406d798454c`) uses the sibling checkout. Its diagnostic reproduced the complete 336-frame set. Local evidence lives in ignored `build/vdl3` with `Comparativa.html`, `visual.csv`, `survey.csv`, `benchmarks.csv` and the test logs. `Validar.command` launches the Release with the existing installation and saved preferences. Select **Options → Graphics → Lighting → Vortex** if needed. The deterministic diagnostic exercises presentation and simulated event inputs. A full live campaign and additional device tests remain manual checks.

## Paired performance

Use the [reproduction commands](lighting.md#reproduction) with 72 measured frames for this pass. The hidden output is 960 × 540 with sync requested off, selection 1920 × 1080 and world 1919 × 674 (1919 × 514 for fisheye). The first 12 draws warm up each case and mode. Three pairs per backend start with the control in runs 1 and 3 and the revised build in run 2. Columns give the median of three draw medians, p95s and first draws in milliseconds, previous → revised. The gallery and CSV also report Off and Original.

The draw timer covers clear, world, instruments and submission. Metal timing excludes GPU completion. Pose preparation and readback are outside the timer. The outage row advances the native event one unit per frame while electricity is off. Its first draw includes construction of the dark field. This is a cold level start. The live transition is covered separately by the zero-ray and cold-equivalence tests.

| Path | Scene | Median | p95 | First draw |
|---|---|---:|---:|---:|
| CPU | Arrival | 4.41 → 4.39 | 4.90 → 4.86 | 34.41 → 29.58 |
| CPU | Combat | 6.14 → 6.11 | 6.75 → 6.73 | 33.39 → 43.93 |
| CPU | 21∶9 fisheye | 4.60 → 4.63 | 5.19 → 5.08 | 39.58 → 46.02 |
| CPU | Level 12 | 4.65 → 4.60 | 5.28 → 5.28 | 73.48 → 76.75 |
| CPU | Level 22 | 4.96 → 4.98 | 5.10 → 5.09 | 80.34 → 86.62 |
| CPU | Animated post | 4.81 → 4.68 | 5.30 → 5.22 | 42.33 → 59.65 |
| CPU | Outage | 6.02 → 4.77 | 6.22 → 5.09 | 30.32 → 37.60 |
| Metal | Arrival | 1.61 → 1.61 | 3.01 → 2.87 | 48.18 → 51.53 |
| Metal | Combat | 4.88 → 4.66 | 6.94 → 6.38 | 46.79 → 59.44 |
| Metal | 21∶9 fisheye | 1.17 → 1.19 | 2.60 → 2.44 | 40.99 → 51.80 |
| Metal | Level 12 | 1.94 → 1.97 | 6.40 → 6.39 | 80.75 → 84.47 |
| Metal | Level 22 | 1.99 → 2.01 | 3.21 → 3.16 | 87.72 → 97.48 |
| Metal | Animated post | 1.95 → 1.95 | 4.99 → 5.09 | 48.84 → 68.10 |
| Metal | Outage | 4.89 → 1.65 | 5.77 → 2.04 | 41.34 → 51.12 |

Steady outage draw medians fell by 1.25 ms on CPU and 3.24 ms on Metal. A changing DAC pulse no longer forces recomposition of every electrical light. Across the three runs the revised outage medians were 4.56–4.86 ms on CPU and 1.64–1.66 ms on Metal. The largest increase among powered scene draw medians was below 0.04 ms on each route. Metal combat varied from 2.38 to 4.71 ms. Including presentation, the revised case medians clustered at 7.99–8.46 ms. This cadence limits conclusions about actual display throughput.

Cold setup remains a cost. In the animated post scene the first draw median increased from 42.33 to 59.65 ms on CPU and from 48.84 to 68.10 ms on Metal. Initial construction includes the extra blockers and four visibility samples on luminous supports. The longest revised first draw in all runs was 100.48 ms in level 22 on Metal. This measurement includes lazy renderer setup and cannot isolate a single cause.

A separate local Release probe timed only `WorldLights::prepare` with eight render threads on already prepared levels. It repeated 15 outage and recovery pairs per level with constant geometry and poses, checking zero new rays and exact map restoration on every cycle. Across the 30 level medians the middle values were 0.476 ms at cut and 0.474 ms on return. The highest level medians were 1.302 and 1.279 ms in level 12. The slowest of the 900 individual transitions took 1.434 ms. The raw samples are in `transitions.csv`. These numbers exclude drawing, presentation and device transfers.
