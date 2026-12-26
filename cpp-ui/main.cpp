#include "bridge.h"
#include <shellapi.h>

static std::wstring folder; // where PersonalAssistant.exe lives
static NOTIFYICONDATAW icon{};
static HWND pillWindow;
const wchar_t* RUN_KEY = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";

static std::wstring offFile() { return folder + L"\\data\\autostart.off"; }
static bool autoStartOn() { return GetFileAttributesW(offFile().c_str()) == INVALID_FILE_ATTRIBUTES; }

static void applyAutoStart() {
    HKEY key;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, 0, 0, KEY_SET_VALUE, 0, &key, 0)) return;
    if (autoStartOn()) {
        wchar_t exe[MAX_PATH];
        GetModuleFileNameW(0, exe, MAX_PATH);
        std::wstring v = L"\"" + std::wstring(exe) + L"\"";
        RegSetValueExW(key, L"PersonalAssistant", 0, REG_SZ, (const BYTE*)v.c_str(), (DWORD)(v.size() + 1) * 2);
    } else RegDeleteValueW(key, L"PersonalAssistant");
    RegCloseKey(key);
}

// Start the Java core hidden. The "job" closes Java whenever this app ends.
static bool startJava() {
    std::wstring cmd = L"\"" + folder + L"\\runtime\\bin\\javaw.exe\" -cp app.jar Main";
    HANDLE job = CreateJobObjectW(0, 0);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
    info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &info, sizeof info);
    STARTUPINFOW si{}; si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(0, &cmd[0], 0, 0, FALSE, CREATE_NO_WINDOW, 0, folder.c_str(), &si, &pi)) return false;
    AssignProcessToJobObject(job, pi.hProcess);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

static void trayMenu(HWND h) {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, hoverPaused ? MF_CHECKED : 0, 1, L"Pause hover");
    AppendMenuW(m, 0, 2, IsWindowVisible(pillWindow) ? L"Hide" : L"Show");
    AppendMenuW(m, autoStartOn() ? MF_CHECKED : 0, 3, L"Start with Windows");
    for (int pc : {100, 80, 60})
        AppendMenuW(m, getOpacity() == pc ? MF_CHECKED : 0, pc, (L"Opacity " + std::to_wstring(pc) + L"%").c_str());
    AppendMenuW(m, 0, 4, L"Quit");
    POINT p; GetCursorPos(&p);
    SetForegroundWindow(h);
    int c = TrackPopupMenu(m, TPM_RETURNCMD, p.x, p.y, 0, h, 0);
    DestroyMenu(m);
    if (c >= 60) setOpacity(c);
    if (c == 1) hoverPaused = !hoverPaused;
    if (c == 2) ShowWindow(pillWindow, IsWindowVisible(pillWindow) ? SW_HIDE : SW_SHOWNOACTIVATE);
    if (c == 3) {
        if (autoStartOn()) CloseHandle(CreateFileW(offFile().c_str(), GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0));
        else DeleteFileW(offFile().c_str());
        applyAutoStart();
    }
    if (c == 4) PostQuitMessage(0);
}

static LRESULT CALLBACK trayProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_APP && (l == WM_RBUTTONUP || l == WM_LBUTTONUP)) { trayMenu(h); return 0; }
    return DefWindowProcW(h, m, w, l);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    CreateMutexW(0, TRUE, L"PersonalAssistantOnce");
    if (GetLastError() == ERROR_ALREADY_EXISTS) return 0;
    SetProcessDPIAware();

    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(0, exe, MAX_PATH);
    folder = exe;
    folder.erase(folder.find_last_of(L'\\'));
    SetCurrentDirectoryW(folder.c_str());
    CreateDirectoryW((folder + L"\\data").c_str(), 0);

    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
    if (!startJava()) {
        MessageBoxW(0, L"Please extract the WHOLE zip first, then run PersonalAssistant.exe.", L"Personal Assistant", MB_ICONERROR);
        return 1;
    }
    applyAutoStart();
    createPill(inst);
    pillWindow = FindWindowW(L"PAPill", 0);

    WNDCLASSW wc{};
    wc.lpfnWndProc = trayProc;
    wc.hInstance = inst;
    wc.lpszClassName = L"PATray";
    RegisterClassW(&wc);
    icon.cbSize = sizeof icon;
    icon.hWnd = CreateWindowW(L"PATray", L"", 0, 0, 0, 0, 0, 0, 0, inst, 0);
    icon.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    icon.uCallbackMessage = WM_APP;
    icon.hIcon = LoadIcon(0, IDI_APPLICATION);
    wcscpy(icon.szTip, L"Personal Assistant");
    Shell_NotifyIconW(NIM_ADD, &icon);

    MSG msg;
    while (GetMessageW(&msg, 0, 0, 0)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    Shell_NotifyIconW(NIM_DELETE, &icon);
    return 0;
}
