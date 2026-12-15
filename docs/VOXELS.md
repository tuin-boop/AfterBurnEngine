# Optional original-engine voxels

F10 → Video and HUD → Voxels switches supported world sprites between original
art and the user's KVX models. The choice is saved as Display/Voxels in the INI;
the initial default is Off. This uses Build's original voxel rasterizer, with
model indices extended beyond 255 and XY bounds extended to 256 for this pack.
It does not replace the game engine with another source port.

Imported local pack: **Voxel Duke Nukem 3D 1.0**, Daniel Peterson (Cheello),
November 21, 2025. Its readme describes EDuke32 installation; our native importer
reads the actual asset definitions instead. Pack assets and the author's readme
remain under ignored `build/playable/voxels/`. They are not added to source.

Players can now put the original ZIP in **autoload/** beside the executable,
or put an extracted folder containing duke3d.def there. Startup automatically
imports supported definitions and matching maphacks into autoload/.cache and
reuses that cache. No Python or manual import step is needed for players.
Keep AfterburnVoxelAutoload.exe beside the game. A one-time Yes/No prompt offers
to enable voxels; either answer is saved, and F10 remains available afterward.
See [autoload instructions](AUTOLOAD.txt). The commands below remain developer
tools for manual import and verification.

```powershell
python tools/import-voxels.py --archive C:/Downloads/voxel_duke3d.zip
tools/build-playable.ps1 -Link
tools/verify-voxels.ps1
```

The importer follows active `.def` includes, handles `tile`, `tile0`/`tile1`,
`scale` and `rotate`, and rejects unknown declarations. Commented-out
`voxels/atomic.def` is not activated. There are 884 unique models and 1,032
mapped tiles in this archive. Every model's five mip levels, dimensions, offset
tables and slab runs are validated. Runtime CRC checks catch changed/truncated
model files; failed models use the original sprite. Models load once on demand.
CON animation frames remain active; a model supplies its own viewing angle
instead of selecting a 2D directional frame. HUD and first-person weapons keep
their original artwork. Translucent sprites and synthetic floor shadows retain
the original compatible sprite drawing.

Floor-aligned magazines (FEMMAG1 / tile 568 and FEMMAG2 / tile 577) use their original pack KVX with a
90-degree render-time rotation. The column reader interprets its Y/Z axes and
surface normals in the floor orientation; original colors, five mip levels and
model bytes are retained. The renderer adjusts the pivot to rest on the authored
floor plane. Upright copies keep the original orientation. No generated model,
pack edit or sprite substitution is involved. `magazine-final-check.txt` audits
the original model identity, all five mip levels' voxel positions/colors and
unchanged model CRC; first-person captures of two floor placements verify drawing.

Map-authored wall/floor X/Y mirror flags now survive voxel conversion. Render-time
column transforms mirror voxel positions, slab order, colors, pivots and face masks
using the same immutable KVX data. Camera-generated actor flips remain separate.
Wall/floor replacements also use world XY scale, avoiding the old face-sprite
pixel-aspect correction that made wall models about 20% too narrow here. This
fixes the reversed E1L2 neon arrow and the vent frame width generally, rather
than modifying individual assets. The smaller square visible through a broken
vent is the map's farther shaft wall, present with both sprites and voxels.
Native mirror audits cover three models, five mips and seven axis combinations;
all 884 original models still pass validation. Broken-vent CPU/GPU captures match.

The pack's `mapinfo` MD4 entries select the appropriate original/World Tour
maphack file against the user's read-only GRP. Thirty maps match this GRP.
Runtime also checks the map filename, byte length and CRC before using a hack,
and checks its original sprite tile to avoid applying fixes to reused save slots.
Recognized pressed/unpressed switch and intact/broken prop states retain the
same authored maphack, including `notmd` exclusions, when loading a saved game.
`angoff`, `mdposxoff`, `mdposyoff`, `mdposzoff` and `notmd` act on temporary
render sprites only. Repeated declarations use the final value. Actor positions,
collision, saved sprites and texture-light source positions stay unchanged.
Two malformed authored text details (a stray slash after E2L9's numeric value
and a bare KEYS header) are normalized explicitly by the importer.

Existing palette-based colored lighting shades the voxel geometry. Atomic
health and keycard emission remains tied to the original live game sprites, so
the replacement option does not change pickup light behavior. Missing pack,
missing mappings and exclusions retain original sprites.

`TUINDUKE_VOXEL_AUDIT=1` in bounded verification loads all 884 models, checks
indices above 255, tile-range mappings, visual-only map offsets/exclusions,
translucent fallback, directional animation selection and toggle behavior.
Artifacts: `build/verification/voxel-final-check.txt`,
`voxel-final-audit-video-options-check.txt` and `build/voxel-quality.log`.
The verification helper also compares sprite mode with pre-change captures,
compares CPU/GPU voxel captures, and exercises missing-pack and map-checksum
fallbacks while protecting the INI and saves.

One-sided wall/floor visibility survives conversion to voxels. Small wall-mounted
controls also check actual sector visibility so a control beneath a raised
counter stays hidden through that counter, including its original-sprite fallback.
Wall-mounted KVX pivots supply their own vertical registration; redundant ART
offsets are omitted. The broken urinal retains the pack's original model and its
four animated spray models, with floor fragments aligned to the actual floor.

Live monsters now interpolate their turning between simulation ticks along the
shortest arc, alongside the original XYZ interpolation. This affects both sprite
and voxel rendering. Gameplay angles, movement, AI, animation timing and random
state remain unchanged; teleporting/spawned actors do not interpolate from stale
saved positions. Native wrap/subtick checks and live moving-monster captures
cover the turning path.

Voxel columns now also clip against the solid sector volume at their transformed
world position. This hides parts of a corpse that intersect a raised counter,
floor or ceiling, alongside the existing foreground-wall clipping. Flat and
sloped planes use the original Build height calculations; parallax planes stay
open. Whole-model air bounds avoid unnecessary clipping work. XY sector queries
are cached and invalidated locally when walls move, while floor/ceiling heights
remain live. Model assets, source sprite positions and gameplay collision are
preserved. TEST10 is the counter-intersection regression, stored in game0.sav.

F10 → Video and HUD → **Fluid Monster Walk** now enables continuous ground
walking (default On), for both sprites and voxels. Duke originally pauses
movement for one or three simulation ticks and then makes a doubled/quadrupled
stride. The new path distributes that distance across every tick, retaining
fractional movement and using the original collision routine. This follows the
continuous-stepping approach in the user's Doom Enhanced FluidMonsters code.
AI execution and attack/animation clocks keep their original cadence. Existing
overlaps use the original full collision-checked step to avoid trapping actors;
airborne/dead actors, demos and multiplayer retain their existing movement.
The setting is stored as Game/FluidMonsters; save formats and assets are unchanged.

The native walking audit calls the actual CON move() path: classic and fluid
movement at both cadence rates and two speeds cover the same distance, while
fluid movement advances on every update. It also checks collision, spawn overlap,
compatibility gates and AI counters. See monster-walk-check.csv/.txt under
build/verification. This smooths walking motion, with the original pose artwork.
