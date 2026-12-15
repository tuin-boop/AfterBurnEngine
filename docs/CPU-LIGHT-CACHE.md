# Exact CPU lighting reuse

The December 14 follow-up profiles the default CPU world renderer in moving
TEST2, at 2560×1440 with HQ4x artwork and the existing lighting settings.
The sampled profile (`build/verification/test2-moving-sampled.txt`) attributes
14.04% of samples to light interpolation, 12.70% to wall-light lookup, 7.79%
to color lookup and 3.04% to wall-palette lookup. These percentages include
24.46% of samples in system/driver code and are sampling estimates.

Two changes address those costs without changing light resolution or radiance:

- A small wall-row cache reuses the exact receiver RGB and shade for the
  existing group of four adjacent columns. An additional palette fast path
  restores those outputs and validates ownership of the cached color row.
  View, wall, sector, sample column and generation changes invalidate reuse.
  GPU collection continues through its existing sampler.
- SSE2 handles the first two color channels together, retaining double
  precision, source order and the original multiply/add operations. Division
  by exactly one is omitted. Hue quantization skips a redundant division for
  the channel equal to the peak. The legacy scalar path remains available to
  verification children for comparison.

`tools/verify-wall-front.ps1` compares reference, optimized and audited builds
of each view. It checks every captured frame's hash plus the final indexed and
presented images. Audit mode recomputes cached wall RGB/shade/palette rows and
the original scalar lighting arithmetic. Cases include TEST, TEST2, source
artwork/HQ4x, Episode 2 Level 1, security cameras, karaoke and a moving door.

The initial 1440p moving TEST2 audit passed 1,941,865 interpolation comparisons
and 2,636,327 wall-cache comparisons; all 12 frame hashes matched the reference.
Artifacts: `build/light-math-audit.log`, `build/verification/light-math-audit-*`.
All nine scene cases subsequently passed reference/optimized/audit comparison
of indexed images, presented images and complete captured frame sequences;
see `build/cpu-light-quality.log` and `build/verification/cpu-quality-*`.
The GPU-lighting Quick regression also passed both saved moving cases with
raw image parity and RGB audits, plus capability and dispatch failure fallbacks
(`build/cpu-light-gpu-regression.log`).

The wall/palette cache alone improved a frozen-world moving-camera ABBA run
from an average 28.230 to 26.911 ms render time (4.7%), and from 29.176 to
27.886 ms frame interval (4.4%). Each run used 240 frames. This is a small
controlled gain, not evidence of 144 FPS in gameplay. Original measurements:
`build/verification/wall-front-frozen-timings.csv`.

## December 15 measurements

Fortnite was absent for the completed comparisons. Combined frozen-world
ABBA frame intervals averaged 32.112 ms reference and 30.995 ms optimized
(3.5% lower). Individual runs varied substantially (reference 29.764/34.459 ms,
optimized 32.642/29.348 ms); this supports only a modest gain.
Isolating the arithmetic change with the cache enabled produced 31.474 ms
scalar versus 31.546 ms optimized: effectively a tie, not another speed gain.

Live gameplay ABBA averaged 34.547 ms reference versus 35.965 ms optimized.
This does not establish a gameplay improvement. World-time workloads differ:
the two reference runs evaluated 23,227 versus 3,019 field misses even though
the final camera coordinates matched. A reproducible animation/tick replay is
needed before using live comparisons to accept further small optimizations.
Artifacts: `light-math-frozen-timings.csv`, `math-only-frozen-timings.csv`,
`light-math-live-timings.csv` under `build/verification/`.

The new moving TEST2 sampled profile (`test2-moving-dec15.txt`) attributes
14.78% to wall-light lookup, 10.19% to interpolation, 10.05% to color lookup,
and 25.16% to system/driver code. Percentages are sampling estimates, not
exclusive instrumented timings. The arithmetic work has not delivered a major
gain. The next GPU investigation should instrument submission, compute and
readback separately before another migration; batching must remove CPU work
and synchronization rather than reproducing it on both processors.

Performance
scripts refuse to start while FortniteClient is running. Correctness captures
can run with other applications open; their timings must not be used as speed
measurements.

Reproduce the combined timing comparison when the GPU is idle:

```powershell
tools/benchmark-wall-front.ps1 -Combined -Frozen -Frames 240
tools/benchmark-wall-front.ps1 -Combined -Frames 180
```

Reference runs disable both new paths. ABBA order limits simple warm-up/order
bias. Frozen runs hold world time fixed while moving the camera. Gameplay runs
advance world time and therefore cannot be assumed to have identical animation
workloads. The scripts preserve the user's INI and both saved games.
