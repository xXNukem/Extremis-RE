# Aliens, bad decisions, and the sector next door

You shoot an alien from a doorway. It charges, then apparently changes its mind and goes home. Broken AI? Not necessarily. That's actually one of the more charming discoveries from the original executable: **some enemies are only allowed to pursue you within a specific sector**.

*In Extremis* doesn't have a modern “see player → chase player forever” routine. It has behaviour modes, recorded sector routes, animation tables and a surprisingly strict set of rules for when an enemy wakes up.

## Meet the 28-byte enemy

`GAME.LAB` stores enemy records as **14 little-endian words**. The loader retains their original order:

| Offset | Field | Why we care |
| --- | --- | --- |
| `+0` | Health | Damage and the removed-enemy sentinel |
| `+2` | Behaviour | Controls activation and pursuit |
| `+4` | State | Walking, waiting, attacking, reacting, dying |
| `+6` | Phase | Animation progress |
| `+8` | Sector | Position in the level's sector network |
| `+10`, `+12` | X, Y | Local or record-space position as interpreted by the engine |
| `+14` | Polygon | Current polygon reference |
| `+16` | Angle | **720 units per turn** |
| `+18` | Reserved | Preserved, not given an invented meaning |
| `+20` | Sprite/flags | Frame selection and flipping |
| `+22` | Elevation | Vertical/special-state component |
| `+24`, `+26` | Home X/Y | Where this enemy belongs |

A removed enemy uses a special **`0xffff` health value**. That matters not just for drawing a corpse: it also affects the motion detector and whether the map can open.

The nine **MONS** resource banks describe visual and behaviour families, not nine identical enemies with different textures. Bank 5 has a special jumping/displacement routine; bank 6 has stationary behaviour. Other banks have their own animations and reactions. Don't blindly copy the rules from MONS1 across all of them.

## The four behaviours

| Mode | What DOS does |
| --- | --- |
| **1** | Pursues within the player's sector; returns to its home position when the player leaves. A shot does **not** promote it into permanent pursuit. |
| **2** | Waits until its sector appears in the connected-sector set **or it is hit**; then changes to mode 3. |
| **3** | Can pursue across sectors using the available routes and connections. |
| **4** | Also supports inter-sector pursuit, with its own initial/state rules. |

The distinction between **2 → 3** and **1 staying 1** was recovered from the EXE, not guessed from a playtest. In particular, the hit routine around `0xe11b–0xe127` only promotes **mode 2**.

### An enemy can “see” you while looking the other way

The DOS *connected-sector* list is **not a raycast visibility check**. It is a traversal through the current sector and neighbouring sectors whose connection-state words pass `(state & 0x01ff) != 0`. No field-of-view test is required to wake a mode-2 enemy in that connected region.

A closed door can prevent activation. Start opening it and the connection becomes active immediately, before the visible door has moved. A mode-2 enemy behind you may then wake up. That's original behaviour, not cheating.

The same sector set also determines whether an **unremoved alien blocks the map**, producing `ATTENTION: AN ALIEN IS NEAR!!`. The port's shared implementation is in [`door.cpp`](../../src/extremis/world/door.cpp), used by [`enemy_system.cpp`](../../src/extremis/gameplay/enemies/enemy_system.cpp).

## Navigation: use the links you're given

Enemies traverse the sector/polygon network in `GAME.LAB`. The port uses the original route links and checks dynamic doors. In recorded tests, modes 3/4 could not cross a closed passage, crossed after it opened, and didn't invent a route where there wasn't one.

Normal enemies and MONS5 now apply the traced door clearance before resolving destination-sector decorations. This keeps approaching sprites away from the door plane even when viewed obliquely. [Door clearance instructions and overlap reproduction](../reference/exe/doors.md#enemy-clearance-and-the-sprite-plane).

Mode 1 has a very different loop: chase locally, then work back toward home. This is why doorway combat can feel strange if you're used to newer FPS enemies. **Fidelity sometimes means keeping the odd bits.**

Navigation is still a fidelity project, not a claim that every enemy in every level has been exhaustively playtested. Specific corner cases remain on the list.

## Animation is driven by state, not file order

MONS images are not a simple flipbook you advance from frame zero to the end. For the level-1 bank, the recovered routines include:

| State/action | EXE evidence | Example behaviour |
| --- | --- | --- |
| Walk | `0xe696–0xe703` | Frames 0–4; horizontal mirror alternates with the cycle |
| Wait | `0xe718–0xe74d` | A **32-entry** lookup table, not just a stationary image |
| Attack | `0xe2ae–0xe300` | Seven-phase table; initial phase is part of the original logic |
| React to damage | `0xe10d–0xe16c` | Brief reaction pose then resumes |
| Die | `0xe22b–0xe29b` | Temporary animation, then the removed sentinel |

**Don't assume** a contiguous image range belongs to one animation just because the indices line up neatly. That mistake can make a perfectly good alien suddenly display the wrong body part.

## The SPT files are not sprite animations

`MONS*.SPT` contains **8-byte masks per image**: an **8×8 hit map**. The original code projects a hit point into the frame's rectangle and checks the matching mask bit. In the recovered convention:

- **Bit 1** rejects the shot.
- **Bit 0** allows the hit.

Another lovely quirk: a horizontally flipped sprite does **not** necessarily have its SPT bits flipped again. Tests compared the original mask interpretation across multiple frames, directions and camera heights rather than replacing it with an approximate rectangle.

In the port, [`enemy_system.cpp`](../../src/extremis/gameplay/enemies/enemy_system.cpp) owns enemy state and damage, [`enemy_navigation.cpp`](../../src/extremis/gameplay/enemies/enemy_navigation.cpp) handles route movement, and [`enemy_effects.cpp`](../../src/extremis/gameplay/enemies/enemy_effects.cpp) handles the special death/fragment effects.

### Windows visibility investigation (2026-11-24)

**Port-tested on macOS Release:** original `GAME.LAB` and `DATA/` load all 30 monster banks with no resource errors using `check_level_banks`; the original level-1 `hud_tests` composition visibly draws MONS1 through the production renderer. Synthetic `enemy_tests` now cover a Unicode resource directory and enemy pixels in 4:3 and 21:9, fisheye on/off, and serial/worker rendering. The optional extended `enemy_tests` run with original assets fails its MONS5 movement/attack assertion at placement 13 on macOS; that separate movement result does not establish a visibility failure. These results do not establish why the user-reported Windows build shows no enemies. Initial enemy-load exceptions previously went only to `stderr` in a Windows GUI executable. They now produce a visible error dialog, and `EXTREMIS_ENEMY_TRACE=1` writes bank, instance, on-screen projection and enemy-layer pixel counts to `extremis-diagnostics.log` beside the port settings file. A native Windows run must distinguish a load failure, an empty scene, rejected projection/depth or later composition before a rendering fix is justified. No enemy AI or Vortex code was changed.

**Port-tested on macOS Debug, 2026-11-24:** `check_level_banks` now passes each full `game_lab::loadLevel` result to the production `enemies::System::load`. Its earlier use of `loadBankTable` passed levels without enemy records or sectors, so its success did not establish that original enemy instances loaded. The corrected check loads all 30 levels and reports 9 instances in level 1 and 68 in level 23, with no failures. The startup validator now performs the same full MONS load after its existing file checks; a later initial-load exception shows the existing dialog and returns failure instead of starting an incomplete game. Synthetic `enemy_tests` distinguish missing SPT, malformed SPR, invalid palette size and invalid mask size. This establishes the previous validation gap and silent-failure path in the port, but **does not establish the trigger of the reported Windows failure**. The recent MSVC compatibility commit changed includes in the resource readers and converted `initial_level.cpp` path construction to `std::filesystem::u8path`; the same `DATA` directory supplies SPR, SPT and PAL. A native Windows failure message or execution result is still needed to identify a Windows-specific resource or runtime cause. No DOS behaviour was investigated or changed here.

**Updated report, 2026-11-24.** The Windows build displays enemies, with individual absences reported in some levels. The fresh-level macOS comparison follows all 672 original IDs through 120 updates. Level 27 record 8 reaches the original MONS5 invalid-polygon timeout. A native Windows capture is still needed to identify the reported instances. [Per-record evidence, macOS baselines and Windows reproduction](../reference/exe/enemy-record-comparison.md)

## When an alien hits back

The original player reaction does more than lower a health bar. A hit can create a sequence of health loss and **physical knockback opposite the player's own facing direction** — not necessarily away from the attacker. The reconstructed reaction was traced around EXE `0x165db–0x166bb`.

The working port uses a fixed update step for deterministic behaviour. That is an explicit adaptation: the original DOS loop ties several enemy movements and animations to its iteration rate and an FPS estimator. **18 Hz in the port is not a proven fixed DOS tick rate.**

## Real example: level 1

There are **nine** enemy records in level 1, including waiting enemies in sectors **3, 5, 6, 7, 14, 12, 11, 10** and one mode-4 enemy. Their coordinates and home positions come from the level data, not from hand-placed guesses. The resource bank for an enemy is chosen per level.

A quick way to investigate an apparent bug is therefore: note the **level, sector, enemy index, behaviour and door states** first. “The alien went home” is not a bug report until we know whether it was a mode-1 enemy.

## Motion detector

The powered detector projects the live enemy records from their current sector origin and local position. It takes up to ten records in level order within the detector rectangle and then applies the current sweep phase. It can pick up a stationary enemy through a wall. The panel is forward-biased, and a target directly behind the player produces no visible marker during the sweep. The sweep graphic and the contact markers are separate CASQUE sprites. The markers use their encoded centers so that the contact stays anchored as it fades. [DOS instruction trace and live position-to-pixel validation](../reference/exe/motion-detector.md).

## Enemy generators

Twelve levels have a generator sector table, with 21 enabled entries in the shipped map. Every 800 update units, each intact generator outside the connected-sector set can reuse one removed mode-4 enemy record. Its level supplies the MONS bank and the spawn health. A close enough inventory-bomb blast changes the generator's Entity A variant and stops that generator. [Locations, slot limits and original instruction trace](../reference/exe/nests-and-bomb.md).

## Still on the workbench

Decorative-object collision is applied in `enemy_system.cpp` through `collision::constrainObjets` in `objet_collision.cpp`, including the **±80 angular-unit** response. `tests/enemy_tests.cpp::objetCollisions` covers normal/MONS5 movement, bounds, solidity and the current animated image extent. Specific enemy routes and the final sequence need continued playtesting. See [Known differences](../reference/known-differences.md).

### Enhanced gore performance baseline (2026-12-04, adapted effect, port-tested)

Local working trees at Extremis `b8ada5d` and Vortex `31f8b10` included the uncommitted v10 + MT1 renderer and gore profiler. Original OUTPOST 33 source `Retro FPS/src/game/effects/SurfaceStainSystem.cpp` (SHA-256 `7d92892daa255d5bbc6dd10bfb0790be5514098620cd02aca9085045884b3434`) stamps intensity and color into 32×32 layers on impact. Its wall renderer looks up a layer per column and its plane renderer reuses a layer across a cell. Vortex already accumulates stains in surface space, but composites projected rectangles in an ordered pass after the world is drawn.

A macOS SDL replay exercised level 18, gore enabled, VSync preference off, eight automatic render threads. After each block of 32 presentations it toggled `EXTREMIS_GORE_SKIP_RENDER`, retaining simulation, sprites and upstream depth preparation. Median present-to-present intervals discard the first two frames per block. In an optimized Debug configuration (`-O3 -g`, level selector enabled) at 2292×900, 18 shot inputs spaced 320 ms apart left 146 tiles, 58 projected. With settled stains, medians were 2.852 ms with composition and 2.106 ms with it skipped (720 samples each). The last 90 composited frames averaged 0.794 ms for the pass, 0.753 ms raster, 0.034 ms preparation and 0.000 ms bake at printed precision. During the interval between first and last SIM reports, medians were 2.325 and 2.197 ms. Peak measured simulation tick was 0.307 ms and includes collision and deposition. The controls retain the cost of particle rendering. Debug without optimization, using frame-spaced firing, settled at 120 tiles, 67 projected, 10.292 vs 5.797 ms per presented frame. These encounters have different final deposits.

The aggregate rectangle area includes transparent and hidden samples. The profiler measures neither actual blend counts nor individual emission, collision, stamp and particle drawing costs. These captures establish the recurring composition cost in this encounter. Other viewpoints, large door-attached deposits and exact incident-frame attribution require separate observations. Local raw captures, replay sources and analysis are under `build/gore-diagnosis/evidence/`.

#### Frozen raster audit (2026-12-04)

Compile the engine with the preprocessor definition `VORTEX_DECAL_RASTER_AUDIT`; setting the environment variable `VORTEX_CAPTURE_DECALS` requests a one-shot capture on the next active decal pass. The level-18 SDL replay sets it after the last deposits. The capture uses scratch color buffers and the existing worker pool. At the original resolution it checks regenerated wall depths/coverage against the live inputs and uses the actual pre-decal framebuffer. At half and one-sixth scale it casts new wall rays with the same camera/scene and scaled focals, onto a diagnostic background. All three counted outputs matched their uncounted counterparts exactly. Scope is the decal pass, before sprites and fisheye.

In the 2292×900 repeat, 144 stored tiles yielded 58 projected and 2,878,460 on-screen rectangle samples. Wall samples split into 1,110,207 rejected by the prepared column, 39,424 by wall coverage, 110,702 by geometric/UV clipping, 593,283 transparent and 389,830 blends. Actual wall pixel iterations were 1,076,827. Plane samples split into 404,114 rejected by wall coverage, zero by the subsequent depth comparison, 73,744 clipped, 48,798 transparent and 108,358 blends. All 635,014 plane candidates entered the pixel loop. On walls 337,838 distinct screen positions were visited more than once, including 38,180 blended more than once; on planes these numbers were 210,955 and zero. Another 52,549 positions were visited by both surface classes; none was blended by both.

Live PERF reported 0.766 ms raster. In the frozen mixed pass, the median of 31 uncounted replays was 0.733 ms raster and 0.037 ms preparation. Timing by decal on the slowest band gave 0.655 ms in planes and 0.072 ms in walls (separate instrumented replays). Looking at the exact source alpha along each projected plane scanline before occlusion, 388,462 visits lay outside the first/last nonzero sample (includes completely empty lines); another 41,460 were holes between them. The 61.2% edge fraction is an oracle upper bound for trimming, not a measured speedup. Candidate for testing: reuse per-source-row nonzero alpha extents from the palette/revision bake to clip the plane scanline conservatively; keep existing UV rounding, depth, alpha and order. The diagnostic and frozen tables are in the local build directory `build/gore-raster-evidence/`.

#### Rejected plane-paint integration trial (2026-12-04, Port-tested)

The local level-18 replay writes resolution and VSync preferences only. On this installation the 13-byte EXTREMIS.CFG (SHA-256 `e066a2d7cfad2e8db3a2f53c029d1667757da82b610fa954790c6b2e229af716`) has zero at file offset 12. With those preferences the port inherits flat floors and ceilings. Its scene renderer bulk-fills two colors before casting walls and omits the textured plane pass. A fresh INKCLIP + WALLFACE replay with settled stains measured 2.671 ms per presentation at 2292×900 and 5.316 ms at 3420×1343. Skipping decal composition in alternating blocks gave 2.077 and 4.312 ms respectively.

With `floor_and_ceiling=1`, a prototype split visible plane spans at world tile boundaries and used the selected layer's baked ink directly alongside the plane texture. Walls and dirty tiles used the existing compositor. The prototype still classified decals and checked map entries per frame. The paired SDL replay alternated reference and prototype every 32 presentations in the same encounter, dropping the first two samples of each block. Values below are medians in milliseconds. The impact interval spans the first to last gore simulation report and includes frames between shots.

| Internal pixels | Impact interval, reference → trial | Settled, reference → trial |
| --- | ---: | ---: |
| 2292×900 | 2.466 → 2.456 | 2.756 → 2.706 |
| 3420×1169 | 8.152 → 8.162 | 8.170 → 8.175 |

A separate same-frame comparison rendered both paths from the same wall framebuffer before sprites and fisheye. Maximum differing color pixels reached 733 at 3420×1343 with eight render threads and 2,226 at 3420×1177 in serial. The exact source of these differences remains unresolved. The trial was discarded. Local captures, analysis and the discarded patch (SHA-256 `f69ce9e5651ad870f268d0788f131f20ea26fccdfa77150cfc6ca7c42875db55`) are under `build/plane-paint-trial/`.

## Enhanced liquid and the shared SDK

The optional effect uses the public `vortex::effects::directedSplash()`
template for contact parameters and three ordered release jets.
`enhanced_gore.cpp` computes relative damage, excess damage, impulse and
fatal gain locally. Only a normalized `Spray` and the contact preset reach
`emitSpray`. The port derives the seed from position, tick, bank and actor.
`enemy_system.cpp` owns the damage tables, 18 Hz update and end of the
death sequence.
The release has its own event. The native sprite layers, pulse on proximity,
palette, resource selection and end-of-level exceptions remain local.
The moving particle colour is shade 4 of the same eight-step material
ramp as surface paint. The pool admits 160 live particles. Accumulated
paint accepts 10,240 distinct tiles per level with a matching atlas quota
and a 128 MiB logical payload budget. An intensive sweep of all 30 original
levels reached 8,069 tiles. The allowance leaves about 27 percent above
that workload. At capacity, existing tiles continue to accept strokes and
new tiles are rejected in arrival order. Repeated hits reuse a tile.
Each new region costs one 32 by 32 `StainLayer` plus
the decal, indexing and renderer storage. Disabling the option clears the
simulation and resident paint. Level loads clear the scene. The clock
and frame selection for death remain independent of particle admission.

Use a Vortex SDK providing emitSpray, SplashProfile and Material::shade or the matching
sibling checkout. A pre-extension SDK lacks these declarations. The local
level 18 replay compared 13 frames on software and 13 on Metal at identical
times before and after the extraction, with identical RGB output and
particle, decal and sprite counts in each backend. This is a fixed-camera
regression sample. No original data files are included.
