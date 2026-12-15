# GPU transfer investigation and Doom Enhanced comparison

The [Doom Enhanced source](https://github.com/tuin-boop/Tuin-Doom-Enhanced)
was inspected, particularly its `platform/` implementation:

- `scene3d/bake_atlas.cpp`, `bake_lights.cpp` and `scene.cpp`: level-load wall,
  floor/ceiling and static-grid bakes. Duke now builds its own original-grid
  world-space bake; see [LEVEL-LIGHT-BAKE.md](LEVEL-LIGHT-BAKE.md).
- `gpu3d/draw.cpp`: one mapped frame-transfer allocation packs dynamic geometry,
  changed resident resources, sector data, palette and HUD uploads.
- `gpu3d/compute.cpp`: reusable mapped upload/download transfers and flights.
- `scene3d/relight.cpp`: immutable geometry snapshot, regional light/grid masks,
  coalesced asynchronous work and a persistent background pool capped at four.
- `gpu3d/device.cpp`: mailbox presentation when supported, FIFO fallback.

The transfer strategy directly informed Duke's fix. Doom's normal world path
keeps rendering on the GPU. Duke's original masked drawing, weapons and HUD
still consume an indexed CPU framebuffer, so that world image returns to CPU.
The Win32/WGL renderer does not expose SDL_GPU's mailbox API; no mailbox mode
has been claimed or silently substituted. Regional rebakes/dirty resident
geometry uploads are additional candidates, with original Build state and
quality constraints still applying.

## Measured bottleneck

TEST3 at 2560×1440, HQ4x and Bloom 100: optional GPU timestamp queries measured
about 1.25 ms across the opaque-world compute passes, while CPU-observed render
time was around 21 ms. CPU phase measurements then isolated the unexpected
waits: about 3.74 ms to read the image, versus 17.02 ms for two tiny status and
sampler-state reads from the much larger field/light buffers. These are measured
API latencies; the exact driver-internal staging mechanism was not established.

The GPU now writes eight status words and the outgoing RGB's original 64-bit
bits after the image's reserved trace area. A single packed return replaces all
three reads. The tiny-read stage fell to about 0.04 ms, and a fresh TEST3 capture
rendered in 10.64 ms with the same 120-frame sequence.

Persistent coherent read/write mapped output further removes the image `GetBufferSubData`
path on supported devices. GPU completion is fenced before CPU reads, with the
same frame's data copied once into the original framebuffer. The packed return
remains the fallback. No previous-frame reuse, reduced light resolution or
weakened effects are involved. A first mapped TEST3 capture measured 7.24 ms
render, again with the original 120 frame hashes. That capture's frame interval
includes hashing overhead and is not a campaign FPS measurement.

Output storage includes a reserved 256-byte diagnostic trace plus 56 bytes of
status/RGB. Phase 19 writes the trailer. Uniform `tailLight` selects the exact
last sampler value; all double bits are retained. There are now 20 programs and
nine SSBOs. Context cleanup unmaps output and releases all programs/buffers.
Device limits are queried at initialization, rather than in every draw.

The initial indexed framebuffer is also copied directly into mapped storage,
with a client-mapped barrier before dispatch. Unsupported devices retain the
ordinary upload/readback path.

Normal-clock gameplay exposed another transfer problem: CPU bake entries grow
as moving geometry requests new nodes. Resizing the resident GPU buffer whenever
that CPU allocation grew repeatedly uploaded roughly 70 MiB, costing about
5.79 ms in a measured frame. The GPU now keeps its level snapshot until the
level revision changes. Existing geometry/radiance checks and exact live
fallbacks handle changed nodes; no stale lighting is accepted. Steady bake
upload time fell to approximately 0.0001 ms.

## Verification and reproduction

All ten scene sequences, indexed images and bloom-composited images match the
original CPU reference with mapped output. Node RGB audits and packed status/
sampler-bit audits pass, along with capability/dispatch failure and forced32-
command chunk parity. Legacy GPU-lighting saved scenes and fallbacks also pass.
Final resident-buffer/direct-upload checks:
`build/resident-final-quality.log`, `build/resident-final-legacy-quality.log`.
Packed ordinary-readback fallback and both mixed CPU/GPU lighting modes also
match their CPU references on the release build.

Flags for bounded verification children:

- `TUINDUKE_VERIFY_PACKED_READBACK=1`: compare packed status and RGB with separate
  original GPU reads. Scene suites disable this expensive audit for tiny-chunk
  stress tests after auditing all normal scenes.
- `TUINDUKE_TEST_NO_MAPPED_OUTPUT=1`: use the packed ordinary-readback fallback.
- `TUINDUKE_WORLD_GPU_TIMERS=1`: timestamp opaque-world phases; normal runs omit
  query creation and collection. Results exclude the first ten draws.

GPU phase indices 0..11: ownership clear/build; sample/node gathering; node
request preparation; node evaluation; interpolation; exact fallback rays;
sample mixing; color quantization/registration; palette-row generation;
color handles; slopes; final indexed pixels. The tiny trailer copy follows.

Frame hashes deliberately cost CPU time. Use the no-hash performance helper
after image verification:

```powershell
tools/benchmark-gpu-world.ps1 -Frozen -ReversePair -SaveSlot 2 -Stationary -Frames 240
tools/benchmark-gpu-world.ps1 -Frozen -ReversePair -SaveSlot 2 -Frames 180
```

The helper protects the INI and saves, refuses Fortnite contention, and compares
CPU/GPU/GPU/CPU. Latest frozen TEST3 results (no per-frame hashing):

| View | CPU mean frame interval | GPU mean frame interval | Approximate rate |
| --- | ---: | ---: | ---: |
| Stationary | 12.2414 ms | 7.9192 ms | 81.7 → 126.3 FPS |
| Moving camera | 16.5021 ms | 8.4646 ms | 60.6 → 118.1 FPS |

Both final indexed and presented images match across the timed CPU/GPU runs.
World time is frozen for these controlled camera comparisons; ordinary gameplay
animations, presentation sync and other views can differ. These figures do not
establish a locked 144 FPS campaign minimum. The user's INI renderer choice was
preserved; select World Renderer GPU, Lighting Device Auto/GPU to use this path.
Artifacts: `street-final-still-timing.log`, `street-final-moving-timing.log` and
the corresponding `gpu-world-frozen-save2-*-timings.csv` under verification/.

The final release normal-clock TEST3 comparison (240 frames, CPU/GPU/GPU/CPU)
measured CPU frame intervals 18.6541 / 18.5307 ms and GPU 8.1158 / 9.1709 ms:
means **18.5924 → 8.6434 ms, about 53.8 → 115.7 FPS**. An earlier repeat measured
52.5 → 125.3 FPS; report the range rather than assuming an invariant rate.
These hidden native tests include normal world animation but do not model
physical display/VSync pacing. Log: `build/street-release-gameplay-timing.log`.
Reproduce without freezing time:

```powershell
tools/benchmark-gpu-world.ps1 -ReversePair -SaveSlot 2 -Stationary -Frames 240
```
