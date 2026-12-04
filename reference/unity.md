# Unity games under Wine on the Mac

## Basics
- `UnityPlayer.dll` + `<Game>_Data/`. `GameAssembly.dll` means IL2CPP (game code is native x64; no
  managed DLLs to patch). Engine version is in `Player.log` (`Initialize engine version: 6000.2.7f2`).
- Pass `-force-d3d11` (DXMT is D3D11-only). Unity 6 also probes D3D12 (`d3d12: failed to create D3D12
  device` is harmless).
- `Player.log`: `prefix/drive_c/users/<user>/AppData/LocalLow/<Company>/<Product>/Player.log` (user is
  `crossover` on WineCX). Keep the PC's `Player.log` in the kit as the reference for a healthy run. A game
  whose Steam Auto-Cloud mirrors that whole folder brings the PC's log down with the saves, and Unity
  renames it to `Player-prev.log` at the first start on the Mac (Against the Storm).
- Unity 2021 and older have no mouse-in-pointer mode: ngfix logs `patch EnableMouseInPointer: missing`,
  and its other parts (window, ⌘Q, audio) still apply.
- Videos (`VideoClip`, `.mp4`) go through Media Foundation → winegstreamer → GStreamer.framework.
  A black screen after the logos with `WindowsVideoMedia error` in the log means GStreamer is missing.
- Window size: with `RetinaMode=n` the window is sized in points (e.g. 1440×842 client on a 1440×900
  display). If a Retina-sized window shows up, pass `-screen-fullscreen 0 -screen-width W -screen-height H`.
  For a borderless window between the menu bar and the Dock see "Borderless window over the work area".
- `Curl error 35: Recv failure: Connection was reset` in Player.log means some web service (analytics)
  is unreachable. Harmless if login and cloud work. `Curl error 35: Cert verify failed. Certificate could
  not be verified (either omitted or unsupported). UnityTls error code: 7` can be the same thing: in
  Dimraeth it was a news-feed host with no DNS record, and the PC's log had `Curl error 6: Could not
  resolve host` at the same point. Compare with the PC's Player.log before chasing certificates.

## Unity 6: clicks and scroll ignored → mouse-in-pointer mode
Symptom: the game renders and the cursor moves, but UI buttons don't react, sometimes with only a click
sound. Two-finger scroll/zoom does nothing. `Player.log` has
`EnableMouseInPointer failed with the following error: …`.

Why: Unity 6's Windows player calls `if (!IsMouseInPointerEnabled()) EnableMouseInPointer(TRUE)`.
Its Input System then takes mouse buttons and the wheel from `WM_POINTERDOWN/UP/UPDATE/WHEEL` (it loads
`GetPointerType` etc. dynamically). Wine 9 (CrossOver 24) has no mouse-in-pointer mode, so the game
only gets legacy `WM_LBUTTONDOWN`. Unity even calls `SetCapture` on them, but the UI never sees a click.
Raw input itself works: registered with flags 0, delivered to the foreground process.

Fix: the **ngfix shim** (`assets/ngfix/`, deployed in Northgard as `payload/ngfix/version.dll`):
- An app-local `version.dll` (UnityPlayer imports 3 functions from VERSION.dll). 14 exports forward to
  `kernelbase`, `VerInstallFileA/W` are stubs.
- Wine loads its builtin version.dll even next to the exe. Set
  `HKCU\Software\Wine\AppDefaults\<Game>.exe\DllOverrides` `version=native,builtin` (launcher prefix tweak).
- DllMain (only in the game exe) IAT-patches UnityPlayer's `EnableMouseInPointer` → TRUE and
  `IsMouseInPointerEnabled`, plus `CreateWindowExW` and `ShowCursor`/`SetCursor` (logged; the
  one-cursor mode, see "Cursor"). It installs
  WH_GETMESSAGE + WH_CALLWNDPROC hooks on the thread that creates `UnityWndClass` or enables pointer mode.
- The message hook rewrites client mouse messages: move → `WM_POINTERUPDATE`; a press with no other
  button held → `WM_POINTERDOWN`, else UPDATE; a release of the last button → `WM_POINTERUP`, else
  UPDATE. wParam = `MAKEWPARAM(1, flags)` (INRANGE|PRIMARY|CONFIDENCE, +INCONTACT and FIRST..FIFTHBUTTON
  from MK_* state); lParam = screen coords. The wheel → `WM_POINTERWHEEL/HWHEEL`
  (`MAKEWPARAM(1, delta)`, lParam already screen). Wine's `GetPointerType` stub answers `PT_MOUSE`,
  and Unity needs nothing more for a mouse.
- The same shim handles quit keys (`reference/input-window-quit.md`). Log: `C:\users\crossover\Temp\ngfix.log`.
- To reuse it: change the exe name check in `DllMain`, check that UnityPlayer still imports VERSION.dll
  (`scripts/pe/imports.py UnityPlayer.dll | grep -i version`). If it doesn't, proxy another small DLL
  it imports that no Wine builtin loads first (verify with `+loaddll`).
- Test without the real game. A stub exe named like the game that imports `UnityPlayer.dll` (dlltool
  import lib for `UnityMain`, never called) shows whether the shim loads natively and patches the IAT.
  A harness that `#include`s ngfix.c and posts legacy messages to its own window shows the conversion.
  Only then ask the user to click.

## Borderless window over the work area
Unity's FullScreenWindow (the usual default) covers the whole screen under Wine: winemac lifts it above
the menu bar while it is active, and the menu bar still slides in over the game at the top edge
(`input-window-quit.md`). Users here prefer a borderless window between the menu bar and the Dock. ngfix
does that when built with `FIT_WORKAREA_DEFAULT=1` or run with `NGFIX_FIT_WORKAREA=1` (Dimraeth):
- It shows UnityPlayer a monitor the size of the work area through IAT hooks: `GetMonitorInfoW/A`
  (rcMonitor = rcWork, which winemac fills from NSScreen visibleFrame), `EnumDisplayMonitors` (rects),
  `EnumDisplaySettingsW/A` (modes of the monitor's size), `GetSystemMetrics` (SM_CX/CYSCREEN) and
  `GetDeviceCaps` (HORZRES/VERTRES/DESKTOP*). Check that UnityPlayer imports them.
- The launcher passes `-screen-fullscreen 1 -window-mode borderless`. Unity's own fullscreen window then
  asks for the work-area size by itself (1440×870 on a 1440×900 Air with a 30-pt menu bar and a hiding
  Dock) and renders at that size, also after the game applies its saved video settings.
- Safety net in the same shim: the window is created without frame styles, `WM_STYLECHANGING` can't add
  them back, and every move/resize is clamped to the work area with SWP_FRAMECHANGED.

Traps found on the way:
- Clamping the window alone doesn't work. In windowed mode (`-popupwindow`) and in FullScreenWindow Unity
  keeps rendering at the size it asked for (1440×900, asked again when the game applies its video
  settings). macOS squeezes that picture into the smaller window, and clicks land above their targets:
  the user sees button hitboxes below the buttons.
- Unity creates its window with a caption (`00ca0000`) and makes it WS_POPUP later. When a clamp keeps the
  old size, win32u's `set_window_pos` re-adds SWP_NOSIZE after WM_WINDOWPOSCHANGING and skips
  WM_NCCALCSIZE, so the caption's frame stays inside the WS_POPUP window (client 1434×838 at 3,59 in a
  1440×870 window): a gray band under the menu bar.
- Check with `winfo.exe <hwnd>`: the client rect must equal the window rect. In ngfix.log, `-> work area`
  lines with a size Unity didn't ask for mean a squeezed picture.

## Render size below the window (blurry, pixelated picture)
With the work-area window, anything Unity renders below the window's size is stretched over it. The
check: ngfix.log lines `window x,y WxH (flags …) -> work area` with a size smaller than the work area, and
Unity's PlayerPrefs at exit (`Screenmanager Resolution Width/Height`, `Screenmanager Fullscreen mode`: 1 =
FullScreenWindow, 3 = windowed). Those are the state at exit only: after a Warhammer Survivors run that went
windowed at 640x400 they read FullScreenWindow 1440x870. PlayerPrefs live in `HKCU\Software\<company>\<product>` (the two lines of
`<Game>_Data/app.info`) as REG_DWORD `<key>_h<hash>`, hash = djb2 with xor over the UTF-8 key
(`h = 5381; h = (h * 33) ^ byte`). ngfix's option 5 writes the work area's size there at every start,
before Unity reads them:
- Unity's windowed size (`Screenmanager Resolution Window Width/Height`), always. `Screen.fullScreen =
  false` and Alt+Enter switch to windowed mode at a size of Unity's choosing: the saved windowed size, or
  the PlayerSettings default (640x400 in Warhammer Survivors); Northgard, with nothing saved, went to
  1280x800 on a 1440x870 work area. With the work area written, Alt+Enter kept 1440x870, and the
  player's next run stayed sharp.
- The game's own saved size (`-DSAVED_RESOLUTION_X/_Y`), for a game script that calls
  `Screen.SetResolution` from its own PlayerPrefs at every start (Warhammer Survivors' `SetupGraphics`:
  `VS_SavedResolutionX/Y`, else `Screen.currentResolution`, which stayed 640x400 under Wine). Unity's
  `-screen-width/-height` lose against such a script.
- Unity caps a FullScreenWindow resolution at the monitor's size, here the work area: 2880x1740 asked
  became 1440x870. A Retina-sized render isn't possible this way; DXMT's MetalFX upscale (ngfix option 6,
  untested in a game) is the other road.

Who changes the resolution, in an IL2CPP game: `callers.py … '^UnityEngine\.Screen::(SetResolution|set_fullScreen)$'`
(direct calls), then `refs.py … icall 'UnityEngine.Screen::set_fullScreen(System.Boolean)'`. Small icall
wrappers are inlined, so a caller shows up only by the icall's name string. The key names a script reads
are string literals: `dis.py` decodes the metadata-usage slots (`= "VS_SavedResolutionX"`). A method used
as a delegate or a signal handler has no direct callers; `refs.py … method NAME` finds the code that takes
its MethodInfo (Warhammer Survivors 2.1.9: `PlayerOptions::FullScreenChanged`, subscribed in
`PlayerOptions::Initialize`, applies the save's `"Fullscreen": false` when a run starts). A save from the
player's PC can carry options that only show up on the Mac this way.

## Sound crackles (FMOD through WASAPI)
Unity's FMOD plays through WASAPI in shared mode and polls (no event): FMOD asked for a 40 ms buffer, 48
kHz, 2 ch, 16-bit. Under Rosetta its feeder thread sometimes refills 100-190 ms late (scene changes,
crowded fights), Wine's coreaudio driver then plays silence, heard as crackling or stutter; the macOS log
(`/usr/bin/log show … 'eventMessage CONTAINS[c] "overload"'`; zsh's builtin `log` is something else)
shows no CoreAudio overload while it happens. ngfix option 7 (`-DAUDIO_MIN_MS_DEFAULT=200`) raises the
shared-mode buffer in IAudioClient::Initialize: 100 ms still ran dry 5 times in 14 minutes, 200 ms 3 times
in 13.5 hours (at loads), with 0.2 s more latency. `NGFIX_AUDIO_STATS=1` logs every 15 s how full the
buffer was, how often it ran empty, the longest gap between the game's writes and the peak level (full-
scale samples mean clipping in the game's mix). Per-app volume tools on the Mac (process taps, an
aggregate device: MacMixer, SoundSource) sit after Wine in the chain; if a noise stays while the stats are
clean, test once without them.

## Cursor
Northgard draws its own cursor in battle and calls `ShowCursor(0)` (count -1). Wine passes the hide to
the Mac driver (`trace+cursor`: `setting cursor with cursor_name (null)`). A "second system cursor" was
reported once before the input fixes and was gone afterwards. If it comes back, compare ngfix.log's
ShowCursor/SetCursor lines with a `trace+cursor` run while the user reproduces it.

When the user wants only the Mac cursor (the game's arrow lags behind the mouse), use ngfix's one-cursor
mode (`input-window-quit.md`, "Cursor") and switch the game's arrow off inside the game:
- Find it with `scripts/il2cpp`: `meta.py GAME_DIR symbols syms.txt`, then `callers.py GAME_DIR syms.txt
  '^UnityEngine\.Cursor::set_visible$'` names the MonoBehaviours that hide the system cursor, `meta.py
  GAME_DIR find <Class>` lists their fields and methods, `dis.py` shows what each method does with which
  field. Northgard (2026-11): `Core.Scripts.UI.Cursor.UICursor` in UI.dll. Awake hides the system cursor,
  OnPoint moves a RectTransform to the mouse, `_cursorImage` (a UGUI Image) is the arrow, and the dragged
  villager or charm are other child objects. The game only swaps that Image's sprite, never its `enabled`.
- Build ngfix with `-DSYSTEM_CURSOR_DEFAULT=1 -DGAME_CURSOR_NAMESPACE=\"…\" -DGAME_CURSOR_CLASS=\"…\"
  -DGAME_CURSOR_IMAGE=\"…\"`. On every `ShowCursor(FALSE)` from UnityPlayer (inside the cursor's Awake) it
  calls `Object.FindObjectsByType(Type, FindObjectsInactive.Include, FindObjectsSortMode.None)` and
  `Behaviour.set_enabled(false)` on each object's Image. If nothing is found yet, it retries on a thread
  timer for 5 s. A check 10 s after the window appears logs `game cursor: … at +0x50` and `lookups ok`, so a
  game update that renames the class shows up at once.
- The IL2CPP API from a shim. GameAssembly.dll exports `il2cpp_*` (`scripts/pe/exports.py`). Call it only
  on Unity's main thread, which is also the window thread (the message hook, a thread timer, the
  ShowCursor hook). Check `il2cpp_thread_current()` first. Find classes by trying `il2cpp_class_from_name`
  on every assembly's image. Get the `System.Type` object with
  `il2cpp_type_get_object(il2cpp_class_get_type(klass))`. Pass value-type arguments by pointer (an
  `INT32` enum, a 1-byte bool). Always pass `&exc` to `il2cpp_runtime_invoke` (an exception otherwise
  unwinds through the shim). Array elements start at +32 (header, bounds, length). Pick overloads by
  name, parameter count and `!il2cpp_method_is_generic`.
- Stripping: a Unity API the game never uses may be missing from the build. `meta.py … find
  '^UnityEngine\.Object$'` shows which overloads have code ("no code" = stripped or generic).
