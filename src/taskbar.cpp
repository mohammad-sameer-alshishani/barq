// Everything that touches the taskbar of Windows. Each change is written down first, so that a
// second, tiny process (the guard) can undo it should Barq ever end without doing so itself.
#include "core.h"
#include <atomic>
#include <thread>

vector<TrayIcon> tray;
static HWND fake = nullptr;
static bool hidden_bar = false;

static wstring restore_file() { return data_dir() + L"\\restore.txt"; }
static HWND real_tray() { // Explorer's own, not the stand-in below
    for (HWND h = nullptr; (h = FindWindowExW(nullptr, h, L"Shell_TrayWnd", nullptr));) {
        DWORD pid;
        GetWindowThreadProcessId(h, &pid);
        if (pid != GetCurrentProcessId()) return h;
    }
    return nullptr;
}
template <class F> static void each_bar(F f) {
    if (HWND h = real_tray()) f(h);
    for (HWND h = nullptr; (h = FindWindowExW(nullptr, h, L"Shell_SecondaryTrayWnd", nullptr));) f(h);
}
static HWND desktop_list() {
    HWND v = FindWindowExW(FindWindowW(L"Progman", nullptr), nullptr, L"SHELLDLL_DefView", nullptr);
    for (HWND w = nullptr; !v && (w = FindWindowExW(nullptr, w, L"WorkerW", nullptr));) v = FindWindowExW(w, nullptr, L"SHELLDLL_DefView", nullptr);
    return v ? FindWindowExW(v, nullptr, L"SysListView32", nullptr) : nullptr;
}
static bool icons_hidden = false;
void icons_desktop(bool show) {
    if (show == !icons_hidden) return;
    icons_hidden = !show;
    mark_restore();
    if (HWND l = desktop_list()) ShowWindowAsync(l, show ? SW_SHOWNA : SW_HIDE);
}

static UINT bar_state = 0;
static int bar_kept = -1; // how it was before the last time, told by restore.txt while Explorer was not there yet
extern vector<HWND> glass_windows(); // glass.cpp
void mark_restore() {
    if (demo) return;
    auto g = glass_windows(), tops = top_windows();
    for (HWND h : pale_windows()) g.push_back(h);
    if (!hidden_bar && !icons_hidden && g.empty() && tops.empty() && !night_changed()) { DeleteFileW(restore_file().c_str()); return; }
    string o = "by " + std::to_string(GetCurrentProcessId()) + "\nbar " + std::to_string(hidden_bar ? (int)bar_state : -1) + "\nicons " + std::to_string(icons_hidden) + "\n";
    if (night_changed()) o += "night 1\n";
    for (HWND h : g) o += "glass " + std::to_string((ULONGLONG)h) + "\n";
    for (HWND h : tops) o += "top " + std::to_string((ULONGLONG)h) + "\n";
    write_file(restore_file(), o);
    static bool guarded = false;
    if (!guarded) { // the guard sleeps until this process ends
        guarded = true;
        wstring c = L"\"" + exe_path() + L"\" --guard " + std::to_wstring(GetCurrentProcessId()) + L" --data \"" + data_dir() + L"\"";
        STARTUPINFOW si{sizeof si};
        PROCESS_INFORMATION pi{};
        if (CreateProcessW(nullptr, c.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | DETACHED_PROCESS, nullptr, nullptr, &si, &pi)) CloseHandle(pi.hProcess), CloseHandle(pi.hThread);
    }
}
static void set_state(HWND h, UINT s) {
    APPBARDATA d{sizeof d, h};
    d.lParam = s;
    SHAppBarMessage(ABM_SETSTATE, &d);
}
void taskbar_hide(bool hide) {
    HWND h = real_tray();
    if (!h || hide == hidden_bar) return;
    APPBARDATA d{sizeof d, h};
    if (hide) {
        bar_state = bar_kept >= 0 ? (UINT)bar_kept : (UINT)SHAppBarMessage(ABM_GETSTATE, &d), bar_kept = -1;
        hidden_bar = true;
        mark_restore();
        set_state(h, ABS_AUTOHIDE); // gives its strip of the screen back
        each_bar([](HWND x) { ShowWindowAsync(x, SW_HIDE); });
    } else {
        hidden_bar = false;
        set_state(h, bar_state);
        each_bar([](HWND x) { ShowWindowAsync(x, SW_SHOWNA); });
        mark_restore();
    }
}
void taskbar_keep() {
    if (!hidden_bar) return;
    each_bar([](HWND x) { if (IsWindowVisible(x)) ShowWindowAsync(x, SW_HIDE); });
}
// by: only what that process left behind. Barq may have been started again in the meantime.
void restore_everything(DWORD by) {
    auto theirs = [&] { return by && read_file(restore_file()).rfind("by " + std::to_string(by) + "\n", 0) != 0; };
    string s = read_file(restore_file());
    if (s.empty() || theirs()) return;
    for (auto& l : split(wide(s), L'\n')) {
        auto f = split(l, L' ');
        if (f.size() < 2) continue;
        long long v = _wtoi64(f[1].c_str());
        if (f[0] == L"bar" && v >= 0) {
            each_bar([](HWND x) { ShowWindowAsync(x, SW_SHOWNA); });
            if (HWND h = real_tray()) set_state(h, (UINT)v);
            else bar_kept = (int)v;
        } else if (f[0] == L"icons" && v) {
            if (HWND x = desktop_list()) ShowWindowAsync(x, SW_SHOWNA);
        } else if (f[0] == L"top" && IsWindow((HWND)v)) {
            SetWindowPos((HWND)v, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        } else if (f[0] == L"night") {
            night_restore();
        } else if (f[0] == L"glass" && IsWindow((HWND)v)) {
            SetLayeredWindowAttributes((HWND)v, 0, 255, LWA_ALPHA);
            SetWindowLongW((HWND)v, GWL_EXSTYLE, GetWindowLongW((HWND)v, GWL_EXSTYLE) & ~WS_EX_LAYERED);
        }
    }
    if (!theirs()) DeleteFileW(restore_file().c_str());
}
int guard_main(DWORD pid) {
    if (HANDLE p = OpenProcess(SYNCHRONIZE, FALSE, pid)) {
        SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
        WaitForSingleObject(p, INFINITE);
        CloseHandle(p);
    }
    Sleep(300);
    restore_everything(pid); // does nothing if Barq has tidied up itself
    // Explorer sometimes hides its taskbar once more while it settles. Stay until it is really there.
    for (int n = 0; n < 20 && !FindWindowW(L"BarqHost", nullptr); ++n) {
        each_bar([](HWND x) { if (!IsWindowVisible(x)) ShowWindowAsync(x, SW_SHOWNA); });
        Sleep(250);
    }
    return 0;
}

// ---------------------------------------------------------------- room at the edge of the screen
// Explorer takes its time to give back the strip of its hidden taskbar, and on some PCs keeps it. Whoever
// wants the lower edge is then pushed up by just that much, although nothing is to be seen there.
#ifdef BARQ_PROF
int test_strip = 0;
#endif
static int strip_of(HMONITOR m) { // how high the hidden taskbar of this screen is
#ifdef BARQ_PROF
    if (test_strip) return test_strip;
#endif
    if (!hidden_bar) return 0;
    int h = 0;
    each_bar([&](HWND x) { RECT r; if (MonitorFromWindow(x, MONITOR_DEFAULTTONEAREST) == m && GetWindowRect(x, &r)) h = r.bottom - r.top; });
    return h;
}
Room room_at(int edge, int given, int size, int strip) {
    int gap = edge - given;
    if (gap <= 0 || !strip || gap > strip + 2) return {given - size, given, given, true}; // nothing in the way, or a bar of somebody else
    return {given - std::max(1, size - gap), given, edge, false}; // together with that strip it is the size that was asked for
}
bool selftest_room() {
    Room a = room_at(1920, 1920, 74, 48), b = room_at(1920, 1872, 74, 48), c = room_at(1920, 1860, 74, 48), d = room_at(1920, 1872, 74, 0);
    return a.top == 1846 && a.floor == 1920 && a.settled && b.top == 1846 && b.floor == 1920 && !b.settled && c.top == 1786 && c.floor == 1860 && c.settled && d.floor == 1872;
}
void taskbar_nudge(bool hard) { // asks for the strip once more
    HWND h = real_tray();
    if (!h || !hidden_bar) return;
    APPBARDATA d{sizeof d, h};
    if (!((UINT)SHAppBarMessage(ABM_GETSTATE, &d) & ABS_AUTOHIDE)) set_state(h, ABS_AUTOHIDE);
    else if (hard) set_state(h, 0), set_state(h, ABS_AUTOHIDE), taskbar_keep();
}
// Our own requests go to Explorer directly: the stand-in steps back for a moment.
struct StepBack {
    StepBack() { if (fake) SetWindowPos(fake, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); }
    ~StepBack() { if (fake) SetWindowPos(fake, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); }
};
bool reserve(HWND h, HMONITOR m, UINT edge, int size, int* floor) {
    StepBack back;
    APPBARDATA d{sizeof d, h};
    d.uCallbackMessage = WM_APPBAR;
    [[maybe_unused]] auto r1 = SHAppBarMessage(ABM_NEW, &d);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(m, &mi);
    d.uEdge = edge, d.rc = mi.rcMonitor;
    if (edge == ABE_TOP) d.rc.bottom = d.rc.top + size;
    else d.rc.top = d.rc.bottom - size;
    [[maybe_unused]] auto r2 = SHAppBarMessage(ABM_QUERYPOS, &d);
    Room q{0, 0, 0, true};
    if (edge == ABE_TOP) d.rc.bottom = d.rc.top + size;
    else {
#ifdef BARQ_PROF
        d.rc.bottom = std::min(d.rc.bottom, mi.rcMonitor.bottom - test_strip);
#endif
        q = room_at(mi.rcMonitor.bottom, d.rc.bottom, size, strip_of(m)), d.rc.top = q.top;
    }
    [[maybe_unused]] auto r3 = SHAppBarMessage(ABM_SETPOS, &d);
#ifdef BARQ_PROF
    GetMonitorInfoW(m, &mi);
    static string log;
    log += utf8(fmt(L"%llu edge %u size %d: new %d query %d set %d rc %d,%d,%d,%d work %d..%d front %p fake %p\n", GetTickCount64() % 1000000, edge, size, (int)r1, (int)r2, (int)r3, d.rc.left, d.rc.top, d.rc.right, d.rc.bottom, mi.rcWork.top, mi.rcWork.bottom, FindWindowW(L"Shell_TrayWnd", nullptr), fake));
    write_file(data_dir() + L"\\ab.txt", log);
#endif
    if (floor) *floor = q.floor;
    return q.settled;
}
void unreserve(HWND h) {
    StepBack back;
    APPBARDATA d{sizeof d, h};
    SHAppBarMessage(ABM_REMOVE, &d);
}

// ---------------------------------------------------------------- icons of programs in the background
// Programs send their icon to the first window of the class Shell_TrayWnd. Ours stands in front,
// takes a copy and passes everything on to Explorer, which stays fully informed.
#pragma pack(push, 4)
struct Nid32 {
    DWORD cbSize, hWnd, uID, uFlags, uCallbackMessage, hIcon;
    WCHAR szTip[128];
    DWORD dwState, dwStateMask;
    WCHAR szInfo[256];
    DWORD uVersion;
    WCHAR szInfoTitle[64];
    DWORD dwInfoFlags;
    GUID guidItem;
    DWORD hBalloonIcon;
};
struct TrayData { DWORD magic, message; Nid32 nid; };
#pragma pack(pop)

static ComPtr<ID2D1Bitmap> from_hicon(HICON i) {
    if (!i) return {};
    ComPtr<IWICBitmap> b;
    ComPtr<IWICFormatConverter> c;
    if (FAILED(wic->CreateBitmapFromHICON(i, &b)) || FAILED(wic->CreateFormatConverter(&c)) || FAILED(c->Initialize(b.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return {};
    UINT w, h;
    c->GetSize(&w, &h);
    if (w > 256 || h > 256 || !w || !h) return {};
    vector<uint32_t> px((size_t)w * h);
    c->CopyPixels(nullptr, w * 4, (UINT)px.size() * 4, (BYTE*)px.data());
    return make_bitmap(px.data(), w, h);
}
static void tray_take(const TrayData& t, size_t len) {
    if (len < offsetof(TrayData, nid) + offsetof(Nid32, szTip)) return;
    TrayData d{};
    memcpy(&d, &t, std::min(len, sizeof d));
    auto& n = d.nid;
    HWND h = (HWND)(LONG_PTR)(LONG)n.hWnd;
    bool g = n.uFlags & NIF_GUID;
    auto it = std::find_if(tray.begin(), tray.end(), [&](auto& x) { return g && x.has_guid ? x.guid == n.guidItem : x.h == h && x.uid == n.uID; });
    if (d.message == NIM_DELETE) {
        if (it != tray.end()) tray.erase(it), panels_touch(), shell_update();
        return;
    }
    if (d.message == NIM_SETVERSION) {
        if (it != tray.end()) it->ver = n.uVersion;
        return;
    }
    if (d.message != NIM_ADD && d.message != NIM_MODIFY) return;
    if (it == tray.end()) {
        if (!IsWindow(h)) return;
        tray.push_back({h, n.uID, 0, 0, n.guidItem, g});
        it = tray.end() - 1;
    }
    if (n.uFlags & NIF_MESSAGE) it->msg = n.uCallbackMessage;
    if (n.uFlags & NIF_TIP) n.szTip[127] = 0, it->tip = n.szTip;
    if (n.uFlags & NIF_STATE && n.dwStateMask & NIS_HIDDEN) it->hidden = n.dwState & NIS_HIDDEN;
    if (n.uFlags & NIF_ICON) it->hi = (HICON)(LONG_PTR)(LONG)n.hIcon, it->bmp = from_hicon(it->hi);
    if (d.message == NIM_ADD || n.uFlags & (NIF_ICON | NIF_STATE)) panels_touch(), shell_update();
}
static LRESULT CALLBACK tray_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_COPYDATA) {
        auto* c = (COPYDATASTRUCT*)l;
        if (c->dwData == 1 && c->cbData >= 32) tray_take(*(TrayData*)c->lpData, c->cbData);
        DWORD_PTR res = 0;
        if (HWND r = real_tray()) SendMessageTimeoutW(r, m, w, l, SMTO_ABORTIFHUNG | SMTO_BLOCK, 1500, &res);
        return (LRESULT)res;
    }
    // Buttons on taskbar icons and a few other private messages belong to Explorer.
    if (m == WM_COMMAND || m >= WM_USER) {
        if (HWND r = real_tray()) return PostMessageW(r, m, w, l);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
void tray_start() {
    if (fake || demo) return;
    WNDCLASSW c{};
    c.lpfnWndProc = tray_proc, c.hInstance = GetModuleHandleW(nullptr), c.lpszClassName = L"Shell_TrayWnd";
    RegisterClassW(&c);
    fake = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, L"Shell_TrayWnd", L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, c.hInstance, nullptr);
    if (!fake) return;
    ChangeWindowMessageFilterEx(fake, WM_COPYDATA, MSGFLT_ALLOW, nullptr);
    SetWindowPos(fake, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    // Asks all programs to say again which icons they have.
    SendNotifyMessageW(HWND_BROADCAST, RegisterWindowMessageW(L"TaskbarCreated"), 0, 0);
}
void tray_stop() {
    if (fake) DestroyWindow(fake), fake = nullptr;
    tray.clear();
}
void tray_keep() { // stay in front, and drop icons whose program is gone
    if (!fake) return;
    if (FindWindowW(L"Shell_TrayWnd", nullptr) != fake) SetWindowPos(fake, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    if (std::erase_if(tray, [](auto& t) { return !IsWindow(t.h); })) shell_update(), panels_touch();
}
void tray_click(const TrayIcon& t, bool right) {
    DWORD pid;
    GetWindowThreadProcessId(t.h, &pid);
    AllowSetForegroundWindow(pid);
    POINT p;
    GetCursorPos(&p);
    auto say = [&](UINT m) {
        if (t.ver >= 4) SendNotifyMessageW(t.h, t.msg, MAKEWPARAM(p.x, p.y), MAKELPARAM(m, t.uid));
        else SendNotifyMessageW(t.h, t.msg, t.uid, m);
    };
    say(right ? WM_RBUTTONDOWN : WM_LBUTTONDOWN), say(right ? WM_RBUTTONUP : WM_LBUTTONUP);
    if (t.ver >= 3) say(right ? WM_CONTEXTMENU : NIN_SELECT);
}

// ---------------------------------------------------------------- the Windows key
// Looks only at the Windows key and V, at Ctrl+Shift+Esc, and at Alt+Tab with the keys that belong to it.
// With the preview of files on (peekfile.cpp) also at the space bar, and at when a letter was typed, not which one.
// Nothing else is looked at, kept or sent anywhere.
static HHOOK hook;
static DWORD hook_thread;
static bool win_alone, ate_v;
static bool tabbing;
static std::atomic<int> keys_want{0}; // 1: the Windows key and Win+V, 2: Ctrl+Shift+Esc, 4: Alt+Tab, 8: the space bar in Explorer
static LRESULT CALLBACK on_key(int code, WPARAM w, LPARAM l) {
    auto* k = (KBDLLHOOKSTRUCT*)l;
    if (code == HC_ACTION && !(k->flags & LLKHF_INJECTED)) {
        bool win = k->vkCode == VK_LWIN || k->vkCode == VK_RWIN, down = w == WM_KEYDOWN || w == WM_SYSKEYDOWN;
        int want = keys_want;
        if ((want & 8) && peekfile_key(k->vkCode, down)) return 1;
        if ((want & 2) && down && k->vkCode == VK_ESCAPE && GetAsyncKeyState(VK_CONTROL) < 0 && GetAsyncKeyState(VK_SHIFT) < 0 && GetAsyncKeyState(VK_MENU) >= 0) {
            PostMessageW(host, WM_HOOKKEY, 2, 0);
            return 1;
        }
        if (want & 4) {
            auto say = [](int n) { PostMessageW(host, WM_HOOKKEY, n, 0); return (LRESULT)1; };
            DWORD v = k->vkCode;
            if (v == VK_TAB && down && k->flags & LLKHF_ALTDOWN && GetAsyncKeyState(VK_CONTROL) >= 0 && (tabbing || !play.on)) {
                if (!tabbing) tabbing = true, send_keys({0xE8}); // so that Alt alone does not open the menu of the program
                return say(GetAsyncKeyState(VK_SHIFT) < 0 ? 4 : 3);
            }
            if (tabbing) {
                if (!down && (v == VK_MENU || v == VK_LMENU || v == VK_RMENU)) tabbing = false, say(5);
                else if (v == VK_ESCAPE) { if (down) say(6); else tabbing = false; return 1; }
                else if (v == VK_TAB) return 1;
                else if (v >= VK_LEFT && v <= VK_DOWN) return down ? say(v == VK_LEFT ? 7 : v == VK_RIGHT ? 8 : v == VK_UP ? 9 : 10) : 1;
            }
        }
        if (!(want & 1)) return CallNextHookEx(nullptr, code, w, l);
        if (win && down) win_alone = true;
        else if (down) {
            bool held = GetAsyncKeyState(VK_LWIN) < 0 || GetAsyncKeyState(VK_RWIN) < 0;
            win_alone = false;
            if (held && k->vkCode == 'V' && GetAsyncKeyState(VK_SHIFT) >= 0 && GetAsyncKeyState(VK_CONTROL) >= 0) {
                ate_v = true;
                send_keys({0xE8}); // a key nobody uses, so that Start stays closed
                PostMessageW(host, WM_HOOKKEY, 1, 0);
                return 1;
            }
        } else if (k->vkCode == 'V' && ate_v) { ate_v = false; return 1; }
        else if (win && win_alone) {
            win_alone = false;
            send_keys({0xE8});
            PostMessageW(host, WM_HOOKKEY, 0, 0);
        }
    }
    return CallNextHookEx(nullptr, code, w, l);
}
void keys_start() {
    keys_want = (cfg.b("keys.win", true) ? 1 : 0) | (cfg.b("tasks.own", true) && cfg.b("keys.tasks", true) ? 2 : 0) | (cfg.b("keys.tabs", false) ? 4 : 0) | (cfg.b("peekfile.on", false) ? 8 : 0);
    if (!keys_want) return keys_stop();
    if (hook_thread || demo) return;
    HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    std::thread([ready] { // a thread of its own: typing never waits for our painting
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
        hook_thread = GetCurrentThreadId();
        hook = SetWindowsHookExW(WH_KEYBOARD_LL, on_key, GetModuleHandleW(nullptr), 0);
        SetEvent(ready);
        MSG m;
        while (GetMessageW(&m, nullptr, 0, 0) > 0) {}
        if (hook) UnhookWindowsHookEx(hook);
        hook = nullptr;
    }).detach();
    WaitForSingleObject(ready, 1000);
    CloseHandle(ready);
}
void keys_stop() {
    if (hook_thread) PostThreadMessageW(hook_thread, WM_QUIT, 0, 0);
    hook_thread = 0;
}

// Explorer was started anew: its taskbar is back and knows nothing of us.
// At the sign-in Barq may be there before Explorer. Then its taskbar is hidden as soon as it answers, before anybody has seen it.
static constexpr UINT_PTR T_AWAIT = 500;
static bool waits = false;
static int step_ = 0;
static ULONGLONG wait_from = 0, tray_at = 0;
static std::function<void(int)> then_;
static HWND known = nullptr;
bool explorer_there() { return real_tray() != nullptr; }
bool explorer_waits() { return waits; }
static void CALLBACK await_look(HWND h, UINT, UINT_PTR t, DWORD) {
    ULONGLONG n = GetTickCount64();
    DWORD_PTR r;
    HWND b = real_tray();
    if (!b) { if (n - wait_from > 60000) SetTimer(h, t, 1000, await_look); return; } // another shell, or none at all
    if (!step_) {
        if (!SendMessageTimeoutW(b, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 15, &r)) return;
        step_ = 1, tray_at = n, known = b, SetTimer(h, t, 60, await_look), then_(1);
    }
    taskbar_keep(); // for some seconds Explorer may still show it once more
    if (step_ == 1 && (FindWindowExW(FindWindowW(L"Progman", nullptr), nullptr, L"SHELLDLL_DefView", nullptr) || desktop_list() || n - tray_at > 8000)) step_ = 2, waits = false, then_(2);
    if (step_ == 2 && n - tray_at > 20000) KillTimer(h, t);
}
void explorer_await(std::function<void(int)> then) { waits = true, step_ = 0, wait_from = GetTickCount64(), then_ = std::move(then), SetTimer(host, T_AWAIT, 60, await_look); }
void taskbar_again() {
    HWND now = real_tray();
    if (now == known) return;
    bool first = !known;
    known = now;
    if (first) return;
    if (hidden_bar) hidden_bar = false, taskbar_hide(true);
    shell_build(), cards_build();
}
