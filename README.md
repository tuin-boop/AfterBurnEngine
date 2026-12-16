<p align="center">
  <img src="win32/afterburn-logo.png" alt="Afterburn Engine logo" width="160">
</p>

# Afterburn Engine

**What if the original Duke Nukem 3D developers had kept enhancing their engine?**

Afterburn continues the original Duke Nukem 3D / Build source as a native Windows
game, preserving its maps, movement, weapons, artwork and palette-driven look.
It uses the original engine directly; it is not based on EDuke32 or Raze.
The game project and executable are still named **TuinDuke Enhanced**.

## Features

- Texture-derived colored lighting on walls, floors, ceilings and actors,
  including animated monitors, signs, switches and temporary explosion spill.
- Native room switches and flicker control physical lamp bleed; destroyed lamps
  stop emitting. Includes an inventory tool for bundled-map lamp coverage.
- Lamp halos, stronger local light pools and brief fluorescent ignition, with
  softer geometry shadow edges on eligible ceiling panels.
- Surviving lamps spill across open sector boundaries, including after nearby
  lights break. Native wall and closed-portal visibility still blocks the spill.
- Gentle room spill lifts editor-painted shadows near visible openings, with
  distance falloff and sky-coloured light entering outdoor doorways and windows.
- Enhanced room lighting uses world-space falloff without the legacy moving
  distance-shade bands. Underwater and lighting-off views retain native shading.
- Optional night outdoor lighting for Episodes 1 and 3, with an ON/OFF toggle
  and 0–100% darkness slider in F10's Video/HUD menu.
  Includes sloped surfaces and window-lit rooms without their own lamps.
- Level-load lighting bakes, cached geometry queries, optional GPU world drawing,
  GPU bloom and presentation, with original CPU rendering and fallback paths.
- **F** toggles a warm flashlight with a bright center, soft spill and distance
  falloff. It follows mouse look and keeps the original texture detail.
- Optional outdoor wind visuals: sparse drifting dust particles,
  gentle gusts, native world clipping and an F10 toggle. No added wind sound.
- Optional wall impact dust, metal sparks and glass fragments, with bounded
  cosmetic particles and native world clipping.
- CPU/GPU frame timings, GPU wait measurements and a 256-frame CSV export.
- Optional voxel replacements, original DEF mappings and checksum-matched
  maphacks. Models clip against foreground and solid level geometry.
- **autoload/** voxel packs: drop in the original ZIP or extracted folder.
  A first-time prompt offers to enable it; later change it in F10.
- Fluid ground-monster walking and interpolated turning while retaining original
  gameplay timing, collision and animation artwork.
- Original Duke, Doom Retro and Tuin Enhanced cosmetic blood styles.
- Compact or classic HUD, fitted inventory icons and top-right keycards.
- Compact F10 menus with grouped settings, aligned values and gold submenu links.
  Optional locally imported Megaton artwork supplies widescreen weapon sprites.
- Widescreen/windowed/fullscreen modes through 3840x2160, mouse-look controls,
  frame-limit/VSync options, monster toggle and optional HQ4x/xBRZ filtering.
- **¬ / backtick** opens the console; **Tab** lists commands such as `god`,
  `notarget`, `noclip` and `give all`.

This is an experimental engine under active development. Performance varies by
scene and rendering path; **144 FPS everywhere is a goal, not a guarantee**.
GPU World Renderer is recommended when using the flashlight. The build remains
32-bit x86 and runs on modern 64-bit Windows.

## Build on Windows

Game data is **not included**. You need your own Duke Nukem 3D `DUKE3D.GRP`.
Optional commercial artwork and voxel packs are also supplied locally.

1. Clone the source with its pinned original-game submodule:

   ```powershell
   git clone --recurse-submodules https://github.com/tuin-boop/AfterBurnEngine.git
   cd AfterBurnEngine
   ```

   If you already cloned it, run `git submodule update --init --recursive`.
   GitHub's source ZIP does not contain submodule contents.

2. Install Python 3, Visual Studio C++ Build Tools with x86/x64 tools and a Windows
   SDK, and [Open Watcom v2](https://github.com/open-watcom/open-watcom-v2).
   Put the Watcom distribution under `toolchains/watcom`, containing
   `binnt64/wcc386.exe`, `binnt64/wlink.exe`, `binnt64/wasm.exe` and its `h` headers.
   A directory junction to an existing installation also works. The C# autoload
   helper builds with the Windows .NET Framework compiler.

3. Configure your own game-data location:

   ```powershell
   Copy-Item local.settings.example.json local.settings.json
   notepad local.settings.json
   ```

   Set `gameData.grpPath` to your `DUKE3D.GRP`. The file is ignored by Git.

4. From PowerShell, build and launch:

   ```powershell
   ./tools/build-playable.ps1 -Link
   ./build/playable/TuinDukeEnhanced.exe
   ```

   Keep `lighting-modern.dll` and the generated supporting files beside the EXE.
   The build creates the configuration and imports optional artwork locally.
   OpenGL GPU features need a compatible graphics driver; CPU paths remain
   available. Fullscreen can be toggled with **Alt+Enter**.

## Voxels and controls

Put a compatible voxel pack ZIP into `build/playable/autoload/`, then launch the
EXE. An extracted folder containing `duke3d.def` also works. Keep
`AfterburnVoxelAutoload.exe` next to the game. The first detected pack prompts
once for Yes/No; use **F10 > Video and HUD > Voxels** afterward.
Pack assets remain unchanged and later starts reuse the import cache.

- **F10:** video, HUD, mouse and effects options.
- **F9 / Ctrl+L:** toggle texture lighting for comparison.
- **F:** flashlight.
- **Ctrl+F8:** detailed frame timings; console `perf dump` exports recent frames.
- **Alt+Enter:** fullscreen/windowed.
- **¬ / backtick:** console; **Tab:** command list.

See [autoload instructions](docs/AUTOLOAD.txt), [voxel integration](docs/VOXELS.md),
[flashlight](docs/FLASHLIGHT.md), [console](docs/CONSOLE.md),
[outdoor wind](docs/OUTDOOR-WIND.md),
[impacts and timings](docs/MODERN-EFFECTS-AND-TIMINGS.md),
[artwork and HUD](docs/STEAM-ART-AND-VIDEO.md), and
[blood styles](docs/RETRO-BLOOD.md).

## Source layout and verification

- `upstream-original/`: pinned original 3D Realms game-source mirror, kept as a
  Git submodule at `e75bb067c0d3eba8f716b7781a5c5b6ec93cc2d4`.
- `engine/`: original Build sources extracted from the source release, with
  Ken Silverman's original license notice restored.
- `win32/`: Windows integration, lighting, GPU renderer, input/audio, HUD and effects.
- `enhancements/`, `native/`, `tests/`: portable helpers, scene workbench and tests.
- `tools/`: source preparation, build/import scripts and bounded verification.
- `config/texture-lights.csv`: fixture definitions.

Generated code and runtime artifacts go under ignored `build/`.
`tools/test-lighting.ps1`, `tools/test-scene.ps1` and `tools/test-audio.ps1`
check portable lighting, geometry and audio. `tools/verify-playable.ps1` checks
bounded runs of the actual game. `tools/verify-autoload.ps1` checks pack import,
cache reuse and removal using local assets. Some saved-scene investigations in
`docs/` require developer saves, which are not distributed.

Further technical notes: [GPU world renderer](docs/GPU-WORLD-RENDERER.md),
[switched and breakable lights](docs/SWITCHED-AND-BREAKABLE-LIGHTS.md),
[level bake](docs/LEVEL-LIGHT-BAKE.md), and
[GPU transfers/performance](docs/GPU-TRANSFERS.md).
The [saved-scene profiling report](docs/PERFORMANCE-INVESTIGATION.md) separates
world setup, GPU execution/waits, voxel drawing and first-use asset loading.
The [map sweep](docs/MAP-PERFORMANCE-SWEEP.md) covers teleport profiling across
all bundled maps and the exact-image checks for optimized opaque walls.

## Credits and licenses

Original game: **3D Realms**. Original Build Engine: **Ken Silverman**.
Thanks to the original authors of Doom Retro, xBRZ, HQ4x and the optional voxel
packs; their retained notices and sources are linked in [LICENSE.md](LICENSE.md).

Commercial Duke game data, Steam artwork, voxel packs, saves and toolchains are
not included in this repository. Component licenses and original notices apply;
see [LICENSE.md](LICENSE.md), [Build's license](engine/BUILDLIC.TXT), and the
original game release notices in `upstream-original/`.
