# Direction: an ongoing original-engine Duke

The user's reference is [DERP](https://github.com/robongrui/derp).
Its useful design ideas here are preservation of original artwork, deriving
lighting from that artwork, a readily accessible settings panel, and a classic
comparison mode. This is inspiration, not a dependency or a change of engine.
No DERP source code has been copied.

## First lighting path

Use Duke tile IDs rather than Doom texture names. A conservative, editable
allowlist identifies intact fixtures, screens, neon, and fire. The original ART
pixels and palette determine an emission mask, color, and coverage. Tiny LEDs
produce less light than a large illuminated face. Transparent pixels never emit.
Broken fixtures do not inherit their intact tile's rule.

Light sources are attached to a wall, masked wall, ceiling, floor, or sprite.
Wall sources face into the owning sector. Portal visibility uses a port of
the original Build `cansee` algorithm, including its slope height checks.
Doors must be evaluated using current sector geometry once gameplay is running.
The original map's authored shades remain the ambient baseline.

## Windows and options

The first native utility is a 64-bit Win32 lighting workbench. It loads the real
GRP and E1L1 geometry, locates texture emitters, and renders a diagnostic plan
view using the light sampler and original Build visibility rules. It supplies
working options and saved preferences. It does not run Duke gameplay or replace
the original renderer. Tested on the available Windows host; broader Windows 11
compatibility remains a release validation task.

The eventual in-game options must include display mode/resolution, frame cap,
FOV, mouse sensitivity, interpolation, lighting intensity/range, texture lights,
weapon lights, shadow quality, and a classic graphics preset. Only implemented
controls belong in the current UI. F4 opens settings; Escape closes them.

## Native game milestone

The original game and assembly renderer now run as a Win32 application,
compiled with a project-local Watcom toolchain. The assembly's DOS segment
assumptions are replaced with a flat Windows address model. Native platform code
replaces DOS video, input, and timers. The GRP stays read-only in Steam.

Texture lighting is connected to opaque wall and flat-span drawing and sprite
shading. Small spans sample world-space light before the original assembly draws
them. The original palette stays in use. Masked drawing remains a separate path;
it must not be sent through opaque drawing. Without active sources, the original
drawing paths are retained.

Original VOC/WAV effects mix into 44.1 kHz stereo WinMM buffers with 64 pitched,
panned voices. Completion callbacks return to the game thread. Original MIDI
tracks use the Windows sequencer.

First-person A/B captures and movement/firing checks are in
`tools/verify-playable.ps1`. Normal launches run continuously at the original map
start. Only explicit verification child processes use a fixed test camera/exit.

## Following milestones

1. Broaden validation to save/load, transitions, mirrors, water, slopes,
   and interactions throughout the original episodes.
2. Complete the remaining surface-lighting paths. Keep simulation state and
   saved map shades untouched.
3. Keep static texture sources separate from short-lived weapon sources; use
   spatial light lists or a bake for scale, and invalidate on geometry/tile changes.
4. Interpolate camera, sprites, and moving emitters together, preserving the
   simulation tick rate. Test doors, mirrors, water, slopes, and masked walls.
5. Expose surface position/depth for GPU world illumination. Bloom/presentation
   now use OpenGL shaders; colored world spill remains in the CPU renderer.

Full scene bounce, reflections, weather, and new gameplay mechanics remain
future experiments. Getting the original game playable comes before those.
