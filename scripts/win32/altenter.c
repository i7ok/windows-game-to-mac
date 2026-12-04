/* altenter EXE: press Alt+Enter (SendInput) in the Unity window (UnityWndClass) owned by EXE, e.g.
 * WarhammerSurvivors.exe; Unity toggles FullScreenWindow <-> windowed, as Screen.fullScreen does.
 * Finds the window through its process: other Unity games of the same Steam may be open, and
 * FindWindow("UnityWndClass") would return whichever comes first. Sends nothing unless that window
 * is in the foreground. */
#include <windows.h>
#include <stdio.h>
#include <string.h>

static HWND found;
static const char *want;

static BOOL CALLBACK each(HWND h, LPARAM lp)
{
    char cls[64], path[MAX_PATH];
    DWORD pid, n = MAX_PATH;
    HANDLE p;
    const char *base;

    if (!GetClassNameA(h, cls, sizeof(cls)) || strcmp(cls, "UnityWndClass")) return TRUE;
    GetWindowThreadProcessId(h, &pid);
    p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) return TRUE;
    if (QueryFullProcessImageNameA(p, 0, path, &n))
    {
        base = strrchr(path, '\\');
        base = base ? base + 1 : path;
        printf("UnityWndClass %p: %s\n", (void *)h, base);
        if (!_stricmp(base, want)) found = h;
    }
    CloseHandle(p);
    return TRUE;
}

int main(int argc, char **argv)
{
    INPUT in[4];
    UINT n;

    if (argc < 2)
    {
        printf("usage: altenter EXE\n");
        return 2;
    }
    want = argv[1];
    EnumWindows(each, 0);
    if (!found)
    {
        printf("no Unity window of %s\n", want);
        return 1;
    }
    if (GetForegroundWindow() != found)
    {
        SetForegroundWindow(found);
        Sleep(500);
    }
    if (GetForegroundWindow() != found)
    {
        printf("%p is not in the foreground, nothing sent\n", (void *)found);
        return 1;
    }
    ZeroMemory(in, sizeof(in));
    in[0].type = INPUT_KEYBOARD; in[0].ki.wVk = VK_MENU; in[0].ki.wScan = 0x38;
    in[1].type = INPUT_KEYBOARD; in[1].ki.wVk = VK_RETURN; in[1].ki.wScan = 0x1c;
    in[2] = in[1]; in[2].ki.dwFlags = KEYEVENTF_KEYUP;
    in[3] = in[0]; in[3].ki.dwFlags = KEYEVENTF_KEYUP;
    n = SendInput(4, in, sizeof(INPUT));
    printf("Alt+Enter to %p (%s): %u of 4 events\n", (void *)found, want, n);
    return 0;
}
