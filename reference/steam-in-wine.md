# Windows Steam inside Wine

A Steamworks game (`steam_api64.dll`, `[Steamworks.NET] Initialized`, `Steam Login success`) needs a
running **Windows** Steam client logged into the user's account. Mac Steam can't serve a Windows
process. Steam Cloud saves then sync with the PC. Copying the game from the PC plus its
`appmanifest_<appid>.acf` into `steamapps/` makes Steam treat it as installed (it may still patch it).

## One Windows Steam for all games
A game reaches Steam only from inside Steam's own prefix: `steam_api` finds the client through the
prefix's registry (`HKCU\Software\Valve\Steam\ActiveProcess`) and talks to it over Windows IPC that lives
in one wineserver. So instead of a Steam inside every game app, all Steam games share one prefix:
`~/Macdows/WindowsSteam-Mac` builds `Windows Steam.app` (Wine, DXMT, dockfix, Steam, every game), and
each game gets a ~1 MB app (icon, `game.conf`, shims) whose executable only runs
`WindowsSteam --launch <its .app>`. Like a Steam shortcut on Windows, a game started while Steam is
closed starts it. Model game kit: `~/Macdows/Dimraeth-Mac` (`game.conf` with name, appid, exe, dir, args,
dlloverrides, shims; `payload/`; `game/`), installed with `WindowsSteam-Mac/add-game.sh`.
- `steam [-silent] -applaunch <appid> <args>` is the same call whether Steam runs or not: a running
  Steam gets it forwarded.
- A game started by a running Steam inherits **Steam's** environment, not its own app's. Per-game
  settings go to `HKCU\Software\Wine\AppDefaults\<exe>` and to the game folder (shims); Steam-wide env
  applies to every game and takes effect when Steam starts.
- Closing: a Steam that a game started shuts down after the last game; one the user opened stays.
- All games of one Steam run on one Wine build. Another engine needs another prefix (one more login);
  move `steamapps` over instead of downloading again.
- Steam can stop a launch to ask the user, and only the user answers: "your account is playing <game>
  on another computer" (`KickingOtherSession` in `console_log.txt`), interstitials, cloud conflicts. A
  cancel writes no line of its own: it shows as `SlowJSMethodCall Apps.CancelGameAction` (console_log)
  and, for Auto-Cloud games, `[AppID N] Starting sync (up,AC Exit,)` (cloud_log). Bound the launcher's
  wait: while the process LaunchServices started for a game app lives, clicks on its icon do nothing.
- A game behind a bootstrapper (`start_protected_game.exe` of EasyAntiCheat, other launchers) is Steam's
  "game process". When the bootstrapper exits without starting the game exe, console_log says
  `Game process removed: AppID N` and nothing else. A watcher that waits only for the game exe then
  keeps a Steam started by the game running in the background.
- Moving per-game apps over: adopt one logged-in prefix of the same engine (`install.sh --adopt`), then
  per game move `steamapps/common/<dir>` + `appmanifest_<appid>.acf`, copy `userdata/<account>/<appid>`
  (Cloud cache) and `AppData/LocalLow/<studio>/<game>`, and carry its HKCU key (Unity PlayerPrefs) with
  `reg export`/`reg import` under the same engine.
- Removing a game without Steam's window, Steam closed (done once, ROB RUN; Steam's view after its
  next start not checked): run the "Run Process On Uninstall" commands of the game's
  `install_script.vdf` with `appwine`. For EAC that is `EasyAntiCheat_EOS_Setup.exe uninstall
  <productid>`, which removes the service, its folder and its keys. Move `steamapps/common/<dir>`,
  `appmanifest_<appid>.acf` and `shadercache/<appid>` to the Trash and drop the app's line from
  `libraryfolders.vdf`. `reg delete` `HKLM\Software\Wow6432Node\Valve\Steam\Apps\<appid>` (the
  install-script flags; a reinstall then runs the script again) and `HKLM\…\Uninstall\Steam App <appid>`,
  and set `Installed=0` in `HKCU\Software\Valve\Steam\Apps\<appid>`. Leave `userdata/<account>/<appid>`:
  it is the Cloud cache, and Steam's own uninstall keeps it too.
- Verified on an M1 (Nov 2026) with two Unity games: a game click with Steam closed starts Steam
  silently and the game ~40 s later; a game started while the user's Steam window is open comes up in
  seconds; each game shows as its own app; Cloud uploads on exit; Steam closes after a game that
  started it and stays when the user opened it; an icon click on a running Steam brings its window;
  Cmd+Q in Steam closes it cleanly with the login kept. Dock → Quit (the terminate hook) is untested.
- Steamworks may write `dumps/assert_<game>.exe_*.dmp` (steamerrorreporter64.exe) soon after a game
  starts; seen with and without the shared Steam, the game runs on.
- A game that lists Steamworks Common Redistributables (`SharedDepots` 228989/228990 in its
  appmanifest) gets their install scripts on its first launch (`RunningInstallScript` in console_log,
  results in `runprocess_log.txt`, once per prefix): VC++ 2022 x86/x64 and DirectX June 2010 (DXSETUP,
  ~30 s, `regsvr32: Successfully registered DLL … XAudio2_7.dll` lines in wine.log). DXSETUP puts
  Microsoft's d3dx9_*/d3dx10/d3dx11/d3dcompiler_4x/xaudio2/xact/x3daudio DLLs over Wine's placeholders
  in system32/syswow64 of the shared prefix. Afterwards `d3dx9_43` and `d3dcompiler_43` load **native**
  (`+loaddll`), `xaudio2_7` stays builtin (WineCX). D3D9 games are fine with native d3dx9 (DoW DE).

## Install and first start
1. Silent install: `wine SteamSetup.exe /S`, then `wineserver -w`. `Steam.exe` lands in
   `C:\Program Files (x86)\Steam`.
2. `steam_dev.cfg` with `@nClientDownloadEnableHTTP2PlatformWindows 0`, because HTTP/2 downloads stall.
3. First launch: the bootstrapper downloads ~336 MB, restarts, may download ~240 MB more, then
   starts `steamwebhelper` (CEF) and shows the "Sign in to Steam" window (an `SDL_app` window, titled
   «Войти в Steam» in Russian Steam). Watch progress in `logs/bootstrap_log.txt`, or with `wtool list`
   (`BootstrapUpdateUIClass` window with progress text).
4. The user logs in (password or QR from the Steam app, Steam Guard on the phone). Then `-applaunch`
   starts the game. The next launches run with `-silent`, so Steam logs in by itself without a window.

## "Unexpected Transport Error (0x3008)" («Непредвиденная ошибка транспорта» in Russian Steam)
- Symptom: no login window. `logs/transport_client.txt` repeats `WebUITransport: Connection rejected`.
  `webhelper_js.txt` shows websocket retries 0..8, then a VGUI dialog with radio buttons appears.
- Root cause (WineCX 24): `CWebUITransport` accepts a websocket only after
  `GetExtendedTcpTable(AF_INET, TCP_TABLE_OWNER_PID_CONNECTIONS)` finds the client-side row (ESTABLISHED,
  local addr:port = peer). Its owner PID must then pass `EqualSid` + `ProcessIdToSessionId` and equal
  Steam's PID or belong to the webhelper. This Wine's `nsiproxy.so` can't read the TCP table at all, so
  every connection is "from unknown source".
- Fix: `scripts/wine/patch_nsiproxy.sh` (built into the Northgard `install.sh`). Verify with
  `scripts/win32/tcptest.exe`: it should print `ret=0`, and your own connection gets a PID after it sends data.
- Owner PIDs exist only for sockets whose fd the Windows process already holds. Wine creates sockets in
  wineserver and hands the fd over lazily, on first I/O. The webhelper sends its upgrade request right
  away, so Steam's check passes.
- The dialog's "VO: Continue Anyway" is «Только для Valve: продолжить» in Russian Steam. Picking it
  does not fix the cause; the patch does. The dialog is VGUI: no Win32 child controls, and it can't be
  captured from another process. Ask the user for a screenshot.

## Login notes
- At the login screen the CM connection is dropped about every 60 s with "Try another CM" /
  "Disconnected By Remote Host", and Steam reconnects. That is normal: login works within it.
- Wine ignores the macOS system proxy (e.g. Hiddify at 127.0.0.1:12334). Steam connects directly,
  which worked in Russia (Nov 2026). Suspect the network only if logins keep failing.
- `cef_log.txt` noise to ignore: `WSALookupServiceBegin failed`, `Failed to set crash key`,
  `gldriverquery.exe` missing SDL2.dll, `Disabling GPU acceleration: Disabled/CommandLine`.

## Closing Steam safely
- Never `kill -9` Steam while logged in: it loses the session token and the user has to log in again
  with phone approval.
- Graceful: `wine steam.exe -shutdown` (the launcher's `--stop`). Steam ignores it while a modal VGUI
  dialog is up. Before any login has happened, `WINEPREFIX=<prefix> wineserver -k` is fine. It kills
  only that prefix's processes, so other Wine sessions of the user survive.
- Close a running game gracefully from outside: post WM_CLOSE to its window
  (`scripts/win32/wclose.exe <hwnd>`; get the hwnd with `wtool list`). The watcher then shuts Steam down.
- The after-game shutdown must wait while another game's launch is pending, not only while another
  game runs. A launch that needs an update sits in `DownloadingDepots` (console_log `GameAction
  [AppID N, …]`), and Steam doesn't download while any game runs. On 2026-11-27 a second game's
  watcher closed Steam the moment that game ended and the queued launch was lost: check the other
  watchers' lock files. With `-silent` nothing shows during such an update, so tell the user (a
  notification after ~15 s in `DownloadingDepots`).

## A hung Steam UI thread (ignores -shutdown, the window won't come back)
How a second `steam.exe <args>` reaches the running client (read from steam.exe): it opens the event
`Global\Valve_SteamIPC_Class`, writes its command line to `HKLM\Software\(Wow6432Node\)Valve\Steam`
`TempAppCmdLine`, reads `SteamPID`, calls `SetEvent` and exits at once. The client's UI thread takes
the (manual-reset) event and runs the command. So `-shutdown`, showing the window and `-applaunch`
all need that thread; if it hangs, every one of them silently does nothing.
- Signs: `TempAppCmdLine` keeps the last command and the event stays signaled (`NtQueryEvent` from a
  small helper); `logs/steamui.txt` goes quiet (it normally logs `SteamUI thread frame stalled for: N
  ms` after every sleep of the Mac); `SendMessageTimeout(SMTO_ABORTIFHUNG)` to steam.exe's
  `vguiPopupWindow` fails at once. The CM connection and the web helper keep working, so menus still
  open and the user just sees a slow, half-dead UI.
- Find the blocked call: `winedbg --command "bt all" 0x<steam pid>` through `scripts/wine/appwine`
  (the pid is `HKCU\Software\Valve\Steam\ActiveProcess\pid`), then name tier0/steamui frames with
  the export table.
- Seen once (2026-11): the UI thread sat in `tier0 CThread::Join` (no timeout) on Steam's jump-list
  thread, which was inside `CoCreateInstance(CLSID_DestinationList {77F10CF0-3DB5-4966-B520-
  B7C54FD35ED6})`. Wine registers that shell32 class as `ThreadingModel=Apartment`, so COM builds it
  in a host apartment thread and waits for an RPC reply that never came. It started when Steam
  logged on again during a dark wake of the sleeping Mac (maintenance wakes every ~15 min) and
  rebuilt the jump list; the Mac slept again mid-call. Fix: delete that CLSID key (both registry
  views) in the launcher's one-time prefix tweaks. macOS has no Jump List, CoCreateInstance then
  fails at once and Steam skips it.
- Closing it: `-shutdown` and WM_QUERYENDSESSION both need the hung thread, so the only way out is
  `WINEPREFIX=<prefix> wineserver -k`. Ask the user first (it is the kill the first rule warns about)
  and copy `config/*.vdf`, `AppData/Local/Steam/local.vdf` (the refresh token) and the prefix's
  `.reg` files aside, so the login can be put back by hand. Then delete the leftover `TempAppCmdLine`
  (both views): a new Steam must not find an old `-shutdown`. The login survived this (2026-11-18).
- Let the launcher notice it (shared Windows Steam launcher, 2026-11-18): after every command it
  hands to a running Steam (Cmd+Q → `-shutdown`, the icon → show, a game icon → `-applaunch`, the
  after-game `-shutdown`), poll `reg query HKLM\Software\Valve\Steam /v TempAppCmdLine` (run `reg`
  without the dockfix `DYLD_INSERT_LIBRARIES`). A healthy client deletes the value within ~1 s
  (measured); still there after 20 s means hung. A Steam younger than 3 min gets until it is 3 min
  old: a starting client takes the command only once it is up. On a hang, ask in an osascript
  `display dialog` (`activate` first, `giving up after` 600 = no, one dialog at a time via a lock
  dir with a pid). On yes, check the value once more (only slow on a busy Mac? then leave it), back
  up the login files (keep the 3 newest), `wineserver -k`, clean the registry, and start Steam again
  for show and launch. A forced close also closes running games: say so in the dialog.
- A Steam that is closing takes no commands either, and its exit can take minutes: the Auto-Cloud
  upload of the last game's saves comes first. Telling it apart from a hang is a must. On 2026-11-27 a
  game clicked 16 s after the after-game `-shutdown` got the hang dialog, and the forced close cut the
  cloud upload (the next Steam: "Need to upload file …"). Signs of a closing Steam: a marker the
  launcher writes with every `-shutdown`, or `LogOff()` as the last session event in
  `logs/connection_log.txt` (Exit in Steam's menu; a new session starts with `Client version:`, a
  logon ends with `RecvMsgClientLogOnResponse() : processing complete`). Then wait for steam.exe to
  go (up to 3 min) and start Steam again with the game.
- Testing it without a real hang: `scripts/win32/steamui.exe suspend` freezes the client's UI thread
  (the owner of its `vguiPopupWindow`s) on a real Steam started `-silent` (no window): detected in
  21 s; `steamui.exe resume` then let Steam run the pending `-shutdown` and log off cleanly. For the
  forced close, run `scripts/win32/fakesteam.exe` in the prefix with Steam closed. It takes Steam's
  event and SteamPID and never answers, so the logged-in Steam is never killed. Measured: backup,
  kill and cleanup took 2 s, and a `-silent` restart logged on with the saved token 14 s later.
  Afterwards set `SteamPID` back to 0.
- Count processes: Steam restarts itself as lowercase `steam.exe`, so match case-insensitively.
  In zsh, `ps args | grep pattern` matches your own shell. Count with `ps -Ao comm | grep -c winetemp-<inode>`.

## Steam quits at start: "failed to initialize update status ui, or create initial window"
`src\steamexe\main.cpp (1436)` in Steam's stdout, then steam.exe exits. Nothing after the three
`Startup` lines in `logs/bootstrap_log.txt`. The bootstrapper's update-status UI object (its Init or
first-window call) gave up about 10 s after `Startup`, where a good start passes that step in under
a second. It depends on load: on 2026-11-18 it failed in 4 of 7 starts, at load averages of 15–50
(other apps busy, Spotlight on a freshly built bundle), twice with starts 1 s apart. The next start,
a minute later at load ~20, worked. Wine's desktop (`explorer.exe /desktop`) was already up for the
second try, so it is not that start-up wait. The cause inside the 10 s is not known. In the
launcher: when steam.exe exits within 90 s, no steam.exe is left and the line is in the log since
the start, try again after 20 s, 3 tries in all, then tell the user the Mac is too busy. While it
retries, keep a marker file fresh so that the "Steam is gone" waits of the game launch don't give up.

## Steam feels slow
First rule out a hung UI thread (above: `TempAppCmdLine` left over, `steamui.txt` quiet). Then the usual
causes: the web UI renders without the GPU, x86 Chromium under Rosetta, so it is slow by nature; memory
pressure (an idle Steam holds ~3 GB, mostly compressed; check `memory_pressure` and the top consumers); a
VPN or network change (reconnects in `connection_log`, CM latency); Spotlight indexing a freshly rebuilt
bundle (high load for minutes). Advice for the user: don't keep Windows Steam open idle, the game icons
start it themselves.

## Overlay
Disable `gameoverlayrenderer,gameoverlayrenderer64=d`. Its D3D11 hooks can hang games at
`GfxDevice: creating device client`. Unchecking it in Steam's settings is not enough.
