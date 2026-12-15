# Outdoor wind visuals

**F10 > Video and HUD > Outdoor Wind** toggles the effect (default On).
The preference is saved as `Effects/OutdoorWind`. This is a visual effect only;
it adds no wind audio and changes no mixer or music code.

Sparse dust flecks and small fluttering paper scraps drift through exposed
outdoor areas. A slow shared direction change and a gentler gust cycle keep
their motion coherent. Paper stays near the local floor; dust drifts around
the player's height. Positions interpolate between 30 Hz cosmetic updates.

Exposure uses the map's parallax-sky ceiling. Enclosed rooms, underwater sectors,
and the original Moon/Big Orbit space skies are excluded. Particles are spawned
near an outdoor player, and original sector/slope/line-of-sight queries prevent
them crossing into solid geometry or enclosed sectors. Existing outdoor particles
can remain visible through openings while the player moves indoors.

The original masked-sprite renderer supplies world depth and occlusion. These
are not a screen overlay. The fixed pool holds at most 40 particles, including
at most eight paper scraps, and leaves original actors priority in the visible
sprite list. No game sprites, AI slots, collision state or gameplay RNG are used.
State resets on level/save load and is not written into the original save format.
Tiny indexed textures are created locally in reserved tiles 6110–6113; ART mods
using those IDs need a different allocation.

`TUINDUKE_WIND_AUDIT=1` enables native outdoor/indoor/space/underwater checks and
the independent-RNG check. `TUINDUKE_TEST_WIND=0/1` selects the verification state.
These flags only apply in bounded verification runs. Artifacts under
`build/verification` include `outdoor-wind-check.txt`, `outdoor-wind-menu.txt`,
the on/off first-person captures, indoor and space checks, and combat/audio logs.
The outdoor on/off capture changes particle pixels while leaving the HUD intact.
