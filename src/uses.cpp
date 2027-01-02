// Which program has the camera or the microphone open. Windows writes it down for its own privacy page, and
// tells when it changes; it is only read here.
#include "core.h"
#include <tlhelp32.h>

int uses_now = 0;
static const wchar_t* STORE = L"Software\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore";
namespace { struct Use { int what = 0; wstring key, path, name; ULONGLONG from = 0, to = 0; bool now = false; }; } // what: 1 camera, 2 microphone
static vector<Use> uses;

static ULONGLONG ft(const FILETIME& f) { return ((ULONGLONG)f.dwHighDateTime << 32) | f.dwLowDateTime; }
static ULONGLONG now_ft() { FILETIME f; GetSystemTimeAsFileTime(&f); return ft(f); }
static wstring path_from(wstring k) { for (auto& c : k) if (c == L'#') c = L'\\'; return k; } // "C:#Program Files#x.exe"
static void read_key(HKEY root, const wstring& at, int what, bool files, vector<Use>& o) {
    HKEY k;
    if (RegOpenKeyExW(root, at.c_str(), 0, KEY_READ, &k)) return;
    wchar_t n[512];
    for (DWORD i = 0, len = 512; !RegEnumKeyExW(k, i, n, &len, nullptr, nullptr, nullptr, nullptr); ++i, len = 512) {
        if (!files && !wcscmp(n, L"NonPackaged")) { read_key(root, at + L"\\NonPackaged", what, true, o); continue; }
        ULONGLONG a = 0, b = 0;
        DWORD z = sizeof a, t = 0;
        if (RegGetValueW(k, n, L"LastUsedTimeStart", RRF_RT_REG_QWORD, &t, &a, &z) || !a) continue;
        z = sizeof b;
        bool has = !RegGetValueW(k, n, L"LastUsedTimeStop", RRF_RT_REG_QWORD, &t, &b, &z);
        o.push_back({what, lower(files ? path_from(n) : wstring(n)), files ? path_from(n) : wstring(n), L"", a, b, has && !b});
    }
    RegCloseKey(k);
}
// "Still in use" also stays there after a crash or when the power failed.
static void really(vector<Use>& v, ULONGLONG boot, const std::function<bool(const wstring& file)>& runs) {
    for (auto& u : v) {
        if (!u.now) continue;
        bool file = u.path.find(L':') != wstring::npos;
        if (u.from < boot || (file && !runs(u.key.substr(u.key.find_last_of(L'\\') + 1)))) u.now = false;
    }
    std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.now != b.now ? a.now : a.from > b.from; });
}
static wstring store_path() {
#ifdef BARQ_PROF
    if (wstring t = cfg.s("uses.key"); !t.empty()) return t; // for tests: a store of its own
#endif
    return STORE;
}
static vector<Use> read_all(const wstring& at) {
    vector<Use> v;
    read_key(HKEY_CURRENT_USER, at + L"\\webcam", 1, false, v), read_key(HKEY_CURRENT_USER, at + L"\\microphone", 2, false, v);
    std::map<wstring, bool> run_;
    if (std::any_of(v.begin(), v.end(), [](auto& u) { return u.now; })) {
        HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        PROCESSENTRY32W p{sizeof p};
        if (s != INVALID_HANDLE_VALUE) { for (BOOL ok = Process32FirstW(s, &p); ok; ok = Process32NextW(s, &p)) run_[lower(p.szExeFile)] = true; CloseHandle(s); }
    }
    really(v, now_ft() - GetTickCount64() * 10000, [&](auto& f) { return run_.count(f) > 0; });
    if (v.size() > 60) v.resize(60);
    return v;
}
static wstring name_of(const Use& u) { return who_name(u.path); }

// ---------------------------------------------------------------- Windows tells when it changes
static HKEY watched[2]{};
static HANDLE rings[2]{}, waits[2]{};
static bool watching = false, asked = false;
static void look();
static void listen(int i) { RegNotifyChangeKeyValue(watched[i], TRUE, REG_NOTIFY_CHANGE_NAME | REG_NOTIFY_CHANGE_LAST_SET | REG_NOTIFY_THREAD_AGNOSTIC, rings[i], TRUE); }
static void CALLBACK rang(void* p, BOOLEAN) { ui([i = (int)(INT_PTR)p] { if (watching && watched[i]) listen(i), look(); }); }
static void stop() {
    watching = false;
    for (int i = 0; i < 2; ++i) {
        if (waits[i]) UnregisterWaitEx(waits[i], INVALID_HANDLE_VALUE);
        if (watched[i]) RegCloseKey(watched[i]);
        if (rings[i]) CloseHandle(rings[i]);
        waits[i] = nullptr, watched[i] = nullptr, rings[i] = nullptr;
    }
}
static void start() {
    watching = true;
    const wchar_t* n[] = {L"\\webcam", L"\\microphone"};
    for (int i = 0; i < 2; ++i) {
        if (RegOpenKeyExW(HKEY_CURRENT_USER, (store_path() + n[i]).c_str(), 0, KEY_READ, &watched[i])) { watched[i] = nullptr; continue; }
        rings[i] = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        listen(i), RegisterWaitForSingleObject(&waits[i], rings[i], rang, (void*)(INT_PTR)i, INFINITE, WT_EXECUTEDEFAULT);
    }
}

namespace {
struct UsesWin : WinFrame {
    UsesWin() : WinFrame(0xE722, T(L"Camera and microphone", L"الكاميرا والمايك")) {}
    void closed() override;
    void paint() override {
        Rc r = frame_();
        text(T(L"What Windows has written down. Barq only reads it. A program that works around Windows is not seen here.", L"هاد اللي مسجّله الويندوز، وبرق بس بيقراه. البرنامج اللي بيلف حوالين الويندوز ما بيبين هون."), {r.x, r.y - 4, r.w, 40}, 12.5f, th.dim, LEFT, 400, TF_WRAP | TF_TOP);
        Rc list{r.x, r.y + 42, r.w, r.h - 42};
        size_t from = hits.size();
        clip(list);
        float y = list.y - to(id("scroll"), scroll, 24);
        for (auto& u : uses) {
            Rc a{list.x, y, list.w, 50};
            y += 56;
            if (a.b() < list.y || a.y > list.b()) continue;
            fill(a, 13 * th.radius, u.now ? mix(th.fill, rgb(0xf5a524), .35f) : th.fill);
            if (auto* p = icon(who_icon(u.path))) img(p, {a.x + 12, a.cy() - 14, 28, 28});
            else fill({a.x + 12, a.cy() - 14, 28, 28}, 8, th.fill2);
            text(name_of(u), {a.x + 52, a.y + 6, a.w - 300, 20}, 14, th.text, LEFT, 600);
            text(u.what == 1 ? T(L"Camera", L"الكاميرا") : T(L"Microphone", L"المايك"), {a.x + 52, a.y + 26, a.w - 300, 18}, 12, th.dim);
            glyph(u.what == 1 ? 0xE722 : 0xE720, {a.r() - 40, a.y, 30, a.h}, 15, u.now ? rgb(th.light ? 0x9a5200 : 0xf5a524) : th.dim);
            text(when(u), {a.r() - 246, a.y, 200, a.h}, 12.5f, u.now ? th.text : th.dim, RIGHT, u.now ? 700 : 500);
        }
        unclip(), trim_hits(from, list);
        if (uses.empty()) text(T(L"Nothing used them so far", L"لسا ما حدا استخدمهم"), {list.x, list.y + 60, list.w, 30}, 14, th.dim, CENTER);
        most = std::max(0.f, uses.size() * 56.f - list.h), scroll = std::min(scroll, most), bar_(list, scroll);
    }
    static wstring when(const Use& u) {
        if (u.now) return T(L"now", L"هسا");
        FILETIME f{(DWORD)u.from, (DWORD)(u.from >> 32)}, l;
        SYSTEMTIME t{}, d = today();
        FileTimeToLocalFileTime(&f, &l), FileTimeToSystemTime(&l, &t);
        wstring o = clock_text(t.wHour * 60 + t.wMinute);
        if (t.wDay != d.wDay || t.wMonth != d.wMonth || t.wYear != d.wYear) { wchar_t b[64]{}; GetDateFormatEx(ar ? L"ar-JO" : L"en-GB", 0, &t, L"d MMM", b, 64, nullptr); o = b + (L"  " + o); }
        if (u.to > u.from) { int s = (int)((u.to - u.from) / 10000000); o += L"  ·  " + (s < 60 ? fmt(T(L"%d s", L"%d ث"), s) : span_text(s)); }
        return o;
    }
};
}
static UsesWin* win = nullptr;
void UsesWin::closed() { dead = true; if (win == this) win = nullptr; if (!watching) uses.clear(); icons_trim(); }

static void look() { // at most a few times a second, Windows writes several values in a row
    if (asked) return;
    asked = true;
    bg([at = store_path()] {
        Sleep(150);
        auto v = read_all(at);
        ui([v] {
            asked = false;
            uses = v;
            int was = uses_now;
            static wstring who;
            uses_now = 0;
            if (watching) for (auto& u : uses) if (u.now) uses_now |= u.what;
            wstring w = uses_words();
            if (uses_now & ~was && cfg.b("uses.say", false)) note_say({L"", (wchar_t)(uses_now & ~was & 1 ? 0xE722 : 0xE720), uses_now & ~was & 1 ? T(L"The camera is on", L"الكاميرا شغّالة") : T(L"The microphone is open", L"المايك مفتوح"), w, rgb(0xf5a524), false, uses_open}, 3500);
            if (uses_now != was || w != who) who = w, shell_update(), island_touch();
            if (win) win->touch();
        });
    });
}
void uses_sync() {
    bool on = cfg.b("uses.on", true) && !demo;
#ifdef BARQ_PROF
    if (try_mode && cfg.s("uses.key").empty()) on = false; // for tests: not the list of the one who works here
#endif
    if (on == watching) return;
    if (on) start(), look();
    else { stop(); if (uses_now) uses_now = 0, shell_update(), island_touch(); }
}
void uses_tick() { // a program that crashed does not say that it stopped
    static int n = 0;
    if (uses_now && ++n % 20 == 0) look();
}
wstring uses_words() {
    wstring o;
    vector<wstring> had;
    for (auto& u : uses) if (u.now) {
        wstring n = name_of(u);
        if (std::find(had.begin(), had.end(), n) == had.end()) had.push_back(n), o += (o.empty() ? L"" : T(L", ", L"، ")) + n;
    }
    return o;
}
float uses_mark(Surface* s, float right, float cy, float a) {
    if (!uses_now || !cfg.b("uses.isle", true)) return 0;
    float w = uses_now == 3 ? 46.f : 26.f;
    if (!s) return w;
    Rc r{right - w, cy - 11, w - 4, 22};
    s->fill(r, 11, rgb(0xf5a524, .22f * a));
    float x = r.x + 3;
    for (int i : {1, 2}) if (uses_now & i) s->glyph(i == 1 ? 0xE722 : 0xE720, {x, r.y, 16, r.h}, 11.5f, rgb(th.light ? 0x9a5200 : 0xffb83d, a)), x += 20;
    s->hit(id("uses"), r, [](const Ev&) { uses_open(); }, CLICK, uses_words());
    return w;
}
void uses_open() {
    if (!win) win = new UsesWin, win->start(640, 620, T(L"Camera and microphone", L"الكاميرا والمايك"));
    look(), win->show(true), activate(win->h);
}
void uses_rows(Surface& u, Rows& s) {
    s.head(T(L"Camera and microphone", L"الكاميرا والمايك"));
    s.sw(T(L"Show when they are in use", L"بيّن لما يكونوا شغّالين"), T(L"A small orange sign, and which program it is. Windows says it, nothing is asked all the time", L"إشارة برتقالية صغيرة، ومين البرنامج. الويندوز بيخبّر لحاله، ما في سؤال كل شوي"), "uses.on", true);
    if (cfg.b("uses.on", true)) {
        s.sw(T(L"In the island", L"بالجزيرة"), T(L"There is also a widget for the bar", L"وفي كمان قطعة للبار"), "uses.isle", true);
        s.sw(T(L"Also say it when it begins", L"وخبّرني لما يبدأ"), L"", "uses.say", false);
    }
    u.button(id("usesopen"), {s.x, s.y, 250, 38}, 0xE81C, T(L"Who used them lately", L"مين استخدمهم آخر فترة"), uses_open), s.y += 46;
}
#ifdef BARQ_PROF
void test_uses(int n) {
    if (n == 1) { // how many there are in the real list, no names
        auto v = read_all(STORE);
        int c = 0;
        for (auto& u : v) c += u.now;
        write_file(data_dir() + L"\\uses.txt", utf8(fmt(L"%d entries, %d in use", (int)v.size(), c)));
    }
    if (n == 2) write_file(data_dir() + L"\\uses.txt", utf8(fmt(L"now=%d who=%s", uses_now, uses_words().c_str())));
}
#endif

bool selftest_uses() {
    bool ok = path_from(L"C:#Program Files#Call me.exe") == L"C:\\Program Files\\Call me.exe";
    auto f = [](int w, const wchar_t* p, ULONGLONG a, ULONGLONG b, bool n) { return Use{w, lower(p), p, L"", a, b, n}; };
    vector<Use> v = {f(1, L"C:\\old.exe", 50, 0, true), f(2, L"C:\\Call.exe", 200, 0, true), f(2, L"C:\\crashed.exe", 300, 0, true), f(1, L"Shop.Camera_x", 150, 0, true), f(1, L"C:\\done.exe", 400, 500, false)};
    really(v, 100, [](const wstring& n) { return n == L"call.exe" || n == L"old.exe"; });
    return ok && v.size() == 5 && v[0].path == L"C:\\Call.exe" && v[0].now && v[1].path == L"Shop.Camera_x" && v[1].now && !v[2].now && !v[3].now && !v[4].now && v[2].from == 400 && v[4].from == 50;
}
