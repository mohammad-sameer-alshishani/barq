// How long a program, or all games together, may be used on a day. Barq only says so: five minutes before, when the time
// is over, and every quarter of an hour after that. It never closes anything. Only these programs are counted, and only
// for today: limit.txt, "2027-01-01|key|seconds|minutes more|said at|quiet".
#include "core.h"

static const wchar_t* GAMES = L"*games";
namespace {
struct Rule { int min; wstring key, name; };
struct Spent { double sec = 0; int more = 0; double said = -1; bool soon = false, quiet = false; };
}
static vector<Rule> rules;
static wstring rules_of = L"?";
static std::map<wstring, Spent> spent;
static wstring day_, moved;
static bool read_ = false, unsaved = false;
static wstring file_() { return data_dir() + L"\\limit.txt"; }
static wstring stamp() { SYSTEMTIME t = today(); return fmt(L"%04d-%02d-%02d", t.wYear, t.wMonth, t.wDay); }

static vector<Rule> rules_read(const wstring& s) { // "120>c:\x\game.exe>Game|..."
    vector<Rule> v;
    for (auto& e : split(s, L'|')) {
        size_t a = e.find(L'>'), b = a == wstring::npos ? a : e.find(L'>', a + 1);
        int m = _wtoi(e.c_str());
        if (b == wstring::npos || b == a + 1 || m < 1 || m > 1440 || v.size() >= 30) continue;
        v.push_back({m, e.substr(a + 1, b - a - 1), e.substr(b + 1)});
    }
    return v;
}
static wstring rules_write(const vector<Rule>& v) {
    wstring o;
    for (auto& r : v) { wstring n = r.name; for (auto& c : n) if (c == L'|' || c == L'>' || c < 32) c = L' '; o += (o.empty() ? L"" : L"|") + std::to_wstring(r.min) + L">" + r.key + L">" + n; }
    return o;
}
static const vector<Rule>& all() {
    wstring s = cfg.s("limit.list");
    if (s != rules_of) rules = rules_read(rules_of = s);
    return rules;
}
static void put(const wstring& key, const wstring& name, int min) { // 0: no limit
    auto v = all();
    auto i = std::find_if(v.begin(), v.end(), [&](auto& r) { return r.key == key; });
    if (!min) { if (i != v.end()) v.erase(i); }
    else if (i != v.end()) i->min = min;
    else v.push_back({min, key, name});
    if (auto s = spent.find(key); s != spent.end()) s->second.more = 0, s->second.said = -1, s->second.soon = s->second.quiet = false;
    cfg.set("limit.list", rules_write(v));
}
static std::map<wstring, Spent> parse(const string& s, const wstring& day) {
    std::map<wstring, Spent> m;
    for (auto& raw : split(wide(s), L'\n')) {
        auto f = split(trim(raw), L'|');
        if (f.size() == 7 && f[0] == day) m[f[1]] = {std::clamp(_wtof(f[2].c_str()), 0., 86400.), std::clamp(_wtoi(f[3].c_str()), 0, 1440), _wtof(f[4].c_str()), f[5] == L"1", f[6] == L"1"};
    }
    return m;
}
static string text_of(const std::map<wstring, Spent>& m, const wstring& day) {
    wstring o;
    for (auto& [k, s] : m) o += day + L"|" + k + fmt(L"|%.0f|%d|%.0f|%d|%d\n", s.sec, s.more, s.said, s.soon, s.quiet);
    return utf8(o);
}
static void day_now() {
    wstring d = stamp();
    if (read_ && d == day_) return;
    if (!read_) spent = parse(read_file(file_()), d), read_ = true;
    else spent.clear(), unsaved = true;
    day_ = d;
}
static void save() { if (unsaved && !demo) write_file(file_(), text_of(spent, day_)), unsaved = false; }

enum { NOTHING, SOON, OVER };
static int due(Spent& s, int min) { // what is to be said now
    double full = (min + s.more) * 60.;
    if (s.quiet) return NOTHING;
    if (s.sec >= full) return s.said < full || s.sec - s.said >= 900 ? s.said = s.sec, OVER : NOTHING;
    if (min >= 15 && !s.more && !s.soon && s.sec >= full - 300) return s.soon = true, SOON;
    return NOTHING;
}
static wstring name_of(const Rule& r) { return r.key == GAMES ? wstring(T(L"Games", L"الألعاب")) : r.name; }
static wstring iso(const wstring& s) { return ar ? L"\u2068" + s + L"\u2069" : s; }
static wstring span_(double sec) { return span_text(std::max(0, (int)sec - 59)); }
static void tell(const Rule& r, int what) {
    Spent& s = spent[r.key];
    wstring n = iso(name_of(r)), t, sub;
    if (what == SOON) t = fmt(T(L"Five more minutes of %s", L"باقي 5 دقايق من وقت %s"), n.c_str()), sub = fmt(T(L"%s today, as you wanted", L"%s لليوم، زي ما بدك"), span_(r.min * 60.).c_str());
    else t = fmt(T(L"Time for %s is over", L"خلص وقت %s لليوم"), n.c_str()), sub = fmt(T(L"%s today", L"صرلك اليوم %s"), span_(s.sec).c_str());
    HMONITOR m = MonitorFromWindow(GetForegroundWindow(), MONITOR_DEFAULTTOPRIMARY);
    if (play.on || full_screen(m)) return banner_show(L"\u23F3", t, sub, 7000, true); // the game keeps the mouse, so there is nothing to click
    Note note{L"\u23F3", 0, t, sub};
    if (what == SOON) { note.now = true; return note_say(note, 6000, true); }
    note_ask(note, 25000, {{T(L"Enough for today", L"لا تذكّرني اليوم"), [k = r.key] { spent[k].quiet = unsaved = true, note_drop(); }},
        {T(L"15 more minutes", L"ربع ساعة كمان"), [k = r.key, min = r.min] { Spent& s = spent[k]; s.more = std::max(0, (int)std::ceil(s.sec / 60) + 15 - min), unsaved = true, note_drop(), settings_touch(); }, true}}, [] { note_drop(), settings_open(L"modes:limits"); });
}
#ifdef BARQ_PROF
static HWND front_() { return test_front ? test_front : GetForegroundWindow(); }
#else
static HWND front_() { return GetForegroundWindow(); }
#endif
static wstring key_of(HWND f) { // asked anew only when another window comes to the front
    static HWND was = nullptr;
    static wstring k;
    if (f == was && !k.empty()) return k;
    was = f, k.clear();
    HWND top = GetAncestor(f, GA_ROOTOWNER);
    for (auto& w : wins) if (w.h == f || w.h == top) return k = w.key;
    DWORD pid = 0;
    GetWindowThreadProcessId(f, &pid);
    wstring p = pid && pid != GetCurrentProcessId() ? window_path(f) : L"";
    return p.empty() ? L"" : k = app_key(p);
}
void limit_tick(bool locked) {
    static ULONGLONG last = 0;
    static unsigned n = 0;
    ULONGLONG t = GetTickCount64();
    double dt = last ? std::min(3., (t - last) / 1000.) : 0; // the PC slept in between
    last = t;
    if (demo || !cfg.b("limit.on", true) || all().empty()) return;
    day_now();
    if (++n % 60 == 0) save();
    HWND f = locked ? nullptr : front_();
    if (!f) return;
#ifdef BARQ_PROF
    bool there = true;
#else
    LASTINPUTINFO li{sizeof li};
    GetLastInputInfo(&li);
    bool there = play.on || GetTickCount() - li.dwTime < 180000 || full_screen(MonitorFromWindow(f, MONITOR_DEFAULTTOPRIMARY));
#endif
    if (!there) return;
    wstring k = key_of(f);
    for (auto r : vector<Rule>(all())) {
        if (r.key == GAMES ? !play.on : k.empty() || k != r.key) continue;
        Spent& s = spent[r.key];
        s.sec += dt, unsaved = true;
        if (int w = due(s, r.min)) tell(r, w);
    }
}
void limit_end() { save(); }

// ================================================================ where it is set
static const int steps[] = {0, 30, 60, 90, 120, 180, 240};
static wstring step_name(int m) { return m ? span_text(m * 60) : wstring(T(L"No limit", L"بدون حد")); }
static int ask(HWND h, POINT p, int now) {
    vector<std::pair<int, wstring>> v;
    for (int m : steps) v.push_back({m + 1, m % 60 == 0 && m ? fmt(m == 60 ? T(L"%d hour a day", L"ساعة باليوم") : m == 120 ? T(L"%d hours a day", L"ساعتين باليوم") : T(L"%d hours a day", L"%d ساعات باليوم"), m / 60) : m ? (m == 30 ? wstring(T(L"Half an hour a day", L"نص ساعة باليوم")) : wstring(T(L"An hour and a half a day", L"ساعة ونص باليوم"))) : step_name(0)});
    return popup(h, p, v, now + 1) - 1;
}
void limit_menu(const App& a, POINT p) { // from the dock
    int now = 0;
    for (auto& r : all()) if (r.key == a.key) now = r.min;
    if (int m = ask(host, p, now); m >= 0) put(a.key, a.name, m);
}
void limit_rows(Surface& u, Rows& s) {
    s.head(T(L"Time for a program or a game", L"حد وقت لبرنامج أو لعبة"));
    s.sw(T(L"Remind me when its time is over", L"ذكّرني لما يخلص الوقت"), T(L"Five minutes before, and when the time of the day is over. Nothing is ever closed.", L"قبل بخمس دقايق، ولما يخلص وقت اليوم. وما بيتسكّر إشي لحاله أبداً."), "limit.on", true);
    if (!cfg.b("limit.on", true)) return;
    if (!demo) day_now();
    for (auto& r : all()) {
        double sec = demo ? r.min * 40. : spent[r.key].sec;
        Rc q = s.row(name_of(r), fmt(T(L"Today %s", L"اليوم %s"), span_(sec).c_str()), 58, 250, r.key == GAMES ? 0xE7FC : 0xE916);
        u.button(id("lim") ^ idw("l", r.key), {q.r() - 204, q.cy() - 17, 152, 34}, 0, span_text(r.min * 60), [h = u.h, r] { POINT p; GetCursorPos(&p); if (int m = ask(h, p, r.min); m >= 0) put(r.key, r.name, m); });
        u.iconbtn(id("limx") ^ idw("l", r.key), {q.r() - 44, q.cy() - 16, 32, 32}, 0xE711, [r] { put(r.key, r.name, 0); }, T(L"Remove", L"إزالة"), 11);
    }
    vector<std::pair<wstring, std::function<void()>>> c;
    auto has = [](const wstring& k) { return std::any_of(all().begin(), all().end(), [&](auto& r) { return r.key == k; }); };
    if (!has(GAMES)) c.push_back({T(L"All games together", L"كل الألعاب سوا"), [] { put(GAMES, L"Games", 120); }});
    std::map<wstring, bool> had;
    for (auto& w : wins) if (!demo && !w.key.empty() && !has(w.key) && !had[w.key] && c.size() < 12) had[w.key] = true, c.push_back({app_name(w), [k = w.key, n = app_name(w)] { put(k, n, 120); }});
    s.chips(c, 1300);
    u.text(T(L"Also with a right click on a program in the dock.", L"وكمان من الرايت كليك على أي برنامج بالدوك."), {s.x + 4, s.y, s.w, 24}, 12.5f, th.dim), s.y += 34;
}

bool selftest_limit() {
    auto v = rules_read(L"120>*games>Games|0>x>y|30>c:\\a.exe>A b|9999>k>n|60>>n|rubbish");
    bool ok = v.size() == 2 && v[0].min == 120 && v[1].key == L"c:\\a.exe" && v[1].name == L"A b" && rules_write(v) == L"120>*games>Games|30>c:\\a.exe>A b";
    Spent s;
    int soon = 0, over = 0, first = 0;
    for (int i = 1; i <= 30 * 60 + 1900; ++i) { s.sec = i; int w = due(s, 30); soon += w == SOON, over += w == OVER; if (w == OVER && !first) first = i; }
    ok &= soon == 1 && first == 1800 && over == 3; // at the end of it, and each quarter of an hour
    Spent m;
    m.sec = 1800, ok &= due(m, 30) == OVER, m.more = 15, ok &= due(m, 30) == NOTHING;
    m.sec = 2650, ok &= due(m, 30) == NOTHING, m.sec = 2700, ok &= due(m, 30) == OVER, m.sec = 9999, m.quiet = true, ok &= due(m, 30) == NOTHING;
    std::map<wstring, Spent> a{{L"c:\\a.exe", {90, 15, 80, true, false}}};
    auto b = parse(text_of(a, L"2027-01-01"), L"2027-01-01");
    return ok && b.size() == 1 && b[L"c:\\a.exe"].sec == 90 && b[L"c:\\a.exe"].more == 15 && b[L"c:\\a.exe"].soon && parse(text_of(a, L"2027-01-01"), L"2027-01-02").empty();
}
#ifdef BARQ_PROF
void test_limit(int l) { // 0: what has been counted; otherwise so many seconds more for the first one
    day_now();
    if (l && !all().empty()) spent[all()[0].key].sec += l, unsaved = true;
    save();
}
#endif
