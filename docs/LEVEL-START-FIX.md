# Menu-start audio wait

An Episode 2, Level 1 load freeze was reproduced by starting the original spoken
difficulty sound immediately before `newgame`. The original DOS loop waited while
the sound's lock stayed at 200. Native playback queued completion callbacks for
delivery on the main thread, which the tight loop never pumped. The level could
therefore wait forever even after playback ended. A direct command-line level
start did not play this sound, so earlier startup checks missed it.

The generated original `newgame` code now calls `td_wait_tick()` while waiting.
That pumps audio completion callbacks, Windows messages and timers and yields
for 1 ms. The voice still finishes normally before level entry; it is not muted
or forcibly stopped. Original upstream sources are unchanged.

Before the fix, the bounded hidden child remained at `sound=107 lock=200` and
`Starting original newgame` after eight seconds. Afterward, E2L1 reached Level
Ready and completed 180 gameplay frames at 2560×1440 with source HQ4x On and Off.
The Episode 1 menu-start regression also passed. Run `verify-level-start.ps1`.
Artifacts are `e2l1-menu-voice-before.log` and `e2l1-menu-fixed-{off,on}-*` under
`build/verification`.

This fixes a reproduced menu-start hang consistent with the reported load-time
failure. The user clarified that their failure returned to Windows rather than
remaining frozen; that separate exit has not been reproduced. Direct E2L1 starts,
gameplay and the actual original episode/skill menu transition from E1L1 passed
with source HQ4x both On and Off. Other difficulty choices are checked separately.

Regular sessions now write unique `logs/player-*.log` and `.errors.log` files.
Original `gameexit` reasons and process exits are appended to `native-events.log`.
Unhandled exceptions record module/offset, episode/level and player/map location,
with a per-session crash copy. Hidden verifiers retain `engine.log` and use
`verification-crash.txt`, so they no longer overwrite player-session evidence.
`--check-player-log` exercises only log setup and exit recording without starting
the game or showing a window.
