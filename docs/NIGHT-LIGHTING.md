# Night outdoor lighting

F10 → Video/HUD → **Night outdoors** enables darker outdoor and window-lit ambient lighting in
Episodes 1 and 3. **Night darkness** adjusts it from 0 to 100% in steps of 5.
The default is ON at 75%. Both controls are saved in the INI's Lighting section
as `NightOutdoors` and `NightDarkness`.

OFF or 0% preserves the previous outdoor brightness. Episodes 2 and 4 retain
their existing lighting. The option operates with enhanced texture lighting;
the classic lighting-disabled comparison keeps native shading.

The adjustment blends unlit outdoor surface shades toward palette shade 24.
Areas already darker than that retain their authored shade. Lamp, sign, fire
and other emitter strengths remain unchanged, so their light can still brighten
the darker surroundings. Native sky panels, including their panorama offsets,
retain their original artwork brightness. It is not a dark screen overlay.

Negative authored surface shades also follow the slider. These values normally
clamp to the brightest palette row; they do not make an ordinary building an
emitter. With night darkness above zero, they blend from visible shade zero
toward shade 24. OFF and 0% retain the original signed shade. Physical fixture
textures and the game's negative-shade sprite flashes keep their existing
brightness. TEST19 in E1L2 exposed this on the white office facade.

Sky illumination entering outdoor/indoor apertures also becomes dimmer. Its
colour and existing wall/portal occlusion remain in use. Authored ambient spill
uses the adjusted outdoor brightness, preventing a darkened street from still
acting as an artificially bright source for a neighbouring room. Roofed rooms
with their own physical lamps or lighting controls retain their base lighting.

Window spill additionally attenuates the exterior's diffuse authored contribution
when the receiver is indoors, including candidates reached through an intervening
open sector. At the default 75%, this contribution is about 27% of its otherwise
computed value. Outdoor-to-outdoor transitions and indoor ambient spreading out
remain unchanged. The sky-source multiplier falls quadratically with darkness;
its default is about 11%, before the existing outdoor surface-brightness factor.
Physical outdoor lamps, neon and fires keep their original source strength.
OFF and 0% bypass both extra attenuations.

Outdoor areas include native parallax-sky sectors and connected, very high
ceiling continuations. The latter require at least 65,536 units of vertical
clearance and a ceiling no more than 32,768 units below the adjoining exterior.
This covers map tricks such as E1L1's rear cinema area without flooding normal
roofed rooms. Classification is cached per level; no map or save geometry is
rewritten. Unusual custom-map constructions may need separate classification.

Window-lit rooms without their own lamps now also follow the darkness slider.
A raised opening to an exterior, optionally through one sill sector, identifies
a window. Connected room sectors must share their ceiling/floor geometry and
have no physical lamp fixtures or lighting controllers anywhere in that group.
Specially tagged sectors and solid boundaries stop grouping. This avoids treating an
ordinary ground-level doorway as a daylight source for an entire building.
The classification uses physical lamp families even when broken, so destroying
a lamp does not turn its room into a daylight-only room on the next load.

Sloped surfaces now use the same ambient-shade entry point as flat surfaces.
Their native slope geometry, texture coordinates and light sampling are retained.
Previously their separate native draw path bypassed the night adjustment.

Lighting sample spacing, shadow precision, source limits and texture/voxel
detail are unchanged. No fullscreen pass, audio or extra particles are added.

## Verification tools

`tools/verify-night-lighting.ps1` checks native shade monotonicity and OFF rules,
compares CPU/GPU captures and frame hashes, compares 0% with OFF, and compares
Episode 2 ON/OFF. It renders local TEST3 in slot 2 and the Episode 3/2 starts.
Native Video/HUD verification additionally exercises the new toggle, all slider
steps, endpoint clamping and menu navigation.
The native shade audit covers the complete signed surface range, -128 to 31.
TEST19's corrected facade matches exactly between CPU and audited GPU rendering
at 1280×720, including indexed/presented images and all four frame hashes.

`tools/audit-night-areas.py` inventories local Episode 1/3 maps without modifying
the archive. The bundled-map inventory covers 19 maps, with 638 sky sectors and
21 high-ceiling exterior candidates. This inventory is not a manual visual
inspection of every outdoor view.

The native audits and renderer comparisons passed. E1L1 classified 38 sky and
four high-ceiling exterior sectors, with 40 floor shades adjusted at 75%.
E3L1 classified 38 sky and four high-ceiling exterior sectors, adjusting 30
floor shades. OFF/0% and Episode 2 ON/OFF captures and frame hashes matched
exactly, as did Episode 1 CPU/GPU output. OFF also matched the pre-change
Episode 1 indexed and presented images. Final menu and TEST16 checks passed;
the stairwell lamp's measured contribution to the rear exterior stayed exactly
5.72095477 while the outdoor base became darker.

The window-spill follow-up passed native open/closed aperture checks and CPU/GPU
images and frame hashes in TEST16. E3L1 additionally exercises three ambient
window cases; an interior camera at sector 295 checks CPU/GPU rendering where
that attenuation is used. At 75%, aggregate sky-aperture strength measured
1.536 versus 30.526 with the night option off in E1L1, and 4.628 versus 55.755
in E3L1. Physical-source totals remained exactly unchanged in both maps.
`TUINDUKE_NIGHT_WINDOW_AUDIT=1` enables these native diagnostics and records an
interior probe camera in `night-window-check.txt`; it is verification-only.
That interior view matched CPU images and frame hashes using direct GPU lighting:
352 GPU samples agreed with CPU evaluation, with maximum RGB error below
0.000000000001 and no lighting fallbacks. OFF also matched the previous release's
indexed image, presented image and frame hashes exactly.

TEST17 exposed the full-bright apartment floor: an authored shade of 8 combined
with 8.27 units of illumination reached the brightest palette row. At 75%, its
base becomes shade 20 and the adjacent room's authored fill decreases; sampled
illumination becomes 3.74. The actual neon contribution stays 2.23479976.
E1L1 identifies nine window-lit sectors under the conservative room rule.
`tools/verify-night-interiors.ps1` checks this saved room and a street view of
the sloped awning on CPU/GPU, along with OFF/0% and native slider/lamp exclusions.
Indexed images, presented images and all frame hashes match between renderers.
OFF/0% also match exactly. Native Episode 3 checks identify four window-lit
sectors, and a fixed-camera Episode 2 ON/OFF comparison remains identical.
