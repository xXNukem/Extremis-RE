# Changelog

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

See the [next release draft](.github/release-notes/next.md) and [technical validation](docs/reference/exe/consumables-and-suit.md).
