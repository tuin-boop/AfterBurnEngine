# Optional blood styles

Open F10, Video / HUD / Effects, then select Blood style:

- **Duke** preserves the original effects (default).
- **Doom Retro** uses the original twelve tiny BLD2 splat masks and translated red, blue and green colours.
- **Tuin Enhanced** uses the irregular pools, patches, specks and smears from the user's Doom Enhanced source. This is the choice for the supplied reference screenshot.

Explosion corpse gibs is a separate, optional setting, disabled by default. It affects dead biological enemies in single-player games; recording and multiplayer disable it. Duke's own gib sprites and actor states are used. Airborne blood also uses Duke artwork, with the adapted spray pattern and interpolated motion. This is an adaptation, not a replacement of Duke actors with Doom actors.

Blood uses its own random generator and cosmetic storage. Normal damage, kills and gameplay random state are preserved. Liquid surfaces reject floor splats. Blood is matte and retains its colour under distance shading; world lighting quality is unchanged.

Live rats and unhatched eggs can have zero health in the original game. They are excluded from corpse pooling/smears and corpse explosion gibs. Monsters off also hides these live actors, without changing their saved health. Existing map blood and actual old corpses are separate from newly generated blood.

Settled marks remain stored when looking away. Spatial cells and conservative fixed-point camera clipping skip offscreen drawing. Fixed-size span routines avoid the original repeated scanline setup. Storage is circular, without shifting old entries or allocating geometry every frame. Duke has no rewind system, so the Doom rewind snapshot optimisation does not apply here.

Floor marks draw beneath objects resting in their sector. Blood and voxel columns now query the saved world-wall silhouettes at their actual projected depth, so foreground ledges and walls hide them. Floor visibility is cached in exact 32-column bit masks and the original span routines still draw the visible runs. These are clipping masks, not lower-resolution blood or lighting. The cache refreshes for every view, including moving doors and security feeds.

Tuin Enhanced retains 320 floor marks; Doom Retro retains up to 131,072. Native Build's shared 1,024 visible-sprite limit still applies. Cosmetic marks reset on loading a level/save or changing style; they are not added to the save format.

## Verification

Combat regression uses the original monster-hit path while rendering live spray. Both optional styles passed 201 repeated hits each at 1440p, with an empty floating-point stack, no invalid sound parameters and no audio underruns. The blood module includes math.h and compiles with prototype warnings treated as errors: missing math declarations had left double return values on the x87 stack and corrupted subsequent sound pitch calculations. The combat audit now fails on a floating-point stack change.

The 320-mark stress scene at 2560 x 1440 retained all marks and produced identical indexed frames, presented frames and 180-frame hash sequences with the old and optimised drawing paths. Blood raster time averaged 40.89 ms versus 13.04 ms, about 3.1 times faster for this deliberately dense scene. Blood preparation averaged 0.55 versus 0.58 ms. These are blood subsystem timings, not a promise of whole-game FPS.

Use tools/benchmark-playable.ps1 with -GPU -WorldRenderer 2 -WorldFields 2 for actual GPU world checks. GPU presentation alone does not select GPU world rendering. The harness verifies that GPU world draws occurred.

TEST6 is the corpse beside the raised pavement/sign, in game6.sav. The geometry audit compares 4,096 cached depth queries with an unsorted wall walk and 4,096 floor-mask samples with direct queries. The benchmark rejects any mismatch. The blood reference switch now uses the C span loop with the same geometry clipping, so it remains a valid pixel reference for the fast assembly spans.

## Source and licence

Adapted from the user's DuctTapeDoom source, particularly platform/scene3d/doomretro_blood.inc and blood.cpp. Original Doom Retro artwork and algorithms are credited to Brad Harding and contributors, under GPL-3.0-or-later. Unmodified BLD2A0 through BLD2L0 and CRRED/CRBLUE/CRGREEN translations are in win32/assets/doomretro-blood. See win32/licenses/DOOM-RETRO-GPL-3.0.md. The build ships the licence alongside the executable.

tools/generate-retro-blood.py decodes the original masks, including Adam7 PNGs, and generates the native mask data plus the adapted procedural Enhanced masks. No Doom IWAD artwork is required.
