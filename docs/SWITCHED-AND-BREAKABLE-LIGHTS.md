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
  37.4123 and off-source strength was zero; sampled spill changed from 6.9634 to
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
