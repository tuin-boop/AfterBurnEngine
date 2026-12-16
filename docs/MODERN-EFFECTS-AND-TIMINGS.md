# Impact effects and frame timings

F10 > Video and HUD includes **Impact Effects**, enabled by default and
persisted as `[Effects] ImpactEffects` (0/1). Weapon motion uses the original
Duke drawing path; the experimental smoothing option has been removed.

## Impacts

Bullet wall hits add small bursts of surface-colored dust, hot sparks on known
metal fixtures, and cyan glass fragments on glass and breakable screen tiles.
Other wall textures use a cached palette sample to select a dust color.
This is a material-family list, not automatic physical-material recognition.
Original damage, bullet holes, breakage and impact sounds remain in charge.

The cosmetic pool has a hard limit of 128 particles. It uses its own integer
random generator, no game sprite slots, and no new lights or sound voices.
Particles step at 30 Hz with interpolated drawing, reject blocked paths and
expire within a second. They use the normal Build masked-sprite sorting and
world clipping. Artwork occupies reserved local tiles 6112–6123; wind uses
6110–6111. Custom ART packs using these IDs need different allocations.

## Performance tools

Press **Ctrl+F8** to toggle detailed timings. Plain F8 keeps its original message
toggle. F10 > Video and HUD > **FPS Display** offers Off / FPS / Timings.
The console accepts `perf on`, `perf off`, `perf reset` and `perf dump`.
The last command writes up to 256 captured frames to `performance.csv` beside
the executable. Startup and warm-up frames are retained in the export.

The overlay shows smoothed milliseconds:

| Reading | Meaning |
| --- | --- |
| Frame | Main-loop frame interval, including pacing |
| CPU work | Render wall-clock time minus the tracked GPU world readback wait; an estimate, not CPU utilization |
| GPU world | Hardware timestamp duration of GPU world dispatches; excludes GPU presentation/bloom |
| World | CPU world recording plus world flush/readback |
| GPU wait | Existing world-output readback/fence wait |
| Actors | Native masked sprite and voxel drawing |
| Light prep | CPU light-list preparation plus actor lighting and palette preparation |
| Weapon/HUD | Native weapon and HUD drawing |
| Present | Postprocessing and presentation |
| Overlay | Diagnostic text, notifications and console drawing |

GPU results are collected asynchronously after availability checks, with no
added blocking query. They can arrive a frame later: the overlay shows the latest
completed samples and CSV results are attached to the originating frame.
Unavailable or unfinished GPU results appear as N/A or an empty CSV field.
CPU world rendering therefore normally shows GPU world N/A, even when GPU bloom
is enabled. Nested CPU sections overlap and should not be added together.
CSV includes separate `sprite_light_ms`, `sprite_palette_ms` and `voxel_load_ms`
columns. Voxel loading is a subset of other CPU work, not an additional total.

The diagnostic text uses one cached panel of Duke's original font, refreshed at
5 Hz and drawn at a compact size on HD displays. Timing capture remains per
frame. The panel occupies reserved tile 6130. Diagnostic flag lookups are cached
outside hot loops so enabling the verification harness does not repeatedly
query the environment for every sprite or shader program.

144 FPS needs a complete frame within 6.94 ms. These tools identify costs;
enabling them does not itself optimize rendering. Detailed profiling, text and
GPU timestamp queries have some overhead. Select FPS or Off for normal play.
Lighting resolution, samples, shadows and texture quality are unchanged.

For a bounded saved-scene profile, `tools/benchmark-playable.ps1 -Performance`
enables capture and copies `<Name>-performance.csv` into `build/verification`.
Use a separate runtime, select the desired save and renderer, and explicitly
match the desired resolution, monster/voxel/blood settings and lighting values.
The benchmark defaults differ from a normal player's settings.

## Native verification

Build an isolated runtime with `tools/build-benchmark-runtime.ps1`, then run
`tools/verify-modernization.ps1`. This investigation uses the local TEST7 save
in slot 7, which is not distributed. The checks cover native material-hit
bursts, collision/expiry, actor-slot and gameplay-RNG preservation,
options, console commands,
asynchronous GPU timings, CPU drawing and native combat/audio.

An additional real wall-firing run produced 50 dust particles and 1,872 draws.
The recorded combat run had 58 hits, zero x87 errors and zero invalid audio,
underrun or write errors. Artifacts are under ignored `build/verification`.
