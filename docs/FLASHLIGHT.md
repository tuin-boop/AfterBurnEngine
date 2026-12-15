# Flashlight

Press **F** during play to toggle the flashlight. It starts off each launch.
Key repeat does not toggle it repeatedly; menus, console input, chat and level
loading retain their input. A brief message confirms the state.

The eye-mounted beam follows the interpolated first-person camera and mouse
look. Its bright center has a smooth transition into softer, wider spill, a
slightly warm color, surface-facing response and an 8192-unit distance limit.
It uses the original indexed textures and Duke palette. Existing bloom catches
bright illuminated surfaces, according to the user's bloom setting.

Opaque receivers come from Build's visible wall, floor and slope geometry;
this is world lighting, not a circle painted over the finished screen. Actor
samples also use native line of sight. Security-camera feeds do not inherit
the player's beam. This version does not add actor/prop shadow maps.

The contribution is evaluated after static irradiance sampling. It does not
enter the level bake or invalidate static light caches as the player aims or
walks. GPU world drawing adds the beam after its field evaluation. Flashlight-
only commands skip static field registration; conservative angular rejection
skips receivers entirely outside the beam. The CPU path uses matching beam
math and preserves native clipping. GPU World Renderer is recommended for
the flashlight; CPU rendering costs more when the beam is on. Texture lights
can be disabled independently. In that case GPU world drawing receives CPU-
sampled lighting to avoid reusing cached texture-light irradiance.

Verification artifacts under build/verification:

- flashlight-key-check.txt: actual native key messages, repeat, menus/loading,
  zero errors.
- flashlight-beam-check.txt: center/rim/outside, behind, range, receiver facing
  and vertical aim checks, zero errors.
- flashlight-aim-cpu/gpu: up/down-look first-person indexed captures match
  byte-for-byte; original models and texture detail retained.
- flashlight-optimized-cpu/gpu: bounded 1440p movement checks, geometry audit
  zero errors. GPU sampled render time about 8.53 ms; CPU about 19.12 ms.
  Real-clock movement traverses different distances as rendering speed changes,
  so these are workload observations, not a controlled renderer speed ratio or
  a guarantee of 144 FPS. One GPU view used the existing CPU replay fallback.
- flashlight-combat-final: 29 native hit events / 1867 airborne draws, zero FPU
  errors. Sound: 94 voices, zero invalid parameters, underruns or write errors.
- flashlight-4k-final: 3840x2160 first-person rendering and geometry audit pass;
  both final combat and 4K scenes completed without GPU CPU-replay fallbacks.

Early development builds activated unnecessary static field work and stalled.
They were not released. Static eligibility now distinguishes texture-lit and
flashlight-only receivers; optional audit detection is checked once per process.
