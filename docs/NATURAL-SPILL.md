# Natural room and window spill

Light can now illuminate very dark editor-painted surfaces without being
multiplied away by their original shade. Zero illumination retains the original
palette row. The original textures and palette remain in use.

Authored bright areas also provide a diffuse ambient hint through visible open
portals. Darker receiving areas gain a smooth, distance-weighted contribution;
the brighter room is not globally dimmed. A receiver can look through one
intervening open sector to the bright aperture, so spill continues through a
doorway sector into the room instead of ending at a rectangular sector border.
It fades over 1536 map units and leaves the deeper room darker. Existing
controller-boundary feathering retains its separate 512-unit transition.

Every receiver-to-aperture path uses the wall, portal and sloped-height visibility
tests. Closed doors, solid walls and intervening lintels can block it. Geometry
cache bounds include the remote aperture so changing a door invalidates affected
receivers. Portal candidates and plane masks avoid work for surfaces that cannot
receive this contribution. This is a local ambient approximation, not a
multi-bounce global illumination solver.

Outdoor openings additionally have soft, directional sky sources on their
outdoor side. Their colour and strength come from a cached sample of the actual
sky artwork and the outdoor sector's brightness. Night skies stay subdued.
These sources can illuminate floors below window sills using the existing 3D
visibility rays. Existing authored emitters are collected first; sky additions
are bounded and leave capacity for explosions. Diagnostics report skipped
sources and portal-list overflow.

Lighting field spacing, shadow intersection precision, texture resolution and
voxel detail are unchanged. Static contributions use the existing level bake
and radiance caches. No new fullscreen passes or sounds were added.

## Verification

The local TEST13 save is slot 0 in the isolated benchmark runtime.
`tools/verify-authored-spill.ps1` checks:

- Dark material becomes brighter under illumination; zero light retains its
  original material colour.
- Painted-shadow fill becomes zero when its portal is blocked, then returns to
  the original value after restoring the portal.
- Spill reaches a room through an intervening sector and decreases farther in.
- Seventeen sky apertures, including four raised window openings, transmit light
  while open and block it when temporarily made solid. No sky sources were
  skipped and no portal-list overflow occurred in this level.
- CPU/GPU indexed images, presented images and all four captured frame hashes
  match. GPU receiver values also match CPU evaluation.

Native lamp switching/destruction, the previous sector-edge checks, Episode 2
loading and the TEST3 street save passed separately. Test children do not modify
player saves or settings. Verification scripts explicitly remove absent saved
environment variables when restoring their state: leaving an empty variable can
still enable C `getenv`-based audits and invalidate performance measurements.

The initial 1440p TEST13 before/after/before comparison, after 20 warm-up frames,
measured median frame intervals of 8.112 / 7.439 / 8.250 ms. GPU world time rose
from about 1.48 to 1.79 ms with the added spill. This is one fixed view; it does
not establish a general speed gain or a campaign-wide 144 FPS guarantee.

The final clean run measured 7.654 ms/frame, 6.798 ms/render and 1.737 ms GPU
world time. Its log confirms zero verification-node audits during profiling.

## Controller origins and unexplained light

TEST14 exposed an artificial bright patch on the lobby carpet. Both connected
floor areas currently had shade 15, but their controllers used different authored
bright baselines. Comparing only the controller-relative deltas produced a
27-step difference and an 8.475-unit ambient contribution where no current
brightness difference existed. Actual ceiling-lamp illumination was only 0.582.

Controlled transitions now require the controller change and the current native
shade difference to agree in direction. Their magnitude is limited to that real
shade difference. Equal current brightness cannot generate a controlled spill,
and a darker neighbour cannot become an invented source. Authored ambient
transport, sky light and real emitters retain their existing calculations.

`tools/verify-controlled-spill.ps1` uses local TEST14 in slot 0. It checks native
controller comparisons, captures source attribution for a floor pixel and
compares CPU/GPU indexed images, presented images and frame hashes. In this save,
1,050 plane comparisons included 152 equal-brightness cases with different
controller origins and 30 changes opposing the current brightness difference.
All passed, alongside 22,852 GPU receiver comparisons. At the reported carpet
patch the false contribution became zero; the real lamp contribution stayed
0.582 and interpolated illumination became 0.585.

The verification-only `TUINDUKE_TRACE_LIGHT_PIXEL` accepts a floor pixel such as
`180,590` and writes `light-probe.csv` after capture. Rows distinguish exact and
interpolated illumination, individual emitter contributions and selected portal
contributions. It does not change sources or map geometry.

## Moving distance-shade bands

Dark lobby corners and the bathroom exposed another, separate effect: Build's
native distance visibility selects darker palette rows using projected camera
depth. Those row boundaries move when walking or turning, so they can resemble
shadows following the player. Bright illumination conceals the steps.

With enhanced lighting enabled, ordinary room views now omit that additional
camera-depth darkening. Light attenuation and geometry occlusion still use the
existing world-space lighting calculations. Native surface shades and textures,
lamp strengths, bloom, lighting samples and shadow precision are unchanged.
Some distant surfaces consequently appear brighter than with native fog applied
on top of their enhanced lighting. This is an intentional rendering change.

Underwater camera sectors retain native visibility. Disabling enhanced lighting
also retains it exactly. Ordinary sectors with nonzero native visibility are
included in the fix; that value is a distance-density control used throughout
normal rooms, rather than a reliable marker for a special fog volume. Parallax
sky visibility is unchanged. No player visibility or map shade values are edited.

`tools/verify-distance-shading.ps1` compares moving CPU/GPU indexed and presented
images and per-frame hashes using local TEST15 in slot 1. It also compares the
lighting-disabled view with a verification-only legacy override. Native audits
check every loaded sector, including 192 nonzero-density sectors in E1L1 and 18
underwater sectors in E1L3. All checks passed. TEST15's corrected corner capture
also removes the broad carpet bands seen in the original view. These checks do
not constitute a manual visual inspection of every map.
