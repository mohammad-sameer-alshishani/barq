// How long the PC needs after signing in until it is calm, and which programs kept it busy. Barq is there early; it asks
// Windows every two seconds how busy the processors are until they rest, then looks once at what each program has used.
// No administrator and no service: boots.txt keeps the last thirty, "2027-01-01 08:12|seconds|file>name>cpu>MB|...".
#include "core.h"
#include <ntsecapi.h>
#include <tlhelp32.h>
#include <set>
#pragma comment(lib, "secur32.lib")

namespace {
struct Load { wstring path, name; double cpu = 0, mb = 0; double cost() const { return cpu + mb / 150; } }; // in seconds: reading holds the others up as well
struct Boot { wstring at; int sec = 0; vector<Load> v; };
struct Calm { // when is it over
    int still = 0;
    double busy = 0;
    bool feed(float part, double dt) { // part: how much of the processors works
        busy += dt;
        still = part < .16f ? still + 1 : 0;
        return still >= 5;
    }
};
}
static void boots_got(const vector<std::pair<Startup, Load>>& l);
static wstring file_() { return data_dir() + L"\\boots.txt"; }
static vector<Boot> parse(const string& s) {
    vector<Boot> v;
    for (auto& raw : split(wide(s), L'\n')) {
        auto f = split(trim(raw), L'|');
        if (f.size() < 2 || f[0].size() != 16 || _wtoi(f[1].c_str()) < 1) continue;
        Boot b{f[0], std::min(3600, _wtoi(f[1].c_str()))};
        for (size_t i = 2; i < f.size(); ++i) if (auto p = split(f[i], L'>'); p.size() == 4) b.v.push_back({p[0], p[1], _wtof(p[2].c_str()), _wtof(p[3].c_str())});
        v.push_back(b);
    }
    return v;
}
static string text_of(const vector<Boot>& v) {
    wstring o;
    auto clean = [](wstring s) { for (auto& c : s) if (c == L'|' || c == L'>' || c < 32) c = L' '; return s = trim(s), s.empty() ? wstring(L"-") : s; };
    for (size_t i = v.size() > 30 ? v.size() - 30 : 0; i < v.size(); ++i) {
        o += v[i].at + fmt(L"|%d", v[i].sec);
        for (auto& l : v[i].v) o += L"|" + clean(l.path) + L">" + clean(l.name) + fmt(L">%.1f>%.0f", l.cpu, l.mb);
        o += L"\n";
    }
    return utf8(o);
}
static long long now_ft() { FILETIME f; GetSystemTimeAsFileTime(&f); return (long long)f.dwHighDateTime << 32 | f.dwLowDateTime; }
long long signed_in() { // when this session began
    HANDLE t;
    long long at = 0;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t)) return 0;
    TOKEN_STATISTICS s{};
    DWORD n = 0;
    if (GetTokenInformation(t, TokenStatistics, &s, sizeof s, &n)) {
        SECURITY_LOGON_SESSION_DATA* d = nullptr;
        if (!LsaGetLogonSessionData(&s.AuthenticationId, &d) && d) at = d->LogonTime.QuadPart, LsaFreeReturnBuffer(d);
    }
    CloseHandle(t);
    return at;
}
static wstring file_name(const wstring& p) { return p.substr(p.find_last_of(L'\\') + 1); }
static vector<Load> sample(long long since) { // what everything that came since then has used; not for the UI thread
    vector<Load> v;
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (s == INVALID_HANDLE_VALUE) return v;
    PROCESSENTRY32W e{sizeof e};
    std::map<wstring, Load> m;
    wchar_t win[MAX_PATH]{};
    GetWindowsDirectoryW(win, MAX_PATH);
    wstring sys = lower(win) + L"\\", self = lower(exe_path());
    for (BOOL ok = Process32FirstW(s, &e); ok; ok = Process32NextW(s, &e)) {
        HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, e.th32ProcessID);
        if (!p) continue;
        FILETIME a, b, k, u;
        wchar_t f[1024];
        DWORD n = 1024;
        if (GetProcessTimes(p, &a, &b, &k, &u) && ((long long)a.dwHighDateTime << 32 | a.dwLowDateTime) >= since && QueryFullProcessImageNameW(p, 0, f, &n)) {
            wstring path = f, l = lower(path);
            IO_COUNTERS io{};
            GetProcessIoCounters(p, &io);
            if (l != self && l.rfind(sys, 0) != 0) { // Windows itself is not to be switched off
                auto& q = m[l];
                q.path = path;
                q.cpu += (((long long)k.dwHighDateTime << 32 | k.dwLowDateTime) + ((long long)u.dwHighDateTime << 32 | u.dwLowDateTime)) / 1e7, q.mb += io.ReadTransferCount / 1048576.;
            }
        }
        CloseHandle(p);
    }
    CloseHandle(s);
    for (auto& [k, q] : m) if (q.cost() >= .3) v.push_back(q);
    std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.cost() > b.cost(); });
    if (v.size() > 15) v.resize(15);
    return v;
}
static wstring exe_in(const wstring& cmd) { // the program in a command line, or nothing
    wchar_t b[2048];
    wstring c = trim(cmd);
    if (DWORD n = ExpandEnvironmentStringsW(c.c_str(), b, 2048); n && n <= 2048) c = b;
    if (!c.empty() && c[0] == L'"') { size_t e = c.find(L'"', 1); return e == wstring::npos ? L"" : c.substr(1, e - 1); }
    size_t e = lower(c).find(L".exe");
    return e == wstring::npos ? c : c.substr(0, e + 4);
}
static bool same_program(const wstring& start, const wstring& ran) { // Update.exe starts app-1.2\Discord.exe
    wstring a = lower(start), b = lower(ran);
    if (a == b) return true;
    size_t p = a.find_last_of(L'\\');
    if (p == wstring::npos) return false;
    wstring dir = a.substr(0, p + 1);
    return std::count(dir.begin(), dir.end(), L'\\') >= 3 && b.rfind(dir, 0) == 0; // not everything in "Program Files" is one program
}
static Load cost_of(const Startup& s, const vector<Boot>& v) { // on average of the last starts it was there for
    wstring f = s.folder ? s.cmd : exe_in(s.cmd);
    if (wchar_t t[MAX_PATH]{}; s.folder && lower(f).ends_with(L".lnk")) {
        ComPtr<IShellLinkW> l;
        ComPtr<IPersistFile> p;
        if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&l))) && SUCCEEDED(l.As(&p)) && SUCCEEDED(p->Load(f.c_str(), STGM_READ)) && SUCCEEDED(l->GetPath(t, MAX_PATH, nullptr, 0)) && *t) f = t;
    }
    Load o{f, s.name};
    int n = 0;
    for (size_t i = v.size(); i-- > 0 && n < 5;) {
        bool any = false;
        for (auto& l : v[i].v) if (same_program(f, l.path)) { o.cpu += l.cpu, o.mb += l.mb, any = true; if (lower(l.path) != lower(f) || o.path.empty()) o.path = l.path; }
        n += any;
    }
    if (n) o.cpu /= n, o.mb /= n;
    return o;
}

// ================================================================ watching
static bool watching = false, done = false;
static void finish(long long since, int sec) {
    bg([=] {
        auto v = sample(since);
        ui([=]() mutable {
            for (auto& l : v) l.name = app_name(Win{nullptr, L"", app_key(l.path), l.path, nullptr, false, false});
            SYSTEMTIME t = today();
            auto all = parse(read_file(file_()));
            int was = 0, n = 0;
            for (size_t i = all.size() > 5 ? all.size() - 5 : 0; i < all.size(); ++i) was += all[i].sec, ++n;
            all.push_back({fmt(L"%04d-%02d-%02d %02d:%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute), sec, v});
            write_file(file_(), text_of(all)), settings_touch();
            if (n < 3 || sec < 45 || sec < was / n * 1.6 || !cfg.b("boots.say", true) || v.empty() || !good_moment()) return; // only when it is much slower than it was
            note_ask({L"\U0001F422", 0, fmt(T(L"This start took %d seconds", L"الإقلاع هالمرة أخد %d ثانية"), sec), fmt(T(L"More than usual. The busiest: %s", L"أكثر من العادة. أكثر واحد شغّل الجهاز: \u2068%s\u2069"), v[0].name.c_str())}, 12000,
                {{T(L"See why", L"شوف ليش"), [] { note_drop(), boots_open(); }, true}, {T(L"All right", L"تمام"), note_drop}}, [] { note_drop(), boots_open(); });
        });
    });
}
void boots_tick(bool) {
    static unsigned n = 0;
    static long long since = 0;
    static ULONGLONG idle = 0, all = 0;
    static Calm c;
    if (done || demo || ++n % 2) return;
    if (!watching) {
        since = signed_in();
#ifdef BARQ_PROF
        if (cfg.b("test.boot", false)) since = now_ft() - 200000000ll;
#endif
        if (!since || !cfg.b("boots.on", true) || now_ft() - since > 90 * 10000000ll) { done = true; return; } // Barq was started by hand, later
        watching = true;
    }
    FILETIME i, k, u;
    if (!GetSystemTimes(&i, &k, &u)) return;
    auto q = [](FILETIME f) { return (ULONGLONG)f.dwHighDateTime << 32 | f.dwLowDateTime; };
    ULONGLONG id_ = q(i), al = q(k) + q(u);
    float part = all && al > all ? 1 - (float)(id_ - idle) / (al - all) : 1;
    idle = id_, all = al;
    int sec = (int)((now_ft() - since) / 10000000);
    bool over = c.feed(part, 2);
    if (early_line_waits()) over = false, c.still = 0; // Windows rests a moment before it begins with its list of programs
    if (!over && sec < 300) return;
    done = true, finish(since, std::max(1, over ? sec - 10 : sec));
}

// ================================================================ the window
static vector<Boot> sample_boots() {
    vector<Boot> v;
    const int s[] = {48, 52, 47, 61, 55, 49, 58, 83, 76, 71, 64};
    for (int i = 0; i < 11; ++i) v.push_back({fmt(L"2026-12-%02d 08:12", 20 + i), s[i], {{L"C:\\Users\\x\\AppData\\Local\\Discord\\app-1\\Discord.exe", L"Discord", 9.4, 310}, {L"C:\\Program Files (x86)\\Steam\\steam.exe", L"Steam", 7.1, 540}, {L"C:\\Program Files\\Adobe\\Creative Cloud\\cc.exe", L"Creative Cloud", 4.2, 260}, {L"C:\\Users\\x\\AppData\\Roaming\\Spotify\\Spotify.exe", L"Spotify", 2.6, 120}}});
    return v;
}
static vector<Startup> sample_starts() {
    HKEY u = HKEY_CURRENT_USER;
    return {{L"Discord", L"C:\\Users\\x\\AppData\\Local\\Discord\\Update.exe --start", u, false, false, true}, {L"Steam", L"C:\\Program Files (x86)\\Steam\\steam.exe -silent", u, false, false, true}, {L"Creative Cloud", L"C:\\Program Files\\Adobe\\Creative Cloud\\cc.exe", HKEY_LOCAL_MACHINE, false, false, true}, {L"Spotify", L"C:\\Users\\x\\AppData\\Roaming\\Spotify\\Spotify.exe", u, false, false, false}, {L"OneDrive", L"C:\\Program Files\\Microsoft OneDrive\\OneDrive.exe", u, false, false, true}};
}
static wstring weight(const Load& l) { // in words
    double c = l.cost();
    return c < .3 ? T(L"hardly felt", L"ما بينحس فيه") : c < 2.5 ? T(L"light", L"خفيف") : c < 7 ? T(L"some", L"وسط") : T(L"heavy", L"ثقيل");
}
namespace {
struct BootWin : WinFrame {
    vector<Boot> v;
    vector<std::pair<Startup, Load>> list;
    bool busy = false;
    BootWin() : WinFrame(0xE7E8, T(L"Why does it start slowly?", L"ليش الإقلاع بطيء؟")) {}
    void closed() override;
    void look() {
        v = demo ? sample_boots() : parse(read_file(file_()));
        busy = true, touch();
        auto fill_ = [v = v](bool sample_) {
            vector<std::pair<Startup, Load>> l;
            for (auto& s : sample_ ? sample_starts() : startup_list()) if (lower(s.cmd).find(lower(exe_path())) == wstring::npos) l.push_back({s, cost_of(s, v)});
            std::stable_sort(l.begin(), l.end(), [](auto& a, auto& b) { return a.second.cost() > b.second.cost(); });
            return l;
        };
        if (demo) { list = fill_(true), busy = false; return; }
        bg([fill_] { CoInitializeEx(nullptr, COINIT_MULTITHREADED); auto l = fill_(false); CoUninitialize(); ui([l] { boots_got(l); }); });
    }
    void paint() override {
        Rc r = frame_(), c{r.x, r.y, r.w, 168};
        fill(c, 24 * th.radius, th.fill);
        if (v.empty()) {
            text(T(L"Barq measures the next start", L"برق رح يقيس الإقلاع الجاي"), {c.x + 24, c.y + 30, c.w - 48, 32}, 20, th.text, CENTER, 700);
            text(T(L"From signing in until the PC is calm. It only works when Barq starts with Windows.", L"من لحظة ما تسجّل دخولك لحد ما يهدى الجهاز. وبيزبط بس إذا برق بيفتح مع الويندوز."), {c.x + 60, c.y + 70, c.w - 120, 60}, 13.5f, th.dim, CENTER, 400, TF_WRAP);
        } else {
            int sum = 0, n = 0;
            for (size_t i = v.size() > 10 ? v.size() - 10 : 0; i < v.size(); ++i) sum += v[i].sec, ++n;
            text(T(L"The last start", L"آخر إقلاع"), {c.x + 24, c.y + 20, 240, 20}, 13.5f, th.dim, LEFT, 650);
            text(fmt(T(L"%d seconds", L"%d ثانية"), v.back().sec), {c.x + 24, c.y + 42, 260, 48}, 36, th.text, LEFT, 750);
            text(fmt(T(L"%d on average, from signing in until the PC is calm", L"المعدل %d، من تسجيل الدخول لحد ما يهدى الجهاز"), sum / n), {c.x + 24, c.y + 96, 250, 48}, 12.5f, th.dim, LEFT, 400, TF_WRAP);
            size_t from = v.size() > 15 ? v.size() - 15 : 0;
            Rc b{c.x + 300, c.y + 24, c.w - 324, c.h - 58};
            float step = b.w / 15, bw = std::min(20.f, step * .64f);
            int top = 30;
            for (size_t i = from; i < v.size(); ++i) top = std::max(top, v[i].sec);
            for (size_t i = from; i < v.size(); ++i) {
                float h = std::max(4.f, b.h * v[i].sec / top), x = b.x + step * (15 - (v.size() - i) + .5f) - bw / 2;
                bool last = i + 1 == v.size();
                fill({x, b.b() - h, bw, h}, std::min(bw / 2, 6.f) * th.radius, last ? th.accent : fade(th.accent, .45f));
                if (last) text(std::to_wstring(v[i].sec), {x - 20, b.b() - h - 18, bw + 40, 17}, 11.5f, th.text, CENTER, 700);
                hit(id("bo", i), {x - 3, b.y, bw + 6, b.h + 10}, nullptr, CLICK, v[i].at.substr(0, 10) + L": " + fmt(T(L"%d seconds", L"%d ثانية"), v[i].sec));
            }
            text(T(L"older", L"أقدم"), {b.x, b.b() + 8, 80, 18}, 11, th.dim), text(T(L"today", L"اليوم"), {b.r() - 80, b.b() + 8, 80, 18}, 11, th.dim, RIGHT);
        }
        float y = c.b() + 16;
        text(T(L"What starts with Windows, the heaviest first", L"اللي بيفتح مع الويندوز، الأثقل أول"), {r.x + 4, y, r.w, 22}, 14, th.dim, LEFT, 650), y += 30;
        Rc l{r.x, y, r.w, r.b() - y - 30};
        most = std::max(0.f, list.size() * 58.f - l.h), scroll = std::min(scroll, most);
        float at = to(id("y"), scroll, 24);
        size_t from = hits.size();
        clip(l);
        if (list.empty()) text(busy ? T(L"Looking...", L"بشوف...") : T(L"Nothing starts with Windows", L"ما في إشي بيفتح مع الويندوز"), {l.x, l.y + 30, l.w, 30}, 14, th.dim, CENTER);
        for (size_t i = 0; i < list.size(); ++i) {
            auto& [s, d] = list[i];
            Rc q{l.x, l.y + i * 58.f - at, l.w - (most > 0 ? 10 : 0), 52};
            if (q.b() < l.y || q.y > l.b()) continue;
            fill(q, 16 * th.radius, th.fill);
            ID2D1Bitmap* p = demo || d.path.empty() ? nullptr : icon(d.path);
            if (p) img(p, {q.x + 14, q.cy() - 13, 26, 26}, 0, s.on ? 1 : .45f); else glyph(0xE7E8, {q.x + 14, q.y, 26, q.h}, 16, th.accent);
            wstring n = s.name;
            if (n.size() > 4 && lower(n).ends_with(L".lnk")) n.resize(n.size() - 4);
            text(n, {q.x + 54, q.y + 6, q.w - 330, 22}, 14, s.on ? th.text : th.dim, LEFT, 600);
            bool known = d.cost() >= .3;
            text(!s.on ? T(L"Switched off", L"مطفي") : known ? fmt(T(L"%.1f s of the processor, read %.0f MB", L"%.1f ثانية معالج، قرأ %.0f ميجا"), d.cpu, d.mb) : wstring(v.empty() ? T(L"Not measured yet", L"لسا ما انقاس") : T(L"Hardly felt", L"ما بينحس فيه")), {q.x + 54, q.y + 27, q.w - 330, 18}, 12, th.dim);
            if (known) {
                float w = 110, f = (float)std::min(1., d.cost() / std::max(8., list[0].second.cost()));
                Rc m{q.r() - 250, q.cy() + 4, w, 6};
                text(weight(d), {m.x, q.y + 7, w, 20}, 12, th.text, CENTER, 600), fill(m, 3, th.fill2), fill({m.x, m.y, std::max(6.f, w * f), 6}, 3, d.cost() >= 7 ? rgb(0xf08a4b) : fade(th.accent, s.on ? 1 : .4f));
            }
            if (s.root == HKEY_LOCAL_MACHINE) glyph(0xEA18, {q.r() - 100, q.y, 24, q.h}, 13, th.dim), hit(id("bsh", i), {q.r() - 102, q.y + 8, 28, 36}, nullptr, CLICK, T(L"For everybody here: Windows asks for an administrator", L"لكل المستخدمين: الويندوز بيطلب صلاحية مسؤول"));
            toggle(id("bon", i), {q.r() - 60, q.cy() - 12, 44, 24}, s.on, [this, i](bool on) { if (demo || !startup_set(list[i].first, on)) return; list[i].first.on = on, touch(), settings_touch(); });
        }
        trim_hits(from, l), unclip(), bar_(l, at);
        text(T(L"Nothing is deleted, each one can be switched on again. Measured without an administrator, so drivers and services are not in it.", L"ما بينحذف إشي، وبتقدر ترجّع أي واحد. القياس بدون صلاحية مسؤول، فالتعريفات والخدمات مش محسوبة."), {r.x + 4, r.b() - 22, r.w - 8, 20}, 12, th.dim);
    }
};
}
static BootWin* win = nullptr;
void BootWin::closed() { dead = true; if (win == this) win = nullptr; icons_trim(); }
static void boots_got(const vector<std::pair<Startup, Load>>& l) { if (win) win->list = l, win->busy = false, win->touch(); }
void boots_open() {
    if (!win) win = new BootWin, win->start(764, 700, T(L"Why does it start slowly?", L"ليش الإقلاع بطيء؟"));
    win->look(), win->show(true), activate(win->h);
}
void boots_rows(Surface& u, Rows& s) {
    s.head(T(L"Why does it start slowly?", L"ليش الإقلاع بطيء؟"));
    s.sw(T(L"Measure every start", L"قيس كل إقلاع"), T(L"How long the PC needs until it is calm, and what kept it busy. One look, then nothing runs.", L"كم بياخد الجهاز لحد ما يهدى، ومين شغله. نظرة وحدة وبعدها ما بيضل إشي شغّال."), "boots.on", true);
    if (cfg.b("boots.on", true)) s.sw(T(L"Tell me when it was much slower", L"خبّرني لما يكون أبطأ بكثير"), L"", "boots.say", true);
    u.button(id("boopen"), {s.x, s.y, 240, 38}, 0xE7E8, T(L"Show me why", L"ورجيني ليش"), boots_open), s.y += 50;
}

bool selftest_boots() {
    Calm c;
    int at = 0;
    for (int i = 1; i <= 60 && !at; ++i) if (c.feed(i < 20 || i == 23 ? .7f : .05f, 2)) at = i; // one more push in between
    bool ok = at == 28;
    vector<Boot> v = {{L"2027-01-01 08:12", 52, {{L"C:\\U\\x\\L\\Discord\\app-1\\Discord.exe", L"Dis|cord>", 9, 300}, {L"C:\\Program Files\\a.exe", L"A", 1, 15}}}, {L"2027-01-02 08:12", 40, {{L"c:\\u\\x\\l\\discord\\app-2\\discord.exe", L"Discord", 5, 100}}}};
    auto b = parse(text_of(v) + "rubbish|4\n2027-01-03 08:12|0\n");
    ok &= b.size() == 2 && b[0].sec == 52 && b[0].v.size() == 2 && b[0].v[0].name == L"Dis cord" && b[1].v[0].cpu == 5;
    Load l = cost_of({L"Discord", L"\"C:\\U\\x\\L\\Discord\\Update.exe\" --start", HKEY_CURRENT_USER, false, false, true}, b);
    ok &= std::abs(l.cpu - 7) < 1e-6 && std::abs(l.mb - 200) < 1e-6;
    ok &= cost_of({L"B", L"C:\\Program Files\\b.exe", HKEY_CURRENT_USER, false, false, true}, b).cpu == 0 && cost_of({L"A", L"C:\\Program Files\\a.exe /x", HKEY_CURRENT_USER, false, false, true}, b).cpu == 1;
    for (int i = 0; i < 40; ++i) v.push_back(v[0]);
    return ok && parse(text_of(v)).size() == 30 && signed_in() > 0;
}
#ifdef BARQ_PROF
void test_boots(int l) { if (l) finish(now_ft() - 36000000000ll, l); else boots_open(); }
#endif
