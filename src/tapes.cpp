// Clicks and typing once recorded, done again with one shortcut. The mouse and the keyboard are only listened to while the
// red strip is on the screen. What was recorded is kept encrypted for this user of this PC. While it is done again every
// click must meet a window of the same program, and typing the same program in front; any touch of the real mouse or
// keyboard ends it. Never in a game: programs against cheating do not like such things, and they are right.
#include "core.h"
#include <atomic>
#include <mutex>
#include <thread>
#include <wincrypt.h>
#pragma comment(lib, "crypt32.lib")

namespace {
enum { MOVE, DOWN_, UP_, ROLL, KEY, KEYUP };
struct Step { int what = 0, ms = 0, x = 0, y = 0, n = 0, more = 0, win = -1; }; // ms since the one before; n: the button, the wheel or the key; more: scan code and whether it is one of the extended
struct Target { wstring exe, cls; RECT r{}; };
struct Tape { wstring name; vector<Target> wins; vector<Step> v; float speed = 1; int times = 1; int length() const { long long n = 0; for (auto& s : v) n += s.ms; return (int)(n / 1000); } };
constexpr int MOST_MS = 5 * 60 * 1000, MARK = 0x42415251;
enum { IDLE, RECORDS, PLAYS };
}
static void tapes_over(bool clicked);
static std::atomic<int> state{IDLE};
static std::atomic<bool> halt{false};
static std::mutex lock_;
static Tape now_;                          // what is being recorded
static ULONGLONG last_at = 0, began = 0;
static POINT last_move{};
static wstring why;                        // it ended before its end
static std::atomic<int> part{0};           // of a thousand
static wstring playing;
static std::atomic<DWORD> hook_thread{0};
static wstring dir_() { return data_dir() + L"\\tapes"; }
static wstring safe(wstring n) { for (auto& c : n) if (wcschr(L"\\/:*?\"<>|", c) || c < 32) c = L' '; n = trim(n); while (!n.empty() && n.back() == L'.') n.pop_back(); if (n.size() > 40) n.resize(40); return trim(n); }

// ================================================================ the file
static string crypt_(const string& s, bool in) {
    DATA_BLOB a{(DWORD)s.size(), (BYTE*)s.data()}, b{};
    if (!(in ? CryptProtectData(&a, L"Barq", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &b) : CryptUnprotectData(&a, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &b))) return "";
    string o((char*)b.pbData, b.cbData);
    SecureZeroMemory(b.pbData, b.cbData), LocalFree(b.pbData);
    return o;
}
static string text_of(const Tape& t) {
    wstring o = fmt(L"barqtape 1 %.2f %d\n", t.speed, t.times);
    for (auto& w : t.wins) o += L"w|" + w.exe + L"|" + (w.cls.empty() ? L"-" : w.cls) + fmt(L"|%d|%d|%d|%d\n", w.r.left, w.r.top, w.r.right, w.r.bottom);
    for (auto& s : t.v) o += fmt(L"%d %d %d %d %d %d %d\n", s.what, s.ms, s.x, s.y, s.n, s.more, s.win);
    return utf8(o);
}
static bool parse(const string& s, Tape& t) {
    bool head = false;
    for (auto& raw : split(wide(s), L'\n')) {
        wstring l = trim(raw);
        if (!head) { if (swscanf_s(l.c_str(), L"barqtape 1 %f %d", &t.speed, &t.times) != 2) return false; head = true, t.speed = std::clamp(t.speed, .5f, 8.f), t.times = std::clamp(t.times, 1, 1000); continue; }
        if (l[0] == L'w') {
            auto f = split(l, L'|');
            if (f.size() != 7) return false;
            t.wins.push_back({f[1], f[2] == L"-" ? L"" : f[2], {_wtoi(f[3].c_str()), _wtoi(f[4].c_str()), _wtoi(f[5].c_str()), _wtoi(f[6].c_str())}});
            continue;
        }
        Step q;
        if (swscanf_s(l.c_str(), L"%d %d %d %d %d %d %d", &q.what, &q.ms, &q.x, &q.y, &q.n, &q.more, &q.win) != 7 || q.what < MOVE || q.what > KEYUP || q.win >= (int)t.wins.size() || t.v.size() > 60000) return false;
        q.ms = std::clamp(q.ms, 0, 60000), t.v.push_back(q);
    }
    return head && !t.v.empty();
}
static bool tape_read(const wstring& name, Tape& t) { t.name = name; return parse(crypt_(read_file(dir_() + L"\\" + name + L".tape"), false), t); }
static bool tape_write(const Tape& t) { SHCreateDirectoryExW(nullptr, dir_().c_str(), nullptr); string c = crypt_(text_of(t), true); return !c.empty() && write_file(dir_() + L"\\" + t.name + L".tape", c); }
static vector<wstring> names;
static bool listed = false;
vector<wstring> tapes_names() {
    if (demo) return {T(L"Open my morning pages", L"افتح صفحات الصبح"), T(L"Fill in the form", L"عبّي النموذج")};
    if (listed) return names;
    listed = true, names.clear();
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW((dir_() + L"\\*.tape").c_str(), &f);
    if (h == INVALID_HANDLE_VALUE) return names;
    do { wstring n = f.cFileName; names.push_back(n.substr(0, n.size() - 5)); } while (FindNextFileW(h, &f));
    FindClose(h);
    return names;
}

// ================================================================ which window
static Target target_of(HWND h) {
    wchar_t c[128]{};
    GetClassNameW(h, c, 128);
    Target t{lower(window_path(h)), c};
    for (auto* s : {&t.exe, &t.cls}) for (auto& x : *s) if (x == L'|' || x < 32) x = L' ';
    if (t.exe.empty()) t.exe = L"-";
    GetWindowRect(h, &t.r);
    return t;
}
static int win_of(Tape& t, HWND h) { // its number in the recording
    if (!h) return -1;
    Target q = target_of(h);
    for (int i = (int)t.wins.size(); i-- > 0;) if (t.wins[i].exe == q.exe && t.wins[i].cls == q.cls && EqualRect(&t.wins[i].r, &q.r)) return i;
    t.wins.push_back(q);
    return (int)t.wins.size() - 1;
}
static bool is_target(HWND h, const Target& t, bool cls) {
    if (!h || !IsWindowVisible(h) || IsIconic(h)) return false;
    if (cls) { wchar_t c[128]{}; GetClassNameW(h, c, 128); wstring q = c; for (auto& x : q) if (x == L'|' || x < 32) x = L' '; if (q != t.cls) return false; }
    wstring e = lower(window_path(h));
    return (e.empty() ? L"-" : e) == t.exe;
}
static HWND find_target(const Target& t, POINT at) { // the one that lies there, or else the topmost of that kind
    HWND h = WindowFromPoint(at);
    if (h) h = GetAncestor(h, GA_ROOT);
    if (is_target(h, t, true)) return h;
    struct P { const Target& t; HWND h = nullptr; } p{t};
    EnumWindows([](HWND w, LPARAM l) -> BOOL { auto& p = *(P*)l; if (is_target(w, p.t, true)) { p.h = w; return FALSE; } return TRUE; }, (LPARAM)&p);
    return p.h;
}

// ================================================================ recording
static void put(Step s) { // on the thread of the hooks
    std::lock_guard<std::mutex> g(lock_);
    ULONGLONG t = GetTickCount64();
    s.ms = (int)std::min<ULONGLONG>(t - last_at, 60000), last_at = t;
    if (now_.v.size() < 60000) now_.v.push_back(s);
}
static bool password_here() { // the old kind of fields says so; those of a browser do not
    GUITHREADINFO g{sizeof g};
    if (!GetGUIThreadInfo(0, &g) || !g.hwndFocus) return false;
    wchar_t c[32]{};
    GetClassNameW(g.hwndFocus, c, 32);
    return !_wcsicmp(c, L"Edit") && (GetWindowLongW(g.hwndFocus, GWL_STYLE) & ES_PASSWORD);
}
struct Hand { // a hand on the mouse, and not a desk that shakes or the mouse being put somewhere by this file
    int sum = 0;
    ULONGLONG at = 0;
    bool feed(int off, ULONGLONG t) { if (off <= 2) return false; if (t - at > 400) sum = 0; at = t, sum += std::min(off, 50); return sum > 30; }
};
static Hand hand;
static std::atomic<int> put_x{0}, put_y{0};
static void mouse_to(int x, int y) { put_x = x, put_y = y, SetCursorPos(x, y); }
static LRESULT CALLBACK on_mouse(int code, WPARAM w, LPARAM l) {
    auto& e = *(MSLLHOOKSTRUCT*)l;
    if (code == HC_ACTION && !(e.flags & LLMHF_INJECTED)) {
        if (state == PLAYS) {
            if (w != WM_MOUSEMOVE || hand.feed(std::abs(e.pt.x - put_x) + std::abs(e.pt.y - put_y), GetTickCount64())) halt = true;
        } else if (state == RECORDS) {
            Step s{MOVE, 0, e.pt.x, e.pt.y};
            bool go = true;
            switch (w) {
            case WM_MOUSEMOVE: {
                static ULONGLONG at = 0;
                ULONGLONG t = GetTickCount64();
                go = t - at >= 16 && std::abs(e.pt.x - last_move.x) + std::abs(e.pt.y - last_move.y) >= 3;
                if (go) at = t, last_move = e.pt;
                break; }
            case WM_LBUTTONDOWN: s.what = DOWN_, s.n = 0; break;
            case WM_LBUTTONUP: s.what = UP_, s.n = 0; break;
            case WM_RBUTTONDOWN: s.what = DOWN_, s.n = 1; break;
            case WM_RBUTTONUP: s.what = UP_, s.n = 1; break;
            case WM_MBUTTONDOWN: s.what = DOWN_, s.n = 2; break;
            case WM_MBUTTONUP: s.what = UP_, s.n = 2; break;
            case WM_MOUSEWHEEL: s.what = ROLL, s.n = (short)HIWORD(e.mouseData); break;
            default: go = false;
            }
            if (s.what == DOWN_) { HWND h = WindowFromPoint(e.pt); std::lock_guard<std::mutex> g(lock_); s.win = win_of(now_, h ? GetAncestor(h, GA_ROOT) : nullptr); }
            if (go) put(s);
        }
    }
    return CallNextHookEx(nullptr, code, w, l);
}
static LRESULT CALLBACK on_key(int code, WPARAM w, LPARAM l) {
    auto& e = *(KBDLLHOOKSTRUCT*)l;
    if (code == HC_ACTION && !(e.flags & LLKHF_INJECTED)) {
        bool up = e.flags & LLKHF_UP;
        if (state == PLAYS && !up) halt = true;
        if (state == RECORDS && !password_here()) {
            Step s{up ? KEYUP : KEY, 0, 0, 0, (int)e.vkCode, (int)(e.scanCode & 0xff) | (e.flags & LLKHF_EXTENDED ? 0x100 : 0)};
            if (!up) { std::lock_guard<std::mutex> g(lock_); s.win = win_of(now_, GetForegroundWindow()); }
            put(s);
        }
    }
    (void)w;
    return CallNextHookEx(nullptr, code, w, l);
}
static bool hooks_start() {
    if (hook_thread) return true;
    HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    static std::atomic<bool> there;
    there = false;
    std::thread([ready] {
        MSG m;
        PeekMessageW(&m, nullptr, 0, 0, PM_NOREMOVE);
        HHOOK a = SetWindowsHookExW(WH_MOUSE_LL, on_mouse, GetModuleHandleW(nullptr), 0), b = SetWindowsHookExW(WH_KEYBOARD_LL, on_key, GetModuleHandleW(nullptr), 0);
        there = a && b;
        if (there) hook_thread = GetCurrentThreadId();
        SetEvent(ready);
        if (there) while (GetMessageW(&m, nullptr, 0, 0) > 0) {}
        if (a) UnhookWindowsHookEx(a);
        if (b) UnhookWindowsHookEx(b);
    }).detach();
    WaitForSingleObject(ready, 2000), CloseHandle(ready);
    return there;
}
static void hooks_stop() { if (DWORD t = hook_thread.exchange(0)) PostThreadMessageW(t, WM_QUIT, 0, 0); }
static void trim_(Tape& t, bool clicked) { // the end is the click on "stop", or the keys of the shortcut: neither belongs to it
    auto& v = t.v;
    if (clicked) {
        for (size_t i = v.size(); i-- > 0;) if (v[i].what == DOWN_) { v.resize(i); break; }
        while (!v.empty() && v.back().what == MOVE) v.pop_back();
    }
    std::map<int, size_t> down; // keys and buttons that never came up again
    for (size_t i = 0; i < v.size(); ++i) {
        int k = v[i].what <= ROLL ? 1000 + v[i].n : v[i].n;
        if (v[i].what == DOWN_ || v[i].what == KEY) { if (!down.count(k)) down[k] = i; }
        else if (v[i].what == UP_ || v[i].what == KEYUP) { if (!down.erase(k)) v[i].what = -1; } // went down before it began
    }
    size_t cut = v.size();
    for (auto& [k, i] : down) cut = std::min(cut, i);
    v.resize(cut);
    std::erase_if(v, [](auto& s) { return s.what < 0; });
    while (!v.empty() && v.back().what == MOVE) v.pop_back();
    if (!v.empty()) v[0].ms = std::min(v[0].ms, 300);
}

// ================================================================ the strip
namespace {
struct TapeBar : Surface {
    static constexpr float BW = 380, BH = 50, E = 14;
    TapeBar() { rtl = ar; }
    void closed() override { dead = true; }
    void paint() override {
        Rc r{E, E, BW, BH};
        bool rec = state == RECORDS;
        shadow(r, 17 * th.radius, E, .2f), glass(r, 17 * th.radius, .85f), stroke(r, 17 * th.radius, rec ? rgb(0xe5484d) : th.accent, 2);
        float t = (GetTickCount64() - began) / 1000.f;
        if (rec) fill({r.x + 18, r.cy() - 6, 12, 12}, 6, rgb(0xe5484d, (int)(t * 2) % 2 ? .45f : 1.f)); else glyph(0xE768, {r.x + 12, r.y, 24, r.h}, 14, th.accent);
        text(rec ? wstring(T(L"Recording clicks and typing", L"عم سجّل الكبسات والكتابة")) : playing, {r.x + 44, r.y + 7, 200, 20}, 13.5f, th.text, LEFT, 650);
        text(rec ? L"\u200E" + mmss(t) + L"\u200E  ·  " + T(L"no passwords", L"بدون كلمات سر") : wstring(T(L"Move the mouse to stop it", L"حرّك الماوس عشان يوقف")), {r.x + 44, r.y + 25, 210, 18}, 12, th.dim);
        if (!rec) fill({r.x + 20, r.b() - 5, (r.w - 40) * part / 1000.f, 2}, 1, th.accent);
        hit(id("tb"), r, nullptr);
        if (rec) button(id("tstop"), {r.r() - 118, r.y + 8, 108, 34}, 0xE71A, T(L"Stop", L"وقّف"), [] { tapes_over(true); }, true);
    }
};
struct TapeWin;
}
static TapeBar* strip = nullptr;
static TapeWin* win = nullptr;
static void strip_show() {
    POINT p;
    GetCursorPos(&p);
    HMONITOR m = MonitorFromPoint(p, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(m, &mi);
    strip = new TapeBar, strip->create(true), strip->mon = m, strip->s = dpi_of(m);
    int w = (int)((TapeBar::BW + 2 * TapeBar::E) * strip->s), h = (int)((TapeBar::BH + 2 * TapeBar::E) * strip->s);
    strip->place((mi.rcWork.left + mi.rcWork.right - w) / 2, mi.rcWork.bottom - h - (int)(12 * strip->s), w, h), strip->show(true);
    SetTimer(host, 481, 250, [](HWND, UINT, UINT_PTR, DWORD) { tapes_tick(); if (strip) strip->touch(); });
}
static void strip_gone() { KillTimer(host, 481); if (strip) strip->hide(true), strip = nullptr; }
static void win_touch(const wstring& fresh);
static bool no_game() { // false: it was said that now is not the time
    if (!play.on && !full_screen(MonitorFromWindow(GetForegroundWindow(), MONITOR_DEFAULTTOPRIMARY))) return true;
    banner_show(L"\U0001F3AE", T(L"Not in a game", L"مش وقت اللعب"), T(L"Programs against cheating could take it for a cheat", L"برامج منع الغش ممكن تفكره غش"), 4000, true);
    return false;
}
static void tapes_over(bool clicked) { // the recording ends
    if (state != RECORDS) return;
    state = IDLE, hooks_stop(), strip_gone();
    Tape t;
    { std::lock_guard<std::mutex> g(lock_); t = std::move(now_), now_ = {}; }
    trim_(t, clicked);
    if (t.v.empty()) return note_say({L"", 0xE783, T(L"Nothing was recorded", L"ما تسجّل إشي"), L"", {0, 0, 0, 0}, true}, 3000);
    auto have = tapes_names();
    for (int i = 1;; ++i) if (t.name = fmt(T(L"Recording %d", L"تسجيل %d"), i); std::find(have.begin(), have.end(), t.name) == have.end()) break;
    bool ok = tape_write(t);
    listed = false;
    if (!ok) return note_say({L"", 0xE783, T(L"This could not be saved", L"ما زبط الحفظ"), L"", {0, 0, 0, 0}, true}, 4000);
    tapes_open(), win_touch(t.name);
}
void tapes_record() {
    if (state == RECORDS) return tapes_over(false);
    if (state == PLAYS) { halt = true; return; }
    if (demo || !cfg.b("tape.on", true) || !no_game()) return;
    { std::lock_guard<std::mutex> g(lock_); now_ = {}, last_at = began = GetTickCount64(); }
    state = RECORDS;
    if (!hooks_start()) { state = IDLE; return note_say({L"", 0xE783, T(L"Windows does not allow it now", L"الويندوز ما سمح هسا"), L"", {0, 0, 0, 0}, true}, 3000); }
    strip_show();
}

// ================================================================ and once more
static void send_mouse(DWORD flags, int data = 0) { INPUT i{INPUT_MOUSE}; i.mi.dwFlags = flags, i.mi.mouseData = (DWORD)data, i.mi.dwExtraInfo = MARK; SendInput(1, &i, sizeof i); }
static void send_key(int vk, int more, bool up) {
    INPUT i{INPUT_KEYBOARD};
    i.ki.wVk = (WORD)vk, i.ki.wScan = (WORD)(more & 0xff), i.ki.dwFlags = (more & 0x100 ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0), i.ki.dwExtraInfo = MARK;
    SendInput(1, &i, sizeof i);
}
static bool nap(int ms) { for (ULONGLONG e = GetTickCount64() + ms; GetTickCount64() < e;) { if (halt) return false; Sleep((DWORD)std::min<ULONGLONG>(15, e - GetTickCount64() + 1)); } return !halt; }
static wstring file_name(const wstring& p) { wstring n = p.substr(p.find_last_of(L'\\') + 1); return n.ends_with(L".exe") ? n.substr(0, n.size() - 4) : n; }
static void run_(const Tape& t) { // not on the UI thread
    static const DWORD down[] = {MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_RIGHTDOWN, MOUSEEVENTF_MIDDLEDOWN}, up[] = {MOUSEEVENTF_LEFTUP, MOUSEEVENTF_RIGHTUP, MOUSEEVENTF_MIDDLEUP};
    std::map<int, int> keys;
    bool but[3]{};
    size_t done = 0, all = t.v.size() * t.times;
    for (int k = 0; k < t.times && !halt; ++k) {
        int dx = 0, dy = 0;
        for (size_t i = 0; i < t.v.size() && !halt; ++i, part = (int)(++done * 1000 / all)) {
            auto& s = t.v[i];
            if (!nap((int)(std::min(s.ms, 10000) / t.speed))) break;
            if (s.what == MOVE) {
                mouse_to(s.x + dx, s.y + dy);
            } else if (s.what == DOWN_) {
                if (s.win >= 0) {
                    auto& w = t.wins[s.win];
                    HWND h = nullptr;
                    for (int n = 0; n < 50 && !(h = find_target(w, {s.x + dx, s.y + dy})) && nap(100); ++n) {} // it may still be opening
                    if (halt) break;
                    if (!h) { why = fmt(T(L"The window of %s is not there", L"نافذة \u2068%s\u2069 مش موجودة"), file_name(w.exe).c_str()), halt = true; break; }
                    RECT r{};
                    GetWindowRect(h, &r), dx = r.left - w.r.left, dy = r.top - w.r.top;
                    HWND at = WindowFromPoint({s.x + dx, s.y + dy});
                    if (!at || GetAncestor(at, GA_ROOT) != h) { // another one lies over it
                        ui([h] { activate(h); });
                        if (!nap(350)) break;
                        at = WindowFromPoint({s.x + dx, s.y + dy});
                        if (!at || GetAncestor(at, GA_ROOT) != h) { why = fmt(T(L"Something covers %s", L"في إشي مغطّي على \u2068%s\u2069"), file_name(w.exe).c_str()), halt = true; break; }
                    }
                }
                mouse_to(s.x + dx, s.y + dy), but[std::clamp(s.n, 0, 2)] = true, send_mouse(down[std::clamp(s.n, 0, 2)]);
            } else if (s.what == UP_) mouse_to(s.x + dx, s.y + dy), but[std::clamp(s.n, 0, 2)] = false, send_mouse(up[std::clamp(s.n, 0, 2)]);
            else if (s.what == ROLL) send_mouse(MOUSEEVENTF_WHEEL, s.n);
            else if (s.what == KEY) {
                if (s.win >= 0) { // what was typed belongs into one program only
                    auto& w = t.wins[s.win];
                    bool ok = false;
                    for (int n = 0; n < 50 && !(ok = is_target(GetForegroundWindow(), w, false)) && nap(100); ++n) {}
                    if (halt) break;
                    if (!ok) { why = fmt(T(L"%s is not in front", L"\u2068%s\u2069 مش قدام"), file_name(w.exe).c_str()), halt = true; break; }
                }
                keys[s.n] = s.more, send_key(s.n, s.more, false);
            } else keys.erase(s.n), send_key(s.n, s.more, true);
        }
    }
    for (auto& [k, m] : keys) send_key(k, m, true); // nothing stays pressed
    for (int i = 0; i < 3; ++i) if (but[i]) send_mouse(up[i]);
}
void tapes_play(const wstring& name) {
    if (state == PLAYS) { halt = true; return; }
    if (state != IDLE || demo || !cfg.b("tape.on", true) || !no_game()) return;
    Tape t;
    if (!tape_read(name, t)) return note_say({L"", 0xE783, T(L"This recording can not be read", L"هالتسجيل ما انقرأ"), name, {0, 0, 0, 0}, true}, 3500);
#ifdef BARQ_PROF
    if (cfg.b("test.tape", false)) { only_said(fmt(L"tape %d steps, %d windows, ", (int)t.v.size(), (int)t.wins.size()) + t.name); return; }
#endif
    halt = false, why.clear(), part = 0, playing = name, state = PLAYS, began = GetTickCount64();
    if (!hooks_start()) { state = IDLE; return; } // nobody could stop it
    { POINT p{}; GetCursorPos(&p), put_x = p.x, put_y = p.y; }
    strip_show();
    bg([t] {
        for (int i = 0; i < 80; ++i) { bool held_ = false; for (int k : {VK_CONTROL, VK_MENU, VK_SHIFT, VK_LWIN, VK_RWIN, VK_LBUTTON}) held_ |= (GetAsyncKeyState(k) & 0x8000) != 0; if (!held_) break; Sleep(25); } // the keys of the shortcut first
        Sleep(120), halt = false;
        run_(t);
        ui([] {
            bool early = halt;
            state = IDLE, hooks_stop(), strip_gone();
            if (early) note_say({L"", 0xE71A, why.empty() ? T(L"Stopped", L"وقّفته") : why.c_str(), playing, {0, 0, 0, 0}, true}, 3500);
        });
    });
}
void tapes_stop() { halt = true; if (state == RECORDS) tapes_over(false); }
void tapes_tick() {
    if (state == IDLE) return;
    HWND f = GetForegroundWindow();
    if (play.on || (f && is_game(lower(window_path(f))))) return tapes_stop();
    if (state == RECORDS && GetTickCount64() - began > MOST_MS) tapes_over(false);
}
void tapes_end() {
    halt = true, hooks_stop(), strip_gone();
    for (int i = 0; i < 20 && state == PLAYS; ++i) Sleep(20);
}
void tapes_init() {}

// ================================================================ the window
namespace {
struct TapeWin : WinFrame {
    Edit name;
    wstring at, sure;
    TapeWin() : WinFrame(0xE7C8, T(L"Record once, do it again", L"سجّل وعيد")) { name.enter = [this] { rename(); }; }
    void closed() override;
    void rename() {
        wstring n = safe(name.t);
        auto v = tapes_names();
        if (at.empty() || n.empty() || n == at || std::find(v.begin(), v.end(), n) != v.end()) { at.clear(), touch(); return; }
        if (!demo && MoveFileW((dir_() + L"\\" + at + L".tape").c_str(), (dir_() + L"\\" + n + L".tape").c_str())) ways_rename(at, n);
        listed = false, at.clear(), touch();
    }
    static void ways_rename(const wstring& a, const wstring& b) { // its shortcut goes with it; nothing: it goes away
        wstring s = cfg.s("hotkey.list"), o;
        for (auto& e : split(s, L'|')) {
            size_t p = e.find(L'>');
            auto v = p == wstring::npos ? vector<App>{} : apps_read(e.substr(p + 1));
            if (v.size() == 1 && v[0].target == L"barq:tape:" + a) { if (b.empty()) continue; v[0].name = b, v[0].target = v[0].key = L"barq:tape:" + b, e = e.substr(0, p + 1) + apps_write(v); }
            o += (o.empty() ? L"" : L"|") + e;
        }
        if (o != s) cfg.set("hotkey.list", o);
    }
    static Combo keys_of(const wstring& n) {
        for (auto& e : split(cfg.s("hotkey.list"), L'|')) { size_t p = e.find(L'>'); if (p == wstring::npos) continue; auto v = apps_read(e.substr(p + 1)); if (v.size() == 1 && v[0].target == L"barq:tape:" + n) return combo_read(trim(e.substr(0, p))); }
        return {};
    }
    void paint() override {
        Rc r = frame_();
        bool on = cfg.b("tape.on", true);
        text(T(L"Barq writes down your clicks and keys until you stop, and does the same again when you want. Any touch of the mouse ends it. Do not type passwords while it records.", L"برق بيكتب كبساتك وكتابتك لحد ما توقّف، وبيعيدهم متى ما بدك. أي حركة ماوس بتوقفه. لا تكتب كلمات سر وهو بيسجّل."), {r.x + 4, r.y - 4, r.w - 8, 44}, 13, th.dim, LEFT, 400, TF_WRAP);
        button(id("trec"), {r.x, r.y + 50, 210, 42}, 0xE7C8, T(L"Record a new one", L"سجّل واحد جديد"), [] { if (win) win->hide(true); SetTimer(host, 482, 350, [](HWND h, UINT, UINT_PTR i, DWORD) { KillTimer(h, i), tapes_record(); }); }, on);
        text(T(L"Not in games, because of programs against cheating.", L"ما بيشتغل بالألعاب، عشان برامج منع الغش."), {r.x + 226, r.y + 50, r.w - 230, 42}, 12.5f, th.dim);
        auto v = tapes_names();
        Rc l{r.x, r.y + 106, r.w, r.h - 106};
        most = std::max(0.f, v.size() * 112.f - l.h), scroll = std::min(scroll, most);
        float a = to(id("y"), scroll, 24);
        size_t from = hits.size();
        clip(l);
        if (v.empty()) glyph(0xE7C8, {l.x, l.y + 50, l.w, 50}, 36, th.dim), text(T(L"Nothing recorded yet", L"لسا ما سجّلت إشي"), {l.x, l.y + 110, l.w, 30}, 16, th.text, CENTER, 650);
        static std::map<wstring, Tape> heads; // read once
        for (size_t i = 0; i < v.size(); ++i) {
            Rc q{l.x, l.y + i * 112.f - a, l.w - (most > 0 ? 10 : 0), 104};
            if (q.b() < l.y || q.y > l.b()) continue;
            const wstring& n = v[i];
            if (!heads.count(n)) { Tape t; if (demo) t.v.assign(42, {KEY, 300}), t.wins.resize(2); else tape_read(n, t); heads[n] = t; }
            Tape& t = heads[n];
            fill(q, 18 * th.radius, th.fill);
            iconbtn(id("tplay", i), {q.x + 12, q.y + 14, 40, 40}, 0xE768, [n] { if (win) win->hide(true); tapes_play(n); }, T(L"Do it again", L"عيده"), 16);
            if (at == n) field(id("tname"), {q.x + 62, q.y + 14, 250, 36}, name, T(L"Name", L"الاسم"));
            else text(n, {q.x + 64, q.y + 12, q.w - 300, 24}, 15, th.text, LEFT, 650), text(t.v.empty() ? wstring(T(L"Can not be read", L"ما بينقرأ")) : fmt(T(L"%d s, %d steps", L"%d ثانية، %d خطوة"), t.length(), (int)t.v.size()), {q.x + 64, q.y + 35, 260, 20}, 12, th.dim),
                hit(id("tren", i), {q.x + 62, q.y + 10, q.w - 320, 46}, [this, n](const Ev&) { at = n, name.put(n), focus = &name, touch(); }, CLICK, T(L"Change the name", L"غيّر الاسم"));
            Combo c = keys_of(n);
            if (c.vk) { float w = combo_caps(*this, 0, 0, c, 12, 1, false); combo_caps(*this, q.r() - 186 - w, q.y + 33, c, 12); }
            button(id("tkey", i), {q.r() - 176, q.y + 16, 122, 34}, 0, c.vk ? T(L"Change keys", L"غيّر الاختصار") : T(L"Shortcut", L"اختصار"), [n, c] {
                act_ask(ASK_KEYS, n, c, {}, [n](const Combo& k, const App&) { ways_rename(n, L""); wstring s = cfg.s("hotkey.list"); cfg.set("hotkey.list", s + (s.empty() ? L"" : L"|") + combo_write(k) + L">" + apps_write({{n, L"barq:tape:" + n, L"", L"barq:tape:" + n, L""}})); if (win) win->touch(); });
            });
            iconbtn(id("tdel", i), {q.r() - 46, q.y + 16, 34, 34}, sure == n ? 0xE73E : 0xE74D, [this, n] { if (sure != n) { sure = n, touch(); return; } sure.clear(); if (!demo) DeleteFileW((dir_() + L"\\" + n + L".tape").c_str()), ways_rename(n, L""); listed = false, heads.erase(n), touch(); }, sure == n ? T(L"Really delete it?", L"أكيد بدك تمسحه؟") : T(L"Delete", L"امسحه"), 13);
            auto keep = [n](auto change) { Tape t; if (demo || !tape_read(n, t)) return; change(t), tape_write(t), heads[n] = t; if (win) win->touch(); };
            static const float sp[] = {1, 2, 4};
            text(T(L"Speed", L"السرعة"), {q.x + 18, q.y + 64, 60, 30}, 12.5f, th.dim);
            segs(id("tsp", i), {q.x + 78, q.y + 64, 170, 30}, {T(L"Mine", L"زيي"), L"2x", L"4x"}, t.speed < 1.5f ? 0 : t.speed < 3 ? 1 : 2, [keep](int k) { keep([k](Tape& t) { t.speed = sp[k]; }); });
            text(T(L"Times", L"كم مرة"), {q.x + 268, q.y + 64, 60, 30}, 12.5f, th.dim);
            iconbtn(id("tm", i), {q.x + 326, q.y + 64, 30, 30}, 0xE738, [keep] { keep([](Tape& t) { t.times = std::max(1, t.times > 10 ? t.times - 10 : t.times - 1); }); }, L"", 11);
            text(std::to_wstring(t.times), {q.x + 356, q.y + 64, 40, 29}, 14, th.text, CENTER, 700);
            iconbtn(id("tp", i), {q.x + 396, q.y + 64, 30, 30}, 0xE710, [keep] { keep([](Tape& t) { t.times = std::min(1000, t.times >= 10 ? t.times + 10 : t.times + 1); }); }, L"", 11);
        }
        trim_hits(from, l), unclip(), bar_(l, a);
    }
};
}
void TapeWin::closed() { dead = true; if (win == this) win = nullptr; }
static void win_touch(const wstring& fresh) { if (win) { if (!fresh.empty()) win->at = fresh, win->name.put(fresh), win->focus = &win->name; win->touch(); } }
void tapes_open() {
    if (!win) win = new TapeWin, win->start(700, 560, T(L"Record once, do it again", L"سجّل وعيد"));
    listed = false, win->show(true), activate(win->h);
}

bool selftest_tapes() {
    Tape t;
    t.name = L"x", t.speed = 2, t.times = 3, t.wins = {{L"c:\\a b.exe", L"Notepad", {10, 20, 300, 400}}, {L"-", L"", {-5, 0, 1, 2}}};
    // the shortcut comes up, a click, "A", a drag, and at the end the click on "stop"
    t.v = {{KEYUP, 9000, 0, 0, VK_CONTROL}, {MOVE, 20, 5, 5}, {DOWN_, 10, 5, 5, 0, 0, 0}, {UP_, 50, 5, 5, 0}, {KEY, 10, 0, 0, 'A', 30, 1}, {KEYUP, 10, 0, 0, 'A', 30}, {MOVE, 10, 90, 90}, {DOWN_, 10, 90, 90, 0, 0, 1}};
    Tape a = t;
    trim_(a, true);
    bool ok = a.v.size() == 5 && a.v[0].what == MOVE && a.v.back().what == KEYUP && a.v[0].ms == 20;
    a = t, a.v.resize(6), a.v.push_back({KEY, 5, 0, 0, VK_CONTROL}), a.v.push_back({KEY, 5, 0, 0, VK_MENU}), a.v.push_back({KEY, 5, 0, 0, 'R'}), trim_(a, false);
    ok &= a.v.size() == 5;
    Tape b;
    string c = crypt_(text_of(a), true);
    ok &= !c.empty() && c.find("barqtape") == string::npos && parse(crypt_(c, false), b) && b.v.size() == 5 && b.v[3].n == 'A' && b.v[3].win == 1 && b.wins.size() == 2 && b.wins[0].exe == L"c:\\a b.exe" && b.wins[1].cls.empty() && b.speed == 2 && b.times == 3;
    Hand h1, h2;
    ok &= !h1.feed(0, 1000) && !h1.feed(8, 1010) && !h1.feed(9, 1700) && !h1.feed(9, 2400); // shakes now and then
    ok &= !h2.feed(6, 1000) && !h2.feed(12, 1008) && h2.feed(20, 1016);
    Tape n;
    c[c.size() / 2] ^= 1;
    return ok && crypt_(c, false).empty() && !parse("barqtape 1 1 1\n9 0 0 0 0 0 0\n", n) && !parse("rubbish", n) && safe(L" a/b:c. ") == L"a b c";
}
#ifdef BARQ_PROF
void test_tapes(int l) { // 0 the window; 1 a sample recording; 2 plays it (only said)
    if (!l) return tapes_open();
    if (l == 1) { Tape t; t.name = T(L"Recording 1", L"تسجيل 1"), t.wins = {{L"c:\\windows\\notepad.exe", L"Notepad", {0, 0, 500, 400}}}, t.v = {{MOVE, 20, 5, 5}, {DOWN_, 400, 5, 5, 0, 0, 0}, {UP_, 50, 5, 5, 0}, {KEY, 900, 0, 0, 'A', 30, 0}, {KEYUP, 60, 0, 0, 'A', 30}}; tape_write(t), listed = false, win_touch(L""); }
    if (l == 2) tapes_play(T(L"Recording 1", L"تسجيل 1"));
}
#endif
