# TEST4 ledge corruption and crash

The user's TEST4 save (`game3.sav`) precedes a ledge in E1L1. At 2560×1440,
textures stretched and floors lost detail, followed by a native access violation
in the GPU world's CPU replay (`lighting-modern.dll` offset 0x13e27).

The replay exception was a consequence of earlier memory damage. A hardware
write watchpoint on `picsiz[815]` caught the original Build `grouscan` slope
renderer overwriting it at EXE address 0x4695a1 in the diagnostic build. Its value
changed from the correct 0x66 (64×64 texture) to a palette-pointer byte. Dimensions
remained 64×64, but texture-coordinate shift counts were now corrupt. Both the
original assembly wall renderer and modern CPU replay could subsequently read
outside texture/palette storage. This was not a malformed voxel model.

`slopalookup[2048]` was sized for the old renderer's resolutions. The reproduced
ledge path used indices up to 3,788. The fixed storage covers the complete signed
32-bit `shoffs >> 15` range (−65,536…65,535), plus MAXYDIM screen rows and guard
space. Its origin is biased by 65,540 entries. Original fixed-point arithmetic,
visibility shading, iteration order and row contents are unchanged. Only the
storage range and address origin change. Cost: approximately half a MiB of
static storage; no per-frame table clear or lighting quality reduction.

The generator changes only generated ENGINE.C. `engine/` and
`upstream-original/` remain unchanged. `TUINDUKE_TEST_LEDGE_SWEEP=1` is a bounded
test path from TEST4 toward the recorded crash position, then a full turn. It
updates camera sector/floor/ceiling state. `TUINDUKE_TEST_CAMERA=x,y,z,angle,horiz`
also supports a fixed saved-game camera override.

First repaired 288-frame run: no texture-size mutation or crash; native audit
recorded 12,993 slope ranges that formerly exceeded the 2,048-entry table.
Exact CPU replay still runs when the full-quality GPU visibility path requests
it. No fallback is disabled to hide the failure.

Original save, crash log, binaries and linker maps are preserved under ignored
`build/test4-crash-baseline/`. TEST4 SHA256:
`E0443229CC2A5094F57C364239536C2C07EEAAD328B38B3B870785FD77AF53F6`.
The final 1440p CPU/GPU and voxel/sprite runs are recorded as
`build/verification/test4-final-VOXELS-WORLD-*` (288-frame sequences plus indexed
and presented frames), with per-run logs under build/.

Both final sprite-mode CPU/GPU sweeps complete without corruption/crash, and
their final indexed/presented frames match. Fifty-five intermediate hashes on
this broad camera path differ; this is not a claim of full-sequence GPU parity.
The primary GPU+voxel release sweep is `build/test4-release-voxels.log`.

The user's AE flame logo is embedded as icon resource 1, with transparent
16/24/32/48/64-pixel variants. `tools/build-icon.ps1` encodes the supplied PNG
without changing its proportions. The window uses the same embedded icon.
