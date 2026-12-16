# Afterburn Engine console

Press **¬ / backtick** (the key below Esc) to open the console. The physical key
and the Windows ¬ character are supported. Escape or the same key closes it.
Single-player gameplay pauses while the console is open; keyboard and mouse
input are kept out of game controls. It also opens from the initialized menu.

Press **Tab** for a command list, or type a prefix and press Tab to list matching
commands. Up/Down recalls the last 16 commands. Left/Right, Home/End, Backspace
and Delete edit the line; Page Up/Down scroll the 128-line output history.

| Command | Effect |
| --- | --- |
| `god` | Toggle original Duke god mode; `on`/`off` also accepted |
| `notarget` | Toggle enemy target acquisition and new enemy attacks |
| `noclip` | Toggle original Duke wall clipping cheat |
| `give all` | All weapons, full ammo, health, armor, inventory and keycards |
| `voxels on/off` | World voxel replacements |
| `monsters on/off` | Existing reversible monster toggle |
| `lights on/off` | Texture lighting |
| `bloom 0..100` | Bloom strength |
| `bleed 50..200` | Light reach |
| `colorbleed 0..200` | Colored spill strength |
| `fps 0..1000` | Frame cap; zero is unlimited |
| `perf on/off` | Detailed CPU/GPU timing overlay; also Ctrl+F8 |
| `perf dump` | Export up to 256 frames to performance.csv beside the EXE |
| `perf reset` | Clear the timing history |
| `renderer cpu/gpu/auto` | World renderer |
| `lighting cpu/gpu/auto` | Lighting device |
| `mouselook on/off` | Mouse look |
| `sensitivity 1..32` | Horizontal mouse sensitivity |
| `status` | Current settings and cheat states |
| `help`, `clear`, `close` | List commands, clear output, close console |

Settings use the same variables, ranges and INI persistence as the menus.
Cheats require a single-player game. `notarget` affects enemy distance queries,
CON target visibility, player-directed movement flags, new shots and scripted
enemy melee damage. Actors still animate and move; original geometry visibility
for lighting is unchanged. Existing projectiles and world hazards are separate
from target acquisition. The extra notarget state lasts for the process; the
original save format is unchanged.

`tools/verify-console.ps1` exercises real Win32 key/character routing in a hidden,
bounded native game: the physical key plus ¬ must toggle only once, Tab must list
the command list, cheats must change real game state, enemy targeting/shooting must be
blocked, and history/editing bounds and clock pause must hold. It restores test
state and protects saves/settings. A normal-clock run verifies pausing outside
the frozen lighting harness. Artifacts: `console-final-check.txt`,
`console-live-check.txt`, `console-final-presented-frame.bmp` under verification/.

With the console closed and cheats off, selected original sprite and CPU/GPU
voxel frame sequences and indexed/presented images are compared with the builds
from before console integration. No render passes run for a closed console.
