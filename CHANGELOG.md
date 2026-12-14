# Changelog

## [1.0.2] - 2026-12-14

### Fixed

- Fix `lip install`: depend on `github.com/LiteLDev/LeviLamina` with a version range instead of the removed `#client` variant / an exact version. No code changes; the DLL is the same as in v1.0.1.

## [1.0.1] - 2026-11-29

### Fixed

- Removed the `FootfallSounds` resource pack hook when the mod is unloaded. The hook was installed at load but never removed.

## [1.0.0] - 2026-11-28

First public release.

- Replaced player footsteps on known surfaces with layered sounds. Twelve surfaces are classified from block IDs, with carpet and snow layers taking priority over the block below.
- Added gait-aware volume and pitch for sneaking, walking, sprinting, jumping, and landing, with alternating feet.
- Added armor rattle from the heaviest body, leg, or foot armor, and a faint splash in water or rain.
- Added surface layers for mobs over their own step sounds, delayed hind-leg steps for quadrupeds, and extra taps for spiders.
- Added `config.json` with master, gait, and per-surface volumes, feature toggles, and block overrides. Changes are reloaded while playing.
- Bundled the `FootfallSounds` resource pack with CC0 footstep recordings for every surface, activated automatically. Without it, Footfall layers reshaped vanilla sounds.
- Detects the local player's landings, which Bedrock plays no sound for, and scales them by fall distance.
- Falls back to the vanilla step when a block, actor, or sound can't be resolved.
- Targets Minecraft Bedrock 1.26.60.5 on Windows x64 with LeviLamina 26.60.9.
