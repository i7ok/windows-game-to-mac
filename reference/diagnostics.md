# Diagnostics toolbox

## Logs (read before guessing)
| Log | Where | Shows |
|---|---|---|
| Launcher/Wine | `~/Library/Logs/<Game>/wine.log` (`.1` = previous run) | launcher steps (`-- …`), Wine `err:`, traces you enabled, Steam bootstrapper output |
| Steam | `prefix/drive_c/Program Files (x86)/Steam/logs/` | `bootstrap_log` (updates), `connection_log` (CM, `Logged On`), `transport_client`/`transport_steamui` (webhelper ↔ client), `webhelper_js`, `cef_log`, `console_log` |
| Game | Unity `Player.log` (see `unity.md`), others in the game folder or `AppData` | engine init, D3D device, Steam init, exceptions, scene/meta flow |
| Shim | `C:\users\crossover\Temp\ngfix.log` | patches applied, hooks, first conversions, keys, cursor calls |

`WINEDEBUG` channels that paid off: `+loaddll` (which DLL loaded, native/builtin), `+event` (winemac's
Cocoa events), `trace+cursor` (cursor set/hide), `trace+nsi,err+nsi` (network tables),
`trace+rawinput`, `err+module` (missing DLLs/dylibs, on by default). Driver services (winedevice for
nsiproxy) log only if they start under your WINEDEBUG, so stop the prefix first (`wineserver -w` / `-k`).

## Seeing Wine windows without screen access
Claude has no Screen Recording permission: CGWindowList gives owners and bounds but no titles, and
`screencapture` would prompt the user. Instead run Win32 helpers inside the session with
`scripts/wine/appwine` (same Wine, same prefix):
- `wtool list [all]`: every top-level window with class, title, rect, child controls and checkbox state.
  `wtool click HWND`: BM_CLICK a real Win32 button.
- `winfo HWND`: style, client origin, foreground/active/focus/capture.
- `wclose HWND`: graceful WM_CLOSE.
- `altenter EXE`: Alt+Enter in that exe's Unity window (FullScreenWindow ↔ windowed, the path of
  `Screen.fullScreen`); Unity's PlayerPrefs at exit tell the size it rendered.
- `focusprobe SEC CLASS`: timeline of focus and mouse button changes while the user acts.
- `rawtest`, `tcptest`, `ptrtest`: isolate Wine behaviour (raw input, TCP owner table, pointer stubs).
Limits: Steam's VGUI dialogs have no child controls, and other processes' surfaces read back black
(PrintWindow/BitBlt), so ask the user for a screenshot. Build the helpers with
`scripts/win32/build.sh` (`i686` for 32-bit prefixes).

The macOS side needs no permission either (`scripts/mac/`, build with `swiftc -O`):
- `hittest X Y`: which Cocoa window a click at that point would reach, through
  `NSWindow.windowNumber(at:belowWindowWithWindowNumber:)`, the call winemac uses (it skips see-through
  windows). The mouse is not moved. That is how Worms' click-through dialogs were proven.
- `winlist [owner]`: on-screen windows front to back with owner, pid, layer and bounds
  (`CGWindowListCopyWindowInfo` without titles).

What the game shows: let the shim dump its own frames (the back buffer at `Present`, or the frame
texture at `UnlockRect`) as BMP every N seconds behind an env switch, convert with `sips -s format png`
and look at them. A shim inside the process can also PrintWindow its own dialogs. Screenshots taken
from outside the process read back black.

Several games of one Windows Steam can be open at once. Anything that sends input or closes a window
must find that window through its process (`GetWindowThreadProcessId` + the image name, as `altenter`
does), never as the first window of a class: a test Alt+Enter once landed in the user's other game.

Wine puts Windows paths in process args (`C:\Program Files (x86)\Steam\steam.exe`). CX runs every
exe from `/var/folders/.../winetemp-*`. `lsappinfo list` shows how macOS registered each process
(name, bundle, Foreground/BackgroundOnly).

## Method that worked
1. Read the logs end to end around the failure. Steam and Unity usually name the problem
   (`Connection rejected`, `EnableMouseInPointer failed`).
2. Form a hypothesis and test it with the smallest possible stand-in: a helper exe, a stub named like the
   game, a harness that includes the shim's source, a throwaway prefix in the scratchpad (same engine).
   Each real-game round trip costs the user minutes and patience.
3. Confirm with the binary's own logic (`reference/dll-and-patching.md`, "Reading a closed binary") rather
   than forum lore. davidesner's SKILL.md lists fixes that are myths for this stack (Windows 7 mode,
   disabling Steam GPU acceleration, `-no-cef-sandbox`).
4. Fix in the kit (install.sh / launcher / shim source), install, verify, then write the finding into
   the kit's `CLAUDE.md`.
5. Only then ask the user to try. Tell them exactly what to do (click X, press ⌘Q) and what you will
   watch. Watch with a background loop (`run_in_background`) on the log or process, not by polling.
   Filter the watch to events that need you: the game exiting, window size changes, crashes, the one
   metric under test (an audio underrun line). Per-battle or per-cursor lines (SetCursor, ShowCursor)
   wake you every few seconds while the user plays.

## A slow game: measure, then sample (Worms)
1. Count calls and time per frame in the shim: the D3D methods (vtable hooks on the device, textures, surfaces)
   and the Win32 calls the game makes every frame (IAT hooks: PeekMessage, GetTickCount, timeGetTime,
   QueryPerformanceCounter, Sleep...). If they add up to a few ms, the game's own code is the cost. Under Wine on
   macOS `GetThreadTimes` looks process-wide (it exceeded 100% of the game thread's time), so don't read it as
   one thread's load.
2. Sample the game thread from a shim thread: `SuspendThread`, `GetThreadContext` (Eip), `ResumeThread` about
   1000 times a second. Count Eip in 16-byte buckets, and for samples outside the exe also the first return
   address into the exe's code found on the stack (who called). Every 10 s log the top buckets as
   module+offset. Then disassemble them (`i686-w64-mingw32-objdump -d -M intel --start-address=...`) and name
   the imports with `scripts/pe/iat.py`. Sampling costs about 20% of the frame rate.
3. What it found: 85% of a Worms battle frame was one per-pixel function using x87 (`fld/fcomp/fnstsw` per pixel,
   `fldcw/fistp` in its blend path). x87 is slow under Rosetta 2, so 2001-era software renderers can be
   CPU-bound where a PC never was. A message loop spinning while it waits (thousands of PeekMessage +
   GetTickCount per frame) shows up as win32u/ntdll, with the loop's return address. Worms' 10–15 s freezes on
   the CPU's turn were of that kind and went away once frames were fast.
4. Change one thing and compare in the same scripted run: frames/s, the slowest frame, the sampler's top.

## The Mac gets hot (fanless Air) or the game slows over time
Give the first verdict from the first sample (thermal state, who loads the GPU and CPU), then refine.
No sudo needed:
- Thermal pressure: `NSProcessInfo.thermalState` (nominal/fair/serious/critical; throttling starts at
  serious).
- Real power draw on battery: `ioreg` AppleSmartBattery Voltage × Amperage (SMC PSTR under-reads).
- GPU share per app: deltas of `accumulatedGPUTime` in `ioreg -a -r -c AGXDeviceUserClient`.
- CPU per process: `ps` / `top`.
`powermetrics` needs root and on an M1 gives no temperatures, only pressure, power and frequency. If root
would help, ask for it at the start and run the command in the user's Terminal tab, where they type the
password. Die temperatures need a small IOHIDEventSystemClient tool (private API), rarely worth the time.

## Shell pitfalls (Claude's Bash tool runs zsh)
- `kill $pids` with several pids fails ("illegal pid"). Use `${=pids}` or a bash script.
- `ps … | grep pattern` matches your own `zsh -c` (its args contain the pattern). Use `ps -Ao comm`
  or `pgrep` with care.
- `pgrep -if 'Game\.exe'` also matches any process whose arguments contain the exe's path, e.g. your
  own `strings …/Game.exe`: a watcher once reported the game as started for the 2 s that command ran
  (DoW DE). Keep commands on the game's files away from running watchers, or match the Windows path
  that Wine puts first in argv (`^[a-z]:\\`), as Worms' launcher does.
- A bare `sleep N` is blocked. Use until-loops with a condition, or background tasks.
- Heredocs mangle backslashes in Windows paths and C escapes. Write source files with the Write tool.
- Wrapper scripts that `export WINEDLLOVERRIDES=…` overwrite yours. Append instead.
