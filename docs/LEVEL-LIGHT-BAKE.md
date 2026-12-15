# Level-load lighting bake

Static world lighting is computed before play in `td_level_ready`, for both new
levels and loaded saves. `level_bake.inc` enumerates the original 128-unit XY
and 2048-unit Z grid: floor/ceiling receivers including slopes, both wall normals,
and the volume grid used for sprite/player samples. The original source order,
shadow visibility, normal math and float rounding are retained. Empty polygon
space and points outside every emitter's support need no stored lighting value.

E1L1/TEST3 stores about 823,000 nodes, with zero table overflow. Hidden tests
measure approximately 0.6 seconds of bake computation per load; this excludes
the normal loading-screen presentation. Normal play shows original Duke text
with bake progress. Native messages/audio continue while the game timer stays
paused during the bake. Verification processes suppress that loading UI.

The compact representation has an eight-million-slot 32-bit index table followed
by up to four million original 48-byte irradiance records. Host reserve is about
224 MiB; only the used prefix is uploaded to the GPU (about 70 MiB for TEST3).
The GPU upload happens once per level revision. Read-only SSBO binding 8 holds
the bake; device limits or allocation failures retain the original live path.
EXE/DLL layout checks cover the appended `TDWorldBatch` fields.

Entries validate sector geometry and radiance revisions, including source
changes and intensity. Doors, explosions, broken/pressed lights and changing
screen colors invalidate affected results. Original live sampling handles misses
and changed lighting; the usual CPU/GPU caches remain available. This is not a
frozen snapshot of future animation. CPU cache updates do not cause the entire
resident GPU bake to be reuploaded each frame.

`TUINDUKE_TEST_NO_LEVEL_BAKE=1` disables the bake in verification children.
`TUINDUKE_VERIFY_LEVEL_BAKE=1` recomputes bake hits against the original sampler.
`TUINDUKE_WORLD_BAKE_STATS=1` adds diagnostic GPU bake-hit counters.
`tools/generate-modern-lighting.py` fingerprints the included bake source.

Initial 1440p TEST3 CPU/GPU sequences match the original frame hashes. The broad
CPU bake audit and GPU node audit suites pass all ten scenes, including E2L1,
animated security screens and the saved moving door, plus failure/flush paths.
Logs: `level-bake-cpu-quality.log`, `level-bake-gpu-quality.log` and
`level-bake-legacy-gpu-quality.log` under `build/`.

Baking alone did not improve TEST3's settled frame rate: CPU already reused most
irradiance, and the GPU's remaining latency was largely elsewhere. The later
[GPU transfer changes](GPU-TRANSFERS.md) address the measured synchronization
cost without changing the lighting image.
