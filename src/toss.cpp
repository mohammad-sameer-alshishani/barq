// A program taken from the dock or from Start with the mouse and let go over a screen opens on that screen. One from the dock
// that is open already moves there instead; with Ctrl held it gets a new window. Only windows that are new are touched, and only
// for a short while after the program was let go.
#include "core.h"

static constexpr UINT_PTR T_TOSS = 490;
namespace {
struct Throw {
    wstring key, dir;      // whose window is waited for: by its name, or from the same folder
    HMONITOR mon;
    ULONGLONG from, until;
    vector<HWND> old;      // those that were there before
    HWND got = nullptr;
    ULONGLONG at = 0;      // when to look at it once more
    int n = 0;
};
struct Sign : Surface {    // says on the screen under the mouse what will happen
    App app;
    bool moves = false;
    static constexpr float GW = 380, GH = 112;
    Sign() { through = true, rtl = ar; }
    void paint() override {
        Rc r = Rc{0, 0, GW, GH}.in(16);
        shadow(r, 22 * th.radius, 16, .12f), glass(r, 22 * th.radius, .5f), stroke(r, 22 * th.radius, fade(th.accent, .8f), 1.5f);
        Rc g{r.x + 18, r.cy() - 21, 42, 42};
        if (auto* b = app.target.empty() ? nullptr : icon(app.target)) img(b, g);
        else glyph(0xE7F4, g, 26, th.accent);
        bool game = is_game(lower(app.target));
        text(moves ? T(L"Comes to this screen", L"بيجي على هالشاشة") : T(L"Opens on this screen", L"بيفتح على هالشاشة"), {r.x + 76, r.y + 15, r.w - 92, 28}, 17, th.text, LEFT, 700);
        text(game ? wstring(T(L"Games may still choose another one", L"بس الألعاب أحيانًا بتختار لحالها")) : screen_say(mon) + L"  ·  " + T(L"Esc: leave it", L"Esc للإلغاء"), {r.x + 76, r.y + 42, r.w - 92, 22}, 12.5f, th.dim);
    }
};
}
static vector<Throw> flying;
static Sign* sign_ = nullptr;
bool toss_on() { return cfg.b("toss.on", true); }

// ---------------------------------------------------------------- while it hangs on the mouse
HMONITOR toss_over(const Carry& c, POINT p, POINT from) { // the screen it would go to, or none
    if (!toss_on() || arranging || c.in || (c.kind != 2 && c.kind != 4)) return nullptr;
    HMONITOR m = MonitorFromPoint(p, MONITOR_DEFAULTTONULL);
    if (!m || std::hypot(float(p.x - from.x), float(p.y - from.y)) < 120 * dpi_of(m)) return nullptr; // a hand that only slipped
    if (Surface* s = c.from; s && s->panel && p.x >= s->px && p.x < s->px + s->pw && p.y >= s->py && p.y < s->py + s->ph) return nullptr; // still over Start
    return m;
}
static vector<const Win*> open_of(const wstring& key) { vector<const Win*> v; for (auto& w : wins) if (w.key == key) v.push_back(&w); return v; }
static bool moves(const Carry& c) { return c.app.target.rfind(L"window:", 0) == 0 || (c.move && GetKeyState(VK_CONTROL) >= 0 && !open_of(c.app.key).empty()); }
void toss_show(const Carry& c, HMONITOR m) {
    if (!m) { if (sign_ && sign_->shown) sign_->hide(); return; }
    if (!sign_) sign_ = new Sign, sign_->create(true);
    bool mv = moves(c);
    if (sign_->shown && sign_->mon == m && sign_->app.key == c.app.key && sign_->moves == mv) return;
    sign_->app = c.app, sign_->moves = mv, sign_->mon = m, sign_->s = dpi_of(m);
    if (!c.pic.empty()) sign_->app.target = c.pic;
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(m, &mi);
    int w = (int)(Sign::GW * sign_->s), h = (int)(Sign::GH * sign_->s);
    sign_->place((mi.rcMonitor.left + mi.rcMonitor.right - w) / 2, mi.rcMonitor.top + (mi.rcMonitor.bottom - mi.rcMonitor.top) / 5, w, h);
    if (!sign_->shown) sign_->show();
    SetWindowPos(sign_->h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE), sign_->touch();
}

// ---------------------------------------------------------------- putting a window there
static RECT middle(const RECT& r, const RECT& work) { // the same size in the middle, and no larger than the room
    LONG w = std::min(r.right - r.left, work.right - work.left), h = std::min(r.bottom - r.top, work.bottom - work.top);
    LONG x = (work.left + work.right - w) / 2, y = (work.top + work.bottom - h) / 2;
    return {x, y, x + w, y + h};
}
static bool own_way(const Win& w) { // one that fills its screen without a frame: a game, or a film
    return !w.min && full_screen(w.mon) && !(GetWindowLongW(w.h, GWL_STYLE) & WS_THICKFRAME) && GetAncestor(GetForegroundWindow(), GA_ROOT) == w.h;
}
static void bring(const Win& w, HMONITOR m) {
    WINDOWPLACEMENT k{sizeof k};
    GetWindowPlacement(w.h, &k);
    bool back = w.min || IsIconic(w.h), big = IsZoomed(w.h) || (back && k.flags & WPF_RESTORETOMAXIMIZED);
    if (!back && MonitorFromWindow(w.h, MONITOR_DEFAULTTONEAREST) == m) return;
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(m, &mi);
    Place p = place_of(w);
    p.mon = mon_name(m), p.show = big ? 3 : 1;
    if (big || back) p.r = k.rcNormalPosition;
    if (!big) p.r = middle(p.r, mi.rcWork);
    place_put(w, p);
}
static wstring waits_for(const App& a) { // the key of the program that will show it
    wchar_t t[MAX_PATH * 2]{};
    DWORD n = _countof(t);
    if (a.target.size() > 2 && a.target[1] == L':' && PathIsDirectoryW(a.target.c_str())) { GetWindowsDirectoryW(t, MAX_PATH); return app_key(wstring(t) + L"\\explorer.exe"); }
    if (a.key == L"web") return SUCCEEDED(AssocQueryStringW(ASSOCF_NONE, ASSOCSTR_EXECUTABLE, L"https", L"open", t, &n)) ? app_key(t) : L"";
    if (a.key != L"file") return a.key;
    const wchar_t* x = PathFindExtensionW(a.target.c_str());
    return *x && SUCCEEDED(AssocQueryStringW(ASSOCF_NONE, ASSOCSTR_EXECUTABLE, x, L"open", t, &n)) ? app_key(t) : L"";
}
static wstring folder_of(const App& a) { // some start a helper that starts the program
    wstring t = lower(a.target);
    wchar_t win[MAX_PATH]{};
    GetWindowsDirectoryW(win, MAX_PATH);
    size_t cut = t.find_last_of(L'\\');
    if (a.key == L"file" || cut == wstring::npos || cut < 4 || !t.ends_with(L".exe") || t.rfind(lower(win), 0) == 0) return L"";
    return t.substr(0, cut + 1);
}
static bool belongs(const Throw& t, const Win& w) { return (!t.key.empty() && w.key == t.key) || (!t.dir.empty() && lower(w.path).rfind(t.dir, 0) == 0); }
static void CALLBACK look(HWND h, UINT, UINT_PTR id, DWORD) {
    ULONGLONG now = GetTickCount64();
#ifndef BARQ_PROF
    if (GetAsyncKeyState(VK_LBUTTON) < 0) return; // somebody may be dragging it
#endif
    for (size_t i = 0; i < flying.size();) {
        Throw& t = flying[i];
        bool over = now > t.until || !IsWindow(host);
        auto known = [&](HWND w) { return std::find(t.old.begin(), t.old.end(), w) != t.old.end(); };
        const Win* hit = nullptr;
        for (auto& w : wins) if (w.h == t.got) hit = &w;
        if (!hit) for (auto& w : wins) if (!known(w.h) && belongs(t, w)) { hit = &w, t.got = w.h, t.at = now + 120, t.n = 0; break; }
        if (!hit && !t.got && now - t.from > 4000) // no new window: it has brought the one to the front that it had
            for (auto& w : wins) if (w.h == fg && belongs(t, w)) { hit = &w, t.got = w.h, t.at = now, t.n = 1; break; }
        if (hit && now >= t.at) {
            if (!own_way(*hit)) bring(*hit, t.mon);
            bool real = GetWindowLongW(hit->h, GWL_STYLE) & WS_THICKFRAME;
            if (++t.n < 2) t.at = now + 900; // many put themselves where they stood the last time, right after they have opened
            else if (real || t.n > 2) over = true;
            else t.old.push_back(hit->h), t.got = nullptr; // a small one that says "loading": the real one comes after it
        }
        if (over) flying.erase(flying.begin() + i); else ++i;
    }
    if (flying.empty()) KillTimer(h, id);
}
bool toss_waits(const wstring& key) { return std::any_of(flying.begin(), flying.end(), [&](auto& t) { return t.key == key; }); }
void toss(const Carry& c, HMONITOR m) {
    toss_show(c, nullptr);
    if (!m) return;
    if (moves(c)) {
        const Win* w = nullptr;
        if (c.app.target.rfind(L"window:", 0) == 0) { HWND h = (HWND)_wtoi64(c.app.target.c_str() + 7); for (auto& x : wins) if (x.h == h) w = &x; }
        else { auto v = open_of(c.app.key); w = v[0]; for (auto* x : v) if (x->h == fg) w = x; }
        if (!w) return;
        HWND h = w->h;
        if (own_way(*w) || is_game(lower(w->path))) note_say({L"", 0xE7FC, app_name(*w), T(L"Games choose their screen themselves", L"الألعاب بتختار شاشتها لحالها"), {0, 0, 0, 0}, true}, 3000);
        else bring(*w, m);
        return activate(h);
    }
    Throw t{waits_for(c.app), folder_of(c.app), m, GetTickCount64(), GetTickCount64() + 45000};
    for (auto& w : wins) t.old.push_back(w.h);
    std::erase_if(flying, [&](auto& x) { return x.key == t.key; });
    flying.push_back(t), SetTimer(host, T_TOSS, 150, look);
    launch(c.app, false, m);
}
void toss_end() { KillTimer(host, T_TOSS), flying.clear(); }

bool selftest_toss() {
    const RECT work{-1440, 162, 0, 1019};
    RECT a = middle({0, 0, 800, 600}, work), b = middle({100, 100, 2100, 1300}, work);
    bool ok = a.right - a.left == 800 && a.bottom - a.top == 600 && a.left == -1120 && a.top == 290 && EqualRect(&b, &work); // centred; too large becomes the room itself
    ok &= folder_of({L"x", L"C:\\Apps\\Chat\\Update.exe", L"", L"k", L""}) == L"c:\\apps\\chat\\" && folder_of({L"x", L"steam://rungameid/1", L"", L"k", L""}).empty() && folder_of({L"x", L"C:\\x.exe", L"", L"k", L""}).empty();
    Throw t{L"k", L"c:\\apps\\chat\\", nullptr, 0, 0};
    Win w{nullptr, L"", L"c:\\apps\\chat\\chat.exe", L"C:\\Apps\\Chat\\app-1.2\\chat.exe", nullptr, false, false};
    ok &= belongs(t, w);
    w.path = L"C:\\Apps\\Other\\o.exe", ok &= !belongs(t, w), w.key = L"k", ok &= belongs(t, w);
    return ok && !belongs({L"", L"", nullptr, 0, 0}, {nullptr, L"", L"", L"", nullptr, false, false});
}
#ifdef BARQ_PROF
void test_toss(int l) { // 1 to 9: the first program of the dock goes to that screen; 11 to 19: it hangs over it
    auto v = screens_all();
    size_t n = (l % 10) - 1;
    Carry c;
    if (!pins.empty()) c.app = pins[0];
    c.kind = 2, c.move = true, c.name = c.app.name;
    if (n >= v.size()) return toss_show(c, nullptr);
    if (l > 10) toss_show(c, v[n]); else toss(c, v[n]);
}
#endif
