# Full-quality 1440p optimization

## GPU lighting and the saved sliding door

The current original-engine build has F10 Lighting Device CPU/GPU/Auto. Auto
uses the measured quicker path in expensive moving views. The GPU computes
the exact fallback radiance/shadow samples; original indexed shading and
geometry remain. Details, quality checks and limitations are in
[GPU-LIGHTING.md](GPU-LIGHTING.md).

Clean TEST movement runs after the other game was closed (90frames,79measured,
original art, Bloom100, Classic ambient, unchanged lighting quality):

| Render size | CPU interval | GPU interval | Auto interval |
| --- | ---: | ---: | ---: |
| 1280×720 | 15.04ms | 10.23ms | 10.21ms |
| 2560×1440 | 48.18ms | 30.75ms | 31.06ms |

This raises the difficult1440p moving view from20.8 to32.5FPS, not60/144.
Raw indexed and bloom-composited frames match exactly across all three modes.
The resolution footer now distinguishes the selected size from ACTIVE size;
Apply Display and confirmation are required to change the render resolution.

The actual saved door is sector193/type9. Three controlled open/close cycles
preserve the save and compare global versus bounds-based regional invalidation.
The latter avoids unrelated lighting-cache work, with96frame sequence parity
across CPU/GPU and both policies. Lighting snapshots now run after interpolation,
fixing a mismatch between cached geometry and the sliding door actually drawn.
The regional-only gain here is modest (~1ms CPU moving-door mean); the separate
Doom note's much larger gain must not be attributed to this Duke implementation.

Security-camera wall/sprite rendering also now uses the render target's actual
row stride. The original main-window stride could write beyond a camera tile;
guarded render-to-tile checks pass with zero changed guard bytes.

This pass keeps the 2560×1440 framebuffer, original texture pixels, lighting
sample locations, world-space node spacing, light counts, shadow checks and bloom.
It does not lower lighting resolution or remove fixtures to gain speed.

## Measured result

The fixed E1L2 bookstore view uses colored lighting, compact HUD, pistol,
monsters off, and GPU presentation. Each run renders 90 frames and excludes
the first 11 from the CPU averages.

| Stage | Render CPU time |
| --- | ---: |
| Before this pass | 107.42 ms |
| Remove per-block instruction rewriting | 73.97 ms |
| Exact conversion and sample reuse | 52.66 ms |
| Modern lighting module | 35.06 ms |
| Whole spans/columns and wall reuse (representative run) | 18.94 ms |

The last result is approximately 82% less CPU rendering time, or 5.7× the
rendering throughput in this particular view. The complete frame interval
measured 19.75 ms (about 51 FPS). A moving camera measured 20.71 ms total;
continuous camera and sector motion measured 22.97 ms total. This is a fixed workload, not a campaign
FPS guarantee. Normal gameplay, doors, sound, desktop compositing and VSync
change the result. The user's reported 16–30 FPS view is not the same test camera.
The final release spot check measured 21.68 ms rendering and 22.69 ms total;
observed stationary results were approximately 19–22 ms rendering. These figures
show the workload improvement and the remaining limit, rather than a fixed FPS promise.

With new lighting disabled, the same software-rendered view measured 15.06 ms
rendering. The original software world drawing is therefore now a significant
limit even when light computation is removed. Native 1440p at 144 FPS remains
unfinished; that target requires under 6.94 ms for the whole frame. GPU bloom
and presentation remain enabled, but GPU world rasterization is not implemented.

## Changes

- The classic horizontal span routine embeds palette addresses in instructions.
  Rewriting those addresses for every eight-pixel lighting block caused frequent
  instruction-cache stalls. A direct-palette assembly path and equivalent modern
  span drawing remove that repeated patching. Unlit spans retain the original
  fast assembly path.
- Conversion, world-ray, wall projection and four-corner illumination data are
  reused without changing their sampling positions or interpolation order.
  Compact screen-coordinate caches improve memory locality. Geometry and current
  emission versions still control invalidation.
- The new lighting code builds as a 32-bit SSE2 module with MSVC, using precise
  floating-point mode. The original game, CON interpreter, geometry, visibility,
  collision and remaining assembly paths keep the original Watcom ABI.
- Whole flat spans and wall columns cross the module boundary together, avoiding
  hundreds of thousands of small calls per frame. The underlying integer texture
  coordinates, palette remaps and eight-pixel lighting blocks are preserved.
- A generated interface checks shared structure layouts and an EXE/DLL version
  fingerprint before use. File I/O, allocation and engine callbacks use the
  original host runtime through explicit calling-convention adapters.

## Build and verification

The default linked build additionally needs Visual Studio C++ Build Tools, which
are already installed on this development host. It produces
`TuinDukeEnhanced.exe` and `lighting-modern.dll`; keep both in the same folder.
The DLL statically links its own MSVC runtime, so playing does not require the
compiler or a separate Visual C++ runtime installation.

`tools/build-playable.ps1 -Link -LegacyLighting` retains the portable Watcom-only
lighting build. Both builds use the same algorithms and original assets.

The entire indexed 1440p framebuffer matches the pre-optimization reference
capture byte for byte. A separate 32-frame test moves the camera and repeatedly
changes an actual E1L2 sector floor. Every frame hash matches the reference
lighting path, including the changing shadows.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/build-playable.ps1 -Link -LegacyLighting
powershell -NoProfile -ExecutionPolicy Bypass -File tools/benchmark-playable.ps1 -Name quality-moving-reference -Scene bookstore -GPU -Frames 32 -Width 2560 -Height 1440 -CompactHUD -Weapon 1 -Move -Door -Reference -FrameHashes
powershell -NoProfile -ExecutionPolicy Bypass -File tools/build-playable.ps1 -Link
powershell -NoProfile -ExecutionPolicy Bypass -File tools/benchmark-playable.ps1 -Name quality-moving-modern -Scene bookstore -GPU -Frames 32 -Width 2560 -Height 1440 -CompactHUD -Weapon 1 -Move -Door -FrameHashes
```

Hash recording adds diagnostic work, so use ordinary benchmark runs for timing.
`-VerifyCache` on the room-lighting verifier also recomputes cached values against
direct calculations. Gameplay/audio, fixture animation, palette fidelity, HUD
exclusion, display resizing, fallback and 4K checks remain separate regressions.
Verification now explicitly chooses the classic or compact HUD, independent of
the user's saved original-game screen-size setting.

Artifacts are under `build/verification/perf1440-*` and `quality-moving-*`.
No interactive game window is launched by these tests.

## Stronger spill and optional xBRZ

A subsequent paired 90-frame bookstore run uses the same full 2560×1440
framebuffer, compact HUD, pistol, colored lighting, Bloom=100 and Classic room
ambient (RoomContrast=0). Lighting resolution and candidate radii are unchanged.

| Spill / filter | Render | Presentation | Frame interval |
| --- | ---: | ---: | ---: |
| Former spill model, xBRZ Off | 19.03 ms | 0.47 ms | 19.64 ms |
| Stronger spill, xBRZ Off | 18.89 ms | 0.47 ms | 19.51 ms |
| Stronger spill, xBRZ On | 19.36 ms | 1.40 ms | 20.91 ms |

The small CPU difference is run variation, not a new speedup claim. Stronger
spill retains approximately the same rendering cost in this scene. The optional
whole-image xBRZ pass adds approximately 0.93 ms of presentation work on this
RTX 5070. It is a visual option, defaults Off, and does not achieve the separate
144 FPS goal. These hidden-window runs include an explicit GPU completion fence;
normal gameplay, VSync and other views can differ. Artifacts are
`build/verification/controls-perf-{before,after,xbrz}-*`.

The original xBRZ pass only rounded very small screen-pixel corners at native
1440p, so it could be difficult to see on enlarged ART pixels. Normal and Strong
now add an edge-aware GPU detail prepass before xBRZ, without reducing framebuffer
or lighting resolution. A 40-frame 1440p bookstore comparison with the chaingun
and Bloom=100 measured presentation at 0.59 ms Off, 1.92 ms Normal and 1.95 ms
Strong. This is a different weapon/view workload from the pistol table above.
The indexed original frame is byte-identical across all three settings.
Normal changes 2,805,806 output pixels (mean absolute channel difference 2.50/255);
Strong changes 3,166,266 (3.90/255). These measurements establish a larger image
effect; visual preference still belongs to the player. Artifacts are
`xbrz-visible-{off,normal,strong}-*` and `xbrz-visible-check.json`.

## Filter levels through 4x

The menu now offers Off, Normal, 2x, 3x and 4x. The former Strong option is 2x.
3x/4x increase both the detail-smoothing footprint and actual xBRZ target scale;
an area resolve averages all subpixels back into the original output size.
Thirty-frame 1440p bookstore runs with the chaingun and Bloom=100 measured GPU
presentation at 2.22 ms (2x), 4.20 ms (3x) and 5.38 ms (4x). Higher modes trade
GPU work and memory for stronger smoothing; CPU world/lighting resolution remains
unchanged. Compared with Off, mean absolute channel differences were 3.90, 4.61
and 5.49 out of 255 respectively. The original indexed frame was identical in
all cases. See `xbrz-level-{2,3,4}x-*` and `xbrz-levels-check.json`.

The filter regression also switches through the actual GPU target sizes in one
running child process, then checks exact original pixels after switching Off.
The real menu handler verifies all five choices in both directions and Back.

## HQ4x and removal of the blur prepass

The smoothing prepass described in the two preceding sections was removed after
visual feedback: increasing its footprint made the picture blurrier rather than
improving pixel-art reconstruction. Current choices are Off, xBRZ 2x/3x/4x and
HQ4x. They receive the original palette-converted frame directly. Enlarged output
now presents the reconstructed GPU target instead of first reducing it back to
the internal resolution. Native-size output still requires an area resolve;
this remains screen-space reconstruction, not prefiltered ART textures.

HQ4x uses the upstream pattern classifier and lookup table. A separate CPU
reference verified 29,600 enlarged output subpixels, with 0.5/255 maximum channel
rounding error and 9,680 flat-region subpixels exactly preserved. The GPU suite
passed Off fidelity, bloom/HUD checks, five-way menu handling, mode changes,
resize and fallback. A 30-frame 1440p bookstore run with the chaingun and Bloom=100
measured 27.39 ms render, 1.88 ms presentation and 29.48 ms frame interval. See
`hq4x-reference-check.json`, `hq4x-reference-*` and `hq4x-1440p-*`.

## Source-art reconstruction

HQ4x now runs once on source ART/Steam pixels, before projection, with a bounded
on-demand cache. The GPU screen filter is Off in this comparison. Both runs use
the same build, fixed bookstore camera, chaingun, 2560×1440, Bloom=100, Classic
room ambient, colored lights and Color Bleed=150; 90 frames, 79 measured.

| Source art | Render | Presentation | Frame interval |
| --- | ---: | ---: | ---: |
| Original | 28.88 ms | 0.53 ms | 29.58 ms |
| HQ4x | 15.55 ms | 0.49 ms | 16.21 ms |

The faster result comes with the new optimized indexed sampling path; it does
not mean HQ4x computation is free or inherently faster than original art. Art
conversion is cached before play and cold tile loads occur outside these warm
averages. Other views, moving geometry, cache pressure and gameplay can differ.
This fixed result is about 62 FPS and does not achieve the separate 144 FPS goal.
Lighting resolution, sample locations, source radii and source counts were not
reduced. Artifacts: `art-final1440-{off,on}-*`.

## TEST save and shadow work

The user's `TEST` save is `build/playable/game0.sav`, Episode 3, Level 1.
It is loaded through the original save loader without rewriting the file. The
initial 60-frame fixed-view capture reproduced 82.69 ms/frame (about 12 FPS) at
2560×1440, source HQ4x, screen filter Off, GPU bloom 100, Classic room ambient.
Thin/small receiver sectors often have no valid interpolation nodes. Their
unchanged exact fallback was issuing about 60 million visibility queries over
that run, with almost no useful exact-ray cache hits.

The lighting module now compiles Build's fixed-point visibility traversal next
to the lighting loops. A cached blocking wall includes its portal witness path;
every new ray must still intersect that path and the blocker must still block
at the new height. This handles overlapping sectors without assuming nearby
rays have equal visibility. Doors/geometry changes invalidate these entries.
Exact fallback RGB is reused only at identical points with identical geometry
and radiance. Moving cameras bypass that large point cache. Shadow witnesses
are checked before the exact-ray table, and exact fallback misses avoid adding
redundant entries there. Screen samples also retain matching static-view values.
Wall influence tests are performed once per wall scan instead of per column.

Final 60-frame checks (49 measured):

| Workload | Reference frame interval | Optimized frame interval |
| --- | ---: | ---: |
| TEST fixed view, initial build vs current | 82.69 ms | 20.84 ms |
| TEST controlled movement, same current build | 76.26 ms | 43.74 ms |

The moving reference uses the original host visibility traversal with the new
reuse disabled; it is not the earlier build. Both final raw indexed frames
match their references byte for byte. Original visibility comparisons passed
on the moving save, roof slope and an opening/closing/restored portal. The
bookstore/chaingun control remains 16.23 ms/frame (79 measured), consistent with
the previous 16.21 ms result. The save hash remains unchanged.

These are bounded hidden child benchmarks. The difficult moving save still
runs around 23 FPS; this work does not achieve 60 or 144 FPS in every scene.
Lighting resolution, shadow rays, source counts and visual settings are retained.
Use `tools/verify-saved-performance.ps1` to repeat still/moving parity checks.
Artifacts: `test-save-final-*`, `saved-perf-*`, `bookstore-perf-final-*`.

The final INI has Source Art Off, which was preserved. An additional check using
that choice measured 26.28 ms fixed (about 38 FPS) and 51.00 ms moving (about
20 FPS). The HQ4x figures above should not be presented as the current Art-Off
settings. Artifacts: `test-save-user-art-off-*` and
`test-save-user-art-off-moving-*`. User configuration and save were retained.
The matching Art-Off original-shadow reference measured66.84ms fixed (15FPS),
versus26.28ms optimized (38FPS); its raw frame matches byte for byte.
The proposed additional unlit drawing-route change did not improve this view
and was reverted before the final build. Final E2L1 entry/gameplay and roof
shadow/field checks passed; switch/color-bleed and source-art suites passed.

## TEST2 flame scene � 14 December 2026

The second user save is `build/playable/game1.sav` (TEST2, E1L1).
Its SHA-256 is `17CCB598A43A96D7A51FDFA176FBF7B6AEF9F42ED346DC87500483A407DFD02C`.
The current user configuration enables HQ4x source artwork, 2560x1440,
Bloom 100, Bleed 200, Color Bleed 150 and Room Contrast 0.
Do not compare this scene with the earlier TEST/Art-Off measurements.

The original slope renderer causes an exact CPU fallback in TEST2. An
experiment resuming GPU collection after slopes was slower and was removed.
It is not part of the release build.

Retained changes:
- Reuse the same slope palette row when adjacent pixels have the same shade
  within the existing eight-pixel lighting block.
- Snapshot slope palette colors before calling original slope assembly.
  Previously, its array retained pointers into the replaceable color-row cache;
  later lookups could overwrite colors before the column was drawn. This made
  small regions depend on cache lookup order. Immutable column snapshots fixed
  the still/moving original/optimized and roof CPU/GPU comparison failures.
- Reuse resolved wall palette rows only when the exact RGB sample, final shade,
  palette, ambient and visibility shade match within an original view. Validate
  both the palette-row key and palette pointer against intervening eviction.
  The original lighting sampler still runs, preserving its state transitions.
- Specialize opaque/filtered/masked wall loops and HQ4x texture-coordinate
  shifts; process constant unlit spans without eight-pixel loop subdivision.

Final same-build comparisons, 180 frames (169 measured), full 1440p/HQ4x:

| View | Original conversion paths | Optimized conversion paths |
| --- | ---: | ---: |
| Frozen TEST2 | 28.1079 ms/frame | 26.3841 ms/frame |
| Live TEST2, idle player | 32.2886 ms/frame | 29.9743 ms/frame |
| Live TEST2 p99 | 38.3812 ms | 35.6224 ms |

These are full frame intervals including presentation: approximately 6% and 7%
less frame time respectively. Live-world simulation/flames are enabled without
synthetic movement or gunfire. The original-conversion control disables the
wall-row reuse and slope duplicate-lookup optimization in the SAME executable;
both paths include the immutable slope fix and specialized drawing loops.
This does not quantify the total change relative to the previous executable.
Artifacts: `test2-final-reference-fixed`, `test2-final-optimized-fixed`,
`test2-final-optimized-live`, `test2-final-reference-live` under `build/verification`.
The earlier provisional 13% result preceded the completed state/lifetime checks
and should not be used as the final improvement figure.

The target remains 144 FPS (6.94 ms/frame), and this scene has not achieved it:
the final live benchmark is around 33 FPS. An unlit diagnostic still measured
14.3789 ms/frame, so moving only shadow-ray fallbacks to the GPU cannot meet
that target here. Original opaque drawing and per-sample shading also need
acceleration. No light count, resolution, shadow, animation or color quality
reduction was made.

`tools/verify-wall-palettes.ps1` passed all four 24-frame still/moving sequences
with original/HQ4x artwork, including presented-image parity. The nine-scene
GPU suite passed TEST, TEST2, both moving saves, roof slopes, E2L1, doors,
security cameras and karaoke, plus both GPU failure fallbacks. Security capture
changed zero bytes outside its 9216-byte tile (372736-byte guard).
`TUINDUKE_VERIFY_WALL_PALETTE=1` recomputes cached row results for diagnostics;
keep it out of performance runs. `benchmark-playable.ps1 -Gameplay -Idle
-SaveSlot 1` keeps world simulation/flames live without injecting controls.
Both original saves and the user's INI hashes remained unchanged.

## Screen-sample geometry reuse

Implemented the next bounded-cache change after the TEST2 work above. Wall and
plane screen samples now use the conservative sector geometry stamp when their
projected world point lies inside the sector bounding rectangle. Candidate
emitter positions are already included in that stamp's query bounds. Points
outside the rectangle retain global invalidation, including clipped-edge and
horizon samples. Camera, material, sector and radiance keys remain unchanged.
The original sampler still executes; palette reuse keeps all existing guards.

`TUINDUKE_TEST_GLOBAL_SCREEN_GEOMETRY=1` selects the preceding global screen
cache policy in the same binary. `TUINDUKE_VERIFY_SCREEN_SAMPLES=1` recalculates
cached wall/plane RGB values and wall shade steps without using the screen cache.
GPU per-batch request IDs still use their original view/generation lifetime.

Final 180-frame TEST2 comparisons (169 measured), 2560x1440/HQ4x, live simulation,
idle controls, GPU mode AUTO, unchanged lighting/presentation settings:

| View | Global screen geometry | Local screen geometry |
| --- | ---: | ---: |
| Standing: CPU render | 28.6549 ms | 26.7425 ms |
| Standing: full interval | 29.9761 ms | 27.7288 ms |
| Moving: CPU render | 29.5845 ms | 28.7846 ms |
| Moving: full interval | 30.4744 ms | 29.7575 ms |

The standing CPU saving is about 1.9 ms / 6.7%. Presentation varied (1.0448 vs
0.6978 ms), so the entire interval difference should not be attributed to this
CPU cache change. Moving-camera improvement was small and may include normal
run variation; camera changes still invalidate view-dependent screen samples.
This remains around 34�36 FPS in these scenes, far below the 144 FPS target.
Artifacts: `screen-final-{global,local}-{live,moving}`.

`tools/verify-screen-geometry.ps1` passed:
- 24-frame still/moving TEST2 global/local frame hashes and indexed/presented images.
- 4,170,346 live TEST2 screen-cache hit recalculations, including retained wall
  and plane samples while geometry changed every frame.
- Original sliding-door 96-frame CPU/GPU/global/regional sequences, all identical,
  with GPU radiance auditing and screen-sample recalculation enabled.
Both original saves and the user's INI hashes remained unchanged.

The next larger work is described in [GPU-WORLD-ROADMAP.md](GPU-WORLD-ROADMAP.md):
keep original Build visibility/gameplay, move opaque drawing and surface lighting
to the GPU, then remove remaining frame transfers. The opt-in implementation is now described in [GPU-WORLD-RENDERER.md](GPU-WORLD-RENDERER.md). It preserves the original image, but the full GPU path is currently slower in moving TEST2, so the existing CPU renderer remains the default. The 144 FPS target is not met.

## Wall batching

Eight-column staging/SSE2 transpose is implemented and pixel-verified. In clean
paired moving TEST2 runs at 2560x1440/HQ4x/full lighting, CPU render time averaged
28.8560 ms with the original per-column entry versus 27.5921 ms with staging;
complete frame intervals 29.7504 versus 28.5775 ms (~33.6 to 35.0 FPS). This is a small
4.4% CPU / 3.9% frame-time gain, not the 144 FPS target. Standing and GPU-lit save
comparisons changed very little. Call batching alone did not show a clear gain.
A 16-column variant showed no reliable improvement and was discarded. See
[WALL-BATCHING.md](WALL-BATCHING.md) and unaggregated wall-batch-timings.csv.
