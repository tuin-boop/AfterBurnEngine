# Source-art HQ4x

F10 > Video and HUD > **Art Filter: HQ4x** reconstructs the original texture and
sprite pixels before Build projects them into the first-person view. Unlike the
separate Screen Filter, this can round enlarged texture details on a nearby wall
at native 1440p. It preserves the authored tile dimensions, panning, sprite size,
palette, gameplay and lighting resolution. It does not invent new artwork.

Coverage currently includes opaque walls, flat floors/ceilings, masked face and
wall sprites, and axis-aligned `rotatesprite` artwork such as weapons, HUD and
menus. Slopes, floor-aligned sprites, translucent 3D sprites and rotated 2D art
retain the original renderer. Live camera screens bypass the immutable source
cache so camera footage is never replaced with an old frame. Ordinary ART
animation frames are reconstructed individually.

For inspection, use Art Filter: HQ4x and Screen Filter: Off. The latter remains
available for low-resolution framebuffer upscaling. Its previous extra smoothing
pass was removed because it blurred the finished frame.

The builder creates `hq4x-art.bin` from the locally owned GRP and optional Steam
art. The current assets yield 3,566 source tiles, with wrapped boundaries for
surfaces and clamped boundaries for sprites. Alpha-aware lookup weights avoid
transparent-edge color fringes. Reconstructed colors are quantized back into
Duke's palette before the original shade/color-light remaps are applied.

The generated file is about 624 MiB, stays under ignored `build/`, and contains
derived proprietary artwork. It is not source to redistribute. The source GRP is
read-only. Keep the cache beside the EXE and `lighting-modern.dll`; the independent
screen HQ4x option additionally uses `hq4x-lut.rgba`. A missing/stale cache falls
back to original art, with a notification when the file cannot be used.

Tiles load on demand into a 96 MiB LRU cache. Palette, dimensions and source
pixel hashes are checked. Reloading a Build tile invalidates its source check.
LRU timestamps are renormalized on counter rollover. Cache generation writes a
temporary file before replacing a completed cache, so an interrupted generation
does not overwrite the last successful file.

The seven-row Video and HUD menu now labels source reconstruction and screen
filtering separately. The fifteen-row lighting menu adds Color Bleed independently
of source reach and bloom. Actual key-handler checks cover both menus and their
wraparound navigation; hidden verifiers do not save user preferences.

`tools/verify-art-filter.ps1` exercises the real menu, captures first-person
output with screen filtering disabled, and checks exact world/UI placement using
nearest-expanded control textures. A forced 2 MiB cache and timestamp rollover
must produce the same HQ4x image as the regular cache; a deliberately missing
cache must produce the original image. The masked-sprite path retains extra
fractional precision compared with the original four-column assembly and showed
six edge-pixel differences in the nearest control scene; geometry bounds stay
authored. The world and UI controls are exact.

`verify-source-art.py` independently checks 9,120 cached subpixels, including
2,800 flat-region and 3,385 transparent subpixels. The algorithm/source/LUT notices
are in `win32/shaders/README.md`. The default modern lighting module supplies
the optimized indexed span/sprite loops; legacy-lighting builds retain original
drawing fallbacks.
