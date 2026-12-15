# Wall column batching

The original Build wall clipping and Duke gameplay are unchanged. The Windows
wrapper groups up to eight opaque wall columns before crossing into the modern
module. Lighting/texture sampling executes in the original column order, with
the original coordinates, palette conversions and lighting-cache state.

For tall adjacent CPU columns with a common clipped height of at least 128 pixels,
the module paints the resolved indexed pixels into small column buffers. It then
transposes 8x8 blocks with SSE2 and writes eight adjacent pixels together, rather
than repeatedly writing down a large framebuffer stride. Partial top/bottom
edges retain their exact individual clip intervals. Short/disjoint groups and
masked/translucent columns retain direct drawing. GPU collection retains its
original frame destination and deferred-run lifetime, avoiding scratch pointers
that would expire before deferred work is replayed.

`TUINDUKE_TEST_WALL_BATCH` is a verification-only control:
- 0: original per-column module entry and drawing.
- 1: eight-column module entries with direct drawing.
- 2: staged drawing with scalar row packing.
- 3: staged drawing with 8x8 SSE2 transpose (default).

The original single-column entry remains for masked/sprite paths. The original
assembly fallback is preserved for configurations without the modern module.
The checked EXE/DLL ABI fingerprint covers the new batch entries.

`tools/verify-wall-batching.ps1` compares all indexed/presented images and frame
sequences between 0 and 3 for both saves with original/HQ4x art, roofs, E2L1 entry,
security cameras and the original 96-frame sliding-door cycle. The broader GPU
suite verifies lighting-device equivalence and exact device-failure fallback.

`tools/benchmark-wall-batching.ps1` compares 0, 1 and 3 at 2560x1440/full lighting/HQ4x,
including paired reversed-order moving TEST2 runs, standing TEST2 and moving TEST
with GPU lighting. It refuses to benchmark while Fortnite's game process remains
active. Raw timings and summaries are kept under build/verification.

## Measured result

Fortnite was closed for the performance runs. At full 2560x1440/HQ4x and unchanged
lighting, two reversed-order 180-frame runs per mode (169 measured frames each)
gave these moving TEST2 averages:

| Path | CPU render | Complete frame interval |
| --- | ---: | ---: |
| Original per-column entry | 28.8560 ms | 29.7504 ms |
| Batching only | 29.3344 ms | 30.2760 ms |
| Eight-column SSE2 staging | 27.5921 ms | 28.5775 ms |

The selected path saved about 1.26 ms / 4.4% CPU time and 3.9% full frame time in this
moving scene (roughly 33.6 to 35.0 FPS). Batching calls alone showed no clear benefit.
Standing TEST2 changed 27.2837 to 27.0620 ms CPU; moving TEST with GPU lighting
changed 22.9665 to 22.9074 ms. Those small changes should not be sold as a useful
speedup. This does not achieve 144 FPS.

A 16-column experiment was also tried in paired runs. It showed no reliable gain
over eight columns and was removed. The final build retains the fully verified
eight-column path. Its final rebuilt roof frame sequence matches the earlier
verified eight-column sequence byte for byte.

`wall-batch-timings.csv` contains the unaggregated measurements. All seven
scalar/batched indexed/presented scene comparisons, the 96-frame original door,
nine CPU/GPU lighting comparisons, camera allocation guards and both GPU-failure
fallbacks passed. Both saves and the user's INI remained unchanged.
