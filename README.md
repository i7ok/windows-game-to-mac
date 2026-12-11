# windows-game-to-mac

A Claude Code skill for running Windows PC games on Apple Silicon Macs as native-looking `.app` bundles
with a free Wine stack (WineCX or Gcenx Wine, DXMT, GStreamer), including Windows Steam inside Wine. It
grew out of real ports:
- Northgard Battlegrounds, Dimraeth (Unity 6, Direct3D 11): work;
- Warhammer 40,000: Dawn of War - Definitive Edition (Direct3D 9): works;
- Worms World Party Remastered: works, with an in-memory speed fix;
- Three Kingdoms: Fate of the Dragon: remastered through a custom DLL;
- Test Drive Unlimited 2 and ROB RUN: stopped by SecuROM and EasyAntiCheat.

## Install

In Claude Code 2.1.275 or later:

```
/plugin install windows-game-to-mac --marketplace i7ok/windows-game-to-mac
```

Or in two steps, which works in any version:

```
/plugin marketplace add i7ok/windows-game-to-mac
/plugin install windows-game-to-mac@macdows
```

You need `git`. On a Mac it comes with the Xcode Command Line Tools: `xcode-select --install`.

To update: `/plugin marketplace update macdows`. Or turn on auto-update once:
`/plugin` → Marketplaces → macdows → Enable auto-update.

## Usage

The skill kicks in by itself when you ask something like "port game X from Windows to my Mac", "run this
Windows game on my Mac" or "clicks don't work in the game", in any language. Claude first checks whether
the game can run at all (DirectX version, engine, copy protection, Steam), then builds a kit: installer,
launcher and docs.

Kits are not in this repository: they hold Wine builds and game files. Steam games share one Windows Steam
app (kit `~/Macdows/WindowsSteam-Mac`) and each gets a small game kit; games without Steam get a
self-contained kit with their own Wine. Without them, Claude builds the kits from `reference/app-bundle.md`
and `reference/steam-in-wine.md`.

## What's inside

| Path | Contents |
|---|---|
| `SKILL.md` | Workflow, rules and a symptom → cause → fix table |
| `reference/triage.md` | Whether a game will run, and by which route (DirectX, engine, DRM, Steam) |
| `reference/stack.md` | Components: WineCX 24 (Sikarugir), Gcenx Wine 11, DXMT, GStreamer; versions and quirks |
| `reference/app-bundle.md` | How the kit and the `.app` work: installer, launcher, Wine environment, Steam watcher |
| `reference/steam-in-wine.md` | Windows Steam inside Wine: install, login, the transport error, clean shutdown |
| `reference/unity.md` | Unity games: Direct3D 11, logs, clicks and scrolling in Unity 6 (the ngfix shim) |
| `reference/input-window-quit.md` | The Mac keyboard in Wine, ⌘Q, Quit from the Dock, focus, cursor |
| `reference/dll-and-patching.md` | Changing behaviour without source code: DLL shims, byte patches |
| `reference/diagnostics.md` | Logs, Wine traces, helper tools, debugging method, shell pitfalls |
| `reference/case-studies.md` | The ports: what broke and how it was fixed |
| `scripts/win32/` | Win32 diagnostic helpers that run inside Wine: windows, focus, input, TCP tables (sources and prebuilt `.exe`) |
| `scripts/pe/` | Python tools for Windows binaries (imports, exports, call sites, string references, the exe's icon) |
| `scripts/il2cpp/` | Python tools for Unity IL2CPP games: classes, fields and methods with their code addresses, callers, disassembly |
| `scripts/mac/` | Swift tools for the macOS side without Screen Recording: which window a click reaches, the on-screen window list |
| `scripts/wine/` | Running the helpers in a game's Wine environment; the `nsiproxy.so` patch for Steam |
| `assets/ngfix/` | Input shim for Unity 6 games (clicks, scrolling, ⌘Q; optional work-area window and one-cursor mode) |
| `assets/dllproxy/` | Generator of a full forwarder for a proxy DLL, for games without a small DLL to hook into |
| `assets/dockfix/` | macOS dylib for the Dock: each game as its own app, Windows Steam shown only with a window up, its icon click and Quit handled |
| `.claude-plugin/` | Manifests of the plugin and the `macdows` marketplace |

## Updating the skill

The skill lives at the repository root: `SKILL.md` and the folders next to it. The author's working copy
is `~/Macdows/.claude/skills/windows-game-to-mac`, where it is a project skill of the `~/Macdows` folder.
After editing, commit and `git push`. The manifest has no `version` field, so every commit becomes a new
version for everyone who updates the marketplace.

Several sessions (one per game) often edit the working copy at the same time. Stage only your own hunks
(`git add -p <file>`), leave other sessions' uncommitted changes alone or commit them only with that
session's agreement, and `git pull --rebase` before pushing. Push a finding only after it was verified in
the game; until then keep it uncommitted and say so in the kit's `CLAUDE.md`. The repository is public:
no personal data, no names of the user's other files.
