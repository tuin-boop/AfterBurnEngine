# Cached security feeds

TEST5 exposed a proximity-dependent lighting change in the original game:
screens showed yellow standby artwork until the player approached within 2048
map units, then changed to a red live camera image. Lighting also used one
shared tile measurement, so one camera could recolor other monitors.

Afterburn initializes valid security feeds before the level lighting bake.
Each monitor owns its cached image and measured emission, including when
several monitors use the same ART tile. Drawing temporarily selects that
monitor's frame; the original shared ART pointer is restored afterwards.
Classic standby reloads cannot overwrite a monitor's cached light color.

Visible screens and screens within their lighting reach refresh at the original
12-tick cadence, scheduling at most one camera per rendered frame. Other screens
retain their last image and light color. A channel change can refresh immediately.
This avoids rendering every camera every frame. Feed resolution, world lighting
samples, shadow checks and color measurement quality are unchanged.

The bookstore's actual camera image is red. TEST5 therefore starts with that
red illumination rather than switching from yellow as the player approaches.
Genuine changes in the camera image still change its emitted color.

Implementation: win32/security.c, per-monitor emission in win32/lighting.c,
and generated original-engine hooks in tools/prepare-original.ps1.

Verification on 2026-12-15:

- TEST5 CPU/GPU 12-frame hashes and final presented images match.
- Saved and near-wall frozen captures initialize the same per-monitor colors.
- 240 normal-clock near-wall frames complete without camera buffer guard errors.
- Emitter audit passes: independent red/blue monitors sharing one tile retain
  their colors through a black standby reload; current-frame red/blue/dark spill
  tests also pass (current_frame_spill_color_errors=0).
- TEST5 save matches the pre-change backup byte for byte.

These are correctness checks, not a claim of 144 FPS throughout the game.
