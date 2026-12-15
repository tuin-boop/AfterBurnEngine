# GPU world renderer

Development implemented in `win32/world_renderer.inc`, `win32/shaders/world.comp`
and the OpenGL driver in `win32/gpu.c`. This keeps the original Build visibility,
clipping, map traversal, game simulation and artwork. Opaque flat surfaces and
walls are drawn from resident indexed original/HQ4x textures on the GPU. Lit
slopes also use a GPU implementation of the original `slopevlin` reciprocal and
palette-feedback stepping. The six-pixel legacy unfiltered/unlit `vlineasm4`
rounding exception stays on the original assembly compatibility path.

Lighting projection, original grid interpolation, palette shading, irradiance
node shadow/radiance evaluation and the exact rays needed by thin sectors run on
the GPU. The GPU ports of original `inside`/`getzsofslope` validate grid-node geometry.
Scene discovery and source metadata still come from the original CPU engine. The 128-unit XY / 2048-unit Z grid and eight-pixel span samples are unchanged.
Source counts, shadow checks, dominant animated texture colors, falloff, strength,
bleed and bloom settings are unchanged. Node factors retain the original float
rounding before ordered RGB accumulation. Static GPU shadow factors use separate
read/write cache tables so rendering threads never read partially written keys.
Each receiver accumulates source RGB in original order. Parallel source
accumulation was discarded after frame-sequence comparisons exposed a mismatch.

The original assembly slope renderer feeds each *output palette color* into the
next texture coordinate's low byte. An identity-palette texture capture changed
one pixel in TEST2. The GPU slope pass reproduces that feedback, the changing
low byte of the X increment, original reciprocal table and eight-pixel groups.
A matching scalar implementation supports exact CPU replay after dispatch errors.

Conservative overflow/capability/error fallbacks preserve full lighting. The GPU
portal queue is bounded at 64; unusually long chains use original CPU visibility,
not missing shadows. Source changes and geometry stamps invalidate affected cache
entries. Animated security texture uploads use per-tile revisions.

Masked/translucent sprites, weapons, HUD and camera-to-tile rendering retain
compatibility paths. The opaque indexed framebuffer still comes back to the CPU
before masks/HUD, then GPU presentation/bloom runs. This transfer and the original
CPU visibility/clipping remain optimization targets. This is not a claim that
all original code now executes on the GPU, or that 144 FPS has been achieved.

## Controls

LATEST December 15: [load-time light baking](LEVEL-LIGHT-BAKE.md), packed GPU
return data and persistent mapped output substantially change the older timing
conclusions below. See [GPU-TRANSFERS.md](GPU-TRANSFERS.md). Controlled TEST3
moving-camera comparison now improves about60.6 ->118.1FPS at unchanged1440p
HQ4x/full lighting; stationary81.7 ->126.3. All ten scene sequences and images
matchCPU. These are controlled no-hash comparisons, not a144FPS minimum.
User settings are preserved: World Renderer is GPU, Lighting Device is CPU.
Select Lighting Device Auto to enable the full faster GPU path. Final release
normal-clock TEST3 results are about53.8 ->115.7FPS; see the transfer note.

December 15 update: the original counter readbacks described by older timings
below have been replaced with GPU-generated indirect dispatch arguments. Node
preparation, node lighting, exact rays and palette rows use separate argument
slots following the ownership/color metadata. Shader-storage/command barriers
order producers and consumers; the CPU no longer waits for the three counts.
Node and exact-ray lighting dispatches now use ceil(count/64) workgroups instead
of count workgroups, retaining every receiver and the same arithmetic.

A fresh frozen-world, moving-camera TEST2 comparison at 2560×1440, HQ4x and
Bloom 100 (90 frames, 79 measured) reduced GPU render time from 39.2274 to
23.8293 ms and frame interval from 42.9241 to 27.4423 ms. All 90 frame hashes
match. The intermediate indirect-only result was 24.6291 ms render. This is
an improvement to the experimental GPU path, not a 144 FPS result or yet proof
that it should replace the default CPU path. Artifacts: `build/stall-before.log`,
`build/stall-after.log`, `build/stall-sized.log` and corresponding
`build/verification/stall-*` captures. Source/binary baseline:
`build/gpu-stall-baseline/`. Normal rendering still requires the final indexed
frame readback before the original masks, weapons and HUD.

Final CPU/GPU/GPU/CPU frozen-world moving-camera comparison (180 frames/run):
CPU frame intervals 27.3989/26.9847 ms; GPU 25.7428/25.3445 ms. Means are
27.1918 ms CPU versus 25.5437 ms GPU: 6.1% lower interval, approximately
36.8 -> 39.1 FPS in this controlled workload. Render means are 26.3401 versus
24.7462 ms. This is the relevant comparison to the playable CPU default; the
larger 39% render reduction above compares against the old GPU prototype.
See `build/gpu-stall-final-timing.log` and
`build/verification/gpu-world-frozen-timings.csv`. All nine scene parity and
node-audit cases, both failure fallbacks and forced32-command flush parity
passed (`build/gpu-stall-quality.log`). The user's renderer choice remains
unchanged; select GPU explicitly to test the improved path.

This renderer is OPT-IN. The existing CPU world renderer remains the default: the
full GPU prototype has not earned a performance switch on the target machine.

F10 -> Video and HUD -> World Renderer: CPU / GPU / Auto. Lighting Device controls
CPU versus GPU lighting within that renderer. Leave Lighting Device at Auto/GPU
to test full GPU lighting; CPU selects GPU drawing with CPU lighting preparation.
World Renderer Auto selects a capable GPU; it is not a performance benchmark.
Unsupported devices fall back.
`Display.WorldRenderer` persists only when normal user settings are saved.

## Verification

`tools/verify-gpu-world.ps1 -FieldMode 2 -Audit` compares indexed and presented
images AND every frame hash against the CPU renderer: TEST2 still/moving with
HQ4x/original art, moving TEST, roof, E2L1 start, security camera, karaoke and the
96-frame original saved-door animation. It also checks capability failure,
dispatch failure and forced 32-command chunk flushing (four moving frames, hundreds of chunks). Audits compare GPU
irradiance node float RGB exactly; the resulting indexed and presented direct-ray contributions are covered by
the complete frame comparison. Intermediate backend direct-ray audits require
agreement within 1e-8.
`-ReuseReference` uses CPU artifacts from a previously completed comparison.
Save files and the user's INI are hash-protected.
GPU receivers preserve double precision, exact integer ray intersections, float
rounding at original cache boundaries, and source accumulation order. Dynamic
GPU dispatch arguments use separate per-pass slots to avoid scratch-buffer reuse.
Large buffers use immutable GPU storage where available, with a static-buffer
fallback. The source math is shared with `lighting.comp` through the generator.

`tools/benchmark-gpu-world.ps1 -Frames 180` compares original CPU drawing to the
GPU path in real moving TEST2 gameplay at 2560x1440/HQ4x/full lighting. It refuses
measurements while FortniteClient is present. `-CompareStages` adds raster-only
and CPU-node/GPU-interpolation intermediate paths. Do not compare cold short
quality-test timings to settled benchmark figures. Results are in
`build/verification/gpu-world-timings.csv`. Final settled moving TEST2 measurement:
CPU render 26.9257 ms / interval 28.9039 ms (~34.6 FPS); GPU render 38.4769 ms /
interval 39.2369 ms (~25.5 FPS). This full GPU path is currently SLOWER. The CPU
default is deliberate; 144 FPS requires a frame interval under 6.944 ms.
The mixed GPU-drawing/CPU-lighting path measured render 30.9274 ms / interval
31.6678 ms (~31.6 FPS), also slower than the current renderer.
Do not treat this implementation as a completed performance upgrade.

Build both EXE and DLL together with `tools/build-playable.ps1 -Link`; the shared
ABI and source fingerprint are checked at runtime. No upstream-original/ or
engine/ source is modified. GRP and generated artwork stay private.

## Final target-resolution and compatibility checks

The fresh CPU/GPU moving TEST2 comparison also passes at 2560x1440: every frame
hash, the indexed image and the presented/bloom image agree. The new options
handler passes all three world-renderer choices and eight video rows, with zero
navigation errors. Existing GPU-lighting saved-view and capability/dispatch
fallback checks still pass. Both save files and the INI retain their original
SHA-256 hashes. The native test children have exited; normal gameplay was left
for the user to test.

Further performance work must address both original CPU world preparation
(about eight milliseconds in this view) and GPU submission/synchronization plus
the indexed frame transfer before masks/HUD. Profile GPU timestamps before
another migration. Keeping the light grid, counts, shadows, source colors and
output resolution unchanged remains a requirement.
