"""Builds the FootfallSounds resource pack from CC0 source recordings.

Usage: python build_sounds.py <sources-dir> <pack-dir>

<sources-dir> must contain the extracted downloads listed in CREDITS.md:
  impact/Audio/*.ogg                      Kenney, Impact Sounds 1.0
  kdd/*.ogg                               TinyWorlds, Different steps on wood, stone, leaves, gravel and mud
  fantozzi/Fantozzi-footsteps/ogg/*.ogg   Fantozzi, Footsteps (Grass/Sand & Stone)

Every file is converted to mono (Bedrock only attenuates mono sounds with distance), trimmed of
leading silence, and peak-normalized so the sets sit at a similar level.
"""

import json
import pathlib
import subprocess
import sys

SOURCES = {
    "grass": [f"impact/Audio/footstep_grass_00{i}.ogg" for i in range(5)],
    "snow": [f"impact/Audio/footstep_snow_00{i}.ogg" for i in range(5)],
    "carpet": [f"impact/Audio/footstep_carpet_00{i}.ogg" for i in range(5)],
    "concrete": [f"impact/Audio/footstep_concrete_00{i}.ogg" for i in range(5)],
    "wood": [f"impact/Audio/footstep_wood_00{i}.ogg" for i in range(5)]
    + [f"kdd/wood0{i}.ogg" for i in (1, 2, 3)],
    "sand": [f"fantozzi/Fantozzi-footsteps/ogg/Fantozzi-Sand{side}{i}.ogg" for side in "LR" for i in (1, 2, 3)],
    "gravel": ["kdd/gravel.ogg"],
    "leaves": ["kdd/leaves01.ogg", "kdd/leaves02.ogg"],
    "mud": ["kdd/mud02.ogg"],
    "soft": [f"impact/Audio/impactSoft_medium_00{i}.ogg" for i in range(5)],
    "plank": [f"impact/Audio/impactPlank_medium_00{i}.ogg" for i in range(5)],
    "metal": [f"impact/Audio/impactMetal_light_00{i}.ogg" for i in range(5)],
    "glass": [f"impact/Audio/impactGlass_light_00{i}.ogg" for i in range(5)],
}

# Sound event -> list of (source group, pitches, volume). Each pitch adds one variant of every file.
EVENTS = {
    "footfall.step.grass": [("grass", [1.0], 1.0)],
    "footfall.step.dirt": [("sand", [0.82], 1.0), ("mud", [1.15], 0.8)],
    "footfall.step.gravel": [("gravel", [0.88, 0.96, 1.04, 1.12], 1.0)],
    "footfall.step.sand": [("sand", [1.0], 1.0)],
    "footfall.step.snow": [("snow", [1.0], 1.0)],
    # One recording set only: mixing shoes and rooms from different packs made stone inconsistent.
    "footfall.step.stone": [("concrete", [0.94, 1.0, 1.06], 1.0)],
    "footfall.step.wood": [("wood", [1.0], 1.0)],
    "footfall.step.metal": [("concrete", [1.12], 0.9)],
    "footfall.step.glass": [("concrete", [1.3], 0.85)],
    "footfall.step.wool": [("carpet", [1.0], 1.0)],
    "footfall.step.leaves": [("leaves", [0.95, 1.1], 1.0), ("grass", [1.2], 0.6)],
    "footfall.step.mud": [("mud", [0.85, 0.95, 1.05], 1.0), ("soft", [0.8], 0.7)],
    "footfall.accent.wood": [("plank", [1.0], 1.0)],
    "footfall.accent.metal": [("metal", [1.0], 1.0)],
    "footfall.accent.glass": [("glass", [1.0], 1.0)],
}


def convert(source: pathlib.Path, target: pathlib.Path) -> None:
    target.parent.mkdir(parents=True, exist_ok=True)
    probe = subprocess.run(
        ["ffmpeg", "-hide_banner", "-nostdin", "-i", str(source), "-af", "volumedetect", "-f", "null", "-"],
        capture_output=True, text=True, check=True,
    )
    peak = next(float(line.split("max_volume:")[1].split("dB")[0])
                for line in probe.stderr.splitlines() if "max_volume:" in line)
    gain = -3.0 - peak
    subprocess.run(
        ["ffmpeg", "-hide_banner", "-nostdin", "-y", "-loglevel", "error", "-i", str(source),
         "-af", f"silenceremove=start_periods=1:start_threshold=-50dB,volume={gain:.2f}dB",
         "-ac", "1", "-ar", "44100", "-c:a", "libvorbis", "-q:a", "5", "-map_metadata", "-1", str(target)],
        check=True,
    )


def main() -> None:
    sources, pack = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
    sounds = pack / "sounds"
    paths: dict[str, list[str]] = {}
    for group, files in SOURCES.items():
        paths[group] = []
        for index, name in enumerate(files, start=1):
            relative = f"sounds/footfall/{group}/{group}{index}"
            convert(sources / name, pack / f"{relative}.ogg")
            paths[group].append(relative)

    definitions = {}
    for event, parts in EVENTS.items():
        entries = []
        for group, pitches, volume in parts:
            for path in paths[group]:
                for pitch in pitches:
                    entries.append({"name": path, "volume": volume, "pitch": pitch, "is3D": True})
        definitions[event] = {"category": "neutral", "max_distance": 16.0, "sounds": entries}

    sounds.mkdir(parents=True, exist_ok=True)
    (sounds / "sound_definitions.json").write_text(
        json.dumps({"format_version": "1.20.20", "sound_definitions": definitions}, indent=2) + "\n",
        encoding="utf-8",
    )
    print(f"{sum(len(v) for v in paths.values())} files, {len(definitions)} sound events")


if __name__ == "__main__":
    main()
