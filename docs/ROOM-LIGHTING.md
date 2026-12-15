# Fixture-lit indoor rooms

The E1L2 bookstore is now an automated reference scene. Its long ceiling
fixtures belong to sectors 7 and 8, beside the main room sectors. Previous
verification mainly exercised a small E1L1 fixture and the arcade neon.

The previous renderer could lower a shade-table index but stopped when that
index reached zero. Neutral white lights also bypassed the extra color-remap
path, and a long strip had only one source at its bounding-box center. Those
limits made some bright rooms appear unchanged despite the light sampler.

The new path applies a darker ambient baseline to indoor sectors within fixture
influence, keeps intact emissive materials bright, and adds direct surface
illumination. Long flat fixtures use up to six samples distributed along their
long axis. Their weights are moderated to avoid simply multiplying brightness.
Falloff includes the receiving wall/floor normal, emitter direction, distance,
and the original Build `cansee` geometry checks. Sampling multiple positions
allows partial visibility around map geometry. This is sampled strip lighting;
it is not a full global-illumination or ray-traced renderer.

White light now has material-relative headroom beyond shade zero. Sprites sample
near their centers and use the same ambient/direct separation. Known broken
fixture variants retain an ambient influence marker with zero emitted energy,
so breaking the last light does not restore a room to its classic brightness.
Authored map shades are never rewritten. Outdoor parallax sectors retain their
authored ambient. F9 disables the new lighting and restores the original look.

F10 > Room Ambient presets map to `[Lighting] RoomContrast` values 0,4,8,12,16:
Classic, Bright, Balanced, Dark, Very Dark. Balanced (8) is the default. This is
independent of Bloom; room illumination works with Bloom set to Off.

## Visibility reuse

Surface lighting now interpolates a world-space light field instead of displaying
binary visibility changes as hard blocks. Floors and ceilings use four nearby
surface samples; walls use four samples along their tangent and height. Sprites
use eight volume samples. Nodes are spaced 128 Build XY units and 2048 Z units.
This softens shadow transitions while retaining the original texture pixels.
It is a lighting approximation, not physical area-light penumbra rendering.

Bounded caches separate source geometry/visibility from summed RGB illumination.
An animation's changing color invalidates affected sectors' RGB samples while
reusing its geometric visibility. Geometry changes invalidate both. Conservative
surface-facing and wall bounds checks skip lights that cannot illuminate a
receiver; unlit walls retain the original assembly rendering path.

A bounded, four-way cache stores exact `cansee` results, using the same integer
endpoints and sectors passed to Build. Color, intensity, falloff and normals
still evaluate live. Moving light endpoints produce new keys. Changes to floor
or ceiling geometry, slopes, wall vertices, portal links or blocking flags
invalidate the cache. This currently uses global geometry invalidation rather
than the selective moving-sector invalidation in Tuin-Doom-Enhanced.

The design follows the user's reference project's separation of ambient,
surface emission and glow, and its emphasis on exact cache verification. No
Doom map/renderer code is substituted into Build.

## Verification

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/verify-room-lighting.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File tools/verify-room-lighting.ps1 -VerifyCache
```

The actual game loads E1L2 and captures the same bookstore view three times:
classic, reduced ambient without direct spill, and fully lit. Bloom is disabled
in every capture, isolating real world-surface changes. The test requires lower
ambient luminance, brighter surfaces with direct lights, and an unchanged HUD.
Artifacts are written under `build/verification/bookstore-*`.

Cache verification recomputes hits through the original `cansee`. It also raises
the light sector's floor to block a real ray, verifies loss of visibility, then
restores the original geometry and verifies visibility returns. The test writes
`moving-sector-light-check.txt` and restores map state before rendering.
Verification duplicates work and its timings should not be used as benchmarks.
`-VerifyCache` also recomputes cached light-field and RGB nodes against direct
lighting calculations, with a tolerance for stored floating-point values.

## Animated emission

The emitter rules cover 96 fixture, screen, neon, pickup and illuminated panel families,
expanded to 144 ART frame states. Each frame has its own dominant bright-color
measurement: qualifying pixels vote into normalized RGB bins, and the strongest
bin supplies the emitted color. Dark frames emit no energy. ART animation uses
the same game-clock snapshot as the renderer. Live camera screens refresh their
emission measurement after their texture is rendered.

Intact SCREENBREAK textures include working displays and animated static;
shattered W_SCREENBREAK frames, broken monitors, blank screens and paper posters
do not emit. The audit inspects all 5120 ART tile slots and usage across 41 maps;
this is an asset audit, not a visual playthrough of every level.

`tools/verify-emissives.ps1` verifies family/frame coverage and red, blue, dark
and broken states. It also updates a live screen texture and checks that actual
surface spill changes color and disappears when black, including cached samples.

Pinball playfields (871), backglass (872), Duke arcade displays (966), animated
theater screens (1280/1289 families), and atomic health (100–115) emit light.
Portable pickups do not trigger darker room ambient, and disappear from the
source list when collected or hidden. Paper movie posters remain non-emissive.

Wall sources use the actual upper/lower solid bands around adjacent sectors,
rather than a fixed fraction of room height. Masked/one-way display sources use
the portal opening; bottom-swapped wall textures follow their displayed tile.
Wide screens distribute up to six sources along the wall. This fixes E1L1's
static monitor source being placed above its visible lower wall panel.

`tools/verify-display-lighting.ps1` captures eight real E1L1 fixture views with
ambient-only and direct lighting, bloom disabled. The emitter audit separately
checks isolated spill from each family and the monitor/arcade source heights.

Live security monitors use a lower emission threshold for dark camera footage.
Wall-mounted sprite sources move slightly off their mounting wall, and static
substitution follows the original renderer's camera-owner state. Their color
and energy refresh after actual `xyzmirror` rendering and after tile reloads
restore the standby image. The security audit renders a real E1L1 camera through
that original path; matching first-person captures verify spill with bloom off.

Illuminated controls now include 15 switch/access families and 32 states. The
emission mask compares each state with its alternate frames and selects changed,
saturated bright pixels. Shared metal housing does not emit. Red/green indicators
follow the current pressed state; access panels follow their displayed red,
green or gold artwork. Black/off handprint frames produce no light. Mechanical
switches without illuminated indicators remain non-emissive. Control sources
follow the indicator's measured center and do not trigger extra room contrast.

Spill has 35% more energy and a gentler falloff inside the same source radius.
Wall-mounted emitters allow a small mounting offset so light reaches their own
wall at grazing angles. Receiving surfaces have a softer angular response;
Build visibility still blocks occluded samples. A bounded local color wash keeps
colored light visible on bright materials. Global room ambient is unchanged:
Classic (`RoomContrast=0`) remains a valid bright-room setting. Existing intensity,
bleed and bloom options remain adjustable.

`tools/verify-controls-and-bleed.ps1` exercises an actual E1L2 DIP switch through
the original `checkhitswitch` handler, verifies red/green/red surface spill,
and compares the indoor DANCE arrows with the former spill model. Bloom and
room contrast are both zero in that comparison; opaque compact HUD panels must
remain unchanged while red spill and total scene luminance increase.

## Saturated local bleed

F10 > Color Bleed controls the local material color wash from 0 to 200% in 25%
steps (default 150). It is separate from Light Bleed, which controls source reach,
and Bloom, which controls soft presentation halos. Setting Color Bleed to zero
keeps the previous material-color mix. Colored Lights Off remains a neutral mode.

The wash uses actual sampled RGB radiance, including weak illumination that did
not previously exceed the material's shade-zero headroom. It follows the dominant
emitter hue, fades with irradiance, and preserves material brightness variation
instead of placing a flat tint over the image. A four-bit wash level is part of
the palette-row cache key. White illumination and black material stay neutral.
Saturated colored lighting can reduce non-dominant channels locally; the user's
Room Ambient setting and authored map shades are not changed.

Emitter and receiver angular response now wrap more softly at grazing angles,
giving broader spill across neighboring walls/floors while keeping the same
source radii, visibility queries and node spacing. Backfaces and blocked samples
remain rejected. GPU halo width scales with image height (bounded 1–3x), using
the same two nine-tap quarter-resolution blur passes. The original base image
is never blurred and the HUD band remains excluded from bloom.

The color-wash audit checks red, green and blue dominance, exact white-light
equivalence, black preservation and the neutral toggle. First-person A/B captures
use the indoor DANCE arrows with bloom disabled and Classic room ambient. These
checks distinguish colored surface illumination from a screen halo. Rendering
still uses Duke's indexed palette, so it cannot reproduce every true-color hue
in the supplied Doom reference screenshots exactly.

The unnamed animated KARAOKE artwork (1244–1246) and illuminated EXOTICA poster
(766) now have explicit emission rules. Paper posters 963–965 remain paper.
Atomic health already emitted blue light; the original sloped-floor path had
not consumed texture lighting. Slopes now retain their original texture sampler
and per-pixel distance shading while receiving the same colored palette lighting
in eight-pixel blocks. Ray/plane intersections and slope normals locate the
receiver; Build's slope heights and visibility still determine occlusion.
The roof capture with bloom disabled gains blue illumination on 164,886 pixels
in a receiver-only region, excluding the pickup, hands and HUD.
