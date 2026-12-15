# GPU lighting on the original renderer

F10 **Lighting Device** offers **CPU**, **GPU**, and **Auto** (default).
Auto measures world-rendering cost per view, probes GPU work in expensive moving
views, and keeps the quicker path. It leaves static views on the existing CPU
caches and retries occasionally as workload changes. Both paths use the same
lighting quality. A forced GPU choice can be slower in light scenes.

The original Build geometry traversal still runs once. Opaque pixel runs retain
their drawing order and copy their palette inputs while expensive exact fallback
lighting samples are collected. An OpenGL compute program calculates those
samples, including Build's integer shadow traversal, in parallel. The original
indexed palette shading then resolves the runs before masked sprites, weapons,
HUD and translucent compositing. No previous-frame lighting is substituted.

Source discovery, dominant animated texture color, field interpolation, game
simulation and ordinary rasterization remain on the CPU. This is additional GPU
lighting work, not a replacement engine or a full hardware geometry renderer.

Quality is retained: unchanged sample positions, source counts, radii, field
spacing, angular response and shadow rules. Compute uses FP64 radiance and
32/64-bit integer intersections. A quotient estimate is corrected with integer
arithmetic to obtain the exact Build quotient. Reused occlusion witnesses must
still intersect every portal of their path and block at the current ray height.
Geometry uploads invalidate on moving walls, doors and slopes; emission updates
every frame. Rare portal-queue overflow and dispatch failures recompute the full
point on the CPU. Unsupported compute hardware also keeps the CPU path.

Sloped surfaces flush pending opaque runs and use the original immediate CPU
path. Render-to-tile security cameras always use that path too. Their current
footage still contributes its measured color to first-person lighting.

The camera audit found a separate memory error: C wall/sprite samplers advanced
by the main screen stride inside a small camera tile. They now use `ylookup[1]`,
the actual render-target row stride. A 372,736-byte guard after a 9,216-byte camera
tile remains unchanged in the regression check. This fixes an actual out-of-tile
write; it has not been established as the cause of the earlier Episode 2 crash.

`tools/verify-gpu-lighting.ps1` compares raw indexed CPU/GPU captures and checks
GPU RGB against the original CPU calculation. Covered scenes include the TEST
save with original/HQ4x art, roofs, Episode 2, moving doors, security cameras and
karaoke. Separate failures exercise capability and mid-batch CPU fallback.
Initial large-sample audits matched within 9e-15 RGB units; indexed captures
matched exactly for supported views. The existing field cache now returns its
stored precision on both misses and hits, avoiding cache-order differences.

After the user closed Fortnite, matching 90-frame moving TEST runs (79 measured)
gave the following frame intervals with original art, GPU bloom100, Color
Bleed150, Light Bleed200 and Classic room ambient. Raw indexed and presented
images match byte for byte across CPU, GPU and Auto at each resolution.

| Render size | CPU | GPU | Auto |
| --- | ---: | ---: | ---: |
| 1280×720 | 15.04ms / 66.5FPS | 10.23ms / 97.8FPS | 10.21ms / 97.9FPS |
| 2560×1440 | 48.18ms / 20.8FPS | 30.75ms / 32.5FPS | 31.06ms / 32.2FPS |

Auto used GPU lighting in89 of90 frames after measuring the first CPU frame.
This is a substantial improvement, but this worst view still does not reach60
or144FPS at1440p. CPU geometry, sampling, palette resolution and rasterization
remain measurable costs. Earlier prototype runs taken while another game used
the GPU are not valid clean comparisons. Artifacts: `gpu-clean-{1280,2560}-{0,1,2}-*`.

## The saved sliding door

The actual TEST doorway is sector193, tag16393 (type9 sliding door). A bounded
child can operate it with the original `operatesectors`/`doanimations` routines,
including interpolation updates, without changing the saved file.

The user's DuctTapeDoom `DOOR-PERFORMANCE.txt` identified a matching pattern:
moving geometry previously invalidated map-wide lighting caches. Duke now keeps
a bounded history of changed old/new sector rectangles. Exact visibility and
per-light field entries are retained only when their original query bounds miss
every relevant change. Irradiance/quad caches use conservative receiver-sector
and candidate-source bounds. Expired history, topology changes and intersecting
queries recompute. Door geometry and its affected shadows are never skipped.

An additional correctness issue surfaced during the real sliding-door test:
geometry snapshots were taken before `dointerpolations`. When a door finished,
GPU geometry could retain an earlier rendered position. Lighting/source/cache
updates now run after interpolation, matching the geometry actually drawn.

All96 frames of a controlled open/close/reopen sequence match across CPU/GPU
and map-wide/regional invalidation. GPU RGB checks on moving geometry differ by
at most1.1e-14. The regional run retained over51,000 cache entries in this check.
That work reduction is not a claim of the same speedup as the separate Doom
engine. `tools/verify-saved-door.ps1 -Audit` repeats the exact sequence comparison.

A separate three-cycle1440p run (270frames,259measured) found CPU moving-door
mean44.71ms with map-wide invalidation and43.67ms with regional invalidation;
p99 was53.99/54.61ms, so no p99 improvement is established from that pair.
Forced GPU moving-door means were34.50/34.24ms, p99 39.64/39.54ms. The direct
regional benefit in this close view is modest; GPU offload produces the larger
gain. Artifacts: `saved-door-performance-*`, `saved-door-verified-*`.
The final Auto run measured36.03ms while geometry moved (p99 41.45ms) and30.70ms
overall, with51moving and208settled measured intervals. Auto's cost comparison
uses dynamic-view samples, so cheap stationary cache hits do not obscure the
cost of moving a door. These are bounded controlled-animation measurements,
not guarantees about minimum gameplay frame rate.

Resolution selection previously displayed the proposed size before application.
The options footer now shows **Active** dimensions and prompts **Apply Display
to Change** while the selection is pending. Apply the change, then confirm it
before comparing FPS. Fullscreen can still use the desktop output size while
the internal render size changes.

Compute requirements and integer types follow the Khronos
[compute shader](https://registry.khronos.org/OpenGL/extensions/ARB/ARB_compute_shader.txt)
and [64-bit shader integer](https://registry.khronos.org/OpenGL/extensions/ARB/ARB_gpu_shader_int64.txt)
specifications. The shader is embedded in the EXE; it adds no external shader
file requirement. Keep the existing lighting DLL and private artwork files
beside the executable.
