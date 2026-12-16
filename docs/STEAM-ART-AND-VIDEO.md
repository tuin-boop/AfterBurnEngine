# Steam artwork, compact HUD and video options

The locally installed Megaton copy contains `duke3d-megaton.def`, extended
weapon PNGs under `tiles/duke3d`, and HUD artwork under `hires`. The importer
reads those files from the configured GRP directory and converts 32 selected
tiles to Duke's original palette, retaining transparency and the definition's
weapon offsets. The original Build renderer draws them. No Megaton executable
or renderer is used, and no commercial artwork is committed or distributed.

`tools/import-steam-art.py` creates the ignored local `build/playable/steam-art.bin`.
The build imports it when absent; rerun the importer after changing the local
asset installation. Missing optional artwork falls back to original assets.
HUD tiles use reserved local IDs 6000–6026; custom ART mods using those IDs need
a different allocation before they can be combined.

The default compact HUD shows health, ammo, armor, current inventory and keys
in a small overlay, freeing the full viewport. It uses the Steam frames, digits
and inventory icons. F10 > Video and HUD switches between Compact and Classic.
`[Display] CompactHUD=0` selects the original status bar; `SteamArt=0` disables
the optional imported artwork on the next launch. Bloom excludes the HUD band.

All seven inventory icons fit inside the panel below its INV label. Their
visible pixel bounds are measured once when artwork loads, so different icon
sizes and transparent padding do not cause overlap. Each keeps its aspect ratio.
The amount occupies a separate right-aligned lane, including three-digit values;
health and ammo retain their existing layout. `hud-item-fit-check.txt` under
`build/verification` records bounds checks for every icon and numeric width case.

Owned keycards appear in a compact, right-aligned row at the top-right of the
screen, with a safe margin and gaps between colors. One, two or three cards
pack into that row; the inventory panel stays clear. The row follows the screen
edge at widescreen resolutions. Classic HUD positioning is unchanged.

F10 includes 3200×1800, 3440×1440, 3840×1600 and 3840×2160 options. Existing
fullscreen/windowed and display keep/revert behavior applies. Resolution controls
the original software framebuffer; borderless fullscreen scales it to the
desktop. 640×360 and 384×216 offer widescreen pixel-art rendering with GPU scaling.
Native 4K rendering is substantially more expensive than those modes.

F10 > Video and HUD also exposes VSync, frame limits (Unlimited, 60, 120, 144,
165, 240, 360) and an FPS display (Off / FPS / Timings). Ctrl+F8 toggles the detailed
CPU/GPU timings; see [frame tools and effects](MODERN-EFFECTS-AND-TIMINGS.md).
VSync defaults off and frame limiting defaults
to Unlimited. The previous forced VSync and unconditional per-frame Sleep(1)
are removed. A QPC deadline pacer implements explicit limits. Rendering uses
the fractional timer remainder for camera interpolation, while original game
simulation ticks and weapon animation timing remain unchanged.

144 FPS requires a total frame time below 6.94 ms. The fixed E1L2 bookstore test
measured 11.83 ms at 640×360 (about 85 FPS), and 5.75 ms at 384×216 (about 174
FPS), with compact HUD, colored lighting and GPU bloom. A 144 FPS pacing check
measured 6.9444 ms at 384×216. These are fixed-view hidden-window measurements
on this host, not a campaign or high-resolution FPS guarantee. Actual monitor
refresh, desktop compositing, moving geometry and gameplay can change results.
144 FPS at higher native resolutions remains an optimization goal.

Verification artifacts include `compact-rpg-*`, `compact-freezer-*`,
`fps-engine-opt-*`, `fps-384216-*`, `fps-144-final-*` and `gpu-4k-*` under
`build/verification`. The benchmark's `frame_interval_ms` includes pacing and
the main-loop interval; `render_ms`/`presentation_ms` isolate their respective work.

F10 > Video and HUD > **Art Filter** selects original art or source HQ4x before
projection. See [source-art coverage and caching](ART-FILTER.md). The separate
**Screen Filter** selects Off / xBRZ 2x / xBRZ 3x /
xBRZ 4x / HQ4x. Settings persist immediately as `[Display] PixelFilter=0..4`.
The former XBRZ key is migrated when PixelFilter is absent. Existing global
brightness, resolution and lighting quality settings are preserved.

The extra edge-aware detail prepass was removed: it was smoothing the whole
image and made higher settings blurrier. xBRZ and HQ4x now receive the original
palette-converted image directly, with no added detail blur. HQ4x uses the actual
Libretro single-pass shader and its 256x256 pattern lookup table, with nearest
sampling. Keep the generated `hq4x-lut.rgba` beside the executable and lighting DLL.
A missing LUT falls back to original pixels rather than corrupting the output.
See `win32/shaders/README.md` for source and license notices.

Fullscreen/window scaling now presents the enlarged GPU image directly when
output is larger than the internal framebuffer. Previously, it was first reduced
back to the internal size and then enlarged again, discarding reconstruction
subpixels. At native-size output an area resolve preserves the chosen resolution.
Rendering and lighting always remain at the selected full resolution. These are
pixel-art edge reconstructors, not sharpening filters or new texture detail.
At native 1440p their effect on already projected large texture blocks is limited;
the Art Filter now supplies a separate source reconstruction path for supported
draw calls. No lower-resolution lighting buffer is introduced here.

Off preserves exact original palette pixels. Higher factors increase GPU time
and memory use; a 4x target is four times wider and taller. Unsupported targets
fall back to original pixels, and changing mode retries the new target. Optional
bloom remains separate and excludes the HUD band.

The GPU verifier checks exact Off pixels, unchanged original indexed frames,
all menu choices, live mode changes, resize and fallback. `verify-hq4x.py` checks
29,600 subpixels of a real enlarged game frame against an independent CPU
implementation of the upstream pattern/LUT algorithm, including flat-region
preservation. Its capture is produced with `benchmark-playable.ps1 -HQ4X
-FilterCapture -Name hq4x-reference -Bloom 0 -Width 640 -Height 400 -GPU -Frames 4`.
