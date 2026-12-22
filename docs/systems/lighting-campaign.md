# EXT-LIGHT-005 · Ceiling coverage and frame pacing

**Adapted, Port-tested.** This is a follow-up to the [accepted EXT-LIGHT-004 appearance](lighting-atmosphere.md). It changes Vortex placement and internal field preparation. It preserves the [profile catalogue](lighting.md#emitter-catalogue), electrical event, game simulation, display settings, HUD, optics and the two legacy modes. There are no new DOS findings.

## Ceiling placement

In ATILAHUN the panel itself was bright. The texture response had power, but `WorldLights` generated fixtures only where `collision::locate` could select a navigation polygon. Sectors 0, 1, 2, 3 and 22 in that map have walls and no such polygons. The problem precedes ray tracing. Of 627 sectors in the campaign, 69 have this layout. A texture repeat does not depend on navigation.

The [adapter](../../src/extremis/render/first_person/scene/world_lights.cpp) keeps the existing query for partitioned space. For the other sectors it validates the directed wall records, including connections, in vertex order and supplies closed rings to `vortex::regions::Footprint`. Vortex evaluates containment and the even-odd rule. A second ring excludes the interior void in sector 1 of level 2. Invalid or open chains supply no coverage. The records are read once when installing fixtures. Collision data, level geometry and the camera remain untouched.

The visible plane and the fixtures use world X and Y, one 128 × 128 SOL repeat per 400 units. The rectangle U axis follows world Y, so its width is the vertical extent in the texture. Zero yaw and pitch −π/2 aim down from Z 254 to the floor at 0. Keep radius 445, intensity 0.50, exponent 1.65, green RGB (.54, 1, .19), side .65 and power 1.1. The ambient triplets stay (.198, .206, .235) and (.036, .042, .057) under power loss. Probe spacing stays at 25. Electrical power gates the rectangle and the independent material threshold, 150 except 205 on SOL10. Night vision keeps its existing path.

| SOL family | Audit and action in texture coordinates |
|---|---|
| 1, 2, 3 | Retain the narrow repeated rails, wide window and octagonal profile. SOL3 has no campaign placement. The reference level 1 green corridor matches exactly. |
| 4 | Four adjacent panes form one 90 × 28 unit at (52,19). In levels 23 and 28 the track can cross a wall on the half-tile grid. Recover a surviving half at its own centre with half the width in X and half the intensity when the group centre lies outside. |
| 5 | In levels 3, 19, 21, 22 and 24 replace the assumed 64-texel spacing with windows at (33,31) and (34,96), each 34 × 46 per full tile. Level 3 goes from 93 to 124 ceiling groups. |
| 6, 7 | Retain the paired bars and segmented tracks. A group centre may lie in the gap between luminous panes. A dark centre texel alone cannot classify the group. |
| 8 | In levels 6, 16 and 18 the two tracks cross the repeat seam or the half-tile grid. Use X 67 and 124, widths 38 and 39, factors 1 and .8. The upper panes have Y 25 and height 30. The lower groups have Y 97 and height 53. Apply the same surviving-half rule as SOL4. |
| 9, 10 | Retain the two narrow tracks and sparse organic accents with their existing reduced power. Decorative green texture detail is not sufficient evidence for another fixture. |

The initial-pose inventory includes 1,796 level/material entries across ceilings, floors, walls, visible door faces and placed objects. Of those, 143 wall, 104 door and 82 object entries select spatial profiles. Counts are by bank slot and level, not by pixel. There is no independent powered floor family. The bright flecks on SOL4 and organic SOL10 remain receivers. Stationary wall sources remain one unit inside the face at 55% height. Door energy follows visible span. ADALLE and animated OBJET use the displayed image revision and the existing per-instance pose and region rules. Their on/off states, heights, anchoring and colour curves remain unchanged. Current SOL tiles are static. Only the powered portions of objects and ceilings have an independent material response.

The local `materials.csv` records bank, slot, uses, bright texels, profile, parameters and animation signal. `survey.csv` includes 5,451 → 5,947 total sources, 3,175 → 3,671 ceiling rectangles and their direct downward visibility. No final centre-to-floor ray was blocked at the sampled pose. A supplementary 4-texel grid within navigable polygons found 48,631 → 26,768 bright samples outside a visible rectangle with a four-world-unit margin, out of 276,981. This heuristic includes borders, organic detail, clipped groups and occluded samples. It excludes the missing sectors by construction. The count cannot measure missing lights or screen luminance.

## Projection and shadows

The local gallery opens on level 3. Isolating one rectangle at (2503.125, 3296.875, 254) leaves material response, the camera and other geometry fixed. The table gives CPU luminance on an 8-bit scale from actual captures. Single-source and ambient columns mute other spatial sources. The other columns retain unrelated lights. See `receivers.csv` for pixel bounds. The actor is staged from the native bank.

| Level 3 crop | Ambient and materials | One rectangle | No ceiling emission | No ceiling self-light | Both |
|---|---:|---:|---:|---:|---:|
| Floor | 12.04 | 14.06 | 13.73 | 21.00 | 21.00 |
| Wall | 44.98 | 74.24 | 77.05 | 122.55 | 122.55 |
| Enemy | 64.73 | 103.60 | 97.63 | 144.35 | 144.35 |
| Ceiling window | 162.97 | 162.97 | 164.49 | 99.91 | 164.49 |

The suspended object in the adjoining room rises from 31.13 to 54.76 with ceiling emission. On level 18, the floor region containing blood goes from 12.71 without ceiling emission to 26.60 with it, 2.92 during the cut and 42.67 with the weapon flash. The test starts with ten persistent marks and 146 particles. Restoration reproduces the powered frame. These are averages of regions including the receiving surface.

The masked planes use world orientation, height, anchor, actual opacity and both windings. They are shadow-only geometry. A separate light can still fill a shadow. There was no evidence warranting a different volume or a change to the floor guard. In the orbit control a single impact moves in 45° steps at radius 88 and height 80. The comparison removes only sprite occlusion. On CPU, pixels darkened by more than four codes in the lower left crop change from 16,474 at 90° to 31 at 270° for the post, and from 20,888 to 94 for the actor. On the right the actor changes from 937 to 3,578. All sixteen poses on both renderers have a measurable shadow. `azimuth.csv` records screen regions, not exact world-space silhouette dimensions.

Check the low, high, overhead, two-source, yaw, actor movement, pillar, tube and door views in `Comparativa.html`. Near-vertical illumination can produce a short shadow. The 25-unit lattice smooths fine cutouts and crossed planes approximate a solid from oblique directions. No artificial spot or dark decal was added. Camera yaw leaves caster orientation unchanged. Translation can still change which door faces are submitted by `prepareOpeningSurfaces`. A changed receiver set requires recollection. This is separate from masked object motion.

## CENTRAL7

The diagnostic resolves the actual continuation through `continuation::find` and `cameraAtStart`. It starts at (320,3100), sector 1. The main tour includes that entry plus 48 stops chosen inside sector polygons. Each stop samples 16 angles, a small collision-constrained displacement, normal enemy updates at 1/60 per step and four staged projectile/impact effects plus weapon pulses over the final third. Enemy state carries across stops. The nine other unpartitioned sectors were sampled separately for 16 frames each in all three modes. Together the runs cover all 58 sector IDs. Their Vortex p95 improved from 28.97 to 14.34 ms on Metal and 38.67 to 24.75 ms on CPU. These tests reposition the camera between stops. They are reproducible stress sequences, not a continuous manual playthrough.

The active map has 921 static segments, 61 doors, 64 objects and 68 actors. Each caster can contribute four masked faces. Large groups of poses update together. Beyond 128 old/new mask bounds the field conservatively uses their union. Previously, unchanged sources near the union detached receiver lists and repeated spatial searches per receiver. The 146 Metal frames with at least 25 actor pose or image changes took 25.04 ms on average to prepare light, including 17.25 ms collecting dependencies and 6.45 ms in probe jobs. The revised values are 11.23, 6.47 and 3.80 ms. Freezing the actor layer but continuing the simulation reduces mean preparation from 8.70 to 3.58 ms in the baseline and from 4.19 to 2.37 ms after the change. Door submissions and changing sources still incur work.

Vortex Render now gathers ordered, front-facing blockers once per emitter. A conservative distance bound skips unreachable patches on stable layouts. After the interpolation guard, a segment bound skips disjoint triangles. For unchanged sources and unchanged receivers, changed masks recheck the existing contributions in place. Changed visibility keys still schedule full samples. The worker row list retains its storage. Compact layout, time tracks, pending work, upload policy and synchronous worker coordination keep their contracts. There are no gameplay identifiers, new public declarations or ABI changes in Vortex.

| Path | Mode | Revision | FPS | Mean | p50 | p95 | p99 | Worst | Cold | Prep | GPU active |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Metal | Off | pre | 121.36 | 8.24 | 8.27 | 9.02 | 9.24 | 9.38 | 0.00 | 0.00 | 4.22 |
| Metal | Original | pre | 121.18 | 8.25 | 8.28 | 9.03 | 9.29 | 9.52 | 0.00 | 0.00 | 4.29 |
| Metal | Vortex | pre | 72.69 | 13.76 | 9.27 | 28.17 | 29.80 | 30.87 | 76.19 | 8.70 | 6.80 |
| Metal | Off | post | 121.39 | 8.24 | 8.26 | 9.02 | 9.21 | 9.41 | 0.00 | 0.00 | 4.14 |
| Metal | Original | post | 121.13 | 8.26 | 8.27 | 9.06 | 9.28 | 9.39 | 0.00 | 0.00 | 4.49 |
| Metal | Vortex | post | 103.07 | 9.70 | 8.90 | 13.71 | 16.03 | 16.75 | 51.82 | 4.19 | 6.83 |
| CPU | Off | pre | 120.58 | 8.29 | 8.30 | 9.05 | 9.27 | 9.39 | 0.00 | 0.00 | — |
| CPU | Original | pre | 120.46 | 8.30 | 8.30 | 9.06 | 9.28 | 9.37 | 0.00 | 0.00 | — |
| CPU | Vortex | pre | 44.35 | 22.55 | 17.60 | 41.49 | 43.12 | 44.49 | 53.52 | 9.05 | — |
| CPU | Off | post | 120.60 | 8.29 | 8.33 | 9.02 | 9.25 | 9.36 | 0.00 | 0.00 | — |
| CPU | Original | post | 120.47 | 8.30 | 8.28 | 9.06 | 9.27 | 9.39 | 0.00 | 0.00 | — |
| CPU | Vortex | post | 55.66 | 17.97 | 15.93 | 26.66 | 27.80 | 29.24 | 31.53 | 4.45 | — |

The main tour uses 781 warm frames per row. The first three frames are excluded. Frame time includes simulation, draw and presentation in a hidden SDL window. It excludes resource loading, test path generation, event polling and metric collection outside the draw. FPS is 1000 divided by mean frame time. Percentiles use nearest ranks. The cold column is the first lighting preparation. The diagnostic times CPU encoding and submission independently of Metal. GPU active time is the union of command buffer execution intervals from Metal completion timestamps. The separate `device` column in the CSV spans first GPU start to last end and can include gaps. Neither number is added to CPU time. CPU rendering also uses SDL presentation. No device timestamps are attributed to that path.

On Metal, mean draw time excluding lighting was 1.28 → 1.31 ms, including 0.044 ms for lighting buffer staging in both versions. Mean simulation was 0.062 → 0.061 ms. Caster comparison and quad generation each averaged approximately 0.003 and 0.002 ms. Spatial index preparation averaged 0.159 → 0.157 ms. Dependency collection fell from 6.32 to 2.71 ms and parallel visibility from 1.77 to 1.03 ms. Mean publication was 106,246 → 106,755 dirty bytes per frame. These are logical map ranges, not driver traffic. Cache hits were 89.63% → 91.08% of recorded lookups. Peak coefficient plus map storage fell from 23.22 to 21.54 MiB. Peak sampled process RSS fell from 161.3 to 154.7 MiB on Metal and from 276.2 to 271.7 MiB on CPU. RSS includes resources and presentation. It is not a GPU memory measurement.

In separate Metal runs at the continuation entry, the warm p95 with only rotation and a fixed scene stayed near 9.3 ms. Driving the first door through its phases while updating enemies gave 28.05 → 15.43 ms. Continuous staged combat gave 30.63 → 17.74 ms. A separate 96-step sweep near the first enemy with 14 persistent marks and 139 initial particles gave 29.22 → 15.96 ms. Level 18 with ten marks and 146 initial particles gave 27.05 → 16.33 ms. The latter runs keep the full effect pipeline active. They do not measure isolated shader cost.

## Campaign

Apple M5, macOS 26.6.2 arm64, AppleClang 21, SDL3, GPU enabled, eight render threads including caller. Matching Release runs used auto aspect, scale 8, 120° FOV, fisheye, textured planes, enhanced gore and sync off. The selector was 2560 × 1664, internal world 2952 × 1200, output 1280 × 832. The rendering preference was the only mode change. No capture readback ran in the timed passes. Each map has 34 steps per mode and renderer, including rotation, motion, animation and combat effects. The 31 warm samples per cell give a screening estimate. The p99 here is the maximum. Initial field cost is one cold observation per mode and map. Metal and CPU have different presentation pacing. Repeat on the target machine before setting a performance budget.

Unweighted mean cold preparation fell from 30.12 to 18.79 ms on CPU and 50.00 to 37.50 ms on the Metal path. Warm light preparation averaged 2.85 → 1.34 and 3.20 → 1.93 ms respectively. SOL8 remains expensive. Levels 6, 16 and 18 have the highest warm p95 on both paths. Level 16 adds 172 ceiling groups and grows from 35.93 to 42.95 MiB in peak field storage. Its cold Metal preparation goes from 100.64 to 91.39 ms in this pair. Level 12 has the highest mean Metal preparation. Level 22 also remains expensive on entry.

**Table key.** Rings counts sectors without navigation polygons. Counts use the initial inventory view, so camera-dependent leaf counts can differ from continuation starts. Geometry is walls / doors / objects / actors. Cold and warm preparation are CPU milliseconds on the Metal path before → after. Warm is the mean. Frame columns show revised p50 / p95 / p99 in milliseconds. Active is mean Metal execution. `campaign.csv` includes the corresponding CPU cold and warm times and both baselines. `benchmarks.csv` has all three modes, both renderers, stages, counters, bytes, RSS, peaks and throughput.

| Level | SOL | Rings | Ceiling | Sources | Geometry | Cold | Warm | CPU frame | Metal frame | Active |
|---:|---:|---:|---:|---:|---|---|---|---|---|---:|
| 1 | 1 | 2 | 75 → 82 | 147 | 250 / 15 / 27 / 9 | 43.4 → 28.5 | 1.6 → 1.1 | 14.1 / 16.6 / 16.6 | 8.4 / 9.2 / 10.8 | 3.1 |
| 2 | 2 | 5 | 49 → 70 | 173 | 351 / 15 / 35 / 12 | 42.7 → 26.6 | 2.9 → 1.7 | 15.8 / 20.2 / 20.2 | 8.4 / 9.8 / 10.7 | 7.2 |
| 3 | 5 | 5 | 93 → 124 | 217 | 409 / 23 / 33 / 18 | 55.6 → 39.2 | 2.2 → 1.5 | 14.3 / 20.2 / 20.9 | 8.5 / 14.1 / 17.5 | 3.4 |
| 4 | 2 | 2 | 21 → 25 | 74 | 168 / 9 / 8 / 9 | 28.3 → 20.3 | 1.7 → 1.1 | 14.6 / 15.8 / 16.1 | 8.3 / 9.3 / 9.5 | 4.8 |
| 5 | 1 | 1 | 88 → 91 | 149 | 275 / 16 / 28 / 12 | 47.2 → 33.5 | 3.4 → 2.1 | 14.7 / 19.0 / 20.0 | 8.5 / 9.2 / 9.4 | 2.6 |
| 6 | 8 | 3 | 223 → 304 | 425 | 452 / 27 / 33 / 24 | 96.7 → 75.5 | 5.9 → 3.2 | 15.2 / 32.8 / 33.0 | 8.4 / 19.3 / 20.2 | 5.4 |
| 7 | 6 | 1 | 53 → 54 | 72 | 356 / 18 / 29 / 21 | 36.1 → 26.2 | 2.7 → 1.7 | 14.2 / 16.9 / 18.3 | 8.4 / 9.3 / 11.7 | 3.1 |
| 8 | 1 | 1 | 96 → 100 | 172 | 257 / 11 / 28 / 13 | 48.6 → 32.7 | 2.9 → 1.7 | 14.5 / 17.9 / 19.1 | 8.3 / 9.3 / 11.0 | 2.3 |
| 9 | 2 | 2 | 48 → 51 | 124 | 305 / 18 / 35 / 18 | 40.5 → 32.3 | 3.1 → 2.0 | 15.1 / 19.2 / 19.2 | 8.5 / 9.8 / 10.8 | 4.6 |
| 10 | 6 | 2 | 90 → 93 | 149 | 491 / 31 / 55 / 34 | 46.6 → 35.0 | 3.1 → 1.7 | 15.0 / 18.8 / 19.1 | 8.5 / 10.8 / 11.6 | 2.4 |
| 11 | 1 | 1 | 58 → 61 | 119 | 168 / 10 / 30 / 17 | 34.1 → 25.6 | 2.4 → 1.7 | 15.0 / 19.4 / 19.5 | 8.6 / 10.1 / 12.3 | 3.2 |
| 12 | 2 | 2 | 127 → 131 | 375 | 727 / 38 / 120 / 35 | 91.5 → 60.2 | 8.5 → 3.4 | 15.5 / 26.7 / 27.4 | 8.5 / 14.5 / 15.2 | 2.5 |
| 13 | 6 | 2 | 103 → 106 | 165 | 535 / 34 / 48 / 34 | 53.7 → 36.4 | 2.9 → 1.6 | 14.9 / 21.7 / 22.4 | 8.5 / 13.0 / 13.2 | 3.1 |
| 14 | 2 | 3 | 50 → 55 | 136 | 318 / 20 / 47 / 23 | 38.6 → 31.5 | 3.2 → 1.9 | 15.2 / 20.0 / 20.8 | 8.3 / 9.5 / 12.4 | 2.7 |
| 15 | 1 | 3 | 130 → 141 | 246 | 333 / 22 / 58 / 24 | 31.7 → 38.4 | 2.8 → 2.0 | 15.7 / 22.4 / 22.9 | 8.4 / 13.0 / 14.5 | 4.5 |
| 16 | 8 | 2 | 294 → 466 | 617 | 558 / 26 / 37 / 33 | 100.6 → 91.4 | 5.8 → 3.3 | 15.8 / 33.3 / 33.4 | 8.6 / 18.9 / 19.8 | 3.2 |
| 17 | 6 | 3 | 39 → 43 | 83 | 263 / 17 / 15 / 19 | 35.2 → 21.6 | 2.4 → 1.5 | 14.4 / 17.0 / 17.1 | 8.5 / 10.9 / 11.1 | 7.7 |
| 18 | 8 | 2 | 195 → 245 | 316 | 327 / 22 / 39 / 26 | 73.5 → 57.2 | 3.8 → 2.7 | 15.0 / 27.0 / 27.5 | 8.5 / 18.9 / 19.2 | 3.2 |
| 19 | 5 | 2 | 96 → 100 | 174 | 297 / 18 / 20 / 17 | 46.3 → 32.7 | 3.7 → 2.4 | 14.9 / 21.1 / 22.1 | 8.4 / 12.3 / 12.5 | 3.3 |
| 20 | 2 | 1 | 5 → 6 | 16 | 30 / 1 / 1 / 13 | 7.2 → 4.8 | 1.3 → 0.8 | 14.4 / 16.1 / 16.4 | 8.3 / 9.2 / 9.2 | 2.5 |
| 21 | 5 | 2 | 112 → 120 | 219 | 375 / 22 / 18 / 23 | 39.2 → 32.9 | 3.6 → 2.3 | 15.2 / 21.3 / 22.5 | 8.4 / 11.4 / 11.7 | 2.3 |
| 22 | 5 | 1 | 271 → 272 | 432 | 810 / 48 / 40 / 45 | 95.5 → 69.9 | 4.4 → 2.4 | 16.1 / 26.3 / 27.3 | 8.5 / 16.7 / 17.6 | 2.4 |
| 23 | 4 | 10 | 129 → 161 | 278 | 921 / 61 / 64 / 68 | 75.7 → 52.1 | 3.9 → 2.1 | 15.1 / 26.0 / 27.5 | 8.7 / 15.5 / 19.9 | 3.7 |
| 24 | 5 | 1 | 66 → 69 | 106 | 181 / 11 / 9 / 12 | 33.5 → 23.7 | 2.3 → 1.6 | 15.0 / 17.7 / 17.9 | 8.4 / 10.4 / 15.0 | 4.9 |
| 25 | 7 | 1 | 51 → 54 | 75 | 181 / 13 / 9 / 15 | 36.0 → 24.4 | 2.2 → 1.3 | 14.6 / 16.1 / 16.8 | 8.3 / 9.3 / 12.2 | 5.5 |
| 26 | 7 | 3 | 86 → 93 | 143 | 283 / 17 / 21 / 20 | 46.0 → 34.9 | 2.8 → 1.7 | 15.5 / 20.0 / 21.7 | 8.5 / 11.2 / 13.3 | 5.0 |
| 27 | 7 | 1 | 106 → 109 | 173 | 429 / 37 / 30 / 35 | 33.2 → 35.2 | 3.3 → 2.2 | 14.6 / 21.0 / 22.0 | 8.4 / 12.5 / 15.3 | 3.3 |
| 28 | 4 | 2 | 66 → 85 | 149 | 523 / 39 / 36 / 35 | 48.0 → 32.5 | 3.3 → 2.2 | 14.8 / 20.7 / 21.1 | 8.5 / 13.4 / 14.9 | 4.6 |
| 29 | 9 | 2 | 269 → 273 | 300 | 190 / 6 / 1 / 7 | 61.5 → 43.4 | 3.0 → 1.9 | 15.6 / 18.2 / 18.6 | 8.3 / 9.3 / 9.3 | 4.1 |
| 30 | 10 | 1 | 86 → 87 | 123 | 452 / 28 / 17 / 1 | 33.3 → 26.4 | 1.1 → 0.8 | 14.0 / 15.3 / 15.5 | 8.4 / 8.9 / 9.2 | 4.4 |

## Architecture matrix

| Capability | Existing Vortex API | Extremis adaptation | Vortex change and reason | Evidence |
|---|---|---|---|---|
| Coverage | `polygonContains`, `polygonBounds`, `regions::Footprint` | Supply closed sector wall rings, preserve inner voids | None | 30 maps, level 2 hole and level 3 row assertions |
| Emission and colour | `Shape::Rectangle`, `RayLighting::setPlaneEmission`, `Light` | SOL4/5/8 centres, dimensions, half groups and supply | None | Isolated window, powered, unpowered and material-only controls |
| Animation, power and combat | Image revisions, `Curve`, `Pulses`, `setAmbient` | Reuse existing ADALLE, OBJET, circuit and weapon inputs | None | Phase captures, outage and restoration tests |
| Actors, doors and shadows | `setCasters`, `Catalog`, `Field`, `prepareOpeningSurfaces` | Same masks, orientations and leaves | Internal ordered blocker reuse and conservative pruning for repeated visibility work | Orbits, transparency, two lights, moving poses versus cold map, door phases |
| Incremental field | `Field::update`, `RenderWorkers`, stable layout | Same layers and source IDs | Private refresh of mask dependencies and row storage to avoid rebuilding unchanged receiver relations | Paired campaign, CENTRAL7, serial versus parallel, Vortex and Wrath tests |
| Surface effects and display | `SpanLight`, `SurfaceEffects`, `SceneRenderer` and CPU presentation | Same paint, actor, particle and instrument layers | None | Blood, combat, night vision, fisheye, wide and flat captures |

**ARCH-013 and ARCH-014 self-review verdict — COMPLIANT** under the [versioned review](../README.md#architecture-review) and [contract](../../../VortexEngine/docs/architecture-contract.md). The path is `AppSession` → `FirstPersonRenderer::draw` → `WorldLights::prepare` → `RayLighting::update` → `Field::update` → existing workers, map and display. The Wrath of Earth RE lighting integration shares the field and scheduling. Its grid placement is specific to that consumer. The game supplies resource and world semantics. Vortex owns containment queries, spatial work, occlusion, response, workers and publication. The local architecture, safe refactoring and regression skills plus the engine and Wrath integration guidance were used. There was no independent reviewer.

## Windows regression checks

EXT-WIN-053, 2026-12-22. The original MSVC Release CPU run stopped at view 74, `actor-lamp`, with `actor-lamp changed after switching lighting`. It had written 222 images. The second Vortex pass in the sequence Off, Original, Vortex, Original, Off, Vortex changed 18 pixels by one code. This reproduced with one and eight workers. The actor-red view had not started. Correcting visibility segment bounds in Vortex alone restored repeatability. See `docs/lighting.md` in the engine checkout. The validator, HUD checks, source settings and field cache policy are unchanged.

The rebuilt Windows x64 Release produced 306 captures per backend on CPU, Direct3D 12 and Vulkan. CPU hashes matched between one and eight threads. Against the previous Windows run, Off and Original matched for all 74 available CPU views and all 102 Direct3D 12 views. The two GPU APIs matched each other in Off and Original. In Vortex mode the greatest full-frame mean absolute RGB error against CPU was 0.000180 codes on either API. Individual edge pixels can differ. The strict engine fixtures still require exact equality. See [SDR presentation and historical luminance](lighting-atmosphere.md#windows-sdr-presentation).

Vulkan process private memory peaked near 2.1 GiB over the capture sequence with both engine versions. The six-scene timing run with 250 frames per mode peaked at 348 MiB. Check longer sessions with repeated scene and resource changes. The Windows run used an RTX 4080 and SDL 3.4.22. The macOS results below describe the earlier campaign audit.

### Windows frame times

The first correct segment bounds added about 0.22 ms to the CENTRAL7 median. Swapping the field and shader libraries independently traced this to the field. Once transmission is zero in all channels, the point query can stop visiting the remaining obstacles. All 306 images per backend matched the corrected exhaustive traversal byte for byte.

Release, Ryzen 9 3900X, eight render threads, 1280 × 720 selector, 960 × 540 output, Vortex lighting and sync off. The table shows median total frame times including presentation, in ms. Four alternating pairs per API used the same two views, 12 warm-up frames and 210 measured frames each. The baseline uses the previous engine and the same SDL3 build.

| Backend and view | p50 before | p50 after | p95 before | p95 after |
|---|---:|---:|---:|---:|
| D3D12 CENTRAL7 | 3.351 | 3.360 | 5.424 | 5.641 |
| Vulkan CENTRAL7 | 3.136 | 3.130 | 4.497 | 4.494 |
| D3D12 moving door | 4.005 | 4.140 | 5.593 | 5.835 |
| Vulkan moving door | 3.794 | 3.912 | 4.774 | 4.619 |

The moving door retained a small median cost on both paths. A separate three-pair run of 80 frames per mode measured 4.667 → 4.676 ms CPU p50 in CENTRAL7. The fixed poses do not cover the full movement tour or sustained interactive play.

## Reproduction and limits

The ignored `build/vdl5/` directory contains the local gallery, data, scripts and frozen source snapshots. Its `pre` directory preserves prior local work and the original settings. The uninstrumented [capture tool](../../tools/lighting_validation.cpp) takes `GAME.LAB cpu|gpu OUTPUT 0`. Review the same camera and state in the two versions. Control builds override only the selected source or caster input. `tour.cpp`, `probe.h`, `instrument.py` and `time.mm` are diagnostic-only. `analysis.py` summarizes the paired runs. These files and original-resource captures should stay local.

- 102 fixed views per mode and renderer at 960 × 540 output. All 408 Off and Original comparisons match byte for byte. The 306 serial CPU images match the parallel path. The largest full-frame mean absolute RGB difference between CPU and Metal is 1.323 codes. HUD checks use the appropriate legacy reference. The earlier 80-view set reproduces all 480 reference images. The separate engine optimization control retained the reference pixels.
- The motion set has 186 captured frames per version and renderer at 1280 × 832. The diagnostic checks camera, sector, simulation step and changed actor counts across versions. Four additional sequences at 960 × 540 hold the camera fixed for 32 steps each. The moving actor, ADALLE and flash-on-blood sequences match across versions on both paths. The door view receives restored entrance light. The gallery plays captured frames at inspection speed. It is not a benchmark.
- Release 148/148, Debug 149/149, Debug ASan and UBSan 149/149 with leak detection disabled. ASan initially detected an invalidated reference in the new test fixture. Copying the prototype before vector expansion fixed it. Vortex 67/67 and Wrath 111/111. Warnings enabled and clang-tidy run on the five affected translation units. External SDL header diagnostics remain.
- The rebuilt Release matches all 612 fixed captures from the uninstrumented validation build. CPU and native Metal ran here. SDL reported Vulkan and Direct3D 12 unavailable. No public engine interface changed. Vortex Editor was not exercised. Long interactive sessions, native Windows/Linux backends and manual acceptance remain open.
- Release engine manifest `2dfcf4ae8f7f9d13e17c0f22a27731ad59714bbce15527f69a08c18f1debdb47`, API 2, ABI 5. The same source manifest was used by the three Extremis suites, Vortex and Wrath.
