// What was open the last time the PC was used. After the next sign-in Barq asks whether to open it
// again, all at once and at the same places. The list is a small file on this PC, without titles.
#include "core.h"
#define SECURITY_WIN32
#include <security.h>
#include <ntsecapi.h>

#ifdef BARQ_PROF // for tests
static const ULONGLONG STILL = 4000, WAIT = 3000, OFTEN = 5;
#else
static const ULONGLONG STILL = 45000, WAIT = 15000, OFTEN = 60;
#endif

static vector<Seen> before;    // the last time
static ULONGLONG due = 0;      // when to ask
static ULONGLONG session = 0;  // when this sign-in happened
static wstring file() { return data_dir() + L"\\last.txt"; }

static ULONGLONG sign_in() {
    ULONGLONG at = 0;
    HANDLE t;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t)) return 0;
    TOKEN_STATISTICS s{};
    DWORD n;
    SECURITY_LOGON_SESSION_DATA* d = nullptr;
    if (GetTokenInformation(t, TokenStatistics, &s, sizeof s, &n) && !LsaGetLogonSessionData(&s.AuthenticationId, &d) && d) at = d->LogonTime.QuadPart, LsaFreeReturnBuffer(d);
    CloseHandle(t);
    return at;
}
static wstring clean(wstring s) {
    for (auto& c : s) if (c < 32) c = L' ';
    return s.empty() ? L"-" : s;
}
static wstring write(ULONGLONG when, const vector<Seen>& v) {
    wstring o = L"S\t" + std::to_wstring(when) + L"\n";
    for (auto& s : v) {
        o += L"A\t" + clean(s.app.name) + L"\t" + clean(s.app.target) + L"\t" + clean(s.app.args) + L"\t" + clean(s.app.key) + L"\n";
        for (auto& p : s.at) o += L"P\t" + clean(p.mon) + fmt(L"\t%d,%d,%d,%d,%d\n", p.show, p.r.left, p.r.top, p.r.right, p.r.bottom);
    }
    return o;
}
static vector<Seen> parse(const wstring& all, ULONGLONG& when) {
    vector<Seen> v;
    when = 0;
    for (auto& raw : split(all, L'\n')) {
        auto f = split(trim(raw), L'\t');
        if (f.size() == 2 && f[0] == L"S") when = _wcstoui64(f[1].c_str(), nullptr, 10);
        if (f.size() == 5 && f[0] == L"A") v.push_back({{f[1], f[2], f[3] == L"-" ? L"" : f[3], f[4], lower(f[1])}, {}});
        Place p;
        if (f.size() == 3 && f[0] == L"P" && !v.empty() && swscanf_s(f[2].c_str(), L"%d,%ld,%ld,%ld,%ld", &p.show, &p.r.left, &p.r.top, &p.r.right, &p.r.bottom) == 5) p.key = v.back().app.key, p.mon = f[1], v.back().at.push_back(p);
    }
    return v;
}
static bool fits(const wstring& path_, const wstring& key, bool any = false) { // games, installers and tools of Windows are not opened again
    wstring p = lower(path_), exe = p.substr(p.find_last_of(L'\\') + 1);
    if (p.empty() || key.empty() || p.find(L"\\temp\\") != wstring::npos || p.find(L"immersivecontrolpanel") != wstring::npos) return false;
    for (const wchar_t* x : {L"setup", L"install", L"unins", L"taskmgr", L"barq", L"credentialui", L"consent"}) if (exe.find(x) != wstring::npos) return false;
    if (any) return true; // chosen by hand for a mode
    auto no = cfg.list("again.not", L"", L'|');
    return std::find(no.begin(), no.end(), key) == no.end() && !is_game(p);
}
static App app_of(const Win& w) { // how it is started
    for (auto* l : {&pins, &all_apps}) for (auto& a : *l) if (a.key == w.key) return a;
    App a{app_name(w), w.path, L"", w.key, L""};
    if (size_t v = lower(w.path).find(L"\\app-"); v != wstring::npos && v + 5 < w.path.size() && iswdigit(w.path[v + 5])) { // the folder has another name after the next update
        wstring up = w.path.substr(0, v) + L"\\Update.exe";
        if (PathFileExistsW(up.c_str())) a.args = L"--processStart " + w.path.substr(w.path.find_last_of(L'\\') + 1), a.target = up;
    }
    return a;
}
static vector<Seen> look(bool any = false) {
    vector<Seen> v;
    for (auto& w : wins) {
        if (!fits(w.path, w.key, any)) continue;
        auto i = std::find_if(v.begin(), v.end(), [&](auto& s) { return s.app.key == w.key; });
        if (i == v.end()) v.push_back({app_of(w), {}}), i = v.end() - 1;
        if (Place p = place_of(w); !p.key.empty()) i->at.push_back(p);
    }
    return v;
}
vector<Seen> seen_now() { wins_refresh(); return look(true); }
string seen_text(const vector<Seen>& v) { return utf8(write(0, v)); }
vector<Seen> seen_read(const string& s) { ULONGLONG w; return parse(wide(s), w); }
static bool is_open(const wstring& key) { return std::any_of(wins.begin(), wins.end(), [&](auto& w) { return w.key == key; }); }
vector<App> again_apps() {
    vector<App> v;
    if (!cfg.b("again.on", true)) return v;
    for (auto& s : before) {
        bool there = !(s.app.target.size() > 2 && s.app.target[1] == L':') || PathFileExistsW(s.app.target.c_str());
        if (there && !is_open(s.app.key) && fits(s.app.target, s.app.key)) v.push_back(s.app);
    }
    return v;
}
int again_left() { return before.empty() ? 0 : (int)again_apps().size(); }
void again_drop() { before.clear(); }

// ---------------------------------------------------------------- opening
static vector<App> queue;
struct Job { Place p; HWND h; };
static vector<Job> jobs;                       // windows that still have to go to their place
static vector<HWND> old;                       // those that were there already
static std::map<HWND, ULONGLONG> fresh;        // since when a new one is there
static ULONGLONG until = 0;
static void CALLBACK next_one(HWND h, UINT, UINT_PTR i, DWORD) { // one after the other, so that they do not get in each other's way
    if (queue.empty()) { KillTimer(h, i); return; }
    launch(queue.front()), queue.erase(queue.begin());
    SetTimer(h, i, 450, next_one);
}
void seen_open(const vector<Seen>& from, const vector<App>& v, bool place) {
    if (v.empty()) return;
    old.clear(), jobs.clear(), fresh.clear();
    for (auto& w : wins) old.push_back(w.h);
    if (place)
        for (auto& s : from) if (std::any_of(v.begin(), v.end(), [&](auto& a) { return a.key == s.app.key; })) for (auto& p : s.at) jobs.push_back({p, nullptr});
    until = GetTickCount64() + 90000, queue = v;
    SetTimer(host, 95, 30, next_one);
}
bool seen_waits(const wstring& key) { return GetTickCount64() < until && std::any_of(jobs.begin(), jobs.end(), [&](auto& j) { return j.p.key == key; }); } // a place is waiting for its window, or has just been given
void again_open(const vector<App>& v) { seen_open(before, v, cfg.b("again.place", true)); }
void again_open() { again_open(again_apps()); }
static void places() {
    if (jobs.empty()) return;
    ULONGLONG now = GetTickCount64();
    if (now > until) { jobs.clear(), old.clear(), fresh.clear(); return; }
    for (auto& j : jobs) {
        if (j.h && IsWindow(j.h)) continue; // a first small window ("loading...") may have given way to the real one
        j.h = nullptr;
        for (auto& w : wins) {
            if (w.key != j.p.key || std::find(old.begin(), old.end(), w.h) != old.end() || std::any_of(jobs.begin(), jobs.end(), [&](auto& x) { return x.h == w.h; })) continue;
            if (!(GetWindowLongW(w.h, GWL_STYLE) & WS_THICKFRAME)) continue;
            auto [i, isnew] = fresh.try_emplace(w.h, now);
            if (now - i->second < 1500) continue;
            j.h = w.h, place_put(w, j.p);
            break;
        }
    }
}

// ---------------------------------------------------------------- the question
struct Offer : Surface {
    vector<App> apps;
    vector<bool> on;
    bool sample = false;
    int seconds = 0;
    static constexpr float SH = 20, TW = 86, TH = 84;
    Offer() { rtl = ar; }
    int cols() const { return std::clamp((int)apps.size(), 5, 7); }
    void put() {
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(mon, &mi);
        int rows = ((int)apps.size() + cols() - 1) / cols();
        int w = (int)((cols() * TW + 32 + 2 * SH) * s), hh = (int)((72 + rows * TH + 62 + 2 * SH) * s);
        place((mi.rcMonitor.left + mi.rcMonitor.right - w) / 2, mi.rcMonitor.top + (int)((cfg.f("bar.h", 34) + 12 - SH + 12) * s), w, hh);
    }
    void closed() override;
    void paint() override {
        Rc r = Rc{0, 0, W(), H()}.in(SH);
        shadow(r, 24 * th.radius, SH, .10f), glass(r, 24 * th.radius, .3f);
        hit(id("back"), r, nullptr);
        text(T(L"Pick up where you left off?", L"نكمّل من وين وقفت؟"), {r.x + 22, r.y + 14, r.w - 80, 28}, 18, th.text, LEFT, 700);
        text(T(L"These were open last time. Click the ones you don't need.", L"كانوا مفتوحين آخر مرة. اكبس على اللي ما بدك ياه."), {r.x + 22, r.y + 41, r.w - 44, 20}, 12.5f, th.dim);
        iconbtn(id("x"), {r.r() - 46, r.y + 14, 30, 30}, 0xE711, [this] { hide(true); }, L"", 11);
        int n = (int)apps.size(), c = cols(), yes = 0;
        for (int i = 0; i < n; ++i) {
            Rc q{r.x + 16 + (i % c) * TW, r.y + 72 + (i / c) * TH, TW, TH};
            uint64_t k = idw("app", apps[i].key);
            float o = to(k ^ 3, on[i] ? 1.f : 0.f, 24), a = .3f + .7f * o;
            yes += on[i];
            fill(q.in(3), 15 * th.radius, mix(fade(th.fill, .4f + .6f * o), th.fill2, hov(k)));
            Rc ic{q.cx() - 19, q.y + 12, 38, 38};
            if (auto* p = icon(apps[i].target)) img(p, ic, 0, a);
            else fill(ic, 11, th.fill2);
            text(apps[i].name, {q.x + 7, q.y + 55, q.w - 14, 20}, 11.5f, fade(th.text, a), CENTER, 500);
            float d = 16 * o;
            fill({q.r() - 14 - d / 2, q.y + 14 - d / 2, d, d}, d / 2, th.accent);
            if (o > .6f) glyph(0xE73E, {q.r() - 22, q.y + 6, 16, 16}, 9, th.on_accent);
            hit(k, q, [this, i](const Ev& e) {
                seconds = 0;
                if (e.kind == CLICK) { on[i] = !on[i]; return; }
                if (popup(h, e.screen, {{1, T(L"Never suggest this one", L"لا تقترحه أبداً")}}) != 1) return;
                auto v = cfg.list("again.not", L"", L'|');
                v.push_back(apps[i].key), cfg.setlist("again.not", v, L'|');
                apps.erase(apps.begin() + i), on.erase(on.begin() + i);
                if (apps.empty()) hide(true); else put();
            }, CLICK | RCLICK, apps[i].name.size() > 13 ? apps[i].name : L"");
        }
        float y = r.b() - 52;
        wstring t = yes == n ? wstring(T(L"Open them all", L"افتحهم كلهم")) : fmt(T(L"Open %d", L"افتح %d"), yes);
        float bw = std::max(130.f, tw(t, 13, 600) + 44);
        button(id("yes"), {r.x + 20, y, bw, 36}, 0, t, [this] {
            vector<App> v;
            for (size_t i = 0; i < apps.size(); ++i) if (on[i]) v.push_back(apps[i]);
            if (!sample) again_open(v);
            hide(true);
        }, true);
        button(id("no"), {r.x + 28 + bw, y, 120, 36}, 0, T(L"Not this time", L"مش هالمرة"), [this] { hide(true); });
        iconbtn(id("set"), {r.r() - 52, y + 1, 34, 34}, 0xE713, [this] { hide(true), settings_open(L"startup"); }, T(L"Settings", L"الإعدادات"), 14);
    }
};
static Offer* offer = nullptr;
void Offer::closed() { dead = true; if (offer == this) offer = nullptr; }
static void ask(const vector<App>& v, bool sample) {
    if (offer) offer->dead = true, offer->hide(), offer = nullptr;
    if (v.empty()) return;
    offer = new Offer;
    offer->apps = v, offer->on.assign(v.size(), true), offer->sample = sample;
    if (offer->apps.size() > 21) offer->apps.resize(21), offer->on.resize(21);
    POINT p;
    GetCursorPos(&p);
    offer->mon = MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), offer->s = dpi_of(offer->mon);
    offer->create(true), offer->put(), offer->show(true);
}
void again_sample() {
    vector<App> v;
    for (auto& s : look()) v.push_back(s.app);
    ask(v, true);
}

// ----------------------------------------------------------------
void again_init() {
    session = sign_in();
    if (demo || !cfg.b("again.on", true)) return;
    ULONGLONG was;
    auto v = parse(wide(read_file(file())), was);
    auto far_ = [](ULONGLONG a, ULONGLONG b) { return (a > b ? a - b : b - a) > 600000000ull; }; // the same sign-in, if less than a minute apart
    if (!v.empty() && was && session && far_(was, session)) before = v, due = GetTickCount64() + WAIT; // programs that start by themselves come first
}
void again_tick() { // once a second
    static ULONGLONG n = 0, since = 0;
    static wstring set, saved;
    ++n;
    if (demo) return;
    places(); // a mode opens programs as well
    if (!cfg.b("again.on", true)) { // switched off: nothing is kept
        if (offer && !offer->sample) offer->hide(true);
        before.clear(), due = 0;
        if (saved != L"-") saved = L"-", DeleteFileW(file().c_str());
        return;
    }
    if (due && early_line_waits()) due = GetTickCount64() + WAIT; // they have not even begun
    if (due && GetTickCount64() >= due && !play.on) due = 0, ask(again_apps(), false);
    if (offer) {
        LASTINPUTINFO li{sizeof li};
        GetLastInputInfo(&li);
        if (GetTickCount() - li.dwTime < 3000 && !offer->hot && ++offer->seconds > 60) offer->hide(true); // it waits as long as nobody is there
    }
    vector<wstring> keys;
    for (auto& w : wins) if (std::find(keys.begin(), keys.end(), w.key) == keys.end()) keys.push_back(w.key);
    std::sort(keys.begin(), keys.end());
    wstring now;
    for (auto& k : keys) now += k + L"\n";
    if (now != set) set = now, since = GetTickCount64();
    // While Windows shuts down the programs go one by one. Only what stayed the same for a while is written.
    if (n % OFTEN || due || (offer && !offer->sample) || GetTickCount64() - since < STILL) return;
    auto v = look();
    if (v.empty()) return;
    if (wstring t = write(session, v); t != saved) saved = t, write_file(file(), utf8(t));
}

bool selftest_again() {
    vector<Seen> a = {{{L"برنامج", L"C:\\x y\\a.exe", L"", L"c:\\x y\\a.exe", L""}, {{L"", L"\\\\.\\DISPLAY1", L"", 3, {-10, 20, 300, 400}}, {L"", L"\\\\.\\DISPLAY2", L"", 1, {0, 0, 5, 6}}}}, {{L"Store", L"Some.App_x!App", L"--a \"b c\"", L"some.app_x!app", L""}, {}}};
    ULONGLONG when;
    auto b = parse(write(133000000000000000ull, a), when);
    bool ok = when == 133000000000000000ull && b.size() == 2 && b[0].app.name == L"برنامج" && b[0].app.args.empty() && b[0].at.size() == 2 && b[0].at[0].r.left == -10 && b[0].at[0].show == 3 && b[0].at[1].r.bottom == 6 && b[1].app.args == L"--a \"b c\"" && b[1].at.empty();
    ok &= fits(L"C:\\Program Files\\Google\\Chrome\\Application\\chrome.exe", L"k") && fits(L"Some.App_x!App", L"k") && !fits(L"C:\\Users\\a\\Downloads\\SomeSetup.exe", L"k") && !fits(L"C:\\Windows\\System32\\Taskmgr.exe", L"k") && !fits(L"D:\\steamapps\\common\\Game\\game.exe", L"k") && !fits(L"", L"");
    return ok && parse(L"", when).empty() && !when && parse(L"P\tx\t1,2,3,4,5\nrubbish", when).empty();
}
