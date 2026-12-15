# TEST3 street lighting investigation

## Latest release result — December 15

The bake, packed readback, mapped output and resident bake lifetime fix supersede
the older GPU timings below. Final normal-clock CPU/GPU/GPU/CPU runs at 1440p
measured about **54 → 116 FPS**; an earlier repeat reached about 125 FPS GPU.
All ten scene sequences and indexed/presented images pass full-quality parity.
See [GPU transfers](GPU-TRANSFERS.md) for phase timings, verification and the
Doom Enhanced source comparison. The user's World Renderer is already GPU,
but Lighting Device remains CPU: switch it to Auto to enable this full path.

## CPU span preparation follow-up

The final CPU change prepares view generation and sector-light state once per
modern opaque flat span, rather than twice per eight-pixel block. Both original
node lookups, interpolation, shade/color conversion and texture samples remain.
GPU collection and exported scalar lighting calls retain their original setup.
No additional persistent lighting cache or approximation is used on CPU.

A same-binary disabled/enabled/enabled/disabled comparison at 1440p HQ4x,
180 frames per run, produced CPU render times 12.7622 / 12.3352 / 11.9886 /
12.6924 ms. Means are 12.7273 ms original versus 12.1619 ms prepared, a 4.4%
reduction. Every 180-frame hash sequence matches the pre-change binary.
Presentation timing varied, so do not equate this render gain to campaign FPS.
CSV: `build/verification/flat-prepared-timings.csv`.

All ten scene comparisons pass complete frame sequences and indexed/presented
images against existing original CPU captures (`build/flat-prepared-quality.log`).
TEST3 additionally passed 1,373,730 screen-space sample audits against original
recomputed RGB. The verification helper is `tools/verify-flat-prepared.ps1`.
GPU-lighting Quick regression also passed both saved moving cases, RGB audits
and capability/dispatch CPU fallback image parity
(`build/flat-prepared-gpu-regression.log`). Updated sampled CPU profile is
`build/verification/test3-prepared-profile.txt`: sector setup drops to 0.31%
of samples; flat cache/interpolation and texture rasterization remain targets.
Diagnostic `TUINDUKE_TEST_NO_FLAT_PREPARED=1` disables setup hoisting in hidden
verification children. The source/binary baseline is `build/flat-palette-baseline/`.

A larger final-palette cache was tried first. It matched images but ran slower
(18.93 ms versus 13.46 ms before); it was discarded completely before the span
preparation change. Do not revive it without addressing its low hit rate and
the cost of validating large cache entries. CPU remains far from 144 FPS here.

TEST3 is slot 2 (`game2.sav`), E1L1, position 6885,41617,-1673, angle 270.
Its SHA-256 is FA80FB2DDF39B6162F347AB78A6D48768755ED47E628429D531E361251E27B0E.

The December 15 controlled captures hold world time and camera fixed, at
2560×1440, HQ4x source art, compact HUD and Bloom 100. Each renders 120 frames;
109 are measured. They are verification timings, not guaranteed gameplay FPS.

| Path | Render time | Frame interval |
| --- | ---: | ---: |
| CPU, full existing lighting | 11.7072 ms | 15.4636 ms |
| CPU, lighting off for diagnosis only | 6.3871 ms | 7.1115 ms |
| GPU before evaluated-node cache | 90.6752 ms | 95.3039 ms |
| GPU with evaluated-node cache | 19.9151 ms | 23.4688 ms |

The diagnostic lighting-off run does not change saved settings or the shipped
quality. It establishes about 5.3 ms of additional CPU render work from the
lit path in this view. The CPU profile attributes 10.08% of all samples to
flat-node cache lookups, 8.61% to flat-light interpolation/setup, 9.79% to flat
rasterization, 9.57% to wall rasterization and 5.96% to color lookup. Only 1.75%
is in lighting-node interpolation itself: CPU already reuses precomputed
irradiance, and applying it to visible surfaces still costs time. Samples
include 26.78% system/driver code; they are estimates, not exclusive timings.

The GPU was evaluating about 20,183 irradiance nodes every frame, despite a
stationary view. Its older cache stored per-source geometric factors, not the
evaluated RGB at each node. A new ping-pong cache stores that exact float result
and validity. Keys include the original request's position/sector/normal bits,
global geometry generation, sector radiance revision, intensity and old-bleed
mode. Global geometry invalidation is deliberately conservative. Dynamic source
changes update radiance revisions; geometry and doors invalidate results.
Collisions are misses, and writes to the next side cannot race reads from the
previous side. Both cache sides initialize with the existing scene cache.
Evaluation errors are never cached. The existing cache-disable diagnostic also
disables this cache.

No nodes, lights, shadow checks or pixels are removed or downsized. The initial
120-frame GPU sequence matches CPU exactly. Reference and cached captures are
under `build/verification/test3-*`; profile is `test3-cpu-profile.txt` there.
Source and paired binaries before the node cache are in
`build/test3-node-baseline/`. The general GPU scene suite now includes TEST3
when its private save is available and protects its hash.

All ten scene comparisons passed indexed/presented images, complete frame
sequences and GPU-node RGB audits. Capability and dispatch failure fallbacks
also passed (`build/test3-node-quality.log`). The forced32-command stress run
exceeded its 45-second bound while repeating CPU node audits per chunk. A
separate four-frame run with node audits disabled passed every reference frame
hash (`build/verification/test3-cache-flush-*`). The test helper now disables
node audits for failure/flush tests, after auditing all normal scene runs;
this removes artificial synchronization from the stress test, not rendering
work or image comparison.

CPU remains the appropriate setting for this scene: the GPU cache cuts GPU
render work by about 78%, but the result is still slower than CPU. Do not present
that 78% as a gain over the playable default. Further work must address visible
surface shading/rasterization and GPU palette generation, not merely recompute
static lighting faster. The original lighting quality requirement remains.
