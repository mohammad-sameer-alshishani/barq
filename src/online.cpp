// Tells when a program goes online that never did before. Now and then it looks at the list of open connections that
// Windows keeps, and remembers only which programs there were: the path and the day, no address, nothing about what is
// sent. It blocks nothing, and what is over between two looks is not seen.
#include "core.h"
#include <ws2ipdef.h>
#include <iphlpapi.h>
#include <set>

wstring proc_path(DWORD pid);              // tasks.cpp
void tasks_net_open();
int signed_by(const wstring& file, wstring& who); // check.cpp: 0 it can not be read, 1 valid, 2 not signed, 3 broken or refused, 4 not to be relied on

namespace {
struct Seen_ { long long at = 0; wstring path; };
struct New_ { wstring path, who; int sig = 0; };
constexpr long long LEARN = 2 * 86400;     // so long it only learns
constexpr int EVERY = 12, REST = 60;       // seconds between two looks, and while a game runs
}
static std::map<wstring, Seen_> seen;      // by its key
static std::set<wstring> asked, windows_;  // being looked at now; parts of Windows, not worth remembering
static vector<New_> fresh;                 // still to be told
static vector<long long> told;             // when, in this hour
static long long since = 0;
static bool running = false, busy = false;
static wstring file_() { return data_dir() + L"\\online.txt"; }

static wstring key_of(const wstring& path) { // the same program after an update: numbers of a version do not count
    wstring s = lower(path), o;
    for (size_t i = 0; i < s.size();) {
        size_t e = i;
        int dots = 0;
        while (e < s.size() && (iswdigit(s[e]) || (s[e] == L'.' && e > i && e + 1 < s.size() && iswdigit(s[e + 1]) && iswdigit(s[e - 1])))) dots += s[e++] == L'.';
        if (dots) o += L'#', i = e;
        else if (e > i) o.append(s, i, e - i), i = e;
        else o += s[i++];
    }
    return o;
}
static bool far4(DWORD a) { // an address of the internet, not of this PC or the network at home
    BYTE b[4];
    memcpy(b, &a, 4);
    return !(b[0] == 0 || b[0] == 10 || b[0] == 127 || b[0] >= 224 || (b[0] == 169 && b[1] == 254) || (b[0] == 172 && (b[1] & 0xF0) == 16) || (b[0] == 192 && b[1] == 168) || (b[0] == 100 && (b[1] & 0xC0) == 64));
}
static bool far6(const BYTE* a) {
    static const BYTE zero[12] = {}, mapped[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF};
    DWORD four;
    memcpy(&four, a + 12, 4);
    if (!memcmp(a, mapped, 12)) return far4(four);
    return memcmp(a, zero, 12) && (a[0] & 0xFE) != 0xFC && !(a[0] == 0xFE && (a[1] & 0x80)) && a[0] != 0xFF; // private, link, many
}
template <class Tab, class F> static void each(int family, F f) {
    ULONG n = 0;
    vector<BYTE> b;
    for (int i = 0; i < 4; ++i) {
        ULONG r = GetExtendedTcpTable(b.empty() ? nullptr : b.data(), &n, FALSE, family, TCP_TABLE_OWNER_PID_CONNECTIONS, 0);
        if (r == NO_ERROR && !b.empty()) { auto* t = (Tab*)b.data(); for (DWORD k = 0; k < t->dwNumEntries; ++k) f(t->table[k]); return; }
        if (r != ERROR_INSUFFICIENT_BUFFER) return;
        b.assign(n += 2048, 0);
    }
}
static bool talks(DWORD st) { return st == MIB_TCP_STATE_ESTAB || st == MIB_TCP_STATE_FIN_WAIT1 || st == MIB_TCP_STATE_FIN_WAIT2 || st == MIB_TCP_STATE_CLOSE_WAIT || st == MIB_TCP_STATE_LAST_ACK || st == MIB_TCP_STATE_CLOSING; } // open now, or a moment ago
static vector<wstring> online_now() { // the programs, once each
    std::set<DWORD> pids;
    each<MIB_TCPTABLE_OWNER_PID>(AF_INET, [&](MIB_TCPROW_OWNER_PID& r) { if (talks(r.dwState) && far4(r.dwRemoteAddr)) pids.insert(r.dwOwningPid); });
    each<MIB_TCP6TABLE_OWNER_PID>(AF_INET6, [&](MIB_TCP6ROW_OWNER_PID& r) { if (talks(r.dwState) && far6(r.ucRemoteAddr)) pids.insert(r.dwOwningPid); });
    std::set<wstring> had;
    vector<wstring> v;
    for (DWORD p : pids) if (p > 4) if (wstring s = proc_path(p); s.find(L':') == 1 && had.insert(lower(s)).second) v.push_back(s);
    return v;
}
static wstring windir() { static const wstring w = [] { wchar_t b[MAX_PATH]{}; GetSystemWindowsDirectoryW(b, MAX_PATH); return lower(b) + L"\\"; }(); return w; }
static bool of_windows(const wstring& path, int sig, const wstring& who) { // signed, and by those who make Windows
    wstring w = lower(who);
    return sig == 1 && (w.rfind(L"microsoft windows", 0) == 0 || (w.rfind(L"microsoft", 0) == 0 && lower(path).rfind(windir(), 0) == 0));
}
static bool self(const wstring& path) { wstring l = lower(path); return l == lower(exe_path()) || l.ends_with(L"\\barq.exe"); }

static void read_(const string& all, long long now) {
    seen.clear(), since = 0;
    for (auto& l : split(wide(all), L'\n')) {
        wstring s = trim(l);
        if (s.rfind(L"since=", 0) == 0) { since = _wtoi64(s.c_str() + 6); continue; }
        size_t c = s.find(L'|');
        long long t = _wtoi64(s.c_str());
        if (c == wstring::npos || t <= 0 || s.size() < c + 5 || s[c + 2] != L':' || seen.size() >= 3000) continue;
        wstring p = s.substr(c + 1);
        seen.try_emplace(key_of(p), Seen_{std::min(t, now), p});
    }
    if (since <= 0 || since > now) since = now, seen.clear();
}
static string text_() {
    string o = "since=" + std::to_string(since) + "\n";
    for (auto& [k, s] : seen) o += std::to_string(s.at) + "|" + utf8(s.path) + "\n";
    return o;
}
static void keep() { write_file(file_(), text_()); }
static bool learning(long long now) { return now - since < LEARN; }

// What is worth a second look: neither known nor asked about already.
static vector<wstring> unknown(const vector<wstring>& now) {
    vector<wstring> v;
    for (auto& p : now) { wstring k = key_of(p); if (!self(p) && !seen.count(k) && !asked.count(k) && !windows_.count(k)) v.push_back(p); }
    return v;
}
static int may_tell(size_t waiting, vector<long long>& at, long long now, int most) { // 0 not now, 1 one, 2 all of them in one note
    std::erase_if(at, [&](long long t) { return now - t >= 3600 || t > now; });
    if (!waiting || (int)at.size() >= most) return 0;
    return at.push_back(now), waiting == 1 ? 1 : 2;
}

static wstring by_whom(const New_& n) {
    if (lower(n.path).find(L"\\windowsapps\\") != wstring::npos) return T(L"From the Store", L"من المتجر");
    switch (n.sig) {
    case 1: return T(L"Signed by ", L"موقّع من ") + (L"\u200E" + n.who + L"\u200E");
    case 2: return T(L"Not signed", L"مش موقّع");
    case 3: return T(L"Its signature is broken", L"توقيعه خربان");
    case 4: return T(L"Signed by somebody Windows does not know", L"موقّع من حدا ويندوز ما بيعرفه");
    }
    return T(L"The file can not be read", L"الملف ما بينقرأ");
}
static wstring folder(const wstring& p) { return L"\u200E" + p.substr(0, p.find_last_of(L'\\')) + L"\u200E"; }
static void online_look();
static void tell(int how) {
    auto v = std::move(fresh);
    fresh.clear();
    auto show = [] { note_drop(), tasks_net_open(); };
    if (how == 1) {
        auto& n = v[0];
        Note q{L"", 0xE774, fmt(T(L"%s is online for the first time", L"\u202B%s أول مرة بيفوت عالنت\u202C"), who_name(n.path).c_str()), by_whom(n) + L"  ·  " + folder(n.path)};
        q.pic = n.path;
        return note_ask(q, 20000, {{T(L"Fine", L"تمام"), note_drop, true}, {T(L"Show", L"ورجيني"), show}, {T(L"Check the file", L"افحص الملف"), [p = n.path] { note_drop(), check_open(p); }}}, show);
    }
    wstring names;
    for (auto& n : v) names += (names.empty() ? L"" : T(L", ", L"، ")) + who_name(n.path);
    note_ask({L"", 0xE774, fmt(T(L"%d programs are online for the first time", L"\u202B%d برامج أول مرة بتفوت عالنت\u202C"), (int)v.size()), names}, 20000, {{T(L"Fine", L"تمام"), note_drop, true}, {T(L"Show them", L"ورجيني إياهم"), [] { note_drop(), online_open(); }}}, [] { note_drop(), online_open(); });
}
static void found(const vector<wstring>& now) { // on the UI thread
    auto v = unknown(now);
    if (v.empty()) return;
    long long t = clock_now();
    if (learning(t)) {
        bool any = false;
        for (auto& p : v) if (lower(p).rfind(windir(), 0)) seen[key_of(p)] = {t, p}, any = true; // those of Windows are looked at later, when it counts
        if (any) keep(), online_look();
        return;
    }
    for (auto& p : v) asked.insert(key_of(p));
    bg([v] { // reading a large program takes a moment
        vector<New_> o;
        for (auto& p : v) { New_ n{p}; n.sig = signed_by(p, n.who), o.push_back(n); }
        ui([o] {
            if (!running) return;
            bool any = false;
            for (auto& n : o) {
                wstring k = key_of(n.path);
                asked.erase(k);
                if (of_windows(n.path, n.sig, n.who)) { windows_.insert(k); continue; }
                if (seen.emplace(k, Seen_{clock_now(), n.path}).second) fresh.push_back(n), any = true;
            }
            if (any) keep(), online_look();
        });
    });
}
void online_sync() {
    bool on = cfg.b("online.on", false) && !demo;
    if (on == running) return;
    running = on, fresh.clear(), asked.clear(), windows_.clear();
    if (!on) return seen.clear(), online_look();
    read_(read_file(file_()), clock_now()), keep(), online_look();
}
void online_tick(bool locked) {
    if (!running) return;
    static int n = 0;
    if (++n >= (play.on || locked ? REST : EVERY) && !busy) {
        n = 0, busy = true;
        bg([] {
#ifdef BARQ_PROF
            vector<wstring> v; // tests never see who is online here
            for (auto& l : split(wide(read_file(data_dir() + L"\\net.txt")), L'\n')) if (!trim(l).empty()) v.push_back(trim(l));
#else
            auto v = online_now();
#endif
            ui([v] { busy = false; if (running) found(v); });
        });
    }
    if (fresh.empty() || locked || play.on || calm_on || hushed() || note_busy() || full_screen(MonitorFromWindow(GetForegroundWindow(), MONITOR_DEFAULTTOPRIMARY))) return;
    if (int how = may_tell(fresh.size(), told, clock_now(), std::clamp((int)cfg.f("online.most", 3), 1, 10))) tell(how);
}

// ================================================================ who was online so far
static wstring day_text(long long t) { // that clock counts seconds of the local time since 1601
    SYSTEMTIME l{};
    ULONGLONG f = (ULONGLONG)t * 10000000;
    FILETIME x{(DWORD)f, (DWORD)(f >> 32)};
    FileTimeToSystemTime(&x, &l);
    return fmt(L"\u200E%d/%d/%d\u200E", l.wDay, l.wMonth, l.wYear);
}
namespace {
struct OnlineWin : WinFrame {
    bool sure = false;
    OnlineWin() : WinFrame(0xE774, T(L"Who was online", L"مين فات عالنت")) {}
    void closed() override;
    void paint() override {
        Rc r = frame_();
        text(!running ? T(L"This is switched off. Settings, Privacy and safety.", L"هاد مطفي. الإعدادات، الخصوصية والأمان.") : T(L"Every program Barq has seen with a connection to the internet, and since when. Only the path and the day are kept.", L"كل برنامج برق شافه متصل بالنت، ومن أي يوم. بينحفظ بس المكان واليوم."), {r.x, r.y - 4, r.w, 40}, 12.5f, th.dim, LEFT, 400, TF_WRAP | TF_TOP);
        vector<const Seen_*> v;
        for (auto& [k, s] : seen) v.push_back(&s);
        std::stable_sort(v.begin(), v.end(), [](auto* a, auto* b) { return a->at > b->at; });
        Rc list{r.x, r.y + 40, r.w, r.h - 40 - 50};
        size_t from = hits.size();
        clip(list);
        float y = list.y - to(id("scroll"), scroll, 24);
        for (auto* s : v) {
            Rc a{list.x, y, list.w, 50};
            y += 56;
            if (a.b() < list.y || a.y > list.b()) continue;
            uint64_t k = idw("onl", s->path);
            fill(a, 13 * th.radius, th.fill);
            if (auto* p = icon(s->path)) img(p, {a.x + 12, a.cy() - 14, 28, 28}); else fill({a.x + 12, a.cy() - 14, 28, 28}, 8, th.fill2);
            hit(k, a, nullptr, CLICK, s->path);
            text(who_name(s->path), {a.x + 52, a.y + 6, a.w - 240, 20}, 14, th.text, LEFT, 600), text(folder(s->path), {a.x + 52, a.y + 26, a.w - 240, 18}, 12, th.dim);
            text(day_text(s->at), {a.r() - 176, a.y, 90, a.h}, 12.5f, th.dim, RIGHT);
            iconbtn(k ^ 3, {a.r() - 78, a.cy() - 16, 32, 32}, 0xEA18, [p = s->path] { check_open(p); }, T(L"Check the file", L"افحص الملف"), 13);
            iconbtn(k ^ 5, {a.r() - 42, a.cy() - 16, 32, 32}, 0xE711, [q = key_of(s->path)] { seen.erase(q), keep(), online_look(); }, T(L"Forget it: the next time it is new again", L"انساه: المرة الجاية بيرجع جديد"), 11);
        }
        unclip(), trim_hits(from, list);
        if (v.empty()) text(T(L"Nobody so far", L"لسا ما حدا"), {list.x, list.y + 80, list.w, 30}, 14, th.dim, CENTER);
        most = std::max(0.f, v.size() * 56.f - list.h), scroll = std::min(scroll, most), bar_(list, scroll);
        long long now = clock_now();
        text(running && learning(now) ? T(L"It only learns, until ", L"لسا عم يتعلّم، لغاية ") + day_text(since + LEARN) : v.empty() ? L"" : fmt(T(L"Programs: %d", L"البرامج: %d"), (int)v.size()), {r.x + 2, r.b() - 38, r.w - 420, 36}, 12.5f, th.dim);
        button(id("onlnow"), {r.r() - 200 - 8 - 190, r.b() - 38, 190, 36}, 0xE9D9, T(L"Who is online now", L"مين عالنت هسا"), [] { tasks_net_open(); });
        button(id("onldel"), {r.r() - 200, r.b() - 38, 200, 36}, 0xE74D, sure ? T(L"Yes, and learn anew", L"أكيد، ويتعلّم من جديد") : T(L"Delete the list", L"احذف القائمة"), [this] {
            if (!sure) { sure = true; return; }
            sure = false, seen.clear(), fresh.clear(), windows_.clear(), since = clock_now();
            if (running) keep(); else DeleteFileW(file_().c_str());
            online_look();
        }, sure);
    }
};
}
static OnlineWin* win = nullptr;
void OnlineWin::closed() { dead = true; if (win == this) win = nullptr; if (!running) seen.clear(); icons_trim(); }
static void online_look() { if (win) win->touch(); settings_touch(); }
void online_open() {
    if (!running && seen.empty() && PathFileExistsW(file_().c_str())) read_(read_file(file_()), clock_now()); // switched off, but the list is still there to look at and to delete
    if (!win) win = new OnlineWin, win->start(720, 640, T(L"Who was online", L"مين فات عالنت"));
    win->show(true), activate(win->h);
}
void online_rows(Surface& u, Rows& s) {
    s.head(T(L"The first time online", L"أول مرة عالنت"));
    s.sw(T(L"Tell me when a program goes online for the first time", L"خبرني لما برنامج يفوت عالنت لأول مرة"), T(L"Who it is, who signed it, and where it lies. It only tells: nothing is blocked.", L"مين هو، ومين موقّعه، ووين مكانه. بس بيخبّر: ما بيمنع إشي."), "online.on", false);
    if (cfg.b("online.on", false)) {
        s.num(T(L"At most, in an hour", L"أكثر إشي بالساعة"), T(L"More of them come together in one note", L"والباقي بييجوا مع بعض بخبر واحد"), "online.most", 1, 6, 3, L"%.0f");
        long long now = clock_now();
        wstring t = running && learning(now) ? fmt(T(L"Until %s it only learns who goes online here. ", L"لغاية %s بس بيتعلّم مين بيفوت عالنت عندك. "), day_text(since + LEARN).c_str()) : L"";
        u.text(t + T(L"Barq looks at the open connections every 12 seconds, in games once a minute: a short one can be missed. Your own network and parts of Windows do not count, and no addresses are kept.",
                     L"برق بيطّلع عالاتصالات المفتوحة كل 12 ثانية، وبالألعاب كل دقيقة: يعني الاتصال القصير ممكن يفوته. شبكة بيتك وأجزاء ويندوز مش محسوبين، وما بينحفظ أي عنوان."), {s.x + 4, s.y, s.w - 8, 56}, 12.5f, th.dim, LEFT, 400, TF_WRAP | TF_TOP), s.y += 60;
    }
    u.button(id("onlopen"), {s.x, s.y, 250, 38}, 0xE81C, T(L"Who was online so far", L"مين فات عالنت لهسا"), online_open), s.y += 46;
}

bool selftest_online() {
    auto ip = [](int a, int b, int c, int d) { BYTE x[4] = {(BYTE)a, (BYTE)b, (BYTE)c, (BYTE)d}; DWORD v; memcpy(&v, x, 4); return far4(v); };
    bool ok = ip(8, 8, 8, 8) && ip(172, 15, 0, 1) && ip(172, 32, 0, 1) && ip(192, 169, 0, 1) && ip(100, 63, 0, 1) && ip(100, 128, 0, 1) && ip(169, 253, 0, 1);
    ok &= !ip(10, 0, 0, 7) && !ip(127, 0, 0, 1) && !ip(192, 168, 1, 1) && !ip(172, 16, 0, 1) && !ip(172, 31, 9, 9) && !ip(169, 254, 1, 1) && !ip(100, 64, 0, 1) && !ip(0, 0, 0, 0) && !ip(239, 255, 255, 250) && !ip(255, 255, 255, 255);
    auto six = [](std::initializer_list<int> first, std::initializer_list<int> last) { BYTE a[16]{}; int i = 0; for (int x : first) a[i++] = (BYTE)x; i = 16 - (int)last.size(); for (int x : last) a[i++] = (BYTE)x; return far6(a); };
    ok &= six({0x20, 1, 0x0d, 0xb8}, {1}) && six({0x2a, 0}, {5}) && !six({}, {1}) && !six({}, {}) && !six({0xfe, 0x80}, {1}) && !six({0xfd, 0x12}, {1}) && !six({0xff, 2}, {0xfb}) && six({}, {0xff, 0xff, 8, 8, 8, 8}) && !six({}, {0xff, 0xff, 192, 168, 1, 1});
    ok &= key_of(L"C:\\X\\app-1.0.9188\\Chat.exe") == key_of(L"c:\\x\\APP-1.0.9200\\chat.exe") && key_of(L"C:\\WindowsApps\\Shop_1.2.0.0_x64__ab\\a.exe") == key_of(L"C:\\WindowsApps\\Shop_1.3.0.0_x64__ab\\a.exe") && key_of(L"C:\\Game 2\\a.exe") != key_of(L"C:\\Game 3\\a.exe") && key_of(L"C:\\a1.exe") == L"c:\\a1.exe" && key_of(L"C:\\x\\1.\\2.exe") == L"c:\\x\\1.\\2.exe";
    ok &= of_windows(windir() + L"system32\\svchost.exe", 1, L"Microsoft Windows Publisher") && of_windows(windir() + L"system32\\curl.exe", 1, L"Microsoft Corporation") && !of_windows(L"C:\\Program Files\\Browser\\b.exe", 1, L"Microsoft Corporation") && !of_windows(windir() + L"system32\\odd.exe", 2, L"") && !of_windows(windir() + L"x.exe", 3, L"Microsoft Windows") && !of_windows(windir() + L"x.exe", 1, L"Somebody");
    // the file, a broken one, and one from the future
    auto was = std::move(seen);
    auto was_since = since;
    const long long now = 1800000000;
    read_("since=1799000000\n1799000100|C:\\a\\b.exe\nrubbish\n12|x\n-5|C:\\neg.exe\n9999999999|C:\\late\\1.2.3\\c.exe\n1799000200|C:\\A\\B.exe\n", now);
    ok &= seen.size() == 2 && since == 1799000000 && seen[L"c:\\a\\b.exe"].at == 1799000100 && seen[key_of(L"C:\\late\\1.2.4\\c.exe")].at == now && !learning(now) && learning(1799000000 + LEARN - 1);
    string t = text_();
    read_(t, now), ok &= text_() == t && unknown({L"C:\\a\\B.exe", L"C:\\late\\2.0\\c.exe", L"C:\\new\\n.exe", L"C:\\q\\Barq.exe", exe_path()}).size() == 1;
    read_("since=1900000000\n1799000100|C:\\a\\b.exe\n", now), ok &= since == now && seen.empty();
    read_("", now), ok &= since == now && seen.empty();
    seen = std::move(was), since = was_since;
    // a few in an hour, the rest together
    vector<long long> at;
    ok &= may_tell(0, at, now, 3) == 0 && may_tell(1, at, now, 3) == 1 && may_tell(1, at, now + 60, 3) == 1 && may_tell(4, at, now + 90, 3) == 2 && may_tell(9, at, now + 100, 3) == 0 && may_tell(9, at, now + 3599, 3) == 0 && may_tell(9, at, now + 3600, 3) == 2 && may_tell(1, at, now + 3601, 3) == 0;
    // real files: one of Windows, and this one, which nobody signed
    wstring who;
    ok &= signed_by(windir() + L"system32\\curl.exe", who) == 1 && lower(who).find(L"microsoft") != wstring::npos && signed_by(L"C:\\no\\such.exe", who) == 0 && signed_by(exe_path(), who) == 2;
    return ok;
}
#ifdef BARQ_PROF
void test_online(int n) {
    if (n == 1) since = clock_now() - LEARN - 5, keep(); // the two days are over
    if (n == 2) bg([] { // what it costs on this PC, only numbers
        LARGE_INTEGER a, b, f;
        FILETIME x, c, d;
        QueryPerformanceFrequency(&f), QueryPerformanceCounter(&a), GetThreadTimes(GetCurrentThread(), &x, &x, &c, &x);
        size_t k = 0;
        for (int i = 0; i < 50; ++i) k = online_now().size();
        QueryPerformanceCounter(&b);
        GetThreadTimes(GetCurrentThread(), &x, &x, &d, &x);
        write_file(data_dir() + L"\\online-cost.txt", utf8(fmt(L"%d programs online, one look takes %.2f ms\n", (int)k, (b.QuadPart - a.QuadPart) * 1000. / f.QuadPart / 50)));
    });
    if (n == 4) tasks_net_open();
    if (n == 3) write_file(data_dir() + L"\\online-state.txt", utf8(fmt(L"running %d learning %d seen %d waiting %d told %d windows %d\n", running, learning(clock_now()), (int)seen.size(), (int)fresh.size(), (int)told.size(), (int)windows_.size())));
}
#endif
