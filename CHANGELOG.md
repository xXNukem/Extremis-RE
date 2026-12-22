# Changelog

## v0.5.4

- Restore the DAM10 below the HUD battery while carried. Keep its inventory image and status visible when choosing whether to place it.
- Compare and confirm charged oxygen and battery exchanges. Preserve the returned container and its exact charge through level changes. X still requires a fuller reserve.
- Show injector slots and available doses separately. Recover empty containers, return supplies or spare weapons to empty lockers and preserve stored guns when switching weapon modes.
- Make locker buttons and inventory rows clickable, protect against queued confirmations and retain the map terminal's code check. Report battery shutdown correctly and validate bomb placement before spending the item.
- Add a [30-level device catalogue](docs/reference/exe/campaign-panels.csv) and [inventory regression and playback checks](docs/reference/inventory-validation.md).

## v0.5.3

- Keep automatic fire on active simulation time. Preserve the first shot and normal frame-to-frame timing without replaying missed shots after a stall. Switching to a semi-automatic weapon requires a fresh press.
- Fix a Windows Vortex lighting error that could let a lamp shine through a blocker onto a sprite. Repeated lighting changes now reproduce the same actor shadows.
- Correct GPU texture wrapping on floors and ceilings, including negative coordinates and odd tile sizes. Enable Vulkan alongside Direct3D 12 in the Windows SDL3 package.
- Document [SDR presentation on HDR displays](docs/systems/lighting-atmosphere.md#windows-sdr-presentation) and [Windows validation](docs/systems/lighting-campaign.md#windows-regression-checks).

## v0.5.2

- Fix MSVC C3493 in the sprite wall-impact depth test by giving the dimensions static storage. The depth calculation and assertions are unchanged.
- Allow Windows packaging checks on release candidate branches before tagging.

## v0.5.1

- Fix MSVC C3493 in the enemy effect table and ceiling light placement. Both constants now have static storage. No changes to lighting parameters, gameplay or the Vortex Engine revision.

## v0.5.0

- **Vortex lighting.** Ceiling lights now illuminate rooms that have walls without navigation polygons, including the entrance to ATILAHUN. Partially visible light strips retain their share of the light. Moving enemies trigger less work on the lighting field, especially in CENTRAL7. [Campaign audit and timings](docs/systems/lighting-campaign.md).
- **Quality of life.** Options → Gameplay → Simplified names shows fixed campaign level numbers and the uses of each access card. Available in English, Spanish and French. The original names remain the default.
- Successful injections and oxygen exchanges play their original full-screen movies from shortcuts and inventory. Removed the preview window from the HUD.
- Playback pauses combat and oxygen use. Repeated inputs during the movie no longer spend the next injector, restart the movie or reverse a tank exchange. The game resumes with the updated health and inventory.
- **Quality of life.** At full health, pressing Z or selecting an injector in the inventory now keeps the dose and skips the movie. Even one point of damage allows normal healing.
- X and inventory use now require a fuller oxygen reserve. The previous tank keeps its remaining oxygen. The inventory shows its charge as a percentage.
- The suit silhouette now flashes after damage. Enemy attacks use the original sequence of six graphical layers. Healing, level changes and fresh or continued games clear transient marks.

See the [v0.5.0 release notes](.github/release-notes/v0.5.0.md) and [technical validation](docs/reference/exe/consumables-and-suit.md).
