# Lighting performance and explosion spill

Latest December 15 work: [level-load baking](LEVEL-LIGHT-BAKE.md) and
[GPU transfer batching/mapped output](GPU-TRANSFERS.md). The optional GPU world
renderer now beats CPU in controlled TEST3 comparisons without image changes.
Earlier CPU-only and GPU-prototype measurements below are historical.

The original Build renderer and gameplay remain in use. No GPU renderer or
other source port has been substituted. Visual acceptance is left to the user;
verification processes run headlessly and exit without capturing the mouse.

The latest [full-quality 1440p pass](PERFORMANCE-1440P.md) reduces the heavy
bookstore render from 107.42 ms to 18.94 ms without lowering lighting resolution.
It also verifies exact frame hashes during camera and sector motion.

## Earlier CPU optimization measurements

Same frozen E1L1 arcade view, 1280×720, colored lighting, 40% bloom,
monsters disabled. Each run renders 90 frames; averages exclude the first 11.
These are render/presentation CPU timings, excluding window compositing,
frame pacing, startup, and monitor refresh. They do not predict campaign FPS.
They predate the expanded strip/ambient lighting described in
[room lighting](ROOM-LIGHTING.md); that scene and its lighting workload differ.

| Build | Rendering | Bloom/pixel conversion | Combined |
| --- | ---: | ---: | ---: |
| Before optimization | 34.24 ms | 12.81 ms | 47.05 ms |
| After optimization | 14.43 ms | 7.69 ms | 22.13 ms |

Artifacts: `build/verification/performance-before-playable-smoke.txt` and
`performance-final-playable-smoke.txt`. Reproduce the current measurement with:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/benchmark-playable.ps1
```

Changes:

- Fixture lookup uses a tile-indexed table.
- Conservative per-sector bounds select nearby sources; the existing `cansee`
  test still decides whether each light reaches a surface. Bounds and lists
  update with current geometry each frame, including doors and moving sources.
- Sectors without a nearby source use original opaque wall drawing.
- Four neighboring wall columns share a visibility sample. Texture sampling and
  distance shading remain at full resolution; vertical light blocks remain eight
  pixels. Mirror views invalidate this cache independently.
- Color-row hashing includes the high bits that encode hue and intensity.
- Bloom uses sliding-window box filters, precomputed palette emission, and a
  lookup table for its final strength calculation. These bloom changes preserve
  the output exactly. Wall sample sharing can slightly change light boundaries.
- Original C modules use the supplied Build makefile's `-orb` optimization flags.

## Temporary explosion lighting

The original `spawn` path registers `EXPLOSION2`, `EXPLOSION2BOT`, shrinker,
and cool explosions. Up to 32 simultaneous pulses emit orange, green, or blue
light through the existing surface sampler and occlusion checks. Main/floor
sprites at the same location and game tick share one pulse. Strength fades
quadratically over 72 game-clock ticks (0.6 seconds), then the pulse is removed.
Timing follows the game clock, so menus pause it. Loading or starting a level
clears transient lights; no authored map shade is changed. F9 disables spill
with the other lighting. Existing bloom catches visible explosion highlights.

## GPU presentation

`win32/gpu.c` wraps the original indexed renderer with OpenGL shader passes.
The indexed image is uploaded as a single-channel texture. Its palette uploads
only when changed. Textures, shader programs and framebuffer targets stay
resident; render targets resize only when the game resolution changes. There
is no full-frame CPU RGB conversion, bloom blur, or GDI image copy on this path.
GPU readback happens only for explicit screenshots/verification captures.

Quarter-resolution highlight extraction and two Gaussian passes create a soft
glow. A screen-like exponential blend adds it without clipping bright details;
nearest sampling preserves the underlying Duke pixels. The status bar and
settings menus are excluded. F9 and the existing Bloom control still apply.
The extraction is a bright-pass effect, not a separate per-material emission
buffer. Opaque surface lighting is calculated separately on the CPU; completing
the remaining masked-surface paths and adding emission-only bloom masks remain
future work.

Initialization/shader/target failures automatically select the CPU fallback.
`[Display] GPUPresentation=0` forces it on the next launch. Normal presentation
uses vsync; mailbox presentation is not implemented by this OpenGL backend.

`tools/verify-gpu.ps1` checks actual hardware shader output in hidden windows:
exact original palette pixels with bloom disabled, glow with an unchanged HUD,
1920×1080/2560×1440, live target resizing and forced initialization failure.
The 1440p test also identified an original reciprocal-table overflow at distances
too small for its signed fixed-point representation; those entries now saturate.

GPU benchmark:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/benchmark-playable.ps1 -Name gpu -GPU
```

Verification benchmarks fence the GPU explicitly and exclude the final image
readback. Normal play does not use per-frame GPU fences. These timings are
diagnostic workload measurements, not displayed FPS or a campaign guarantee.

On this host's RTX 5070, the 90-frame 1280×720 arcade sample measured 1.07 ms
for GPU presentation (including its explicit diagnostic fence), versus 7.91 ms
for CPU bloom/conversion. World rendering measured 14.89/14.94 ms respectively.
See `gpu-final-playable-smoke.txt` and `cpu-final-playable-smoke.txt` under
`build/verification`. The GPU uses the new softer glow blend, so its bloom image
is intentionally different from the CPU fallback's additive bloom.

GPU world lighting additionally needs surface position/depth and material data;
an indexed final image alone is insufficient to light walls correctly.

## Surface lighting reuse

World-space light-field nodes cache source visibility/falloff separately from
summed RGB illumination. Static geometry is reused when screen animation changes
the emission color; affected sectors refresh their RGB nodes. Geometry changes
invalidate both caches. Four-node surface interpolation softens the previous
hard visibility steps, and the original high-resolution artwork remains intact.
Surface-facing and wall-bounds culling also preserve the original fast assembly
path where a receiver cannot be lit. These changes approximate the lighting
between nodes rather than promising pixel-identical hard shadows.

The E1L2 bookstore at 1280×720 measured 24.38 ms render CPU time over 79 measured
frames, compared with the earlier 37.35 ms scene measurement (about 35% lower).
GPU presentation measured 0.42 ms with the diagnostic fence. This workload now
includes the expanded animated screen families. These are fixed-view timings,
not an FPS guarantee. See `animated-light-final-playable-smoke.txt` in verification
artifacts. Use `tools/benchmark-playable.ps1 -Scene bookstore -GPU` to repeat;
`-ExactLighting` selects the point-sampled comparison path for diagnosis.

`tools/verify-room-lighting.ps1 -VerifyCache` recomputes geometric and RGB node
hits against direct calculations and exercises a closing/reopening sector.
`tools/verify-emissives.ps1` verifies current-frame color changes reach actual
surface spill even when cached data is present.

After adding arcade/pinball/pickup emitters and correcting visible wall-band
placement, the same bookstore spot check measured 24.65 ms render and 0.40 ms
presentation (`display-band-final-playable-smoke.txt`).

## Reference review

Reviewed the user's [Tuin-Doom-Enhanced](https://github.com/tuin-boop/Tuin-Doom-Enhanced)
at `3e69fa3c425d8e5cb819ad9513a37e85924ab060`: its `platform/shaders/blur.frag`,
`present.frag`, `scene3d/surface_lights.cpp`, and the performance/door performance
notes. The useful principles here are a separate soft-glow pass, a blend that
retains bright detail, resident GPU resources, bounded caches, and verifying
optimized paths against original results. The Vulkan renderer and its shadow,
threading, surface-merge and mailbox implementations have not been transplanted.
This OpenGL integration is newly implemented for the original Build framebuffer.
