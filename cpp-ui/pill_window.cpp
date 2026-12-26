#include "bridge.h"
#include <windowsx.h>
#include <algorithm>
#include <cstdio>
#include <set>

bool hoverPaused = false;
enum View { LIST, TRASH, TOP3 };
static HWND pill, input, search;
static std::vector<Task> tasks;
static std::set<std::wstring> reminded;
static View view = LIST;
static bool connected, expanded, pinned, hold, busy;
static int scrollTop, dpi = 96, alpha = 100, anchorX, anchorY, summaryDay;
static DWORD leftAt;
static ULONGLONG focusEnd; // 0 = timer off
static WNDPROC oldEdit;
static HFONT font, strike;
const int ROWS = 7, W = 360;

static int S(int v) { return MulDiv(v, dpi, 96); }

static void saveSettings() {
    FILE* f = fopen("data\\settings.txt", "w");
    if (f) { fprintf(f, "%d %d %d %d", anchorX, anchorY, alpha, summaryDay); fclose(f); }
}
int getOpacity() { return alpha; }
void setOpacity(int percent) {
    alpha = percent;
    SetLayeredWindowAttributes(pill, 0, (BYTE)(255 * alpha / 100), LWA_ALPHA);
    saveSettings();
}

// Local time as "yyyy-MM-dd HH:mm", optionally some minutes ahead
static std::wstring stamp(int ahead = 0) {
    SYSTEMTIME t; GetLocalTime(&t);
    FILETIME f; SystemTimeToFileTime(&t, &f);
    ULARGE_INTEGER u{{f.dwLowDateTime, f.dwHighDateTime}};
    u.QuadPart += (ULONGLONG)ahead * 600000000ULL;
    f = {u.LowPart, u.HighPart};
    FileTimeToSystemTime(&f, &t);
    wchar_t b[20];
    swprintf(b, 20, L"%04d-%02d-%02d %02d:%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute);
    return b;
}

static std::wstring textOf(HWND h) {
    wchar_t b[300];
    GetWindowTextW(h, b, 300);
    return b;
}
static std::wstring lower(std::wstring s) { if (!s.empty()) CharLowerW(&s[0]); return s; }

// The tasks the current view should show
static std::vector<Task> visible() {
    std::vector<Task> v;
    std::wstring q = lower(textOf(search));
    for (auto& t : tasks)
        if (view == TOP3 ? !t.done : lower(t.title + L" " + t.tag).find(q) != std::wstring::npos) v.push_back(t);
    if (view == TOP3) { // earliest due first, tasks without a date last
        std::stable_sort(v.begin(), v.end(), [](const Task& a, const Task& b) {
            return (a.due.empty() ? L"9999" : a.due) < (b.due.empty() ? L"9999" : b.due);
        });
        if (v.size() > 3) v.resize(3);
    }
    return v;
}
static int shown() { return std::min((int)visible().size(), ROWS); }

static void layout() {
    int w = S(expanded ? W : 220);
    int h = S(expanded ? 74 + std::max(shown(), 1) * 30 + 48 : 40);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(MonitorFromPoint({anchorX, anchorY}, MONITOR_DEFAULTTONEAREST), &mi);
    int x = std::max((int)mi.rcWork.left, std::min(anchorX - w / 2, (int)mi.rcWork.right - w));
    int y = std::max((int)mi.rcWork.top, std::min(anchorY, (int)mi.rcWork.bottom - h));
    SetWindowPos(pill, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE);
    SetWindowRgn(pill, CreateRoundRectRgn(0, 0, w + 1, h + 1, S(38), S(38)), TRUE);
    ShowWindow(input, expanded ? SW_SHOW : SW_HIDE);
    ShowWindow(search, expanded ? SW_SHOW : SW_HIDE);
    MoveWindow(search, S(68), S(44), S(150), S(22), TRUE);
    MoveWindow(input, S(52), h - S(38), w - S(70), S(24), TRUE);
    InvalidateRect(pill, 0, TRUE);
}

static void refresh() {
    connected = bridgeSend(view == TRASH ? L"TRASH" : L"LIST", tasks);
    scrollTop = std::max(0, std::min(scrollTop, (int)visible().size() - ROWS));
    layout();
}
static bool run(const std::wstring& command) {
    std::vector<Task> ignored;
    bool ok = bridgeSend(command, ignored);
    refresh();
    return ok;
}

static void collapse() {
    expanded = hold = false;
    leftAt = 0;
    SetWindowTextW(search, L"");
    view = LIST;
    refresh();
}
static void open() {
    expanded = true;
    refresh();
    SYSTEMTIME t; GetLocalTime(&t);
    int today = t.wYear * 10000 + t.wMonth * 100 + t.wDay;
    if (connected && today != summaryDay && std::any_of(tasks.begin(), tasks.end(), [](const Task& k) { return !k.done; })) {
        summaryDay = today;
        saveSettings();
        view = TOP3;
        layout();
    }
}

static void checkAlerts() {
    if (focusEnd && GetTickCount64() >= focusEnd) {
        focusEnd = 0;
        busy = true;
        MessageBoxW(0, L"25 minutes done. Take a short break!", L"Focus timer", MB_SYSTEMMODAL | MB_ICONINFORMATION);
        busy = false;
    }
    static DWORD last;
    if (GetTickCount() - last < 5000) return;
    last = GetTickCount();
    std::vector<Task> all;
    if (!bridgeSend(L"LIST", all)) return;
    std::wstring now = stamp();
    for (auto& t : all) {
        std::wstring id = std::to_wstring(t.id);
        if (t.done || t.due.empty() || t.due > now || !reminded.insert(id + t.due).second) continue;
        busy = true;
        std::wstring msg = t.title + L"\n\nDue: " + t.due + L"\n\nYes = snooze 10 minutes\nNo = mark as done\nCancel = dismiss";
        int c = MessageBoxW(0, msg.c_str(), L"Task reminder", MB_YESNOCANCEL | MB_SYSTEMMODAL | MB_ICONINFORMATION);
        busy = false;
        if (c == IDYES) run(L"SNOOZE " + id + L" 10");
        if (c == IDNO) run(L"TOGGLE_TASK " + id);
        break; // one pop-up at a time
    }
}

static void taskMenu(const Task& t) {
    const wchar_t* tags[] = {L"", L"Uni", L"Projects", L"Personal"};
    HMENU m = CreatePopupMenu();
    for (int i = 0; i < 4; i++)
        AppendMenuW(m, t.tag == tags[i] ? MF_CHECKED : 0, i + 1, i ? tags[i] : L"No tag");
    AppendMenuW(m, MF_SEPARATOR, 0, 0);
    AppendMenuW(m, 0, 10, L"Due in 1 hour");
    AppendMenuW(m, 0, 11, L"Due today 18:00");
    AppendMenuW(m, 0, 12, L"Due tomorrow 09:00");
    AppendMenuW(m, 0, 13, L"Clear due date");
    POINT p; GetCursorPos(&p);
    std::wstring id = std::to_wstring(t.id);
    busy = true;
    SetForegroundWindow(pill);
    int c = TrackPopupMenu(m, TPM_RETURNCMD, p.x, p.y, 0, pill, 0);
    busy = false;
    DestroyMenu(m);
    if (c >= 1 && c <= 4) run(L"SET_TAG " + id + L" " + tags[c - 1]);
    if (c == 10) run(L"SET_DUE " + id + L" " + stamp(60));
    if (c == 11) run(L"SET_DUE " + id + L" " + stamp().substr(0, 10) + L" 18:00");
    if (c == 12) run(L"SET_DUE " + id + L" " + stamp(1440).substr(0, 10) + L" 09:00");
    if (c == 13) run(L"SET_DUE " + id + L" ");
}

static LRESULT CALLBACK editProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_KEYDOWN && w == VK_RETURN && h == input) {
        std::wstring s = textOf(h);
        if (s.empty()) return 0;
        view = LIST;
        if (run(L"ADD_SMART " + s)) { SetWindowTextW(h, L""); hold = false; }
        else MessageBeep(MB_ICONWARNING); // e.g. impossible date
        return 0;
    }
    if (m == WM_CHAR && (w == VK_RETURN || w == VK_ESCAPE)) return 0;
    if (m == WM_KEYDOWN && w == VK_ESCAPE) { SetWindowTextW(h, L""); pinned = hold = false; SetFocus(pill); return 0; }
    return CallWindowProcW(oldEdit, h, m, w, l);
}

static void text(HDC dc, const std::wstring& s, int x, int y, int w, COLORREF c, HFONT f = 0, UINT align = DT_LEFT) {
    RECT r = {S(x), S(y), S(x + w), S(y + 30)};
    SelectObject(dc, f ? f : font);
    SetTextColor(dc, c);
    DrawTextW(dc, s.c_str(), -1, &r, align | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
}

static void paint() {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(pill, &ps);
    RECT r; GetClientRect(pill, &r);
    HBRUSH bg = CreateSolidBrush(RGB(28, 28, 32));
    FillRect(dc, &r, bg);
    DeleteObject(bg);
    SetBkMode(dc, TRANSPARENT);
    const COLORREF white = RGB(235, 235, 240), grey = RGB(140, 140, 150), blue = RGB(120, 200, 255), red = RGB(255, 120, 120);

    int pending = 0;
    for (auto& t : tasks) if (!t.done) pending++;
    wchar_t clock[16] = L"";
    if (focusEnd) {
        ULONGLONG now = GetTickCount64();
        int left = focusEnd > now ? (int)((focusEnd - now + 999) / 1000) : 0;
        swprintf(clock, 16, L"%02d:%02d", left / 60, left % 60);
    }
    std::wstring head = !connected ? L"Starting..." : view == TRASH ? L"Trash"
        : view == TOP3 ? L"Good day! Your top tasks" : std::to_wstring(pending) + L" pending";
    if (focusEnd && !expanded) head += std::wstring(L"  \u2022 ") + clock;
    if (pinned) head += L"  \u2022 pinned";
    text(dc, head, 10, 5, expanded ? W - 20 : 200, white, 0, DT_CENTER);

    if (expanded) {
        text(dc, L"Find", 20, 40, 44, grey);
        text(dc, focusEnd ? std::wstring(L"Stop ") + clock : L"Focus 25m", 226, 40, 78, blue);
        text(dc, view == LIST ? L"Trash" : L"Back", 308, 40, 44, blue);
        std::vector<Task> v = visible();
        if (v.empty()) text(dc, L"Nothing here.", 10, 74, W - 20, grey, 0, DT_CENTER);
        std::wstring now = stamp();
        for (int i = 0; i < shown(); i++) {
            Task& t = v[scrollTop + i];
            int y = 74 + i * 30;
            if (!t.tag.empty())
                text(dc, L"\u25cf", 14, y, 14, t.tag == L"Uni" ? blue : t.tag == L"Projects" ? RGB(255, 190, 80) : RGB(130, 220, 130));
            text(dc, view == TRASH ? L"\u21ba" : t.done ? L"\u2611" : L"\u2610", 30, y, 20, blue);
            text(dc, t.title, 52, y, t.due.empty() ? 262 : 184, t.done ? grey : white, t.done ? strike : font);
            if (!t.due.empty())
                text(dc, t.due.substr(0, 10) == now.substr(0, 10) ? t.due.substr(11) : t.due.substr(5, 5),
                     240, y, 68, !t.done && t.due <= now ? red : grey, 0, DT_RIGHT);
            text(dc, L"\u00d7", 320, y, 24, red, 0, DT_CENTER);
        }
        text(dc, L"Add", 18, MulDiv(r.bottom, 96, dpi) - 41, 32, grey);
    }
    EndPaint(pill, &ps);
}

static void click(int x, int y) {
    if (y < 70) { // toolbar
        if (x >= 226 && x < 306) focusEnd = focusEnd ? 0 : GetTickCount64() + 25 * 60 * 1000;
        if (x >= 306) { view = view == LIST ? TRASH : LIST; scrollTop = 0; refresh(); }
        InvalidateRect(pill, 0, TRUE);
        return;
    }
    int row = (y - 74) / 30;
    if (y < 74 || row >= shown()) return;
    std::wstring id = std::to_wstring(visible()[scrollTop + row].id);
    if (view == TRASH) {
        if (x >= 320) {
            busy = true;
            int c = MessageBoxW(pill, L"Delete this task forever?", L"Trash", MB_YESNO | MB_ICONWARNING);
            busy = false;
            if (c == IDYES) run(L"PURGE " + id);
        } else if (x < 52) run(L"RESTORE " + id);
    } else run((x >= 320 ? L"DELETE_TASK " : L"TOGGLE_TASK ") + id);
}

static LRESULT CALLBACK pillProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    int x = MulDiv(GET_X_LPARAM(l), 96, dpi), y = MulDiv(GET_Y_LPARAM(l), 96, dpi);
    switch (m) {
    case WM_PAINT: paint(); return 0;
    case WM_TIMER: {
        if (busy) return 0;
        if (!connected) refresh();
        else checkAlerts();
        POINT p; RECT r;
        GetCursorPos(&p); GetWindowRect(h, &r);
        bool inside = PtInRect(&r, p) && IsWindowVisible(h);
        HWND f = GetFocus();
        bool typing = (f == input || f == search) && (hold || GetWindowTextLengthW(f) > 0);
        if (inside) {
            leftAt = 0;
            if (!expanded && !hoverPaused) open();
        } else if (expanded && !pinned && !typing) {
            if (!leftAt) leftAt = GetTickCount();
            else if (GetTickCount() - leftAt > 200) collapse();
        }
        static DWORD tick;
        if (focusEnd && GetTickCount() - tick > 500) { tick = GetTickCount(); InvalidateRect(h, 0, TRUE); }
        return 0;
    }
    case WM_HOTKEY:
        if (busy) return 0;
        if (w == 1) ShowWindow(h, IsWindowVisible(h) ? SW_HIDE : SW_SHOWNOACTIVATE);
        else {
            ShowWindow(h, SW_SHOW);
            view = LIST;
            SetWindowTextW(search, L"");
            expanded = hold = true;
            refresh();
            SetForegroundWindow(h);
            SetFocus(input);
        }
        return 0;
    case WM_COMMAND:
        if ((HWND)l == search && HIWORD(w) == EN_CHANGE) { scrollTop = 0; if (view == TOP3) view = LIST; if (expanded) layout(); }
        return 0;
    case WM_LBUTTONDOWN:
        if (y < 38) { // header: drag to move, click to pin
            RECT a, b;
            GetWindowRect(h, &a);
            ReleaseCapture();
            SendMessageW(h, WM_NCLBUTTONDOWN, HTCAPTION, 0);
            GetWindowRect(h, &b);
            if (a.left != b.left || a.top != b.top) {
                anchorX = (b.left + b.right) / 2;
                anchorY = b.top;
                saveSettings();
            } else {
                pinned = !pinned;
                if (pinned && !expanded) open();
            }
            InvalidateRect(h, 0, TRUE);
        } else if (expanded) click(x, y);
        return 0;
    case WM_RBUTTONUP:
        if (expanded && view != TRASH && y >= 74 && (y - 74) / 30 < shown())
            taskMenu(visible()[scrollTop + (y - 74) / 30]);
        return 0;
    case WM_MOUSEWHEEL:
        scrollTop += GET_WHEEL_DELTA_WPARAM(w) > 0 ? -1 : 1;
        scrollTop = std::max(0, std::min(scrollTop, (int)visible().size() - ROWS));
        InvalidateRect(h, 0, TRUE);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

void createPill(HINSTANCE inst) {
    HDC screen = GetDC(0);
    dpi = GetDeviceCaps(screen, LOGPIXELSX);
    ReleaseDC(0, screen);
    LOGFONTW lf{};
    lf.lfHeight = -S(14);
    wcscpy(lf.lfFaceName, L"Segoe UI");
    font = CreateFontIndirectW(&lf);
    lf.lfStrikeOut = TRUE;
    strike = CreateFontIndirectW(&lf);

    anchorX = GetSystemMetrics(SM_CXSCREEN) / 2;
    anchorY = S(8);
    FILE* f = fopen("data\\settings.txt", "r");
    if (f) {
        if (fscanf(f, "%d %d %d %d", &anchorX, &anchorY, &alpha, &summaryDay) < 3) alpha = 100;
        fclose(f);
    }
    if (alpha != 80 && alpha != 60) alpha = 100;

    WNDCLASSW wc{};
    wc.lpfnWndProc = pillProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(0, IDC_ARROW);
    wc.lpszClassName = L"PAPill";
    RegisterClassW(&wc);
    pill = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED, L"PAPill", L"", WS_POPUP | WS_CLIPCHILDREN,
                           0, 0, S(220), S(40), 0, 0, inst, 0);
    HWND* boxes[] = {&search, &input};
    for (HWND* box : boxes) {
        *box = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 0, 0, pill, 0, inst, 0);
        SendMessageW(*box, WM_SETFONT, (WPARAM)font, TRUE);
        SendMessageW(*box, EM_SETLIMITTEXT, 250, 0);
        oldEdit = (WNDPROC)SetWindowLongPtrW(*box, GWLP_WNDPROC, (LONG_PTR)editProc);
    }
    setOpacity(alpha);
    layout();
    ShowWindow(pill, SW_SHOWNOACTIVATE);
    bool a = RegisterHotKey(pill, 1, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'H');
    bool b = RegisterHotKey(pill, 2, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, VK_SPACE);
    SetTimer(pill, 1, 100, 0);
    if (!a || !b) {
        busy = true;
        MessageBoxW(0, L"Another app already uses Ctrl+Alt+H or Ctrl+Alt+Space, so that shortcut is off.", L"Personal Assistant", MB_ICONWARNING);
        busy = false;
    }
}
