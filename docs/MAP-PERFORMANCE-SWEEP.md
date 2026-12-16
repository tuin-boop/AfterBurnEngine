# Map performance sweep

The teleport profiler reads the player's local game data without modifying maps
or saved games. It selects 12 spatially spread positions and two headings per
map, including secret and multiplayer areas. The 41-map sweep plans 984 views;
the native runtime rejects positions without enough actual sloped standing space.
This screens world rendering, not every possible playthrough or combat situation.

## Results

The final sweep loaded all 41 maps, measured 974 valid viewpoints and rejected ten
positions with insufficient standing space. It recorded no crashes or CPU replays.

Longer comparisons used the previous playable build and the candidate with the
same local assets/settings: 2560×1440, full lighting, voxels, 100% bloom and balanced
room ambient. Each run captured 120 frames and discarded 20 warm-up frames.
An idle knee weapon excluded weapon-animation work from these timing comparisons.

| View | Previous render median | Updated render median |
| --- | ---: | ---: |
| E2L3 Warp Factor, fixed | 31.63 ms | 4.21 ms |
| E2L3 Warp Factor, moving | 79.84 ms | 3.65 ms |
| E2L4 Fusion Station | 26.00 ms | 2.90 ms |
| E2L2 Incubator | 23.69 ms | 2.60 ms |
| E3L5 Movie Set | 14.31 ms | 13.91 ms |

Movie Set's remaining cost includes about 6.4 ms of voxel drawing. Its model detail
was retained. These uncapped, controlled views do not guarantee a frame rate in
every combat or gameplay situation. Local evidence is in `build/sky-release-comparison.csv`,
`build/map-tour-sky-final-summary.csv` and the associated verification logs.

## Fixes

The largest slowdowns came from parallax skies inheriting the last physical
wall's lighting context. Space sky textures 84/88 are 128×400 pixels; treating
them as nearby lit walls forced expensive CPU lighting across most of the view.
The sky now has its own sector/plane context and no physical wall receiver.
Its native palette, ambient shade and night adjustment remain; nearby point
lights and the flashlight illuminate physical geometry rather than the sky.
The original wall context is restored after every parallax scan.

Unlit opaque columns can now use the existing GPU renderer. CPU and GPU sky
drawing share the same column/palette sampling path, including tall textures.
Physical wall, floor and ceiling light sampling, visibility, color, detail and
bloom settings are unchanged.

The Raw Meat corridor also exposed a wall node gathered at x=128 and searched
for at x=127. Explicit `precise` multiply/add steps preserve the CPU's rounding
order between shader phases. Concurrent node registration now publishes its
immutable query reference atomically before other invocations compare the full
key. This avoids duplicate reservations while retaining full coordinate, sector
and quantized-normal matching, capacity limits and safe CPU replay.

## Reproduce

Configure the original game data locally and prepare a separate runtime copy at
`build/benchmark-runtime`, then run:

```powershell
./tools/build-benchmark-runtime.ps1
python tools/make-map-tours.py
./tools/profile-map-tours.ps1 -Prefix map-tour-sky-final
python tools/summarize-map-tours.py --prefix map-tour-sky-final
./tools/verify-world-opaque-paths.ps1
./tools/verify-world-node-collisions.ps1
```

The tour holds each view for ten frames and discards the first three for its
median. It uses 2560×1440, GPU world rendering/lighting, voxels, 100% bloom,
balanced room ambient and the 75% night option. Monsters are disabled to isolate
world rendering. Logs, summaries and CSVs remain under ignored `build/`.
Only one bounded hidden game process runs at a time.

The opaque-path verifier compares indexed captures, presented captures and every
frame hash for CPU drawing, audited GPU drawing and forced CPU replay. It covers
fixed and moving Warp Factor, Fusion Station and Raw Meat views. The CPU reference
uses the modern scalar column path; the classic four-column assembly can round
boundary texels differently. A forced pistol pose and shade remove timed spawn
and player-state differences from the world-rendering comparison. Timing runs
omit frame hashing and exclude warm-up frames.

`TUINDUKE_TEST_LEGACY_SKY_LIGHTING=1` is a verification-only switch for measuring
the previous sky workload. The collision verifier deliberately enables it to
retain the original dense TEST18 cache stress pattern, then restores the caller's
environment. Ordinary play always uses the corrected sky context.
