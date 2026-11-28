# Footfall

A LeviLamina client mod that replaces Bedrock's flat footsteps with layered, surface-aware ones. Wood sounds hollow, gravel crunches when you run, metal rings, and armor rattles with every step. Sneaking is quiet and landing a jump hits hard. Four-legged mobs get a hind-leg step and spiders patter.

**Compatibility** · Windows x64 · Minecraft Bedrock **1.26.60.5** · LeviLamina **26.60.9**

It runs on the modded client only and works on any server. The bundled `FootfallSounds` resource pack holds real footstep recordings, all CC0. Footfall adds it to the active pack stack automatically. Without the pack, or with `recordedSounds` set to `false`, Footfall reshapes and layers the game's own step sounds instead.

## What you hear

| Situation | Layers |
| --- | --- |
| Player on a known surface | Footfall's own surface sound in place of the vanilla step, with alternating left and right feet and small pitch and volume variation |
| Sneak / walk / sprint / land | Volume and pitch follow the gait. Sprinting adds a heel-to-toe scuff and landing adds a heavy thud |
| Surface accents | Hollow wood, gravel and snow crunch when running, metal chain ring, glass chime, rustling leaves |
| Armor | Leather, chainmail, gold, iron, diamond, or netherite rattle from the heaviest piece worn on the body, legs, or feet |
| Wet | A faint splash under a player's feet in water or rain |
| Mobs | The mob's own vanilla step plus a quieter surface layer. Quadrupeds add a delayed hind-leg step; spiders add two quick soft taps |

Blocks Footfall doesn't recognize keep the vanilla sound, as do slime, honey, and blocks from add-ons. A footstep whose source can't be matched to a nearby actor also stays vanilla.

## Install manually

1. Close the game and select a LeviLauncher instance running the versions above.
2. Extract `Footfall-client-windows-x64.zip` into the instance's `mods` directory. The DLL should be at `mods/Footfall/Footfall.dll` and the sound pack at `mods/Footfall/resource_packs/FootfallSounds/`.
3. Launch the instance and walk on different blocks.

## Settings

The first launch writes `mods/Footfall/config/config.json`. Footfall reloads the file about every two seconds after it changes, so you can tune it while playing.

| Key | Default | Meaning |
| --- | --- | --- |
| `enabled` | `true` | `false` restores every vanilla footstep |
| `recordedSounds` | `true` | Use the bundled recordings. `false` uses reshaped vanilla sounds |
| `masterVolume` | `1.0` | Scales every layer (0–4) |
| `players` / `mobs` | `true` | Apply to players and to other mobs |
| `armorLayer` / `wetLayer` | `true` | Armor rattle and wet splash |
| `mobSurfaceLayer` | `true` | Surface layer under the mob's own step |
| `quadrupeds` | `true` | Hind-leg steps and spider taps |
| `sneakVolume` / `sprintVolume` / `landVolume` | `0.45` / `1.3` / `1.6` | Gait loudness relative to walking |
| `surfaceVolume` | all `1.0` | Per-surface volume. `0` mutes that surface |
| `blockOverrides` | — | Block ID to surface, for example `"minecraft:target": "wood"`. Use `"vanilla"` to keep a block's vanilla sound |

Surfaces: `grass`, `dirt`, `gravel`, `sand`, `snow`, `stone`, `wood`, `metal`, `glass`, `wool`, `leaves`, `mud`.

## Build

Use Xmake 3.1.2, LLVM Clang, and Visual Studio with the Desktop development with C++ workload.

```powershell
xmake f -p windows -a x64 -m release -y
xmake -y
xmake build acoustics_tests
xmake run acoustics_tests
./scripts/package.ps1
```

The installation ZIP and its SHA-256 checksum are written to `dist/`.

The sound pack is committed ready to use. To rebuild it, download the three CC0 packs listed in [CREDITS.md](resource_packs/FootfallSounds/CREDITS.md), extract them as described at the top of `scripts/build_sounds.py`, and run `python scripts/build_sounds.py <sources> resource_packs/FootfallSounds` with FFmpeg on `PATH`.

## Release preparation

The package ID is `github.com/sh-ayu/Footfall`. Keep this project's files, including `.github/` and `lip.toml`, at the root of the publication repository. If the repository name or owner changes, update `id` in `lip.toml`.

Before publishing, check these in game:

- Walk, sprint, and sneak on grass, stone, wood, gravel, sand, snow, wool, glass, and an iron block. The vanilla step should not play underneath.
- Land from a jump, and a long fall.
- Wear iron armor and leather armor, then remove it.
- Stand on carpet laid over stone. It should sound like wool.
- Watch a cow, a horse, a zombie, and a spider walk past.
- Join a server and watch another player walk past.
- Set `enabled` to `false` and save. Vanilla footsteps should return within a few seconds.
- Check the log for `FootfallSounds pack activated`, and for `Sound "…" is unavailable`. Any layer named there is missing.
- Set `recordedSounds` to `false` and compare the reshaped vanilla mode.

The first release uses tag `v1.0.0`. Use the matching changelog entry for release notes and attach the installation ZIP and `SHA256SUMS.txt`. After publishing, verify that LeviLauncher can resolve the package and that its client asset installs under `mods/Footfall/`. [LeviMC package publishing guide](https://levimc.org/tutorials/develop/publish-a-package/)

Inspired by Sollace's Java Edition mod Presence Footsteps. Footfall is an independent implementation and shares no code or sound assets with it. [Presence Footsteps](https://github.com/Sollace/Presence-Footsteps)
