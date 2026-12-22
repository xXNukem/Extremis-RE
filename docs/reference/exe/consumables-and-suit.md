# Consumable movies and suit damage

Static inspection and port validation on 2026-12-21. Offsets below are absolute file offsets into the EXE unless a resource is named. Brackets denote DOS memory. No live DOS session was measured.

| Local input | SHA-256 |
| --- | --- |
| `EXTREMIS.EXE` | `7b2883d5fccdd75d75e4832cf55a82a46358ffb25d7c037b2fa12551ba32f397` |
| `GAME.LAB` | `acd5eb522ef45acdded0e062a5c94c6c78b69a93cf7c85d248cb1f7efcb61b2c` |
| `INJECT.ANM` | `f677c3780cab046ea318e4f9cbb36f2476cfcb58a0e69f2c284ad1d38ba52a09` |
| `OXYGEN.ANM` | `4636161775e62d5fe10e04396b04eebaf0cb838eeb8ce202121d7f9e70d52ac9` |
| `CASQUE.SPR` | `c8670b466a97df1aec097a1d8780e5a712494be5867927c28b7fd5ceb4f25349` |

## Inventory decisions

**EXE-confirmed.** The inventory dispatcher at `0x1bbef–0x1bc1e` sends section 1 to `0x1bd1c` and section 2 to `0x1bdf4`. Both paths commit the effect before calling the movie player.

- **Oxygen.** At `0x1c446–0x1c4f3` the reserve dword `[0x544f]` maps absent (−1), empty (0) and filled to UI states 0, 1 and 2. At `0x1bd21–0x1bd53` the first two states exit, as does AX = 1 from the prompt at `0x1ccf7`. The two dwords at `[0x548d]` and `[0x544f]` exchange values at `0x1bd59–0x1bd6e`. The call setup at `0x1bd96–0x1bdc0` selects `DATA\OXYGEN.ANM` (file `0x1aada`, pointer `0x1a8da`), mode −2 and delay 20. The call at `0x1bdbb` enters `0x1470f`.
- **Injector.** Inventory entry sorts the signed words `[0x5459]` and `[0x545b]` in descending order at `0x1ab48–0x1ab68`. The UI at `0x1c50a–0x1c693` distinguishes none, one empty, one filled, two empty, filled plus empty, and two filled (states 0–5). At `0x1bdf4–0x1bf37` states 0, 1 and 3 exit. In 2 and 4, AX = 1 cancels, otherwise the first slot becomes zero. In 5, AX = 2 cancels, AX = 0 moves the second slot to the first, and either accepted choice clears the second. A successful use writes 1000 to health `[0x5491]`. At `0x1bf5f–0x1bf89` the arguments identify `DATA\INJECT.ANM` (file `0x1aaca`, pointer `0x1a8ca`), mode −2 and delay 16. The call at `0x1bf84` enters `0x1470f`.

## Oxygen after a completed film

**EXE-confirmed, rechecked against the EXE hash above.** The exchange at `0x1bd59–0x1bd6e` loads both dwords before writing either one. The earlier checks at `0x1bd21–0x1bd53` test the menu state and cancellation only. There is no comparison with the active charge. Either positive bottle can therefore be selected again. At `0x14205–0x1422e` only −1 suppresses the reserve icon.

- The positive-reserve branch at `0x1c4c4–0x1c4ed` computes `floor([0x544f] × 100 / 288000)`. The routine at `0x1d022–0x1d059` writes three decimal digits to `[0x230b4]` within the bottle level label at `[0x230a1]` (file `0x232a1–0x232b7`). The use and decline prompts are separate strings at file `0x232b8` and `0x232cb`. A partial reserve remains usable even if the displayed integer rounds down to zero.
- Cabinet item kind 1 at `0x19039–0x190af` reads the same reserve. An absent bottle leaves `0xffff` in the cabinet and an empty one leaves `0x1000`. Both install the new amount × 160. Positive charge takes the choice path. At `0x19367–0x193b2`, result zero in `[0x1a884]` stores `0x1000 | floor(old reserve / 160)` at cabinet offset +6 and installs the new amount × 160. This is separate from changing the active tank. Through v0.5.3 a charged reserve blocked pickup. [EXT-INV-001](#locker-transactions) implements the comparison and confirmed exchange.

**Port-tested.** The reversible operation predates the films. Base `465b43de` already called `Inventory::useOxygen` from X and inventory. The port accepted any positive reserve and labelled it “Use oxygen bottle” without displaying the charge. The modal input guard prevents a second transaction during playback. Once playback finished, a new input legitimately reached the old exchange again.

**Adapted by user request.** Both entry points call `ItemSession::useConsumable` and [Inventory::useOxygen](../../../src/extremis/gameplay/player/player_inventory.cpp). The new `canUseOxygen` condition requires a living player and a positive reserve strictly greater than the active oxygen, in ticks. It also gates the confirmation prompt. The underlying `Vitals::exchangeOxygen` still swaps both quantities. Only normal breathing reduces their total. If the active charge later falls below the retained reserve, it can be used again. The inventory and prompt show the truncated reserve percentage in all three languages, with `<1%` for a positive trace charge since EXT-INV-001. The percent sign uses the existing inventory text renderer's mark support. Empty and absent bottles retain their distinct labels.

## Movie entry, timing and return

**EXE-confirmed.** Normal inventory entry at `0x6f17–0x6f29` clears the message queue, sets mode `[0x1a87c] = 0` and calls `0x1ab2e` synchronously. The return path at `0x6f7d–0x6f98` sets `[0x1428] = 1`, `[0x142a] = 159` and `[0x5425] = 0xffff` before jumping back to `0x6c25`. There is no gameplay update inside the following inventory movie loop.

- The two call sites above supply callback −1, black RGB and mode −2. The player reads the ANM1 count at header +4 and sets palette entry zero to black at `0x14738–0x14782`. At `0x14783–0x147b9` mode −2 passes 100 percent to `0x14611`. This sets the palette to black (`0x1464a–0x14668`, DAC transfer at `0x1468e–0x146bb`). Page and tick counters `[0x14956]` and `[0x1428]` reset at `0x147bc–0x147c5`.
- At `0x14811–0x1485b` the player decodes a complete or delta page, bypasses the callback at `0x1482a`, waits for retrace via `0x16f3` and transfers the page via `0x1745`. For −2 the branch at `0x1485d–0x148bb` goes to `0x148b3`, installing the ANM palette through `0x1796`. No timed black hold, pickup fade or exit fade was found on this route.
- The wait at `0x14904–0x14926` only polls `0x2a27` for Escape (AL = 0x1b) when `[0x14958] != 0`. That flag is cleared at `0x63c9`, normal movie completion `0x14943` and `0x21166`. The introduction sets it to −1 at `0x1f557`. No enabling write was found on either inventory path. The wait continues while `[0x1428] <= [ebp+0x18]`, then resets the counter. The page comparison at `0x1492f–0x1493d` follows the wait even on the last page.
- Inventory restores the backdrop and palette at `0x1bdd5–0x1bdef` and `0x1bf9e–0x1bfb8`. At `0x1c029–0x1c033` a nonzero `[0x6097]` returns to the selector at `0x1bb14`. This evidence concerns inventory use. Z/X are port shortcuts.

**EXE-confirmed.** At `0x13fac–0x13fe0` and `0x13fe0–0x14015` the HUD computes empty columns as `floor((maximum − current) × 43 / maximum)`. A positive result calls `0x140e8` at x = 68 for oxygen (maximum 288000, y = 162) and health (maximum 1000, y = 178). Health 992 and 1000 therefore both light 43 columns.

**DATA-confirmed.** Decoded 320×200 frames have the following union of nonzero pixel bounds (inclusive). The wait thresholds imply counts of 17 and 21. The nominal 160 Hz timebase comes from the existing [PIT research](../../systems/audio.md). Actual DOS wall time remains unknown.

| File | Pages | X | Y | Port ticks per page |
| --- | ---: | --- | --- | ---: |
| INJECT.ANM | 10 | 76–270 | 20–179 | 17 |
| OXYGEN.ANM | 8 | 87–225 | 9–190 | 21 |

## What the silhouette represents

**EXE-confirmed.** The level field at +6 supplies the MONS bank `[0x5192]` at `0x1135a–0x11363`. At `0x7e8e–0x7eb4` the attack cursor `[0x57b7]` resets and `[0x57b9]` receives the address `0x580d + 20 × (bank − 1)`. The nine ten-word rows at `0x5a0d–0x5ac0` select the following marker indices.

| MONS | Successive attacks |
| --- | --- |
| 2, 3, 8 | 5, 0, 3, 1, 2, 0, 5, 1, 3, 2 |
| 1, 4, 5, 6, 7, 9 | 5, 2, 4, 3, 5, 4, 2, 3, 4, 3 |

The same-sector attack paths include phase 2 at `0xe300–0xe386`, phase 2 with `[0x51d6] != 1` at `0xe869–0xe8fb`, and phase above 60 at `0xec86–0xed0c`. The reaction sets `[0x51d6] = 1`, clears `[0x51d8]`, selects sound 9 plus cursor parity, and writes active = 1 and remaining = 50 into record `0x5493 + 10 × index`. The cursor wraps after ten. Health decreases by two during the reaction at `0x1663f–0x1665c`. The nonzero blast subtraction at `0x10425–0x1043e` has no such marker write at that site.

The HUD draws CASQUE image 19 (31×41, SPR header `0x79cd`) at (125,155) at `0x13f15–0x13f49`. At `0x13f4a–0x13faa` it decrements each active record, clears its flag on zero and still tests bit 2 of `[0x5423]` for drawing on that iteration. The phase counter is cleared at `0x6aab` and incremented at `0x7387`. The blit at `0x14092–0x140e7` skips zero indices and uses the supplied top-left corner.

The six records at `0x5693–0x56ce` store five words each (active, remaining, zero-based image, x, y). The records are cleared on start or continuation at `0x6b55–0x6b8c` and during shuttle cleanup at `0xc7ce–0xc805`. **DATA-confirmed.** Absolute SPR header offsets below include the four-byte base of the resource directory.

| Record in draw order | CASQUE image | X | Y | SPR header |
| ---: | ---: | ---: | ---: | --- |
| 0 | 22 | 129 | 175 | `0x8032` |
| 1 | 23 | 141 | 175 | `0x8121` |
| 2 | 20 | 125 | 161 | `0x7ecc` |
| 3 | 21 | 147 | 161 | `0x7f7f` |
| 4 | 24 | 135 | 164 | `0x8210` |
| 5 | 25 | 134 | 155 | `0x82bd` |

**Interpretation.** The sequence depends on the bank and attack count. The traced code supplies no hit coordinates, per-limb health or independent suit durability. The player model has one health value and a separate oxygen supply. The six records describe temporary presentation.

## Port regression diagnosis

**Port-tested, before correction.** The superseded HUD code cropped the pages into a framed 60×60 inset and advanced a separate player without entering the modal movie phase. During shortcut playback normal enemy and survival updates continued. Each fresh Z/X press could perform another transaction and restart the clip. A held key producing only SDL repeats did not cause additional uses.

Instrumented macOS sessions started from `CARTOON0` (level 10, health 900, oxygen 72000, reserve 288000 and two charges of 100). Each presented frame recorded SDL key transitions, accepted uses, vitals before input, after item actions, before and after survival, HUD state, slot charges, reserve, movie page, simulation gate, suit mask and bar widths. The equipment icons count containers including empty ones. Doses count strictly positive charges.

- At the ordinary checkpoint position, Z restored health to 1000. A second press spent the other dose during playback at full health. No spontaneous return to 900 occurred on CPU or Metal. No checkpoint reinitialization or replay of an old HUD snapshot was seen.
- A controlled combat run used the same checkpoint loadout and level with a test camera in sector 28 and one nearby MONS4. On Metal, frame 6 healed from 900 to 1000. By frame 20 health was 992. Frame 22 accepted another Z, spent the remaining dose and restored 1000. Frames 23, 27, 30 and 34 each applied two points of real attack damage, returning to 992. This reproduces a rise and fall under attack. The exact conditions of the manual observation are unknown.
- Fresh X presses at 491, 614 and 730 ms exchanged the tanks three times during playback. Normal oxygen consumption also continued. The intermediate oxygen readings were 287997, 71926 and 287978. Both issues arose in simulation and input handling. The HUD followed the resulting state.

## Port decisions and ownership

[ItemSession](../../../src/app/session/item_session.cpp) applies one existing `Inventory::useInjector` or `useOxygen` transaction before entering `interaction::Phase::Movie`. Rejection or cancellation leaves the movie inactive. The [reserve rule](#oxygen-after-a-completed-film) supersedes the earlier acceptance of equal tanks. The [injector rule](#injector-at-full-health) prevents spending a dose at full health. **Adapted.** For simultaneous shortcut requests the first success in the existing Z then X order owns the movie. A quick use returns to gameplay and a menu use returns to the refreshed selection. Playback never saves or writes back vitals or inventory.

[Input handling](../../../src/app/session/session_events.cpp) retains quit and key releases. Presses, Escape and clicks during playback are consumed without queuing a use or a shot. The [existing session loop](../../../src/app/session/app_session.cpp) gates simulation on modal state and the transition frame. [Playback](../../../src/app/session/item_animation.cpp) uses active elapsed time with Vortex `FramePlayback`, including the last page interval. Focus loss and inactive updates suspend it and discard the resume interval. Death and level loading clear the interface. A missing or malformed optional clip logs a diagnostic and leaves the committed effect in place.

[Enemy attacks](../../../src/extremis/gameplay/enemies/enemy_system.cpp) share the sound cursor and combine simultaneous markers. Recoil keeps its damage without restarting markers. [Vitals](../../../src/extremis/gameplay/player/player_vitals.cpp) advances the shared blink phase at the port's fixed 18 Hz gameplay rate. The timers expire after 50 steps, omitting a possible last DOS draw. **Adapted** rules clear markers on healing, level changes and communication or shuttle cleanup. Unclassified damage (blast or diagnostic) flashes all six pieces. Death suppresses the effect. New games and [password checkpoints](password-continuation.md) start with a clean suit and the actual starting health. The port has no arbitrary saved-game snapshot.

**ARCH-013/014 self-review, COMPLIANT.** Extremis RE base `465b43de` selected the clean sibling Vortex source `8187cc4c`. The local submodule at `0b132b4e` was unused. No engine changes or structural exceptions. Extremis selects the assets, events, rates and layers. [Interaction resources](../../../src/extremis/ui/original_interactions.cpp) own immutable decoded movies. The [movie painter](../../../src/extremis/ui/interaction_animation.cpp) writes every pixel with `IndexedMaterial::writeChannels` and the page palette. Both backends take the existing [FirstPersonRenderer::draw](../../../src/extremis/render/first_person/presentation/first_person_view.cpp) movie branch through `pickupTexture_.queue` for centered 4:3 presentation before world, HUD and tint composition. The full black palette change is represented by the immediate page cut. Pickup retains its own fades. Renderer teardown releases pages and presentation buffers.

For gameplay, `SurvivalSession::hudState` and `AppSession::updateCombat` supply the [HUD](../../../src/extremis/ui/original_hud.cpp). Vortex `OverlayFrame::draw` invokes the painter. The cached 320×50 panel restores the clean silhouette and bars via `blitNearest` before transparent CASQUE layers. CPU and fallback use `OverlayComposer::compose` and PresentationSDL. The GPU route through `GpuView::present` uses SceneRenderer and `OverlayPass::drawLayers`. No resident sprite bank is modified.

## Validation and remaining checks

**Port-tested, local working tree, 2026-12-21.** Before the fix, the focused survival and recoil tests failed. Isolated checks also failed on duplicate Z, reversed X and bypassed movie mode. The corrected [session tests](../../../tests/survival_session_tests.cpp) cover single, held and repeated keys, cancellation, both inventory actions, recovery, pause, level load, death and 30/60/144 FPS. [Recoil](../../../tests/player_recoil_tests.cpp) checks suspension and eight subsequent damage steps with the helmet flash. [HUD tests](../../../tests/hud_tests.cpp) check CASQUE pixels, all 18 complete pages, palette and restoration at 640×480, 960×540 and 1260×540 with four aspect settings, fisheye, scales 1–6 and MAX.

The earlier controlled combat run after the cinematic correction, before the reserve rule, recorded the following samples. Times are host milliseconds. Page numbers start at zero. During a film the HUD state exists off screen. A dash in the bar column means the movie covers it.

| Frame | ms | Event | Page | Simulation | Health / HUD | Charged doses | Oxygen | Lit health columns |
| ---: | ---: | --- | ---: | --- | --- | ---: | ---: | ---: |
| 0 | 20 | Checkpoint | — | active | 900 / 900 | 2 | 72000 | 39 |
| 7 | 106 | Z down, one injection | 0 | paused | 1000 / 1000 | 1 | 71989 | — |
| 12 | 185 | Z up | 0 | paused | 1000 / 1000 | 1 | 71989 | — |
| 22 | 351 | Z down and up | 2 | paused | 1000 / 1000 | 1 | 71989 | — |
| 216 | 1167 | Last page | 9 | paused | 1000 / 1000 | 1 | 71989 | — |
| 217 | 1171 | Gameplay visible | — | transition | 1000 / 1000 | 1 | 71989 | 43 |
| 223 | 1251 | Enemy damage | — | active | 998 / 998 | 1 | 71979 | 43 |
| 249 | 1342 | Helmet visible | — | active | 996 / 996 | 1 | 71964 | 43 |

The following results are historical for the cinematic correction before the stricter oxygen rule.

- Eight instrumented macOS CPU/Metal runs with scripted SDL events checked 15,004 frames. Both vitals matched the HUD state. When visible, logical and displayed bars matched the 43-column formula. Movie captures for pages 0, 4 and 7 plus injector page 9 matched between shortcuts and inventory on both backends. In Debug, F5 damage after playback reduced health to 750 and lit all six pieces. Inventory injection restored 1000 and cleared the mask.
- GPU-enabled CTest passed 144/144 Debug and 143/143 Release on macOS arm64 and the same counts for LLVM-MinGW Windows x64 under Wine (including a host CMake test). Each suite passed 35 pixel comparisons on Metal or Vulkan via MoltenVK, including damage, both movies and healed HUD at 4:3, 16:9, 21:9 and automatic aspect. The CPU sanitizer subset passed 12/12 with ASan and UBSan. Clang-tidy reported only SDL header diagnostics.
- Separate local probes exercised mouse fire on CPU and classic Return on Metal. Ammunition stayed at 350 through both movies and decreased on a fresh shot afterwards. A virtual SDL controller used a test-only Z/X mapping. A missing injector file and malformed oxygen header left the inventory usable.
- Nine interleaved Release samples of 12,000 HUD draws per case gave medians of 4.72 µs before and 4.79 µs after with no marks, 5.78 and 5.65 µs with all six. This measures only logical HUD drawing.

### Reserve regression results

**Port-tested on 2026-12-21, before the injector change.** The user subsequently accepted the fuller-reserve rule. The two new checks failed on the preceding working tree because a smaller reserve displaced a fuller tank and started a second film. [Inventory tests](../../../tests/inventory_tests.cpp) cover absent, empty, equal, smaller and partially charged bottles, a one-tick advantage and reuse after breathing. [Session tests](../../../tests/survival_session_tests.cpp) wait for each started film to finish before the next of ten attempts, separately for X, Z and both inventory actions. They check health, oxygen, reserve, each injector, the HUD and return to the correct screen. [Interaction tests](../../../tests/interaction_tests.cpp) compare the reserve row and confirmation in English, Spanish and French.

A separate instrumented Release application used a hidden SDL window, scripted focus and keys and a fixed 1/30 s update. The checkpoint was `CARTOON0`. Twenty pre-fix oxygen attempts on Metal reproduced the reversal. Eight post-fix runs covered both items and both entry points on CPU and Metal (80 attempts). Every transaction conserved the sum of both oxygen values. The upper green bar matched active oxygen and the lower red bar matched health. The table shows the paused inventory case. Shortcut runs also accounted for breathing between actions.

| Inventory point | Active | Reserve | Health | Injector charges |
| --- | ---: | ---: | ---: | --- |
| Start | 72000 | 288000 | 900 | 100, 100 |
| First exchange | 288000 | 72000 | 900 | 100, 100 |
| Former second exchange | 72000 | 288000 | 900 | 100, 100 |
| Corrected attempts 2–10 | 288000 | 72000 | 900 | 100, 100 |

At that stage, the second injection still spent a dose at full health. The following change supersedes that result. Oxygen movie pages 0, 4 and 7 matched the previous captures byte for byte. GPU-enabled macOS and Windows x64 under Wine passed 144/144 Debug and 143/143 Release, with 35 CPU/GPU presentation comparisons per configuration. The CPU ASan/UBSan subset passed 16/16. Clang-tidy diagnostics were confined to SDL headers. This change uses the same architecture and presentation routes described above.

### Injector at full health

**Adapted by user request.** The port checked whether the player was alive and the slot charged, so a second injection could empty a slot even when healing had no effect. [Inventory::canUseInjector](../../../src/extremis/gameplay/player/player_inventory.cpp) now also requires health below `Vitals::maximumHealth`. [ItemSession](../../../src/app/session/item_session.cpp) checks this before offering a choice. Both Z and inventory confirmation check it at the point of use. Rejection leaves both slots untouched and starts no movie. A successful use still calls `Vitals::restoreHealth` and empties one slot.

**Port-tested on 2026-12-21.** The new inventory, interaction and session checks failed before the change and passed afterwards. They cover full health, a one-point deficit, missing or discharged injectors, repeated use and healing after another hit. In four instrumented Release runs on `CARTOON0` (Z and inventory on CPU and Metal), the first injection raised health from 900 to 1000 and changed charges from 100/100 to 0/100. After playback, attempts 2–10 kept those values and started no film. Four equivalent oxygen runs preserved health and injector charges.

GPU-enabled Debug and Release passed 144/144 and 143/143 tests respectively on macOS and under Wine with the Windows x64 builds. All 35 CPU/GPU presentation comparisons per configuration matched. The CPU ASan/UBSan subset passed 16/16. Clang-tidy reported only SDL header diagnostics. **ARCH-013/014 self-review, COMPLIANT.** The rule stays in Extremis inventory logic and reuses the existing playback and rendering paths.

**Unknown.** Manual acceptance of the injector rule and suit indicator, live DOS timing, physical controllers and native Windows remain pending. The diagnostic probes and captures are local build outputs. No game resources are distributed here.

## Locker transactions

**EXE-confirmed, 2026-12-22.** Targeted static checks against the EXE hash at the top of this note. Offsets in this section are absolute file offsets. This extends the earlier use and movie investigation. No live DOS comparisons were made.

| Range | Observed instructions and conditions |
| --- | --- |
| `0xa52f–0xa55d`, `0x183d9–0x183fa`, `0x18fad–0x18fb4` | Supply dispatch rejects a wall parameter of `0xffff`. The item routine splits the word at wall +6 into high nibble and low 12 bits. Choice zero enters the transfer branches. There is no direct deposit through that empty-supply path. |
| `0x18fba–0x190af` | Battery and spare oxygen use signed dwords `[0x544b]` and `[0x544f]`. Absent (−1) leaves `ffff`, zero leaves `0000` or `1000`. A positive charge opens the comparison. |
| `0x1b255–0x1b3a8`, `0x1b3cd–0x1b511`, `0x19321–0x193b2` | The proposal in `[0x1a880]` and current charge are expressed as truncated percentages against 144000 or 288000 ticks. With `[0x1a884] == 0` the returned word holds the family and integer quotient of the old charge divided by 160. The incoming low bits times 160 become the carried charge. This leaves active oxygen `[0x548d]` untouched. The use action at `0x1bd59–0x1bd6e` exchanges the two dwords independently. |
| `0x190ba–0x1912e`, `0x193b4–0x193bf` → `0x1b536–0x1b5c1` | Test slot `[0x5459]` for −1 then zero, then repeat for `[0x545b]`. Copy the low 12 bits into the first qualifying slot and leave `ffff` for absence or `2000` for a spent container. Two charged slots lead to a notice. |
| `0x1ab48–0x1ab68`, `0x142a3–0x1430a` | Entering the inventory routine sorts signed injector words descending. The HUD counts words other than −1, including spent containers. See [inventory decisions](#inventory-decisions) for the later use branch. |
| `0x19139–0x191a6`, `0x1b7eb–0x1b809`, `0x193ca–0x1941d` | First free card slot without duplicate filtering. Full inventory offers indices 0–2 for exchange and 3 for exit. Storage subtracts `0x3000` from the incoming word and adds it to the outgoing card. |
| `0x191a8–0x191db` | Mine pickup requires `[0x545d] == −1` and stores 100. Placement and the inventory entry restriction are covered by the earlier [bomb trace](nests-and-bomb.md). |
| `0xa51f–0xa52a` → `0x804d–0x806b`, `0x8d1d–0x8d24`, `0x8d8d–0x8d93`, `0x8de6–0x8e20` | Weapon path splits the parameter without the supply sentinel test at dispatch. Nonzero choice cancels. A_ARME precedes the swap. The returned word is the low nibble of `[0x54d1]` shifted left 12 plus the low 12 bits of `[0x54cf]`. No check for different families or positive ammunition precedes this write. A safe empty weapon operation cannot be inferred from this dispatch. |

**DATA-confirmed.** The [stock catalogue](campaign-panels.csv) has 27 injector words `2064`, 12 cells `0384`, 16 bottles (one 360, two 900 and thirteen 1800 units), 28 cards, 39 bombs `6064` and 44 weapons. None starts empty. Other positive injector amounts in tests exercise the encoding. Their occurrence in stock play is unconfirmed.

**Port-tested / Adapted.** [Inventory](../../../src/extremis/gameplay/player/player_inventory.cpp) computes the terms and verifies them again on confirmation. [World](../../../src/extremis/gameplay/items/level_items.cpp) checks the selected device and carries sub-unit ticks in the in-memory level. [ItemSession](../../../src/app/session/item_session.cpp) commits before presentation. Explicit deposits, exact remainders, stable injector positions, skipping empty-for-empty when a slot is missing, safe defaults, the fuller-tank rule and full-health protection are port choices. For the [campaign and session tests](../inventory-validation.md), every comparison with the executable concerns static instructions. Original timing, rejected-input appearance and non-stock corrupt parameters remain outside that evidence.
