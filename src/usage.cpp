// Screen time: how long each program was in front, by day and week. Only names and seconds, no titles of
// windows and nothing typed, in one small file on this PC. Off until somebody switches it on.
#include "core.h"
#include <powrprof.h>

namespace { struct Used { wstring day, path, name; double sec = 0; }; }
static wstring file() { return data_dir() + L"\\usage.txt"; }
static wstring months_file() { return data_dir() + L"\\months.txt"; }
static wstring stamp(const SYSTEMTIME& t) { return fmt(L"%04d-%02d-%02d", t.wYear, t.wMonth, t.wDay); }

// ---------------------------------------------------------------- whose time runs
namespace {
struct Meter {
    double pend = 0; // read, but maybe nobody was there any more
    double feed(double dt, double idle, double limit) { // returns the seconds that count for certain
        if (idle >= limit) return pend = 0;
        pend += dt;
        if (idle > 20) return 0;
        double s = pend;
        return pend = 0, s;
    }
    double end() { double s = pend; return pend = 0, s; } // another window came: somebody was there
};
struct UsageWin;
}
static Meter meter;
static wstring at_path, at_name;  // the program in front, none: ours, the desktop, a part of Windows
static HWND at = nullptr;
static ULONGLONG since = 0;
static vector<Used> fresh;        // not written yet
static UsageWin* win = nullptr;

static vector<Used> parse(const string& s) {
    vector<Used> v;
    for (auto& raw : split(wide(s), L'\n')) {
        auto f = split(trim(raw), L'|');
        if (f.size() == 4 && f[0].size() == 10 && _wtof(f[3].c_str()) > 0) v.push_back({f[0], f[1], f[2], _wtof(f[3].c_str())});
    }
    return v;
}
static void merge(vector<Used>& all, const vector<Used>& more) {
    for (auto& u : more) {
        auto i = std::find_if(all.begin(), all.end(), [&](auto& x) { return x.day == u.day && app_key(x.path) == app_key(u.path); });
        if (i == all.end()) all.push_back(u);
        else i->sec += u.sec, i->name = u.name;
    }
}
static string text_of(const vector<Used>& v, const wstring& from) { // days before that one are left out
    wstring o;
    auto clean = [](wstring s) { for (auto& c : s) if (c == L'|' || c < 32) c = L' '; return s = trim(s), s.empty() ? wstring(L"-") : s; };
    for (auto& u : v) if (u.day >= from && u.sec >= 1) o += u.day + L"|" + clean(u.path) + L"|" + clean(u.name) + fmt(L"|%.0f\n", u.sec);
    return utf8(o);
}
static wstring oldest() { return stamp(day_plus(today(), 1 - (int)std::max(1.f, cfg.f("usage.days", 60)))); }
// Days that go leave one sum for each program and month behind, and which day was the longest: "2026-12|path|name|sec", "2026-12|*|2026-12-24|sec".
static string months_put(const string& old, const vector<Used>& gone, const wstring& from) {
    vector<Used> v; // day: the month
    for (auto& raw : split(wide(old), L'\n')) {
        auto f = split(trim(raw), L'|');
        if (f.size() == 4 && f[0].size() == 7 && f[0] >= from && _wtof(f[3].c_str()) > 0) v.push_back({f[0], f[1], f[2], _wtof(f[3].c_str())});
    }
    std::map<wstring, double> days;
    for (auto& u : gone) {
        wstring m = u.day.substr(0, 7);
        if (m < from) continue;
        days[u.day] += u.sec;
        auto i = std::find_if(v.begin(), v.end(), [&](auto& x) { return x.day == m && x.path != L"*" && app_key(x.path) == app_key(u.path); });
        if (i == v.end()) v.push_back({m, u.path, u.name, u.sec});
        else i->sec += u.sec, i->name = u.name;
    }
    for (auto& [d, s] : days) {
        wstring m = d.substr(0, 7);
        auto i = std::find_if(v.begin(), v.end(), [&](auto& x) { return x.day == m && x.path == L"*"; });
        if (i == v.end()) v.push_back({m, L"*", d, s});
        else if (s > i->sec) i->sec = s, i->name = d;
    }
    return text_of(v, L"");
}
static wstring months_from() { SYSTEMTIME t = today(); return fmt(L"%04d-%02d", t.wYear - 2, t.wMonth); }
static vector<Used> save() { // adds what is new, drops what is too old
    auto all = parse(read_file(file()));
    wstring from = oldest();
    if (fresh.empty() && std::none_of(all.begin(), all.end(), [&](auto& u) { return u.day < from; })) return all;
    merge(all, fresh);
    vector<Used> gone;
    for (auto& u : all) if (u.day < from) gone.push_back(u);
    std::erase_if(all, [&](auto& u) { return u.day < from; });
    if (write_file(file(), text_of(all, from))) {
        fresh.clear();
        if (!gone.empty() && cfg.b("story.keep", true)) write_file(months_file(), months_put(read_file(months_file()), gone, months_from()));
    }
    return all;
}
static bool skipped(const wstring& path) { auto no = cfg.list("usage.not", L"", L'|'); return std::find(no.begin(), no.end(), app_key(path)) != no.end(); }
static void add(double sec) {
    if (sec <= 0 || at_path.empty()) return;
    merge(fresh, {{stamp(today()), at_path, at_name, sec}});
}
static void who(HWND f) { // the program behind a window
    at = f, at_path.clear(), at_name.clear();
    if (!f) return;
    HWND top = GetAncestor(f, GA_ROOTOWNER);
    for (auto& w : wins) if (w.h == f || w.h == top) at_path = w.path, at_name = app_name(w);
    if (at_path.empty()) { // a small window, or one that has just come
        DWORD pid = 0;
        GetWindowThreadProcessId(f, &pid);
        wchar_t c[64]{};
        GetClassNameW(f, c, 64);
        for (const wchar_t* n : {L"Progman", L"WorkerW", L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd"}) if (!wcscmp(c, n)) pid = 0;
        wstring p = pid && pid != GetCurrentProcessId() ? window_path(f) : L"", l = lower(p);
        if (p.empty() || l.find(L"\\systemapps\\") != wstring::npos || l.ends_with(L"\\applicationframehost.exe") || l.ends_with(L"\\lockapp.exe")) { at = nullptr; return; } // asked again in a second
        at_path = p, at_name = app_name(Win{f, L"", app_key(p), p});
    }
    if (skipped(at_path)) at_path.clear();
}
static double away(bool& there) { // seconds without mouse and keyboard; there: a film or a call goes on in front
    LASTINPUTINFO li{sizeof li};
    GetLastInputInfo(&li);
    double s = (GetTickCount() - li.dwTime) / 1000.;
    there = false;
    if (s > 20 && s < 4 * 3600) {
        ULONG st = 0; // whoever plays something asks Windows to keep the screen on
        CallNtPowerInformation(SystemExecutionState, nullptr, 0, &st, sizeof st);
        there = (st & ES_DISPLAY_REQUIRED) && ((media.any && media.playing) || full_screen(MonitorFromWindow(GetForegroundWindow(), MONITOR_DEFAULTTONEAREST)));
    }
    return there ? 0 : s;
}
#ifdef BARQ_PROF
extern HWND test_front;
static HWND front() { return test_front ? test_front : GetForegroundWindow(); }
#else
static HWND front() { return GetForegroundWindow(); }
#endif
static void run_on() { // the time until now belongs to the one that was in front
    ULONGLONG t = GetTickCount64();
    double dt = since ? std::min(5., (t - since) / 1000.) : 0; // the PC slept in between
    bool there;
    since = t;
#ifdef BARQ_PROF
    double idle = test_front ? 0 : away(there); // nobody touches the hidden desktop
#else
    double idle = away(there);
#endif
    add(meter.feed(dt, idle, 60 * std::max(1.f, cfg.f("usage.away", 3))));
}
void usage_front() { // Windows said that another window is in front, or the second is over
    if (demo || !cfg.b("usage.on", false)) return;
    HWND f = front();
    if (f == at) return;
    run_on(), add(meter.end()), who(f);
}
static void shown_again();
void usage_tick(bool locked) {
    static bool on = false, first = true;
    static unsigned n = 0;
    if (first && !demo) first = false, save(); // days that are too old go, also while it is switched off
    bool want = !demo && cfg.b("usage.on", false) && !locked;
    if (want != on) { // begins, or ends
        if (on) add(meter.end()), save(), shown_again();
        on = want, at = nullptr, at_path.clear(), meter.pend = 0, since = 0;
    }
    if (!on) return;
    usage_front(), run_on();
    if (++n % 300 == 0) save();
    if (win && n % 20 == 0) shown_again();
}
string usage_text() { return demo ? string() : text_of(save(), oldest()); }
string usage_months() { return demo ? string() : read_file(months_file()); }
void usage_quit() { if (cfg.b("usage.on", false) && !demo) add(meter.end()), save(); }
void usage_delete() { fresh.clear(), meter.pend = 0, DeleteFileW(file().c_str()), DeleteFileW(months_file().c_str()), shown_again(), settings_touch(); }
static void forget(const wstring& path) { // never again, and nothing of before
    auto no = cfg.list("usage.not", L"", L'|');
    no.push_back(app_key(path)), cfg.setlist("usage.not", no, L'|');
    auto all = save();
    std::erase_if(all, [&](auto& u) { return app_key(u.path) == app_key(path); });
    if (string m = read_file(months_file()); !m.empty()) { // the longest days stay: they say nothing about it
        wstring o;
        for (auto& raw : split(wide(m), L'\n')) if (auto f = split(trim(raw), L'|'); f.size() == 4 && app_key(f[1]) != app_key(path)) o += trim(raw) + L"\n";
        write_file(months_file(), utf8(o));
    }
    write_file(file(), text_of(all, oldest())), at = nullptr, shown_again();
}

// ---------------------------------------------------------------- the panel
namespace { struct Row { wstring path, name; double sec; }; }
static vector<Row> rows_of(const vector<Used>& all, const wstring& from, const wstring& to) {
    vector<Row> v;
    for (auto& u : all) {
        if (u.day < from || u.day > to) continue;
        auto i = std::find_if(v.begin(), v.end(), [&](auto& r) { return app_key(r.path) == app_key(u.path); });
        if (i == v.end()) v.push_back({u.path, u.name, u.sec});
        else i->sec += u.sec, i->name = u.name;
    }
    std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.sec > b.sec; });
    return v;
}
static wstring dur(double sec) { return span_text(std::max(0, (int)sec - 30)); } // to the nearest minute
static double nice(double top) { // hours between two lines of the chart
    for (double h : {.25, .5, 1., 2., 3., 4., 6.}) if (top <= h * 3600 * 4) return h * 3600;
    return 8 * 3600.;
}
namespace {
struct UsageWin : Window {
    vector<Used> all;
    bool week = false, sure = false;
    int back_ = 0, pick = 6; // weeks back, and which of the seven days
    float scroll = 0, most = 0;
    Rc list;
    UsageWin() { focusable = true, rtl = ar; }
    void closed() override;
    void wheel(int d) override { scroll = std::clamp(scroll - d * 70.f, 0.f, most); }
    bool key(WPARAM k) override {
        if (k == VK_ESCAPE) return hide(true), true;
        if (k == VK_LEFT || k == VK_RIGHT) return go((k == VK_LEFT) != rtl ? -1 : 1), true;
        return false;
    }
    SYSTEMTIME day(int i) { return day_plus(today(), i - 6 - 7 * back_); }
    void go(int by) { // one day or one week
        scroll = 0, sure = false;
        if (!week) { pick += by; if (pick >= 0 && pick <= 6) return; }
        if (back_ - by < 0) { pick = std::min(pick, 6); return; }
        back_ -= by, pick = by < 0 ? 6 : 0;
        if (stamp(day(6)) < oldest()) back_ += by, pick = 0;
    }
    wstring words(const SYSTEMTIME& d, const wchar_t* f) { wchar_t b[64]{}; GetDateFormatEx(ar ? L"ar-JO" : L"en-GB", 0, &d, f, b, 64, nullptr); return b; }
    void paint() override {
        const float M = 18;
        Rc r = Rc{0, 0, W(), H()}.in(M);
        shadow(r, 26 * th.radius, M, .10f), glass(r, 26 * th.radius, .45f);
        hit(id("back"), r, [this](const Ev&) { sure = false; });
        hit(id("drag"), {r.x, r.y, r.w, 62}, [this](const Ev&) { drag(); }, DOWN);
        Rc lg{r.x + 22, r.y + 18, 34, 34};
        fill(lg, 11 * th.radius, th.accent), glyph(0xE9D2, lg, 17, th.on_accent);
        text(T(L"Screen time", L"وقت الشاشة"), {r.x + 68, r.y + 17, 240, 34}, 20, th.text, LEFT, 700);
        iconbtn(id("x"), {r.r() - 50, r.y + 18, 34, 34}, 0xE711, [this] { hide(true); }, L"", 12);
        iconbtn(id("set"), {r.r() - 88, r.y + 18, 34, 34}, 0xE713, [] { settings_open(L"modes:usage"); }, T(L"Settings", L"الإعدادات"), 14);
        segs(id("tab"), {r.r() - 290, r.y + 18, 190, 34}, {T(L"Day", L"يوم"), T(L"Week", L"أسبوع")}, week, [this](int i) { week = i, scroll = 0; });
        float x = r.x + 24, w = r.w - 48, y = r.y + 72;
        bool on = demo || cfg.b("usage.on", false);
        if (!on && all.empty()) {
            glyph(0xE9D2, {x, r.y + 190, w, 60}, 40, th.dim);
            text(T(L"Barq can write down how long each program is in front.", L"برق بيقدر يسجّل كم بضل كل برنامج قدامك."), {x, r.y + 256, w, 30}, 16, th.text, CENTER, 650);
            text(T(L"Only the name and the minutes, never what is in the window. It stays on this PC, and one button deletes it.", L"بس الاسم والدقايق، وأبداً مش شو بالنافذة. بضل على جهازك، وبكبسة بتمسحه كله."), {x + 60, r.y + 286, w - 120, 44}, 13, th.dim, CENTER, 400, TF_WRAP | TF_TOP);
            button(id("on"), {r.cx() - 90, r.y + 344, 180, 40}, 0, T(L"Switch it on", L"شغّله"), [] { cfg.set("usage.on", true); }, true);
            return;
        }
        // seven days, one colour: it is always the same thing
        double sum[7]{}, top = 0, seven = 0;
        int days = 0;
        for (int i = 0; i < 7; ++i) {
            wstring d = stamp(day(i));
            for (auto& u : all) if (u.day == d) sum[i] += u.sec;
            top = std::max(top, sum[i]), seven += sum[i], days += sum[i] >= 60;
        }
        pick = std::clamp(pick, 0, 6);
        wstring from = stamp(day(week ? 0 : pick)), to_ = stamp(day(week ? 6 : pick));
        bool now = !back_ && pick == 6;
        const wchar_t* longd = ar ? L"dddd، d MMMM" : L"dddd, d MMMM";
        wstring head = week ? (back_ ? words(day(0), L"d MMMM") + L" - " + words(day(6), L"d MMMM") : wstring(T(L"The last seven days", L"آخر سبع أيام"))) : now ? wstring(T(L"Today", L"اليوم")) : words(day(pick), longd);
        text(head, {x, y, 300, 20}, 13, th.dim, LEFT, 600);
        double total = week ? seven : sum[pick];
        text(total < 30 ? T(L"Nothing yet", L"لسا ولا إشي") : dur(total), {x, y + 18, 320, 40}, 29, th.text, LEFT, 700);
        iconbtn(id("next"), {x + w - 32, y + 8, 32, 32}, rtl ? 0xE76B : 0xE76C, [this] { go(1); }, T(L"Later", L"بعده"), 12);
        iconbtn(id("prev"), {x + w - 68, y + 8, 32, 32}, rtl ? 0xE76C : 0xE76B, [this] { go(-1); }, T(L"Earlier", L"قبله"), 12);
        if (days > 1) text(T(L"A day, on average", L"المعدل باليوم"), {x + w - 290, y + 6, 206, 18}, 12, th.dim, RIGHT), text(dur(seven / days), {x + w - 290, y + 22, 206, 22}, 15, th.text, RIGHT, 650);
        y += 70;
        const float CH = 132, AX = 44;
        double step_ = nice(std::max(top, 1800.)), high = step_ * std::ceil(std::max(top, 1800.) / step_);
        Rc c{x + AX, y, w - AX, CH};
        for (double v = 0; v <= high + 1; v += step_) {
            float yy = c.b() - (float)(v / high) * c.h;
            line(c.x, yy, c.r(), yy, fade(th.line, v ? .7f : 1.4f));
            if (v) text(v < 3600 || fmod(v, 3600) ? fmt(T(L"%.0f min", L"%.0f د"), v / 60) : fmt(T(L"%.0f h", L"%.0f س"), v / 3600), {x, yy - 9, AX - 8, 18}, 11, th.dim);
        }
        float cw = c.w / 7, bw_ = std::min(46.f, cw - 14);
        for (int i = 0; i < 7; ++i) {
            uint64_t k = id("day", i);
            float h_ = to(k ^ 5, (float)(sum[i] / high) * c.h, 18), f = to(k ^ 7, week || i == pick ? 1.f : 0.f, 24), o = hov(k);
            Rc b{c.x + i * cw + (cw - bw_) / 2, c.b() - h_, bw_, h_};
            if (h_ > 1) clip({b.x - 1, b.y, b.w + 2, b.h}), fill({b.x, b.y, b.w, b.h + 8}, std::min(6.f, 6 * th.radius), fade(th.accent, .38f + .62f * std::max(f, o * .6f))), unclip(); // round on top, flat on the line
            bool sel = !week && i == pick;
            SYSTEMTIME d = day(i);
            text(!back_ && i == 6 ? wstring(T(L"Today", L"اليوم")) : words(d, ar ? L"dddd" : L"ddd"), {c.x + i * cw, c.b() + 6, cw, 18}, 12, sel || o > .5f ? th.text : th.dim, CENTER, sel ? 700 : 500);
            if ((sel || (o > .02f && !week)) && sum[i] >= 30) text(dur(sum[i]), {b.cx() - 45, b.y - 19, 90, 17}, 11.5f, fade(th.text, sel ? 1 : o), CENTER, 650);
            else if (week && o > .02f && sum[i] >= 30) text(dur(sum[i]), {b.cx() - 45, b.y - 19, 90, 17}, 11.5f, fade(th.text, o), CENTER, 650);
            hit(k, {c.x + i * cw, c.y - 16, cw, c.h + 42}, [this, i](const Ev&) { pick = i, week = false, scroll = 0; }, CLICK, words(d, longd) + L": " + (sum[i] < 30 ? wstring(T(L"nothing", L"ولا إشي")) : dur(sum[i])));
        }
        y += CH + 36;
        // whose time it was
        auto rows = rows_of(all, from, to_);
        std::erase_if(rows, [](auto& q) { return q.sec < 30; });
        list = {x, y, w, r.b() - 58 - y};
        size_t from_ = hits.size();
        clip(list);
        float yy = y - to(id("scroll"), scroll, 24), name = 190, val = 150;
        for (size_t i = 0; i < rows.size(); ++i, yy += 40) {
            if (yy > list.b() || yy < list.y - 40) continue;
            auto& q = rows[i];
            Rc a{x, yy, w, 37};
            uint64_t k = idw("use", app_key(q.path));
            fill(a, 11 * th.radius, mix(fade(th.fill, .0f), th.fill2, hov(k)));
            if (auto* p = icon(q.path)) img(p, {a.x + 8, a.cy() - 12, 24, 24});
            else fill({a.x + 8, a.cy() - 12, 24, 24}, 7, th.fill2);
            text(q.name, {a.x + 42, a.y, name - 46, a.h - 1}, 13, th.text, LEFT, 600);
            float room = a.w - name - val - 12, len = to(k ^ 5, (float)(q.sec / rows[0].sec), 18) * room;
            fill({a.x + name, a.cy() - 5, room, 10}, 5, fade(th.fill2, .5f)), fill({a.x + name, a.cy() - 5, std::max(4.f, len), 10}, std::min(4.f, 5 * th.radius), th.accent);
            text(dur(q.sec), {a.r() - val, a.y, 96, a.h - 1}, 13, th.text, RIGHT, 650);
            text(fmt(L"%.0f%%", q.sec / total * 100), {a.r() - 50, a.y, 42, a.h - 1}, 12, th.dim, RIGHT);
            hit(k, a, [this, path = q.path, name = q.name](const Ev& e) { if (popup(h, e.screen, {{1, fmt(T(L"Never record %s, and forget it", L"لا تسجّل %s أبداً، وانسى اللي فات"), name.c_str())}}) == 1) forget(path); }, RCLICK, q.name.size() > 20 ? q.name : L"");
        }
        unclip(), trim_hits(from_, list);
        if (rows.empty()) text(!on ? T(L"Nothing was written down on this day", L"ما في إشي مسجّل بهاليوم") : now || week ? T(L"It begins to count from now on", L"العدّ بيبدأ من هسا") : T(L"Nothing was written down on this day", L"ما في إشي مسجّل بهاليوم"), {x, y + 40, w, 30}, 13.5f, th.dim, CENTER);
        most = std::max(0.f, rows.size() * 40.f - list.h), scroll = std::min(scroll, most);
        if (most > 0) { float hh = std::max(24.f, list.h * list.h / (list.h + most)); fill({r.r() - 12, list.y + (list.h - hh) * std::min(1.f, scroll / most), 4, hh}, 2, th.fill2); }
        float by = r.b() - 48;
        wstring t = sure ? T(L"Really delete all of it?", L"أكيد بدك تمسحه كله؟") : T(L"Delete all of it", L"امسحه كله");
        float dw = tw(t, 13, 600) + 54;
        button(id("del"), {x + w - dw, by, dw, 34}, 0xE74D, t, [this] { if (!sure) { sure = true; return; } sure = false, usage_delete(); });
        text(on ? fmt(cfg.b("story.keep", true) ? T(L"Only on this PC. Days older than %.0f become one sum a month.", L"على جهازك بس. والأيام الأقدم من %.0f يوم بيضل منها مجموع الشهر.") : T(L"Only on this PC. Days older than %.0f are dropped.", L"على جهازك بس. والأيام الأقدم من %.0f يوم بتنمسح لحالها."), cfg.f("usage.days", 60)) : wstring(T(L"Recording is off", L"التسجيل مطفي")), {x, by, w - dw - 12, 34}, 12.5f, th.dim);
    }
};
}
void UsageWin::closed() { dead = true; if (win == this) win = nullptr; icons_trim(); }
static void shown_again() { if (win) win->all = save(), merge(win->all, fresh), win->touch(); }
void usage_open() {
    if (!win) win = new UsageWin, win->start(760, 700, T(L"Screen time", L"وقت الشاشة"));
    shown_again(), win->show(true), activate(win->h);
}

bool selftest_usage() {
    Meter m;
    double s = 0;
    for (int i = 0; i < 100; ++i) s += m.feed(1, i % 5, 180);        // somebody types now and then
    bool ok = s == 100;
    for (int i = 1; i <= 100; ++i) s += m.feed(1, i, 180);           // reads without touching anything
    ok &= s == 120;
    s += m.feed(1, 0, 180), ok &= s == 201;                          // and was there all the time
    for (int i = 1; i <= 1000; ++i) s += m.feed(1, i, 180);          // goes away
    s += m.feed(1, 0, 180), ok &= s == 222 && !m.pend;               // that does not count
    for (int i = 1; i <= 60; ++i) s += m.feed(1, i, 180);
    ok &= m.end() == 40 && !m.end();
    vector<Used> a = {{L"2026-12-30", L"C:\\Editor.exe", L"محرر | x", 90.4}, {L"2026-10-01", L"C:\\old.exe", L"old", 500}, {L"2026-12-31", L"Some.App!App", L"Store", .2}};
    auto b = parse(text_of(a, L"2026-11-02"));
    ok &= b.size() == 1 && b[0].name == L"محرر   x" && b[0].sec == 90 && b[0].path == L"C:\\Editor.exe";
    merge(b, {{L"2026-12-30", L"c:\\editor.exe", L"Editor", 10}, {L"2026-12-31", L"C:\\Editor.exe", L"Editor", 5}, {L"2026-12-31", L"C:\\b.exe", L"B", 300}});
    ok &= b.size() == 3 && b[0].sec == 100 && b[0].name == L"Editor";
    string mo = months_put("2026-12|c:\\a.exe|A|100\n2026-12|*|2026-12-05|90\n2020-01|c:\\a.exe|A|5\n", {{L"2026-12-07", L"C:\\A.exe", L"A", 50}, {L"2026-12-07", L"c:\\b.exe", L"B", 60}, {L"2027-01-01", L"c:\\b.exe", L"B", 7}}, L"2025-01");
    ok &= mo == "2026-12|c:\\a.exe|A|150\n2026-12|*|2026-12-07|110\n2026-12|c:\\b.exe|B|60\n2027-01|c:\\b.exe|B|7\n2027-01|*|2027-01-01|7\n";
    auto d = rows_of(b, L"2026-12-31", L"2026-12-31"), w = rows_of(b, L"2026-12-25", L"2026-12-31");
    ok &= d.size() == 2 && d[0].name == L"B" && d[1].sec == 5 && w.size() == 2 && w[0].sec == 300 && w[1].sec == 105;
    return ok && parse("rubbish\n2026-12-31|x|y\n||||").empty() && nice(3600) == 900 && nice(5 * 3600) == 7200;
}
