# Switched and breakable lamps

Physical lamp emission now follows the original game's lighting controllers.
Switching a room off removes its lamp spill; switching it on restores it and
follows the native fade. Lamps no longer force their texture to full brightness
while their circuit is off. Original switch tags, game scripts, breakage,
glass fragments and sounds remain responsible for gameplay.

The renderer follows native SE12 switched circuits, SE3/4 flashing circuits and
SE8/9 shade fades. Native wall hitag 1 exemptions remain independently lit.
Fire, monitors, pickup glows and signs keep their own existing emission rules;
turning off a room does not indiscriminately extinguish everything glowing in it.

Broken TECHLIGHT2/4 and WALLLIGHT1/2/3/4 variants emit no light. Destroying a
hanging or dome lamp removes its source. Switching the circuit afterward cannot
repair the broken fixture. Original map circuit metadata is read once per level
without replacing the live board, so controller deletion and loaded saves can
still be interpreted correctly. Custom maps use the same tagged-controller path
when their original map can be read; this is not a guarantee of correct semantics
for every third-party script or arbitrary bright texture.

Emitter changes invalidate the existing affected radiance caches. Switching does
not rebake the entire level or change lighting resolution, samples, shadows,
bleed settings, texture detail or voxel detail. Existing lighting options apply.

## Inventory of the local game data

`python tools/audit-map-lights.py` reads the GRP configured in
`local.settings.json` and writes CSV/JSON under `build/verification`.
It does not modify or export game artwork or map geometry.

The local Atomic game data contained 41 episode maps and 687 placements of
recognized intact/broken lamp families. Of those placements, 177 were in sectors
with native light controllers. Six previously missing lamp families now have
rules: DOMELITE, CAMERALIGHT, SPOTLITE, DESKLAMP, POLICELIGHTPOLE and HEADLAMP.
The resulting inventory has no missing definitions among its 13 placed intact
physical lamp families. This is a map/rule inventory, not manual playtesting of
every individual light in every map.

| Family | Placements |
| --- | ---: |
| TECHLIGHT2 / TECHLIGHT4 | 273 / 104 |
| WALLLIGHT1 / WALLLIGHT2 / WALLLIGHT3 / WALLLIGHT4 | 16 / 51 / 25 / 4 |
| HANGLIGHT / DOMELITE | 21 / 65 |
| CAMERALIGHT / SPOTLITE | 12 / 2 |
| DESKLAMP / POLICELIGHTPOLE / HEADLAMP | 10 / 2 / 3 |

Broken variants account for the remainder of the 687 placements. HUD-only light
tiles and scripted natural-lightning effects are outside this physical-lamp
inventory. Non-lamp emissive rules remain in `config/texture-lights.csv`.

## Native checks

Build an isolated runtime, copy the updated `config/texture-lights.csv` to its
`texture-lights.csv`, then run `tools/verify-lamp-circuits.ps1`.

The test calls original switch, effector and damage routines. Both CPU and GPU
paths passed identical source/spill audits with bloom disabled:

- A real E1L1 switch cycles its linked lamp on/off/on. On-source strength was
  37.4123 and off-source strength was zero; sampled spill changed from 20.8605 to
  zero, exercising the lighting cache rather than just changing a texture.
- Native flicker changed fixture strength from 24.3 to zero.
- All six ceiling and six wall break families become their original broken
  tiles and emit zero. Hanging/dome sprite lamps are removed by original damage.
- A destroyed switched lamp stays dark after controller removal, metadata reload
  and a subsequent switch press.
- All 13 intact lamp families have qualifying bright pixels in the local ART.

Episode 2 loading and a normal 2560×1440 street rendering check also passed.
Tests are bounded, use the isolated runtime, and do not write player saves or
settings. They do not establish a campaign-wide frame-rate guarantee.

## Lamp appearance

Switched fluorescent panels briefly pulse during their first 0.3 seconds, then
settle. Other switched bulbs rise smoothly. Switching off has a short fade;
destruction cuts emission immediately. Lamps already on when loading a level or
save start settled. These changes affect rendered emission, not gameplay timing.

Physical lamps concentrate up to 40% more light near their source while retaining
the existing radius and outer bleed. Eligible single-source ceiling panels use
two nearby, half-weight emitters to soften geometry shadow edges. This does not
add actor shadow maps or change occlusion resolution. Existing bloom passes give
bright neutral highlights a tighter core and soft halo; source textures remain
unchanged. Bloom strength remains controlled by the existing option.

`tools/verify-lamp-visuals.ps1` captures off/ignition/rise/on states, checks GPU
lighting against CPU node evaluation, checks source capacity, and profiles a
fixed 1440p street view against a verification-only legacy visual mode. Local
80-frame medians after 20 warm-up frames were 9.214 ms per frame with the new
visuals versus 9.233 ms before (render: 8.371 versus 8.400 ms). This is effectively
unchanged performance in that scene, not a general speed-up claim. The local
E1L1 capture had six paired panels and no source overflow. Native CPU/GPU switch
and destruction tests, Episode 2 loading, CPU bloom fallback and a 180-frame
combat/audio check passed; the audio check reported zero invalid audio,
underruns or write errors.

## Spill across open sectors

The E1L2 bookstore could show a sharp brightness boundary after shooting out one
ceiling panel. Direct light already considered neighbouring sectors, but native
SE3/4/12 controllers also changed the entire receiving sector's ambient shade.
Ceiling emitters additionally excluded nearby ceiling receivers.

The first attempt boosted incoming spill but still left a visible line. The
renderer now feathers the controller-induced shade difference over 512 map units
on either side of an open portal. Both sides approach the same midpoint at the
edge. A visibility test to the neighbouring side prevents feathering across
solid geometry or a closed portal. Authored brightness differences are retained;
the native gameplay shade arrays and maps are not rewritten.

A separate grid-boundary bug was also involved: native ray traversal excludes
an intersection exactly at the ray endpoint. A node on a shared edge could
therefore be inside the receiving sector but incorrectly get zero light from
the other side. Lighting now accepts the endpoint through either sector only
when it lies exactly on their shared open edge, with both sloped height ranges
open at that point. Solid walls and closed doors do not qualify. CPU and GPU
implement the same integer edge tests.

Ceiling panels also provide a weaker, visibility-tested ceiling fill. This is a
local fill approximation, not a multi-bounce lighting simulation. Circuit state
and broken tiles are unchanged. The broken lamp still emits zero; surviving
lamps supply the spill. Shade rounding and colour quantization handle the signed
ambient correction consistently on the CPU and GPU.

Both CPU and GPU paths use the same calculation and native visibility rules.
Changes in controlled shade, including neighbouring controllers, invalidate
cached receiver radiance. Only differing open portals need feathering. Light radii,
field spacing, texture resolution and shadow intersection precision are retained.
The implementation applies to all maps through fixture/controller metadata;
there are no bookstore sector IDs or map-specific overrides in the fix.

`tools/verify-sector-spill.ps1 -SaveSlot 9` uses the local TEST12 save in the
isolated runtime. Native probes found the surviving lamp in sector 7 reaching
the broken panel's sector 8: factor 0.652600428886 with the portal open, zero
after temporarily blocking it, and the same original value after restoring it.
CPU/GPU reports matched, broken-source emission stayed zero, and 83,380 GPU
receiver-node comparisons passed against CPU evaluation. An additional regression
checks a node exactly on the bookstore room boundary, blocks/restores that portal,
and checks the actual floor/ceiling shade rows immediately to each side. The
maximum difference is one original palette shade row. The earlier source-only
test did not catch the visible boundary. Existing native switch,
destruction, Episode 2 loading and 1440p street checks also passed.

For the first spill-only attempt in this fixed 2560x1440 TEST12 view, 80-frame
medians after 20 warm-up frames
were 8.315 ms/frame with the fix versus 8.058 ms with the previous sector-spill
behaviour (render: 7.426 versus 7.215 ms). This single comparison indicates a small
cost, not a speed improvement or a guarantee of 144 FPS throughout the campaign.

After the edge-visibility and portal-shade corrections, the same fixed-view
check measured 7.517 ms/frame and 6.587 ms/render. These runs happened separately;
the result is a smoke measurement, not evidence of a controlled speed gain.
