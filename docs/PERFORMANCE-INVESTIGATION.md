# Saved-scene performance investigation, 16 December 2026

## TEST18: lighting-node hash collisions

TEST18 exposed a repeated GPU-to-CPU replay. At 2560×1440, the renderer attempted
121 views but completed only one on the GPU; the other 120 were replayed on the
CPU after the GPU status check rejected an unmatched lighting node. The GPU
table treated an equal 32-bit hash as an equal node. Distinct coordinates,
sectors or quantized normals can share that hash.

Registration now compares the complete node identity before sharing an entry,
and lookup continues probing past a different node with the same hash. A thread
whose representative is not yet published is skipped without spinning; duplicate
equal nodes are safe. Existing capacity, probe-limit and status fallbacks remain.
No lighting samples, light strengths, shadow tests, texture/voxel detail, output
resolution or buffer limits were reduced. Collision statistics use the existing
GPU status readback rather than an additional synchronization step.

Both runs used 120 frames, discarding the first 20 for these median timings,
with world renderer/fields 2, voxels, monsters off, bloom 100, room contrast 8,
light bleed 200 and night darkness 75%. Presentation was uncapped for profiling.

| Median time | Before | After |
| --- | ---: | ---: |
| Complete frame | 26.909 ms | 8.367 ms |
| Rendering | 25.903 ms | 7.572 ms |
| World flush | 21.795 ms | 3.563 ms |
| GPU world timestamp | 2.031 ms | 2.756 ms |

The after run completed all 121 GPU views with zero CPU replays. By view 90 it
had resolved 196 hash collisions. Complete-frame time corresponds to roughly
37 versus 120 FPS in this fixed saved view; it is not a campaign-wide FPS claim.
GPU gathering itself costs somewhat more because identity checks are now exact,
while avoiding the CPU replay removes the much larger cost.

`tools/verify-world-node-collisions.ps1` uses local TEST18 in slot 0. Its fixed
48-frame and moving 16-frame 1440p checks require real collision coverage and no
CPU replays. CPU/GPU indexed images, presented images and every frame hash match,
and native lighting-node audits pass. A separate known Episode 3 interior still
uses the conservative fallback for another condition; its output remains exactly
equal to the CPU reference. That separate fallback was not disabled by this fix.

## Earlier saved-scene investigations

The TEST2 flame, TEST3 street and PERF100 saves were profiled in an isolated
runtime. Lighting stayed at the player's settings: intensity 100, bleed 200,
colored bleed 150, bloom 100, room contrast 0, with colored lights, GPU world
drawing and full original lighting resolution. Main measurements used
2560×1440, monsters, voxels, Tuin Enhanced blood and compact HUD. No lighting
samples, shadows, emitter counts, texture detail or voxel detail were reduced.

## First fix: make the measurements useful

The original double-pass text overlay cost approximately 2.53 ms per frame at
1440p. A cached panel of the same original font, drawn smaller on HD displays,
cost about 0.32–0.38 ms. It refreshes its text five times a second while recording
timings every frame. This improves the detailed-timings mode; ordinary play with
the simple FPS counter does not receive that same saving.

Adding more scopes exposed another measurement problem: the verification-only
trace flag was looked up for every timing event. Cache that flag once. The GPU
world diagnostic pixel flag was also looked up for every shader program; it is
now read during context initialization. These fixes remove verification
overhead, not rendering quality. Early measurements that include that overhead
must not be presented as a production-game speed comparison.

## Remaining steady costs

Representative median milliseconds after warm-up, from fixed-view captures with
the corrected profiler:

| Reading | TEST2 flame | TEST3 street |
| --- | ---: | ---: |
| CPU world setup/recording | 1.09 | 2.84 |
| CPU world flush, including output wait | 3.15 | 2.87 |
| GPU world execution | 2.06 | 1.67 |
| Existing wait for GPU world output | 2.49 | 1.99 |
| Actor drawing | 1.42 | 2.03 |
| Of which voxel drawing | 1.40 | 1.85 |
| Actor lighting and palette preparation | 0.008 | 0.079 |
| Overlay | 0.34 | 0.32 |
| Total render wall time | 8.01 | 9.16 |

Rows overlap: GPU execution overlaps its CPU wait; voxel drawing is within actor
drawing; output wait is within world flush. They cannot be added to make a frame
total. These are hidden-window, uncapped measurements on this host. The 144 FPS
budget is 6.94 ms including the rest of the frame, so it remains unmet in these
views. GPU world rendering was faster than CPU world rendering in a separate
street comparison; moving everything back to the CPU is not the next step.

The main targets are CPU world command generation, CPU voxel rasterization and
the synchronous handoff of the GPU world image back to the CPU actor renderer.
The corrected measurements do not support blaming steady actor light sampling
or palette generation for most of the cost. Prebaking alone cannot eliminate
these drawing and transfer costs.

## Moving-frame spikes and voxel validation

Actual walking runs also had occasional longer actor-pass frames while GPU
world time stayed much steadier. Some first-use voxel models were loaded and
validated during drawing. A dedicated load scope measured about 1.57 ms for one
frame's loads. This contributes to hitches but does not explain every 10+ ms
actor-pass spike; further per-draw and scheduling investigation is still needed.

Voxel CRC32 used eight bit-steps for every input byte. It now uses a 256-entry
table with the same polynomial, initial state and final inversion. CRC, size,
layout and model integrity checks remain in place. A native 1 MiB checksum test
measured 1.59 ms versus 6.60 ms for the original loop, with identical results.
Across 71 matching model loads, recorded total loading time was 11.52 ms versus
24.14 ms. This is first-use loading work, not a whole-game 2× speedup. Walking
paths change with real time, so their FPS ratios are not controlled A/B proof.

The loader logs are buffered until reporting rather than printed during drawing.
Native verification covers 64 length/alignment cases, the standard CRC32 check
vector and comparisons against the original checksum on real loaded files.
`TUINDUKE_VOXEL_CRC_AUDIT=1` enables it; the legacy test switch is
`TUINDUKE_TEST_LEGACY_VOXEL_CRC=1`. Both are verification-only.

## Correctness and reproduction

Two fixed-view comparisons each checked 1,024,000 indexed world pixels outside
the changed diagnostic panel and found zero differences. No game-lighting code
or shader lighting calculation was changed. Saves and player configuration are
preserved when the paired executable/DLL are promoted.
Final native checks audited 74 real checksum inputs, exercised the 14-row video
menu, and ran combat with 28 hits and 1,596 airborne blood draws. Geometry and
x87 checks reported zero errors; audio had 63 played voices and zero invalid
audio, underrun or write errors.

Use `tools/build-benchmark-runtime.ps1` before profiling a source change. Example
for the local TEST3 save (not distributed):

```powershell
./tools/benchmark-playable.ps1 -Name street-profile `
  -RuntimeDirectory build/benchmark-runtime -SaveSlot 2 `
  -GPU -WorldRenderer 2 -WorldFields 2 -Width 2560 -Height 1440 `
  -Frames 180 -Gameplay -Walk -Monsters 1 -Voxels -CompactHUD `
  -BloodStyle 2 -Bloom 100 -RoomContrast 0 -FrameLimit 0 -Performance
```

Check the isolated INI for other lighting values before comparing runs. Frozen
view profiles omit `-Gameplay -Walk`. Verification disables VSync; frame-limit
zero removes deliberate pacing. Avoid frame hashing during timing intervals.
Results are under ignored `build/verification`: `profile-clean-*`,
`profile-moving-*`, `profile-load-*` and `performance-final-*`.
