# GPU world rendering in the original Build engine

The goal is 144 FPS at 2560x1440 with the current lighting and source-art quality.
That is a 6.94 ms total frame budget. The existing GPU backend handles bloom,
presentation and exact fallback shadow/radiance requests. CPU wall/floor drawing,
lighting interpolation and palette conversion remain substantial costs.

## First playable milestone: opaque walls and flat surfaces

Keep original Build sector traversal, portal visibility, clipping, view controls
and Duke gameplay. Record its visible flat spans and wall columns as commands
instead of painting every pixel on the CPU. Upload original/HQ4x indexed ART to
a resident GPU cache. Preserve the existing unsigned fixed-point texture steps,
wrapping, clip intervals, palettes and draw ordering.

Resolve opaque coverage by original command order, then shade only the final
visible surface. A tiled command list avoids a full-screen scan of every span.
Start with indexed output and one readback before the existing masked sprites,
weapons and HUD. Keep the CPU renderer as an exact reference and fallback.
CPU slopes can initially submit completed indexed runs in the same command
sequence; do not silently disable lighting or revert the entire normal view.

This first milestone removes CPU pixel painting and establishes the GPU surface
information needed for the lighting milestone. It does not by itself promise 144.

## Move surface lighting onto the GPU

Port the existing interpolation positions and 128-world-unit/2048-Z grids,
normal/facing tests, palette quantization and color-wash formulas. Reuse the
already implemented exact Build shadow traversal. Retain geometric attenuation
factors for unchanged lights/geometry, while applying current animated emission
colors and explosion intensity every frame. Preserve the current sampling rate;
no reduced lighting resolution, light cap or shadow quality.

Keep source/geometry/node buffers resident and update changed regions. CPU
visibility and gameplay remain original. Preserve conservative invalidation and
exact CPU fallback for unsupported GPU traversal cases.

## Remove remaining frame transfers

Move masked sprites, original indexed translucency tables, slope sampling and
HUD/weapon compositing to the same GPU indexed target in separate verified steps.
Normal presentation can then use that target directly. Preserve camera tiles,
mirrors and screenshots with explicit fallback/readback where required.

## Acceptance checks

Use TEST and TEST2, live flames, the original animated sliding door, E2L1 entry,
roof slopes, monitors/camera tiles, explosions, mirrors and widescreen weapons.
Compare indexed/presented images and light samples with the original paths;
measure CPU preparation, GPU work, transfers and p99 separately. Test both
stationary and moving views. Keep the user's saves and display settings intact.

Do not treat CPU cache improvements as a substitute for this GPU pipeline work,
or claim 144 FPS before the worst scenes meet the 6.94 ms frame budget.
