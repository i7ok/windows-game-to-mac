/* ngfix: input and window fixes for Unity 6 games under Wine on macOS.
 *
 * Loaded into the game as an app-local version.dll (UnityPlayer.dll imports VERSION.dll); the
 * real version functions are forwarded to kernelbase by version.def.
 *
 * 1. Clicks. Unity 6 calls EnableMouseInPointer(TRUE) and its Input System then takes mouse
 *    buttons from WM_POINTER* messages only. Wine 9 (CrossOver 24) has no mouse-in-pointer mode,
 *    so the game gets legacy WM_LBUTTONDOWN etc. and ignores them. We report the mode as on and
 *    rewrite the legacy client-area mouse messages into WM_POINTERDOWN/UP/UPDATE (and the wheel,
 *    i.e. two-finger trackpad scrolling, into WM_POINTERWHEEL/HWHEEL), the way Windows sends
 *    them. Wine's GetPointerType() already answers PT_MOUSE.
 * 2. Command+Q. This (CrossOver) Mac driver maps Command to Alt, so the game just gets Alt+Q;
 *    we close the window instead. Q is matched by scan code, so any keyboard layout works. Option
 *    is not Alt unless OptionIsAlt is set. Quit from the Dock reaches the game as
 *    WM_QUERYENDSESSION, which we also turn into a normal close.
 * 3. Window (optional, FIT_WORKAREA_DEFAULT / NGFIX_FIT_WORKAREA). A window covering the whole screen
 *    is "fullscreen" for winemac: lifted above the menu bar while active, yet the menu bar still
 *    slides in at the top edge. This gives the game a borderless window over the work area instead
 *    (below the menu bar, above the Dock), like a normal Mac window. Unity sizes its back buffer from
 *    the monitor (FullScreenWindow) or from the resolution it asked for (windowed), so merely
 *    shrinking its window gives a scaled picture with clicks landing above their targets (button
 *    hitboxes below the buttons). So UnityPlayer is shown a
 *    monitor the size of the work area (GetMonitorInfo's rcWork, which winemac fills from NSScreen
 *    visibleFrame): rcMonitor = rcWork, EnumDisplayMonitors' rects, display modes of the monitor's
 *    size and SM_CX/CYSCREEN all become the work area. With -screen-fullscreen 1 -window-mode
 *    borderless (launcher) Unity's own fullscreen window then covers exactly the work area.
 *    Safety net: Unity's top-level window is created without frame styles, WM_STYLECHANGING can't
 *    add them back, and every move/resize is clamped to the work area. Unity creates the window with
 *    a caption and makes it WS_POPUP later, and Wine skips WM_NCCALCSIZE when a clamped move keeps the
 *    old size; that once left the caption's frame (3 px sides, 29 px top: a gray band) inside a
 *    WS_POPUP window, so every clamp sets SWP_FRAMECHANGED. Windowed mode keeps the work area's size
 *    through Unity's saved windowed size (see 5.).
 *    NGFIX_FIT_WORKAREA=1 or =0 in the environment overrides the build's FIT_WORKAREA_DEFAULT.
 * 4. One cursor, the Mac's (optional, SYSTEM_CURSOR_DEFAULT / NGFIX_SYSTEM_CURSOR). A game that draws
 *    its own cursor hides the system one (Cursor.visible = false, i.e. ShowCursor(FALSE)) and draws an
 *    arrow that follows the mouse a frame or more behind it. In this mode the Mac cursor stays: Unity's
 *    ShowCursor only counts, and a cursor Unity sets that isn't one of Windows' standard ones (winemac
 *    shows those as the native macOS cursors) becomes the standard arrow. If the game's arrow is a UI
 *    Image held by an IL2CPP MonoBehaviour, name them in GAME_CURSOR_NAMESPACE/CLASS/IMAGE: whenever the
 *    game hides the cursor, that Image of every such object is switched off through the IL2CPP API that
 *    GameAssembly.dll exports (Object.FindObjectsByType, Behaviour.enabled = false), on the game's main
 *    thread, and 10 s after the window appears the lookups are checked once (ngfix.log). Find the class
 *    with scripts/il2cpp (callers.py of UnityEngine.Cursor::set_visible, then dis.py) and make sure the
 *    game never re-enables that Image. Northgard Battlegrounds: -DGAME_CURSOR_NAMESPACE=\"Core.Scripts.UI.Cursor\"
 *    -DGAME_CURSOR_CLASS=\"UICursor\" -DGAME_CURSOR_IMAGE=\"_cursorImage\" (it only swaps that Image's
 *    sprite; the villager or charm being dragged are other objects and still follow the mouse).
 *    NGFIX_SYSTEM_CURSOR=1 or =0 in the environment overrides the build's SYSTEM_CURSOR_DEFAULT.
 * 5. Saved resolution (with the work-area window; NGFIX_SAVED_RESOLUTION=0 turns it off). ngfix writes the
 *    work area's size into PlayerPrefs at start, before Unity reads them, so nothing renders below the
 *    window's size and gets stretched over it:
 *    - Unity's windowed size ("Screenmanager Resolution Window Width/Height"), always. Screen.fullScreen =
 *      false and Alt+Enter switch to windowed mode at a size of Unity's choosing, not the window's:
 *      Warhammer Survivors 2.1.9 applies its saved "Fullscreen" option (false in a save from another PC)
 *      when a run starts and went to 640x400 (its PlayerSettings default, the saved windowed size);
 *      Northgard went to 1280x800 on Alt+Enter. With the work area written there, Alt+Enter kept
 *      1440x870 (Unity saved Screenmanager Resolution 1440x870 in windowed mode at exit).
 *    - The game's own saved size (optional, SAVED_RESOLUTION_X/_Y), for a game that sets its resolution
 *      from its PlayerPrefs at every start: Warhammer Survivors' SetupGraphics calls
 *      Screen.SetResolution(VS_SavedResolutionX/Y, or Screen.currentResolution without them), and under
 *      Wine that kept 640x400. Unity's own "-screen-width/-height" didn't change that (the script sets the
 *      size again).
 *    PlayerPrefs live in HKCU\Software\<company>\<product>, read from <exe>_Data\app.info (PLAYERPREFS_KEY
 *    names the subkey instead); ngfix adds Unity's "_h<djb2-xor hash>" suffix itself. Unity caps a
 *    FullScreenWindow resolution at the monitor's size (here the work area): 2880x1740 asked became
 *    1440x870, so a Retina-sized render is not possible this way.
 * 6. MetalFX (optional, METALFX_DEFAULT / NGFIX_METALFX). DXMT upscales its swapchain with MetalFX
 *    (spatial, x d3d11.metalSpatialUpscaleFactor, default 2) when DXMT_METALFX_SPATIAL_SWAPCHAIN=1 is in the
 *    environment; it reads that with GetEnvironmentVariableW when the swapchain is created. Set Steam-wide
 *    it would reach every game, so ngfix sets it in this game's process only. The game renders the
 *    window's size (points with RetinaMode off), MetalFX fills the pixels of a Retina screen.
 *    NGFIX_METALFX=1 or =0 in the environment overrides the build's METALFX_DEFAULT.
 * 7. Audio buffer (optional, AUDIO_MIN_MS_DEFAULT / NGFIX_AUDIO_MS, AUDIO_STATS_DEFAULT / NGFIX_AUDIO_STATS).
 *    Unity's FMOD plays through WASAPI in shared mode; Wine's coreaudio driver plays silence whenever the
 *    buffer runs dry, which the user hears as crackling. On macOS the CoreAudio side stays on time (no
 *    overload in the system log), so the gaps come from the game's FMOD feeder thread refilling late under
 *    Rosetta. UnityPlayer creates the device enumerator through its CoCreateInstance import; ngfix then
 *    hooks IAudioClient::Initialize in mmdevapi's vtable (one vtable for every IAudioClient): it logs what
 *    FMOD asks for and raises a shared-mode buffer to AUDIO_MIN_MS (more slack, that much more latency).
 *    With AUDIO_STATS a thread samples GetCurrentPadding every 2 ms and logs every 15 s how full the buffer
 *    was and how often it ran empty.
 *    NGFIX_AUDIO_MS=<ms> and NGFIX_AUDIO_STATS=1 or =0 in the environment override the build's defaults.
 *
 * Only active in GAME_EXE (UnityCrashHandler64.exe sits in the same folder).
 * Wine loads its builtin version.dll even when one sits next to the exe, so the launcher sets
 * HKCU\Software\Wine\AppDefaults\<GAME_EXE>\DllOverrides version=native,builtin.
 * Log: %TEMP%\ngfix.log (C:\users\crossover\Temp in a WineCX prefix).
 *
 * Template from the Northgard Battlegrounds port; the window part comes from the Dimraeth port, where it
 * is always on. For another game: set GAME_EXE (or -DGAME_EXE=L\"...\"), check that its
 * UnityPlayer.dll still imports VERSION.dll, for the window the display functions patched in
 * install(), for the cursor ShowCursor/SetCursor (scripts/pe/imports.py; no other module of the
 * game may call them), and for the audio buffer ole32!CoCreateInstance. build.sh links gdi32 for
 * GetDeviceCaps and the cursor checks.
 */
#define COBJMACROS
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <mmreg.h>

#ifndef GAME_EXE
#define GAME_EXE L"Northgard Battlegrounds.exe"
#endif
#ifndef FIT_WORKAREA_DEFAULT
#define FIT_WORKAREA_DEFAULT 0   /* 1: borderless window over the work area (see 3.) */
#endif
#ifndef SYSTEM_CURSOR_DEFAULT
#define SYSTEM_CURSOR_DEFAULT 0  /* 1: only the Mac cursor (see 4.) */
#endif
/* the game's own cursor (see 4.): its MonoBehaviour and the field holding its arrow Image; "" = none */
#ifndef GAME_CURSOR_NAMESPACE
#define GAME_CURSOR_NAMESPACE ""
#endif
#ifndef GAME_CURSOR_CLASS
#define GAME_CURSOR_CLASS ""
#endif
#ifndef GAME_CURSOR_IMAGE
#define GAME_CURSOR_IMAGE ""
#endif
/* saved resolution (see 5.): HKCU subkey of the PlayerPrefs ("" = from app.info), the game's own
   width/height keys ("" = none) */
#ifndef PLAYERPREFS_KEY
#define PLAYERPREFS_KEY L""
#endif
#ifndef SAVED_RESOLUTION_X
#define SAVED_RESOLUTION_X ""
#endif
#ifndef SAVED_RESOLUTION_Y
#define SAVED_RESOLUTION_Y ""
#endif
#ifndef METALFX_DEFAULT
#define METALFX_DEFAULT 0        /* 1: DXMT's MetalFX upscaling for this game only (see 6.) */
#endif
#ifndef AUDIO_MIN_MS_DEFAULT
#define AUDIO_MIN_MS_DEFAULT 0   /* >0: shared-mode audio buffers at least this many ms (see 7.) */
#endif
#ifndef AUDIO_STATS_DEFAULT
#define AUDIO_STATS_DEFAULT 0    /* 1: log how full the audio buffer was, every 15 s (see 7.) */
#endif

#define MOUSE_POINTER_ID 1
#define MK_ANY_BUTTON (MK_LBUTTON | MK_RBUTTON | MK_MBUTTON | MK_XBUTTON1 | MK_XBUTTON2)
#define SCAN_Q 0x10
#define FRAME_STYLES (WS_CAPTION | WS_THICKFRAME | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX)

static BOOL pointer_mode;
static DWORD hooked_threads[8];
static int hooked_count;
static LONG converted, wheel_converted, cursor_calls_logged;
static BOOL fit_workarea = FIT_WORKAREA_DEFAULT;
static HWND fit_hwnd;
static WNDPROC fit_prev_proc;
static LONG fits_logged;
static BOOL system_cursor = SYSTEM_CURSOR_DEFAULT;
static BOOL saved_resolution = TRUE;
static BOOL metalfx = METALFX_DEFAULT;
static int audio_min_ms = AUDIO_MIN_MS_DEFAULT;
static BOOL audio_stats = AUDIO_STATS_DEFAULT;

static void log_line(const char *fmt, ...)
{
    WCHAR path[MAX_PATH];
    char buf[512];
    va_list args;
    FILE *f;
    SYSTEMTIME st;

    GetTempPathW(MAX_PATH - 16, path);
    lstrcatW(path, L"ngfix.log");
    if (!(f = _wfopen(path, L"a"))) return;
    GetLocalTime(&st);
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    fprintf(f, "%02d:%02d:%02d.%03d [%04lx] %s\n", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
            GetCurrentThreadId(), buf);
    fclose(f);
}

static UINT pointer_flags(WPARAM mk)
{
    UINT flags = POINTER_MESSAGE_FLAG_INRANGE | POINTER_MESSAGE_FLAG_PRIMARY | POINTER_MESSAGE_FLAG_CONFIDENCE;
    if (mk & MK_LBUTTON) flags |= POINTER_MESSAGE_FLAG_FIRSTBUTTON;
    if (mk & MK_RBUTTON) flags |= POINTER_MESSAGE_FLAG_SECONDBUTTON;
    if (mk & MK_MBUTTON) flags |= POINTER_MESSAGE_FLAG_THIRDBUTTON;
    if (mk & MK_XBUTTON1) flags |= POINTER_MESSAGE_FLAG_FOURTHBUTTON;
    if (mk & MK_XBUTTON2) flags |= POINTER_MESSAGE_FLAG_FIFTHBUTTON;
    if (mk & MK_ANY_BUTTON) flags |= POINTER_MESSAGE_FLAG_INCONTACT;
    return flags;
}

/* WM_*BUTTON* bit of the button a legacy message is about */
static WPARAM message_button(UINT msg, WPARAM wp)
{
    switch (msg)
    {
    case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK: return MK_LBUTTON;
    case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_RBUTTONDBLCLK: return MK_RBUTTON;
    case WM_MBUTTONDOWN: case WM_MBUTTONUP: case WM_MBUTTONDBLCLK: return MK_MBUTTON;
    case WM_XBUTTONDOWN: case WM_XBUTTONUP: case WM_XBUTTONDBLCLK:
        return HIWORD(wp) == XBUTTON1 ? MK_XBUTTON1 : MK_XBUTTON2;
    }
    return 0;
}

static void to_pointer_message(MSG *msg)
{
    WPARAM mk = msg->wParam & MK_ANY_BUTTON, button;
    POINT pt = { (short)LOWORD(msg->lParam), (short)HIWORD(msg->lParam) };
    UINT new_msg;

    switch (msg->message)
    {
    case WM_MOUSEMOVE:
        new_msg = WM_POINTERUPDATE;
        break;
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN: case WM_XBUTTONDOWN:
    case WM_LBUTTONDBLCLK: case WM_RBUTTONDBLCLK: case WM_MBUTTONDBLCLK: case WM_XBUTTONDBLCLK:
        /* a press is POINTERDOWN only when no other button was already held */
        button = message_button(msg->message, msg->wParam);
        new_msg = (mk & ~button) ? WM_POINTERUPDATE : WM_POINTERDOWN;
        break;
    case WM_LBUTTONUP: case WM_RBUTTONUP: case WM_MBUTTONUP: case WM_XBUTTONUP:
        new_msg = mk ? WM_POINTERUPDATE : WM_POINTERUP;
        break;
    default:
        return;
    }
    ClientToScreen(msg->hwnd, &pt);
    msg->message = new_msg;
    msg->wParam = MAKEWPARAM(MOUSE_POINTER_ID, pointer_flags(mk));
    msg->lParam = MAKELPARAM(pt.x, pt.y);
    if (InterlockedIncrement(&converted) == 1) log_line("first mouse message converted to WM_POINTER");
}

/* WM_MOUSEWHEEL/HWHEEL carry screen coordinates already; only the wParam layout changes */
static void to_pointer_wheel(MSG *msg)
{
    msg->message = msg->message == WM_MOUSEWHEEL ? WM_POINTERWHEEL : WM_POINTERHWHEEL;
    msg->wParam = MAKEWPARAM(MOUSE_POINTER_ID, HIWORD(msg->wParam));
    if (InterlockedIncrement(&wheel_converted) == 1) log_line("first wheel message converted to WM_POINTERWHEEL");
}

/* Command arrives as Alt (WM_SYSKEYDOWN with the context bit); accept the Windows key too */
static BOOL command_down(const MSG *msg)
{
    return (msg->lParam & (1 << 29)) || GetAsyncKeyState(VK_MENU) < 0 ||
           (GetAsyncKeyState(VK_LWIN) | GetAsyncKeyState(VK_RWIN)) < 0;
}

static void close_game_window(HWND hwnd, const char *why)
{
    HWND top = GetAncestor(hwnd, GA_ROOT);
    log_line("%s: closing window %p", why, (void *)(top ? top : hwnd));
    PostMessageW(top ? top : hwnd, WM_CLOSE, 0, 0);
}

/* --- 4. one cursor, the Mac's ----------------------------------------------------------------------
 * The game's arrow is reached through the IL2CPP API of GameAssembly.dll, only on the game's main thread
 * (Unity's scripting thread, which also owns the window and calls ShowCursor/SetCursor). */
static struct
{
    BOOL done, ok;                /* lookups finished; and they worked */
    void *(*domain_get)(void);
    void **(*domain_get_assemblies)(void *domain, size_t *count);
    void *(*assembly_get_image)(void *assembly);
    void *(*class_from_name)(void *image, const char *ns, const char *name);
    void *(*class_get_field_from_name)(void *klass, const char *name);
    size_t (*field_get_offset)(void *field);
    void *(*class_get_methods)(void *klass, void **iter);
    const char *(*method_get_name)(void *method);
    UINT32 (*method_get_param_count)(void *method);
    BYTE (*method_is_generic)(void *method);
    void *(*class_get_method_from_name)(void *klass, const char *name, int argc);
    void *(*class_get_type)(void *klass);
    void *(*type_get_object)(void *type);
    void *(*runtime_invoke)(void *method, void *obj, void **args, void **exc);
    UINT32 (*array_length)(void *array);
    void *(*thread_current)(void);
    void *cursor_class;           /* GAME_CURSOR_NAMESPACE.GAME_CURSOR_CLASS */
    size_t image_offset;          /* its GAME_CURSOR_IMAGE field */
    void *find_objects;           /* UnityEngine.Object.FindObjectsByType(Type, FindObjectsInactive, FindObjectsSortMode) */
    void *set_enabled;            /* UnityEngine.Behaviour.set_enabled(bool) */
} il2;

static void *il2cpp_find_class(const char *ns, const char *name)
{
    size_t i, count = 0;
    void **assemblies = il2.domain_get_assemblies(il2.domain_get(), &count);

    for (i = 0; assemblies && i < count; i++)
    {
        void *klass = il2.class_from_name(il2.assembly_get_image(assemblies[i]), ns, name);
        if (klass) return klass;
    }
    return NULL;
}

/* TRUE once the game's cursor class and the two Unity methods are known; FALSE also while it's too early */
static BOOL il2cpp_ready(void)
{
    HMODULE ga;
    void *object_class, *behaviour_class, *field, *method, *iter = NULL;

    if (il2.done) return il2.ok;
    if (!(ga = GetModuleHandleW(L"GameAssembly.dll"))) return FALSE;
    if (!il2.thread_current)
    {
#define API(f) (il2.f = (void *)GetProcAddress(ga, "il2cpp_" #f))
        if (!API(domain_get) || !API(domain_get_assemblies) || !API(assembly_get_image) || !API(class_from_name) ||
            !API(class_get_field_from_name) || !API(field_get_offset) || !API(class_get_methods) ||
            !API(method_get_name) || !API(method_get_param_count) || !API(method_is_generic) ||
            !API(class_get_method_from_name) || !API(class_get_type) || !API(type_get_object) ||
            !API(runtime_invoke) || !API(array_length) || !API(thread_current))
        {
            log_line("game cursor: GameAssembly.dll lacks the il2cpp API, the game's arrow stays");
            il2.done = TRUE;
            il2.thread_current = NULL;
            return FALSE;
        }
#undef API
    }
    if (!il2.thread_current()) return FALSE;   /* not on a scripting thread (or scripting not up yet) */
    il2.done = TRUE;

    object_class = il2cpp_find_class("UnityEngine", "Object");
    behaviour_class = il2cpp_find_class("UnityEngine", "Behaviour");
    il2.cursor_class = il2cpp_find_class(GAME_CURSOR_NAMESPACE, GAME_CURSOR_CLASS);
    field = il2.cursor_class ? il2.class_get_field_from_name(il2.cursor_class, GAME_CURSOR_IMAGE) : NULL;
    while (object_class && (method = il2.class_get_methods(object_class, &iter)))
        if (!strcmp(il2.method_get_name(method), "FindObjectsByType") && il2.method_get_param_count(method) == 3 &&
            !il2.method_is_generic(method))
            il2.find_objects = method;
    il2.set_enabled = behaviour_class ? il2.class_get_method_from_name(behaviour_class, "set_enabled", 1) : NULL;
    if (!field || !il2.find_objects || !il2.set_enabled)
    {
        log_line("game cursor: lookups failed (%s.%s.%s: %s, FindObjectsByType: %s, Behaviour.set_enabled: %s), "
                 "the game's arrow stays", GAME_CURSOR_NAMESPACE, GAME_CURSOR_CLASS, GAME_CURSOR_IMAGE,
                 field ? "ok" : "missing", il2.find_objects ? "ok" : "missing", il2.set_enabled ? "ok" : "missing");
        return FALSE;
    }
    il2.image_offset = il2.field_get_offset(field);
    log_line("game cursor: %s.%s.%s at +0x%lx", GAME_CURSOR_NAMESPACE, GAME_CURSOR_CLASS, GAME_CURSOR_IMAGE,
             (unsigned long)il2.image_offset);
    return il2.ok = TRUE;
}

/* switch the arrow Image of every game cursor off: how many, or -1 when not possible (yet) */
static int hide_game_cursor(void)
{
    INT32 include_inactive = 1, sort_none = 0;   /* FindObjectsInactive.Include, FindObjectsSortMode.None */
    BYTE disabled = 0;
    void *args[3], *exc = NULL, *found;
    UINT32 i, count;
    int hidden = 0;

    if (!il2cpp_ready()) return -1;
    args[0] = il2.type_get_object(il2.class_get_type(il2.cursor_class));
    args[1] = &include_inactive;
    args[2] = &sort_none;
    found = il2.runtime_invoke(il2.find_objects, NULL, args, &exc);
    if (exc || !found) return -1;
    count = il2.array_length(found);
    for (i = 0; i < count; i++)
    {
        /* Il2CppArray: object header, bounds, length, then the elements */
        BYTE *cursor = ((BYTE **)((BYTE *)found + 4 * sizeof(void *)))[i];
        void *image = cursor ? *(void **)(cursor + il2.image_offset) : NULL;
        if (!image) continue;
        exc = NULL;
        args[0] = &disabled;
        il2.runtime_invoke(il2.set_enabled, image, args, &exc);
        if (!exc) hidden++;
    }
    return hidden;
}

static UINT_PTR cursor_timer;      /* the main thread's timer: the check after start, then retries */
static BOOL cursor_checked;        /* that check ran */
static DWORD cursor_retry_until;   /* GetTickCount() limit of the retries; 0 = none */
static LONG cursor_hides_logged;

static void set_cursor_timer(UINT ms)
{
    if (cursor_timer) KillTimer(NULL, cursor_timer);
    cursor_timer = ms ? SetTimer(NULL, 0, ms, NULL) : 0;
}

/* the game hid the system cursor (UICursor.Awake): switch its own arrow off, now or in the next seconds */
static void switch_off_game_cursor(void)
{
    int n;

    if (!GAME_CURSOR_CLASS[0]) return;   /* no game cursor class configured: the Mac cursor alone */
    n = hide_game_cursor();
    if (n > 0)
    {
        if (InterlockedIncrement(&cursor_hides_logged) <= 20) log_line("game cursor: %d arrow(s) switched off", n);
        return;
    }
    if (il2.done && !il2.ok) return;
    cursor_retry_until = (GetTickCount() + 5000) | 1;
    set_cursor_timer(100);
}

static void cursor_timer_fired(void)
{
    int n;

    if (!cursor_checked)
    {
        cursor_checked = TRUE;
        n = hide_game_cursor();
        if (n > 0) log_line("game cursor: check after start: %d arrow(s) switched off", n);
        else if (!n) log_line("game cursor: check after start: lookups ok, no %s in this scene", GAME_CURSOR_CLASS);
        else if (il2.ok) log_line("game cursor: check after start: FindObjectsByType failed");
        else if (!il2.done) log_line("game cursor: check after start: scripting not reachable yet");
        if (!cursor_retry_until)
        {
            set_cursor_timer(0);
            return;
        }
    }
    if (cursor_retry_until)
    {
        n = hide_game_cursor();
        if (n > 0 || (il2.done && !il2.ok) || (LONG)(GetTickCount() - cursor_retry_until) >= 0)
        {
            if (n > 0) log_line("game cursor: %d arrow(s) switched off (retry)", n);
            else log_line("game cursor: no %s found to switch off", GAME_CURSOR_CLASS);
            cursor_retry_until = 0;
            set_cursor_timer(0);
        }
    }
}

static int (WINAPI *real_ShowCursor)(BOOL);
static HCURSOR (WINAPI *real_SetCursor)(HCURSOR);
static LONG unity_show_count;   /* ShowCursor's display count as Unity sees it (one cursor mode) */
static HCURSOR arrow_cursor;

static int WINAPI fake_ShowCursor(BOOL show)
{
    int count;

    if (!system_cursor) count = real_ShowCursor(show);
    else count = show ? ++unity_show_count : --unity_show_count;   /* the Mac cursor never hides */
    if (InterlockedIncrement(&cursor_calls_logged) <= 40)
        log_line("ShowCursor(%d) -> %d%s", show, count, system_cursor ? " (Mac cursor kept)" : "");
    if (system_cursor && !show) switch_off_game_cursor();
    return count;
}

/* one of Windows' standard cursors (user32's resources): winemac shows those as the macOS cursors */
static BOOL standard_cursor(HCURSOR cursor, char *what, size_t size)
{
    ICONINFOEXW info;
    const WCHAR *file;
    BOOL ret;

    if (!cursor)
    {
        snprintf(what, size, "none");
        return FALSE;
    }
    memset(&info, 0, sizeof(info));
    info.cbSize = sizeof(info);
    if (!GetIconInfoExW(cursor, &info))
    {
        snprintf(what, size, "unknown");
        return FALSE;
    }
    file = wcsrchr(info.szModName, '\\');
    file = file ? file + 1 : info.szModName;
    ret = info.wResID && !lstrcmpiW(file, L"user32.dll");
    if (ret) snprintf(what, size, "user32 cursor %u", info.wResID);
    else
    {
        BITMAP bm;
        memset(&bm, 0, sizeof(bm));
        GetObjectW(info.hbmColor ? info.hbmColor : info.hbmMask, sizeof(bm), &bm);
        snprintf(what, size, "custom %ldx%ld, hotspot %lu,%lu", bm.bmWidth, bm.bmHeight, info.xHotspot, info.yHotspot);
    }
    if (info.hbmMask) DeleteObject(info.hbmMask);
    if (info.hbmColor) DeleteObject(info.hbmColor);
    return ret;
}

static HCURSOR WINAPI fake_SetCursor(HCURSOR cursor)
{
    static HCURSOR last = (HCURSOR)-1, last_use;

    if (cursor != last)   /* Unity sets the cursor on every WM_SETCURSOR: look at each new one once */
    {
        char what[80];
        BOOL standard = standard_cursor(cursor, what, sizeof(what));
        last = last_use = cursor;
        if (system_cursor && !standard)
        {
            if (!arrow_cursor) arrow_cursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
            last_use = arrow_cursor;
        }
        if (InterlockedIncrement(&cursor_calls_logged) <= 40)
            log_line("SetCursor(%p): %s%s", (void *)cursor, what, last_use != cursor ? " -> standard arrow" : "");
    }
    return real_SetCursor(last_use);
}

static LRESULT CALLBACK get_msg_proc(int code, WPARAM wp, LPARAM lp)
{
    MSG *msg = (MSG *)lp;

    if (code == HC_ACTION && msg)
    {
        if (pointer_mode && (msg->message == WM_MOUSEWHEEL || msg->message == WM_MOUSEHWHEEL))
            to_pointer_wheel(msg);
        else if (pointer_mode && msg->message >= WM_MOUSEMOVE && msg->message <= WM_XBUTTONDBLCLK)
            to_pointer_message(msg);
        else if ((msg->message == WM_KEYDOWN || msg->message == WM_SYSKEYDOWN) && wp == PM_REMOVE)
        {
            UINT scan = (msg->lParam >> 16) & 0xff;
            if ((scan == SCAN_Q || msg->wParam == 'Q') && command_down(msg))
            {
                close_game_window(msg->hwnd, "Command+Q");
                msg->message = WM_NULL;
            }
        }
        else if (msg->message == WM_TIMER && !msg->hwnd && cursor_timer && msg->wParam == cursor_timer)
        {
            if (wp == PM_REMOVE) cursor_timer_fired();
            msg->message = WM_NULL;
        }
    }
    return CallNextHookEx(NULL, code, wp, lp);
}

/* sent messages: Quit from the Dock (or Wine's own quit) asks with WM_QUERYENDSESSION */
static LRESULT CALLBACK call_wnd_proc(int code, WPARAM wp, LPARAM lp)
{
    CWPSTRUCT *cwp = (CWPSTRUCT *)lp;

    if (code == HC_ACTION && cwp && cwp->message == WM_QUERYENDSESSION)
        close_game_window(cwp->hwnd, "quit request");
    return CallNextHookEx(NULL, code, wp, lp);
}

/* message hook on every thread that creates a Unity window or turns pointer mode on */
static void hook_thread(DWORD tid)
{
    int i;
    for (i = 0; i < hooked_count; i++) if (hooked_threads[i] == tid) return;
    if (hooked_count == ARRAYSIZE(hooked_threads)) return;
    if (SetWindowsHookExW(WH_GETMESSAGE, get_msg_proc, NULL, tid) &&
        SetWindowsHookExW(WH_CALLWNDPROC, call_wnd_proc, NULL, tid))
    {
        hooked_threads[hooked_count++] = tid;
        log_line("message hooks installed on thread %04lx", tid);
    }
    else log_line("SetWindowsHookEx failed: %lu", GetLastError());
}

static BOOL WINAPI fake_EnableMouseInPointer(BOOL enable)
{
    log_line("EnableMouseInPointer(%d)", enable);
    pointer_mode = enable;
    hook_thread(GetCurrentThreadId());
    return TRUE;
}

static BOOL WINAPI fake_IsMouseInPointerEnabled(void)
{
    return pointer_mode;
}

static HWND (WINAPI *real_CreateWindowExW)(DWORD, LPCWSTR, LPCWSTR, DWORD, int, int, int, int, HWND, HMENU,
                                           HINSTANCE, LPVOID);

/* the work area of the window's monitor: below the menu bar, above the Dock (if it doesn't hide) */
static BOOL get_work_area(HWND hwnd, RECT *rc)
{
    MONITORINFO mi = { sizeof(mi) };
    if (!GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY), &mi)) return FALSE;
    *rc = mi.rcWork;
    return rc->right > rc->left && rc->bottom > rc->top;
}

static void fit_now(HWND hwnd)
{
    RECT wa;
    if (IsIconic(hwnd) || !get_work_area(hwnd, &wa)) return;
    SetWindowPos(hwnd, NULL, wa.left, wa.top, wa.right - wa.left, wa.bottom - wa.top,
                 SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

/* Unity's window procedure first, then our geometry wins: every move/resize lands on the work area */
static LRESULT CALLBACK fit_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    LRESULT ret = CallWindowProcW(fit_prev_proc, hwnd, msg, wp, lp);

    if (msg == WM_WINDOWPOSCHANGING && lp)
    {
        WINDOWPOS *pos = (WINDOWPOS *)lp;
        RECT wa;
        if ((pos->flags & (SWP_NOMOVE | SWP_NOSIZE)) != (SWP_NOMOVE | SWP_NOSIZE) && !IsIconic(hwnd) &&
            pos->x > -32000 && get_work_area(hwnd, &wa))
        {
            int x = wa.left, y = wa.top, cx = wa.right - wa.left, cy = wa.bottom - wa.top;
            if ((pos->x != x || pos->y != y || pos->cx != cx || pos->cy != cy) &&
                InterlockedIncrement(&fits_logged) <= 20)
                log_line("window %d,%d %dx%d (flags %x) -> work area %d,%d %dx%d", pos->x, pos->y, pos->cx,
                         pos->cy, pos->flags, x, y, cx, cy);
            pos->x = x;
            pos->y = y;
            pos->cx = cx;
            pos->cy = cy;
            /* FRAMECHANGED: Wine sends WM_NCCALCSIZE only when the size changes or this is set */
            pos->flags = (pos->flags & ~(SWP_NOMOVE | SWP_NOSIZE)) | SWP_FRAMECHANGED;
        }
    }
    else if (msg == WM_STYLECHANGING && (INT)wp == GWL_STYLE && lp)
    {
        STYLESTRUCT *ss = (STYLESTRUCT *)lp;
        ss->styleNew = (ss->styleNew & ~FRAME_STYLES) | WS_POPUP;
    }
    else if ((msg == WM_SETTINGCHANGE && wp == SPI_SETWORKAREA) || msg == WM_DISPLAYCHANGE)
        fit_now(hwnd);
    return ret;
}

static HWND WINAPI fake_CreateWindowExW(DWORD ex, LPCWSTR cls, LPCWSTR name, DWORD style, int x, int y, int w,
                                        int h, HWND parent, HMENU menu, HINSTANCE inst, LPVOID param)
{
    BOOL unity = !IS_INTRESOURCE(cls) && !lstrcmpiW(cls, L"UnityWndClass");
    BOOL fit = unity && fit_workarea && !fit_hwnd && !(style & WS_CHILD);
    DWORD orig_style = style;
    HWND hwnd;

    if (fit) style = (style & ~FRAME_STYLES) | WS_POPUP;   /* born borderless: no title bar, no frame */
    hwnd = real_CreateWindowExW(ex, cls, name, style, x, y, w, h, parent, menu, inst, param);
    if (hwnd && unity)
    {
        hook_thread(GetCurrentThreadId());
        if (system_cursor && GAME_CURSOR_CLASS[0] && !cursor_checked && !cursor_timer)
            set_cursor_timer(10000);   /* the check after start */
        if (fit)
        {
            RECT wa = { 0 };
            fit_hwnd = hwnd;
            fit_prev_proc = (WNDPROC)SetWindowLongPtrW(hwnd, GWLP_WNDPROC, (LONG_PTR)fit_wndproc);
            get_work_area(hwnd, &wa);
            log_line("window %p (style %08lx -> %08lx) kept over the work area %ld,%ld-%ld,%ld", (void *)hwnd,
                     orig_style, style, wa.left, wa.top, wa.right, wa.bottom);
            fit_now(hwnd);
        }
    }
    return hwnd;
}

/* --- the monitor as UnityPlayer sees it: the size of the work area -------------------------------
 * ngfix's own calls below go through ngfix's imports, so they reach the real functions. */
static LONG display_logged;

static BOOL primary_monitor(MONITORINFO *mi)
{
    POINT origin = { 0, 0 };
    mi->cbSize = sizeof(*mi);
    return GetMonitorInfoW(MonitorFromPoint(origin, MONITOR_DEFAULTTOPRIMARY), mi);
}

static BOOL WINAPI fake_GetMonitorInfoW(HMONITOR mon, LPMONITORINFO mi)
{
    BOOL ret = GetMonitorInfoW(mon, mi);
    if (ret && mi)
    {
        if (InterlockedIncrement(&display_logged) <= 30)
            log_line("GetMonitorInfo: monitor %ld,%ld-%ld,%ld reported as %ld,%ld-%ld,%ld", mi->rcMonitor.left,
                     mi->rcMonitor.top, mi->rcMonitor.right, mi->rcMonitor.bottom, mi->rcWork.left, mi->rcWork.top,
                     mi->rcWork.right, mi->rcWork.bottom);
        mi->rcMonitor = mi->rcWork;
    }
    return ret;
}

static BOOL WINAPI fake_GetMonitorInfoA(HMONITOR mon, LPMONITORINFO mi)
{
    BOOL ret = GetMonitorInfoA(mon, mi);
    if (ret && mi) mi->rcMonitor = mi->rcWork;
    return ret;
}

struct enum_monitors_ctx { MONITORENUMPROC proc; LPARAM lp; };

static BOOL CALLBACK enum_monitor_as_work_area(HMONITOR mon, HDC hdc, LPRECT rc, LPARAM lp)
{
    struct enum_monitors_ctx *ctx = (struct enum_monitors_ctx *)lp;
    MONITORINFO mi = { sizeof(mi) };
    RECT r = *rc;
    if (GetMonitorInfoW(mon, &mi)) r = mi.rcWork;
    return ctx->proc(mon, hdc, &r, ctx->lp);
}

static BOOL WINAPI fake_EnumDisplayMonitors(HDC hdc, LPCRECT clip, MONITORENUMPROC proc, LPARAM lp)
{
    struct enum_monitors_ctx ctx = { proc, lp };
    if (hdc || !proc) return EnumDisplayMonitors(hdc, clip, proc, lp);
    return EnumDisplayMonitors(NULL, clip, enum_monitor_as_work_area, (LPARAM)&ctx);
}

/* a display mode the size of the primary monitor becomes the size of its work area */
static void mode_as_work_area(DWORD *w, DWORD *h, DWORD mode)
{
    MONITORINFO mi;
    DWORD mw, mh, ww, wh;
    if (!primary_monitor(&mi)) return;
    mw = mi.rcMonitor.right - mi.rcMonitor.left;
    mh = mi.rcMonitor.bottom - mi.rcMonitor.top;
    ww = mi.rcWork.right - mi.rcWork.left;
    wh = mi.rcWork.bottom - mi.rcWork.top;
    if (*w != mw || *h != mh || (ww == mw && wh == mh)) return;
    if (InterlockedIncrement(&display_logged) <= 30)
        log_line("EnumDisplaySettings(%ld): %lux%lu reported as %lux%lu", (long)mode, *w, *h, ww, wh);
    *w = ww;
    *h = wh;
}

static BOOL WINAPI fake_EnumDisplaySettingsW(LPCWSTR dev, DWORD mode, DEVMODEW *dm)
{
    BOOL ret = EnumDisplaySettingsW(dev, mode, dm);
    if (ret && dm) mode_as_work_area(&dm->dmPelsWidth, &dm->dmPelsHeight, mode);
    return ret;
}

static BOOL WINAPI fake_EnumDisplaySettingsA(LPCSTR dev, DWORD mode, DEVMODEA *dm)
{
    BOOL ret = EnumDisplaySettingsA(dev, mode, dm);
    if (ret && dm) mode_as_work_area(&dm->dmPelsWidth, &dm->dmPelsHeight, mode);
    return ret;
}

static int WINAPI fake_GetSystemMetrics(int index)
{
    MONITORINFO mi;
    if ((index == SM_CXSCREEN || index == SM_CYSCREEN) && primary_monitor(&mi))
        return index == SM_CXSCREEN ? mi.rcWork.right - mi.rcWork.left : mi.rcWork.bottom - mi.rcWork.top;
    return GetSystemMetrics(index);
}

static int WINAPI fake_GetDeviceCaps(HDC hdc, int index)
{
    int ret = GetDeviceCaps(hdc, index);
    MONITORINFO mi;
    if ((index == HORZRES || index == VERTRES || index == DESKTOPHORZRES || index == DESKTOPVERTRES) &&
        primary_monitor(&mi))
    {
        BOOL vertical = index == VERTRES || index == DESKTOPVERTRES;
        int full = vertical ? mi.rcMonitor.bottom - mi.rcMonitor.top : mi.rcMonitor.right - mi.rcMonitor.left;
        int work = vertical ? mi.rcWork.bottom - mi.rcWork.top : mi.rcWork.right - mi.rcWork.left;
        if (ret == full)
        {
            if (InterlockedIncrement(&display_logged) <= 30) log_line("GetDeviceCaps(%d): %d reported as %d", index, ret, work);
            ret = work;
        }
    }
    return ret;
}

/* --- 5. saved resolution ------------------------------------------------------------------------------
 * Unity keeps an int PlayerPref as REG_DWORD "<key>_h<hash>" in HKCU\Software\<company>\<product>; the
 * hash is djb2 with xor over the key's UTF-8 bytes. Written once at start (DllMain), before any game
 * script runs; the game reads its saved resolution seconds later. */
static DWORD prefs_hash(const char *key)
{
    DWORD h = 5381;
    while (*key) h = (h * 33) ^ (BYTE)*key++;
    return h;
}

static BOOL set_int_pref(HKEY key, const char *name, DWORD value)
{
    WCHAR value_name[128];
    _snwprintf(value_name, ARRAYSIZE(value_name), L"%hs_h%lu", name, prefs_hash(name));
    value_name[ARRAYSIZE(value_name) - 1] = 0;
    return !RegSetValueExW(key, value_name, 0, REG_DWORD, (const BYTE *)&value, sizeof(value));
}

/* "Software\<company>\<product>" from <exe>_Data\app.info (two lines, UTF-8), where Unity reads them */
static BOOL playerprefs_key(WCHAR *path, DWORD size)
{
    WCHAR file[MAX_PATH], *dot, *nl;
    char data[512];
    WCHAR text[512];
    DWORD got = 0;
    HANDLE f;
    int n;

    if (PLAYERPREFS_KEY[0])
    {
        lstrcpynW(path, PLAYERPREFS_KEY, size);
        return TRUE;
    }
    GetModuleFileNameW(NULL, file, MAX_PATH - 20);
    dot = wcsrchr(file, '.');
    if (dot) *dot = 0;
    lstrcatW(file, L"_Data\\app.info");
    f = CreateFileW(file, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return FALSE;
    ReadFile(f, data, sizeof(data) - 1, &got, NULL);
    CloseHandle(f);
    n = MultiByteToWideChar(CP_UTF8, 0, data, got, text, ARRAYSIZE(text) - 1);
    text[n] = 0;
    nl = wcschr(text, '\n');
    if (!nl || nl == text) return FALSE;
    *nl = 0;
    if (nl[-1] == '\r') nl[-1] = 0;
    for (dot = nl + 1; *dot; dot++)
        if (*dot == '\r' || *dot == '\n') *dot = 0;
    if (!nl[1]) return FALSE;
    _snwprintf(path, size, L"Software\\%s\\%s", text, nl + 1);
    path[size - 1] = 0;
    return TRUE;
}

static void write_saved_resolution(void)
{
    MONITORINFO mi;
    WCHAR path[300];
    DWORD w, h;
    HKEY key;

    if (!primary_monitor(&mi))
    {
        log_line("saved resolution: no monitor info, left to the game");
        return;
    }
    if (!playerprefs_key(path, ARRAYSIZE(path)))
    {
        log_line("saved resolution: no app.info, PlayerPrefs key unknown");
        return;
    }
    w = mi.rcWork.right - mi.rcWork.left;
    h = mi.rcWork.bottom - mi.rcWork.top;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, path, 0, NULL, 0, KEY_SET_VALUE, NULL, &key, NULL))
    {
        log_line("saved resolution: can't open HKCU\\%ls", path);
        return;
    }
    if (set_int_pref(key, "Screenmanager Resolution Window Width", w) &&
        set_int_pref(key, "Screenmanager Resolution Window Height", h))
        log_line("saved resolution: Unity's windowed size = %lux%lu (the work area), HKCU\\%ls", w, h, path);
    else
        log_line("saved resolution: writing Unity's windowed size to HKCU\\%ls failed", path);
    if (SAVED_RESOLUTION_X[0] && SAVED_RESOLUTION_Y[0])
    {
        if (set_int_pref(key, SAVED_RESOLUTION_X, w) && set_int_pref(key, SAVED_RESOLUTION_Y, h))
            log_line("saved resolution: %s = %lu, %s = %lu (the work area)", SAVED_RESOLUTION_X, w, SAVED_RESOLUTION_Y, h);
        else
            log_line("saved resolution: writing %s/%s failed", SAVED_RESOLUTION_X, SAVED_RESOLUTION_Y);
    }
    RegCloseKey(key);
}

/* --- 7. audio buffer -----------------------------------------------------------------------------------
 * FMOD (inside UnityPlayer) creates the MMDeviceEnumerator through UnityPlayer's CoCreateInstance import.
 * On the first one ngfix activates a throwaway IAudioClient on the default render device and patches
 * Initialize in its vtable, which every IAudioClient of mmdevapi shares; FMOD's own client comes later. */
static const GUID ng_CLSID_MMDeviceEnumerator =
    { 0xbcde0395, 0xe52f, 0x467c, { 0x8e, 0x3d, 0xc4, 0x57, 0x92, 0x91, 0x69, 0x2e } };
static const GUID ng_IID_IMMDeviceEnumerator =
    { 0xa95664d2, 0x9614, 0x4f35, { 0xa7, 0x46, 0xde, 0x8d, 0xb6, 0x36, 0x17, 0xe6 } };
static const GUID ng_IID_IAudioClient =
    { 0x1cb9ad4c, 0xdbfa, 0x4c32, { 0xb1, 0x78, 0xc2, 0xf5, 0x68, 0xa7, 0x03, 0xb2 } };

static const GUID ng_IID_IAudioRenderClient =
    { 0xf294acfc, 0x3146, 0x4483, { 0xa7, 0xbf, 0xad, 0xdc, 0xa7, 0xc2, 0x60, 0xe2 } };

static HRESULT (WINAPI *real_CoCreateInstance)(REFCLSID, LPUNKNOWN, DWORD, REFIID, LPVOID *);
static HRESULT (STDMETHODCALLTYPE *real_AudioInitialize)(IAudioClient *, AUDCLNT_SHAREMODE, DWORD, REFERENCE_TIME,
                                                         REFERENCE_TIME, const WAVEFORMATEX *, LPCGUID);
static HRESULT (STDMETHODCALLTYPE *real_GetBuffer)(IAudioRenderClient *, UINT32, BYTE **);
static HRESULT (STDMETHODCALLTYPE *real_ReleaseBuffer)(IAudioRenderClient *, UINT32, DWORD);
static LONG audio_patched, stats_generation;
static LONGLONG last_write, longest_gap;   /* QueryPerformanceCounter ticks between the game's writes */
static BYTE *pending_data;                 /* GetBuffer's pointer, until ReleaseBuffer */
static UINT32 stream_channels, stream_bits, peak_permille;
static BOOL stream_float;
static ULONGLONG full_scale_samples;       /* samples at (or past) full scale: the mix clipped */

/* stats: how loud the game's output got, and how many samples hit full scale (16-bit: the rails, where
 * FMOD's float-to-int conversion clips; float: |x| >= 1, where the device clips) */
static void scan_samples(const BYTE *data, UINT32 frames)
{
    UINT32 i, n = frames * stream_channels, peak = 0;
    ULONGLONG clipped = 0;

    if (stream_float && stream_bits == 32)
    {
        const float *f = (const float *)data;
        for (i = 0; i < n; i++)
        {
            float v = f[i] < 0 ? -f[i] : f[i];
            UINT32 pm = v >= 4.0f ? 4000 : (UINT32)(v * 1000);
            if (v >= 1.0f) clipped++;
            if (pm > peak) peak = pm;
        }
    }
    else if (!stream_float && stream_bits == 16)
    {
        const SHORT *s = (const SHORT *)data;
        for (i = 0; i < n; i++)
        {
            int v = s[i] < 0 ? -(int)s[i] : s[i];
            if (v >= 32767) clipped++;
            if ((UINT32)v * 1000 / 32768 > peak) peak = (UINT32)v * 1000 / 32768;
        }
    }
    else return;
    full_scale_samples += clipped;
    if (peak > peak_permille) peak_permille = peak;
}

static HRESULT STDMETHODCALLTYPE fake_GetBuffer(IAudioRenderClient *render, UINT32 frames, BYTE **data)
{
    HRESULT hr = real_GetBuffer(render, frames, data);
    pending_data = SUCCEEDED(hr) && data ? *data : NULL;
    return hr;
}

/* stats: the time between two writes of the game is how long its feeder thread was away */
static HRESULT STDMETHODCALLTYPE fake_ReleaseBuffer(IAudioRenderClient *render, UINT32 frames, DWORD flags)
{
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (last_write && now.QuadPart - last_write > longest_gap) longest_gap = now.QuadPart - last_write;
    last_write = now.QuadPart;
    if (pending_data && frames && !(flags & AUDCLNT_BUFFERFLAGS_SILENT)) scan_samples(pending_data, frames);
    pending_data = NULL;
    return real_ReleaseBuffer(render, frames, flags);
}

static void patch_render_client(IAudioClient *client)
{
    IAudioRenderClient *render;
    void **vtbl;
    DWORD old;

    if (real_ReleaseBuffer || FAILED(IAudioClient_GetService(client, &ng_IID_IAudioRenderClient, (void **)&render)))
        return;
    vtbl = *(void ***)render;
    if (VirtualProtect(&vtbl[3], 2 * sizeof(void *), PAGE_READWRITE, &old))
    {
        real_GetBuffer = vtbl[3];
        real_ReleaseBuffer = vtbl[4];
        vtbl[3] = (void *)fake_GetBuffer;
        vtbl[4] = (void *)fake_ReleaseBuffer;
        VirtualProtect(&vtbl[3], 2 * sizeof(void *), old, &old);
    }
    IAudioRenderClient_Release(render);
}

struct audio_stats_ctx { IAudioClient *client; DWORD rate; LONG generation; };

/* samples the buffer's fill; ends when a newer stream gets the stats */
static DWORD WINAPI audio_stats_thread(void *arg)
{
    struct audio_stats_ctx *ctx = arg;
    UINT32 size = 0, pad, prev = 0, min_pad = ~0u, low = ctx->rate / 200;   /* 5 ms */
    ULONGLONG sum = 0, samples = 0;
    DWORD empties = 0, lows = 0, last = GetTickCount();
    BOOL playing = FALSE;
    LARGE_INTEGER freq;

    QueryPerformanceFrequency(&freq);
    IAudioClient_GetBufferSize(ctx->client, &size);
    while (ctx->generation == stats_generation && SUCCEEDED(IAudioClient_GetCurrentPadding(ctx->client, &pad)))
    {
        if (pad) playing = TRUE;
        if (playing)
        {
            if (pad < min_pad) min_pad = pad;
            if (!pad && prev) empties++;
            if (pad < low && prev >= low) lows++;
            sum += pad;
            samples++;
        }
        prev = pad;
        if (GetTickCount() - last >= 15000)
        {
            if (samples)
                log_line("audio: buffer %u ms, filled min %u ms, avg %u ms; ran empty %lu times, under 5 ms %lu times; "
                         "longest gap between the game's writes %u ms; peak %u.%u%% of full scale, %llu samples at full scale",
                         size * 1000 / ctx->rate, min_pad * 1000 / ctx->rate,
                         (UINT32)(sum / samples) * 1000 / ctx->rate, empties, lows,
                         (UINT32)(longest_gap * 1000 / freq.QuadPart), peak_permille / 10, peak_permille % 10,
                         full_scale_samples);
            longest_gap = 0;
            peak_permille = 0;
            full_scale_samples = 0;
            min_pad = ~0u;
            sum = samples = 0;
            empties = lows = 0;
            last = GetTickCount();
        }
        Sleep(2);
    }
    IAudioClient_Release(ctx->client);
    HeapFree(GetProcessHeap(), 0, ctx);
    return 0;
}

static HRESULT STDMETHODCALLTYPE fake_AudioInitialize(IAudioClient *client, AUDCLNT_SHAREMODE mode, DWORD flags,
                                                     REFERENCE_TIME duration, REFERENCE_TIME period,
                                                     const WAVEFORMATEX *fmt, LPCGUID session)
{
    REFERENCE_TIME asked = duration;
    UINT32 frames = 0;
    HRESULT hr;

    if (mode == AUDCLNT_SHAREMODE_SHARED && audio_min_ms > 0 && duration < (REFERENCE_TIME)audio_min_ms * 10000)
        duration = (REFERENCE_TIME)audio_min_ms * 10000;
    hr = real_AudioInitialize(client, mode, flags, duration, period, fmt, session);
    if (SUCCEEDED(hr)) IAudioClient_GetBufferSize(client, &frames);
    log_line("audio: Initialize(%s, flags %08lx, buffer %ld ms (asked %ld), period %ld ms, %lu Hz, %u ch, %u bit) -> %08lx, %u frames",
             mode == AUDCLNT_SHAREMODE_SHARED ? "shared" : "exclusive", flags, (long)(duration / 10000),
             (long)(asked / 10000), (long)(period / 10000), fmt ? fmt->nSamplesPerSec : 0, fmt ? fmt->nChannels : 0,
             fmt ? fmt->wBitsPerSample : 0, hr, frames);
    if (SUCCEEDED(hr) && audio_stats && fmt && fmt->nSamplesPerSec)
    {
        struct audio_stats_ctx *ctx = HeapAlloc(GetProcessHeap(), 0, sizeof(*ctx));
        stream_channels = fmt->nChannels;
        stream_bits = fmt->wBitsPerSample;
        stream_float = fmt->wFormatTag == WAVE_FORMAT_IEEE_FLOAT ||
                       (fmt->wFormatTag == WAVE_FORMAT_EXTENSIBLE && fmt->cbSize >= 22 &&
                        ((const WAVEFORMATEXTENSIBLE *)fmt)->SubFormat.Data1 == WAVE_FORMAT_IEEE_FLOAT);
        patch_render_client(client);
        HANDLE thread;
        if (ctx)
        {
            IAudioClient_AddRef(client);
            ctx->client = client;
            ctx->rate = fmt->nSamplesPerSec;
            ctx->generation = InterlockedIncrement(&stats_generation);
            if ((thread = CreateThread(NULL, 0, audio_stats_thread, ctx, 0, NULL))) CloseHandle(thread);
            else
            {
                IAudioClient_Release(client);
                HeapFree(GetProcessHeap(), 0, ctx);
            }
        }
    }
    return hr;
}

static void patch_audio_client(IMMDeviceEnumerator *enumerator)
{
    IMMDevice *device;
    IAudioClient *client;
    void **vtbl;
    DWORD old;

    if (FAILED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(enumerator, eRender, eConsole, &device)))
    {
        log_line("audio: no default render device, Initialize not hooked");
        return;
    }
    if (SUCCEEDED(IMMDevice_Activate(device, &ng_IID_IAudioClient, CLSCTX_ALL, NULL, (void **)&client)))
    {
        vtbl = *(void ***)client;
        if (vtbl[3] != (void *)fake_AudioInitialize &&
            VirtualProtect(&vtbl[3], sizeof(void *), PAGE_READWRITE, &old))
        {
            real_AudioInitialize = vtbl[3];
            vtbl[3] = (void *)fake_AudioInitialize;
            VirtualProtect(&vtbl[3], sizeof(void *), old, &old);
            log_line("audio: IAudioClient::Initialize hooked (buffer at least %d ms, stats %s)", audio_min_ms,
                     audio_stats ? "on" : "off");
        }
        IAudioClient_Release(client);
    }
    IMMDevice_Release(device);
}

static HRESULT WINAPI fake_CoCreateInstance(REFCLSID clsid, LPUNKNOWN outer, DWORD context, REFIID iid, LPVOID *out)
{
    HRESULT hr = real_CoCreateInstance(clsid, outer, context, iid, out);
    IMMDeviceEnumerator *enumerator;

    if (SUCCEEDED(hr) && out && *out && IsEqualGUID(clsid, &ng_CLSID_MMDeviceEnumerator) &&
        !InterlockedCompareExchange(&audio_patched, 1, 0))
    {
        if (SUCCEEDED(IUnknown_QueryInterface((IUnknown *)*out, &ng_IID_IMMDeviceEnumerator, (void **)&enumerator)))
        {
            patch_audio_client(enumerator);
            IMMDeviceEnumerator_Release(enumerator);
        }
    }
    return hr;
}

/* point UnityPlayer.dll's import of dll!name at func; returns the previous target */
static void *patch_import(HMODULE module, const char *dll, const char *name, void *func)
{
    BYTE *base = (BYTE *)module;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_DATA_DIRECTORY *dir = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    IMAGE_IMPORT_DESCRIPTOR *imp;

    for (imp = (IMAGE_IMPORT_DESCRIPTOR *)(base + dir->VirtualAddress); imp->Name; imp++)
    {
        IMAGE_THUNK_DATA *names, *slots;
        if (lstrcmpiA((char *)(base + imp->Name), dll)) continue;
        names = (IMAGE_THUNK_DATA *)(base + (imp->OriginalFirstThunk ? imp->OriginalFirstThunk : imp->FirstThunk));
        slots = (IMAGE_THUNK_DATA *)(base + imp->FirstThunk);
        for (; names->u1.AddressOfData; names++, slots++)
        {
            DWORD old;
            void *prev;
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            if (strcmp((char *)((IMAGE_IMPORT_BY_NAME *)(base + names->u1.AddressOfData))->Name, name)) continue;
            VirtualProtect(&slots->u1.Function, sizeof(void *), PAGE_READWRITE, &old);
            prev = (void *)slots->u1.Function;
            slots->u1.Function = (ULONG_PTR)func;
            VirtualProtect(&slots->u1.Function, sizeof(void *), old, &old);
            return prev;
        }
    }
    return NULL;
}

static void install(void)
{
    HMODULE unity = GetModuleHandleW(L"UnityPlayer.dll");

    if (!unity)
    {
        log_line("UnityPlayer.dll not loaded, nothing patched");
        return;
    }
    log_line("patch EnableMouseInPointer: %s",
             patch_import(unity, "USER32.dll", "EnableMouseInPointer", fake_EnableMouseInPointer) ? "ok" : "missing");
    log_line("patch IsMouseInPointerEnabled: %s",
             patch_import(unity, "USER32.dll", "IsMouseInPointerEnabled", fake_IsMouseInPointerEnabled) ? "ok" : "missing");
    real_CreateWindowExW = patch_import(unity, "USER32.dll", "CreateWindowExW", fake_CreateWindowExW);
    log_line("patch CreateWindowExW: %s", real_CreateWindowExW ? "ok" : "missing");
    if (!real_CreateWindowExW) real_CreateWindowExW = CreateWindowExW;
    real_ShowCursor = patch_import(unity, "USER32.dll", "ShowCursor", fake_ShowCursor);
    log_line("patch ShowCursor: %s", real_ShowCursor ? "ok" : "missing");
    if (!real_ShowCursor) real_ShowCursor = ShowCursor;
    real_SetCursor = patch_import(unity, "USER32.dll", "SetCursor", fake_SetCursor);
    log_line("patch SetCursor: %s", real_SetCursor ? "ok" : "missing");
    if (!real_SetCursor) real_SetCursor = SetCursor;
    if (fit_workarea)
    {
        static const struct { const char *dll, *name; void *func; } display[] =
        {
            { "USER32.dll", "GetMonitorInfoW", fake_GetMonitorInfoW },
            { "USER32.dll", "GetMonitorInfoA", fake_GetMonitorInfoA },
            { "USER32.dll", "EnumDisplayMonitors", fake_EnumDisplayMonitors },
            { "USER32.dll", "EnumDisplaySettingsW", fake_EnumDisplaySettingsW },
            { "USER32.dll", "EnumDisplaySettingsA", fake_EnumDisplaySettingsA },
            { "USER32.dll", "GetSystemMetrics", fake_GetSystemMetrics },
            { "GDI32.dll", "GetDeviceCaps", fake_GetDeviceCaps },
        };
        int i;
        for (i = 0; i < ARRAYSIZE(display); i++)
            log_line("patch %s: %s", display[i].name,
                     patch_import(unity, display[i].dll, display[i].name, display[i].func) ? "ok" : "missing");
    }
    if (audio_min_ms > 0 || audio_stats)
    {
        real_CoCreateInstance = patch_import(unity, "ole32.dll", "CoCreateInstance", fake_CoCreateInstance);
        log_line("patch CoCreateInstance: %s", real_CoCreateInstance ? "ok" : "missing");
        if (!real_CoCreateInstance) real_CoCreateInstance = CoCreateInstance;
    }
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, void *reserved)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        WCHAR exe[MAX_PATH], *name, env[8];
        DisableThreadLibraryCalls(inst);
        GetModuleFileNameW(NULL, exe, MAX_PATH);
        name = wcsrchr(exe, '\\');
        if (lstrcmpiW(name ? name + 1 : exe, GAME_EXE)) return TRUE;
        if (GetEnvironmentVariableW(L"NGFIX_FIT_WORKAREA", env, ARRAYSIZE(env)))
            fit_workarea = env[0] != '0';
        if (GetEnvironmentVariableW(L"NGFIX_SYSTEM_CURSOR", env, ARRAYSIZE(env)))
            system_cursor = env[0] != '0';
        if (GetEnvironmentVariableW(L"NGFIX_SAVED_RESOLUTION", env, ARRAYSIZE(env)))
            saved_resolution = env[0] != '0';
        if (GetEnvironmentVariableW(L"NGFIX_METALFX", env, ARRAYSIZE(env)))
            metalfx = env[0] != '0';
        if (GetEnvironmentVariableW(L"NGFIX_AUDIO_MS", env, ARRAYSIZE(env)))
            audio_min_ms = _wtoi(env);
        if (GetEnvironmentVariableW(L"NGFIX_AUDIO_STATS", env, ARRAYSIZE(env)))
            audio_stats = env[0] != '0';
        log_line("ngfix loaded (work-area window: %s, cursor: %s, saved resolution: %s, MetalFX: %s, "
                 "audio buffer min: %d ms%s)",
                 fit_workarea ? "on" : "off", system_cursor ? "the Mac's only" : "the game's",
                 fit_workarea && saved_resolution ? "the work area" : "the game's",
                 metalfx ? "on" : "off", audio_min_ms, audio_stats ? ", stats" : "");
        /* DXMT reads it when the swapchain is created; one set Steam-wide (WS_EXTRA_ENV) stays as it is */
        if (metalfx && !GetEnvironmentVariableW(L"DXMT_METALFX_SPATIAL_SWAPCHAIN", env, ARRAYSIZE(env)))
            SetEnvironmentVariableW(L"DXMT_METALFX_SPATIAL_SWAPCHAIN", L"1");
        if (fit_workarea && saved_resolution) write_saved_resolution();
        install();
    }
    return TRUE;
}

/* VERSION.dll exports that kernelbase lacks (nobody in the game calls them) */
DWORD WINAPI VerInstallFileA(DWORD flags, LPSTR src_name, LPSTR dest_name, LPSTR src_dir, LPSTR dest_dir,
                             LPSTR cur_dir, LPSTR tmp_name, PUINT tmp_len)
{
    return VIF_CANNOTREADSRC;
}

DWORD WINAPI VerInstallFileW(DWORD flags, LPWSTR src_name, LPWSTR dest_name, LPWSTR src_dir, LPWSTR dest_dir,
                             LPWSTR cur_dir, LPWSTR tmp_name, PUINT tmp_len)
{
    return VIF_CANNOTREADSRC;
}
