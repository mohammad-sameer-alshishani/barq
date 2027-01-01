// Every program at its home: a place and a screen chosen once, and its first window goes there whenever it opens. Only windows that
// are new are moved, once; what somebody drags elsewhere afterwards stays there.
#include "core.h"
#include <set>

static constexpr UINT_PTR T_NEST = 441;
bool seen_waits(const wstring& key);       // again.cpp: a mode, or "open again", has a place for it already

namespace {
struct Home { Place p; wstring name; bool frame = true; }; // p.r is counted from the corner of its screen; frame: it was a window that can be sized, so a small one that says "loading" is not it
struct Job { HWND h; Home to; ULONGLONG at; int n = 0; };
}
static vector<Home> homes;
static vector<Job> jobs;
static std::set<HWND> seen;
static bool begun = false, loaded = false;
static bool on() { return cfg.b("nest.on", true); }

static vector<Home> parse(const wstring& s) { // key>screen>show,left,top,right,bottom,frame>name|...
    vector<Home> v;
    for (auto& l : split(s, L'|')) {
        auto f = split(l, L'>');
        Home h;
        int fr = 1;
        RECT& r = h.p.r;
        if (f.size() != 4 || f[0].empty() || f[1].empty() || swscanf_s(f[2].c_str(), L"%d,%ld,%ld,%ld,%ld,%d", &h.p.show, &r.left, &r.top, &r.right, &r.bottom, &fr) != 6) continue;
        if ((h.p.show != 1 && h.p.show != 3) || r.right - r.left < 20 || r.bottom - r.top < 20 || std::abs(r.left) > 30000 || std::abs(r.top) > 30000 || r.right - r.left > 30000 || r.bottom - r.top > 30000 || v.size() >= 100) continue;
        if (std::any_of(v.begin(), v.end(), [&](auto& x) { return x.p.key == f[0]; })) continue;
        h.p.key = f[0], h.p.mon = f[1], h.name = f[3], h.frame = fr != 0, v.push_back(h);
    }
    return v;
}
static wstring write(const vector<Home>& v) {
    wstring o;
    auto clean = [](wstring s) { for (auto& c : s) if (c == L'|' || c == L'>' || c < 32) c = L' '; return s; };
    for (auto& h : v) o += (o.empty() ? L"" : L"|") + clean(h.p.key) + L">" + clean(h.p.mon) + L">" + fmt(L"%d,%ld,%ld,%ld,%ld,%d", h.p.show, h.p.r.left, h.p.r.top, h.p.r.right, h.p.r.bottom, h.frame) + L">" + (trim(h.name).empty() ? L"?" : clean(h.name)); // split() leaves empty parts out
    return o;
}
static vector<Home>& list() { if (!loaded) loaded = true, homes = parse(cfg.s("nest.list")); return homes; }
static void keep() { cfg.set("nest.list", write(homes)); }
static HMONITOR screen(const wstring& name) { for (HMONITOR m : screens_all()) if (mon_name(m) == name) return m; return nullptr; }
static MONITORINFO info(HMONITOR m) { MONITORINFO mi{sizeof mi}; GetMonitorInfoW(m, &mi); return mi; }
static RECT onto(RECT r, const RECT& mon, const RECT& work) { // from the corner of the screen to where it is now, and not over its edge if the screen got smaller
    OffsetRect(&r, mon.left, mon.top);
    LONG w = std::min(r.right - r.left, work.right - work.left + 16), h = std::min(r.bottom - r.top, work.bottom - work.top + 16); // the rim nobody sees may stand over
    r.left = std::clamp(r.left, work.left - 8, std::max(work.left - 8, work.right + 8 - w)), r.top = std::clamp(r.top, work.top - 8, std::max(work.top - 8, work.bottom + 8 - h));
    return {r.left, r.top, r.left + w, r.top + h};
}
static bool sized(HWND h) { return GetWindowLongW(h, GWL_STYLE) & WS_THICKFRAME; }
static const Win* win_of(HWND h) { for (auto& w : wins) if (w.h == h) return &w; return nullptr; }
static bool put(const Win& w, const Home& h) {
    HMONITOR m = screen(h.p.mon);
    if (!m) return false;
    auto mi = info(m);
    Place p = h.p;
    p.r = p.show == 1 ? onto(p.r, mi.rcMonitor, mi.rcWork) : (OffsetRect(&p.r, mi.rcMonitor.left, mi.rcMonitor.top), p.r);
    return place_put(w, p);
}
static bool there(const Win& w, const Home& h) {
    HMONITOR m = screen(h.p.mon);
    if (!m) return true;
    if (h.p.show == 3) return IsZoomed(w.h) && MonitorFromWindow(w.h, MONITOR_DEFAULTTONEAREST) == m;
    RECT r{};
    auto mi = info(m);
    RECT to = onto(h.p.r, mi.rcMonitor, mi.rcWork);
    GetWindowRect(w.h, &r);
    auto near_ = [](LONG a, LONG b) { return std::abs(a - b) < 8; };
    return !IsZoomed(w.h) && near_(r.left, to.left) && near_(r.top, to.top) && near_(r.right, to.right) && near_(r.bottom, to.bottom);
}
static bool other(const Win& w, const Home& h) { // a window of this program is open already: the second one stays where it opens
    return std::any_of(wins.begin(), wins.end(), [&](auto& x) { return x.h != w.h && x.key == w.key && (!h.frame || sized(x.h)); });
}
static void CALLBACK step(HWND h, UINT, UINT_PTR t, DWORD) {
    ULONGLONG now = GetTickCount64();
#ifndef BARQ_PROF
    if (GetAsyncKeyState(VK_LBUTTON) < 0) return; // somebody may be dragging it
#endif
    for (size_t i = 0; i < jobs.size();) {
        Job& j = jobs[i];
        if (now < j.at) { ++i; continue; }
        const Win* w = win_of(j.h);
        bool may = w && IsWindow(j.h) && !IsIconic(j.h) && !full_screen(w->mon) && !seen_waits(w->key) && !toss_waits(w->key) && (j.n || !other(*w, j.to));
        if (may && !there(*w, j.to)) may = put(*w, j.to);
        if (may && !j.n++) { j.at = now + 900, ++i; continue; } // many put themselves where they stood the last time, right after they have opened
        jobs.erase(jobs.begin() + i);
    }
    if (jobs.empty()) KillTimer(h, t);
}
void nest_windows() {
    if (demo || !on() || list().empty()) { begun = false, seen.clear(); return; }
    if (!begun) { begun = true, seen.clear(); for (auto& w : wins) seen.insert(w.h); return; } // what was open before stays where it is
    std::erase_if(seen, [](HWND h) { return !IsWindow(h) || !IsWindowVisible(h); }); // one on another virtual desktop is still visible in this sense
    for (auto& w : wins) {
        if (!seen.insert(w.h).second) continue;
        for (auto& h : list()) if (h.p.key == w.key && (!h.frame || sized(w.h))) { jobs.push_back({w.h, h, GetTickCount64() + 200}), SetTimer(host, T_NEST, 100, step); break; }
    }
}
bool nest_has(const wstring& key) { return std::any_of(list().begin(), list().end(), [&](auto& h) { return h.p.key == key; }); }
void nest_drop(const wstring& key) { if (std::erase_if(list(), [&](auto& h) { return h.p.key == key; })) keep(); }
static wstring where(const wstring& mon) {
    HMONITOR m = screen(mon);
    if (!m) return T(L"a screen that is not connected now", L"شاشة مش موصولة هسا");
    RECT r = info(m).rcMonitor, a = info(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY)).rcMonitor;
    if (!r.left && !r.top) return T(L"main screen", L"الشاشة الرئيسية");
    if (r.right <= a.left + 8) return T(L"left screen", L"الشاشة اليسار");
    if (r.left >= a.right - 8) return T(L"right screen", L"الشاشة اليمين");
    return r.top < a.top ? T(L"upper screen", L"الشاشة اللي فوق") : T(L"lower screen", L"الشاشة اللي تحت");
}
wstring screen_say(HMONITOR m) { return where(mon_name(m)); }
void nest_set(HWND f) {
    const Win* w = win_of(f);
    auto say = [&](wchar_t g, const wstring& t, const wstring& sub, int ms) { note_say({L"", g, t, sub, {0, 0, 0, 0}, true}, ms); };
    if (!w) return say(0xE80F, T(L"Every program at its home", L"كل برنامج وبيته"), T(L"Go to a window first, then press again", L"روح على نافذة أول، واكبس كمان مرة"), 3000);
    wstring name = app_name(*w);
    if (is_game(lower(w->path)) || (!w->min && full_screen(w->mon) && !sized(f))) return say(0xE7FC, name, T(L"Games choose their place themselves", L"الألعاب بتختار مكانها لحالها"), 3000);
    if (!SetWindowPos(f, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE)) return say(0xE7BA, name, T(L"It runs as administrator, Windows does not let it be moved", L"شغّال كمسؤول، وويندوز ما بيسمح نحرّكه"), 3500);
    Home h{place_of(*w), name, sized(f)};
    if (h.p.key.empty() || h.p.mon.empty()) return;
    auto mi = info(w->mon);
    if (h.p.show == 2) h.p.show = 1, OffsetRect(&h.p.r, info(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY)).rcWork.left, info(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY)).rcWork.top);
    OffsetRect(&h.p.r, -mi.rcMonitor.left, -mi.rcMonitor.top);
    h.p.title.clear();
    std::erase_if(list(), [&](auto& x) { return x.p.key == h.p.key; }), homes.push_back(h);
    if (homes.size() > 100) homes.erase(homes.begin());
    if (!on()) cfg.set("nest.on", true);
    keep();
    say(0xE80F, fmt(T(L"The home of %s is here", L"بيت %s صار هون"), name.c_str()), fmt(T(L"It opens there from now on: %s", L"من هسا بيفتح هناك: %s"), where(h.p.mon).c_str()), 3500);
}
void nest_key() { HWND f = GetAncestor(GetForegroundWindow(), GA_ROOT); nest_set(win_of(f) ? f : fg); }
void nest_changed() { loaded = false; }
void nest_end() { KillTimer(host, T_NEST), jobs.clear(); }
void nest_rows(Surface& u, Rows& s) {
    s.head(T(L"Every program at its home", L"كل برنامج وبيته"));
    s.sw(T(L"Programs open at their place", L"البرامج تفتح بمكانها"), T(L"Right click a program in the dock, then \"Its home is here\". Its first window goes there whenever it opens.", L"كليك يمين على البرنامج بالدوك، وبعدها «هون بيته». وأول نافذة إله بتروح لهناك كل ما يفتح."), "nest.on", true);
    if (!on()) return;
    for (size_t i = 0; i < list().size(); ++i) {
        Home h = list()[i];
        const Win* w = nullptr;
        for (auto& x : wins) if (x.key == h.p.key && (!h.frame || sized(x.h))) { w = &x; break; }
        Rc r = s.row(h.name, where(h.p.mon) + (h.p.show == 3 ? T(L", maximised", L"، مكبّر على كلها") : fmt(L"  ·  \u200E%ld × %ld\u200E", h.p.r.right - h.p.r.left, h.p.r.bottom - h.p.r.top)), 54, w ? 190.f : 60.f, 0xE80F);
        if (w) u.button(id("nsg", i), {r.r() - 176, r.cy() - 17, 124, 34}, 0, T(L"Take it there", L"وديه هسا"), [h, f = w->h] { if (auto* x = win_of(f)) put(*x, h); });
        u.iconbtn(id("nsx", i), {r.r() - 44, r.cy() - 16, 32, 32}, 0xE711, [k = h.p.key] { nest_drop(k); }, T(L"Forget its home", L"انسى بيته"), 11);
    }
    if (list().empty()) u.text(T(L"No program has a home yet.", L"لسا ما في برنامج إله بيت."), {s.x + 4, s.y, s.w, 24}, 12.5f, th.dim), s.y += 30;
}

bool selftest_nest() {
    vector<Home> v(2);
    v[0].p = {L"c:\\a b\\x.exe", L"\\\\?\\DISPLAY#X#1", L"", 1, {-8, 43, 900, 700}}, v[0].name = L"ديسكورد | > x", v[1].p = {L"some.app_1!app", L"M", L"", 3, {10, 10, 500, 400}}, v[1].frame = false;
    auto b = parse(write(v));
    bool ok = b.size() == 2 && b[0].p.key == v[0].p.key && b[0].p.mon == v[0].p.mon && EqualRect(&b[0].p.r, &v[0].p.r) && b[0].frame && !b[1].frame && b[1].p.show == 3 && b[0].name.find(L'|') == wstring::npos;
    for (const wchar_t* x : {L"", L"|||", L"a>b>c>d", L"a>b>1,0,0,5,5,1>n", L"a>b>2,0,0,500,500,1>n", L">b>1,0,0,500,500,1>n", L"a>b>1,0,0,99999,500,1>n", L"a>b>1,0,0,500,500>n"}) ok &= parse(x).empty();
    RECT m{-1440, 119, 0, 1019}, w{-1440, 162, 0, 1019};
    for (RECT r : {RECT{-8, 40, 800, 700}, RECT{1200, 800, 3000, 2500}, RECT{0, 0, 1440, 900}, RECT{-5000, -5000, -4000, -4000}}) {
        RECT o = onto(r, m, w);
        ok &= o.left >= w.left - 8 && o.top >= w.top - 8 && o.right <= w.right + 8 && o.bottom <= w.bottom + 8 && o.right > o.left && o.bottom > o.top;
    }
    RECT same = onto({100, 200, 700, 600}, m, w);
    return ok && same.left == -1340 && same.top == 319 && same.right == -740 && same.bottom == 719;
}
#ifdef BARQ_PROF
void test_nest(int l) { if (l) return nest_set((HWND)(LONG_PTR)l); write_file(data_dir() + L"\\nest.txt", utf8(write(list()) + fmt(L"\njobs %d seen %d", (int)jobs.size(), (int)seen.size()))); }
#endif
