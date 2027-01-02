// Several timers with names beside the one of the island, a stopwatch with laps, and the window for both and
// for the time in other cities. All of them go on where they were when Barq starts again: timers.txt keeps
// by the clock of the PC when each of them ends.
#include "core.h"

namespace {
struct Named { wstring name; Timer_ t; };
struct Watch { // seconds
    bool on = false;
    double sum = 0, from = 0;
    vector<double> laps; // each counted from the very beginning
};
struct All { Timer_ main; int part = 0, round = 0; vector<Named> more; Watch w; };
struct Over { wstring name; double total; long long at; };
}
static vector<Named> more_;
static Watch watch;
static const size_t MOST = 12;

static double qpc() { static LARGE_INTEGER f; if (!f.QuadPart) QueryPerformanceFrequency(&f); LARGE_INTEGER t; QueryPerformanceCounter(&t); return (double)t.QuadPart / f.QuadPart; }
static double watch_now(const Watch& w) { return w.sum + (w.on ? qpc() - w.from : 0); }
static long long wall_ms() { FILETIME f; GetSystemTimeAsFileTime(&f); return (long long)(((ULONGLONG)f.dwHighDateTime << 32 | f.dwLowDateTime) / 10000 - 11644473600000ull); }

// ================================================================ kept over a restart
static string pack(const All& a, long long wall) { // "main|r|focus|total|when it ends or what is left|part|round", "timer|...|name", "watch|r|when it began or how much|laps"
    string o;
    auto one = [&](const Timer_& t) { return string(t.paused ? "p" : "r") + "|" + (t.focus ? "1" : "0") + "|" + std::to_string((long long)(t.total * 1000)) + "|" + std::to_string((t.paused ? 0 : wall) + (long long)(t.now() * 1000)); };
    if (a.main.on) o += "main|" + one(a.main) + "|" + std::to_string(a.part) + "|" + std::to_string(a.round) + "\n";
    for (auto& n : a.more) o += "timer|" + one(n.t) + "|" + utf8(n.name) + "\n";
    if (a.w.on || watch_now(a.w) > 0) {
        o += string("watch|") + (a.w.on ? "r|" : "p|") + std::to_string((a.w.on ? wall : 0) + (a.w.on ? -1 : 1) * (long long)(watch_now(a.w) * 1000)) + "|";
        for (double l : a.w.laps) o += std::to_string((long long)(l * 1000)) + ",";
        o += "\n";
    }
    return o;
}
static vector<Over> unpack(const string& s, long long wall, All& a) { // what ran out meanwhile comes back
    vector<Over> over;
    a = {};
    for (auto& line : split(wide(s), L'\n')) {
        auto f = split(trim(line), L'|');
        auto n = [&](size_t i) { return i < f.size() ? _wtoi64(f[i].c_str()) : 0ll; };
        if (f.size() >= 5 && (f[0] == L"main" || f[0] == L"timer")) {
            Timer_ t{true, f[1] == L"p", f[2] == L"1", n(3) / 1000.0, 0, GetTickCount64()};
            long long left = n(4) - (t.paused ? 0 : wall);
            wstring name = f[0] == L"timer" && f.size() > 5 ? f[5] : L"";
            if (t.total <= 0 || t.total > 360000) continue;
            if (left <= 0) { if (!t.paused) over.push_back({name, t.total, n(4)}); continue; }
            t.left = std::min(left / 1000.0, t.total); // a clock that was set back must not make it longer
            if (f[0] == L"main") a.main = t, a.part = (int)n(5), a.round = (int)n(6);
            else if (a.more.size() < MOST) a.more.push_back({name, t});
        } else if (f.size() >= 3 && f[0] == L"watch") {
            a.w.on = f[1] == L"r", a.w.from = qpc(), a.w.sum = std::max(0.0, (a.w.on ? wall - n(2) : n(2)) / 1000.0);
            if (f.size() > 3) for (auto& l : split(f[3], L',')) if (!l.empty() && a.w.laps.size() < 200) a.w.laps.push_back(_wtoi64(l.c_str()) / 1000.0);
        }
    }
    return over;
}
static wstring file_() { return data_dir() + L"\\timers.txt"; }
static wstring sign_() { // changes only when somebody did something
    auto one = [](const Timer_& t) { return t.on ? fmt(L"%d%d %.0f %.0f %llu|", t.paused, t.focus, t.total * 1000, t.left * 1000, t.at) : wstring(L"-"); };
    wstring s = one(timer_);
    for (auto& n : more_) s += n.name + one(n.t);
    return s + fmt(L"%d %.3f %.3f %d", watch.on, watch.sum, watch.from, (int)watch.laps.size());
}
static wstring kept;
static void save() {
    if (demo) return;
    wstring s = sign_();
    if (s == kept) return;
    kept = s;
    int part, round;
    focus_state(part, round);
    write_file(file_(), pack({timer_, part, round, more_, watch}, wall_ms()));
}

// ================================================================ they run and they end
static wstring name_of(const wstring& n) { return n.empty() ? T(L"Timer", L"مؤقت") : n; }
static wstring long_text(double sec) { // "1:30 min", "10 min", "1:05:00"
    int s = (int)std::lround(sec);
    return s % 60 || s >= 3600 ? mmss(s) : fmt(T(L"%d min", L"%d د"), s / 60);
}
static void add(const wstring& name, double sec) {
    if (sec < 1 || more_.size() >= MOST) return;
    wstring n = name.substr(0, 60);
    for (auto& c : n) if (c == L'|' || c < 32) c = L' ';
    more_.push_back({trim(n), {true, false, false, sec, sec, GetTickCount64()}});
    save(), shell_update(), panels_touch();
}
static void pause(Timer_& t) { t.left = t.now(), t.at = GetTickCount64(), t.paused = !t.paused, save(), shell_update(), panels_touch(); }
static void longer(Timer_& t) { t.left += 60, t.total = std::max(t.total, t.now()), save(), shell_update(), panels_touch(); }
static void drop(size_t i) { if (i < more_.size()) more_.erase(more_.begin() + i), save(), shell_update(), panels_touch(); }
static double sec_of(const wstring& s) { // "10" are minutes, "1:30" and "1:00:00" are what they look like
    double v = 0, p = 0;
    int parts = 1;
    bool any = false, dot = false;
    double unit = .1;
    for (wchar_t c : trim(s)) {
        if (c >= L'٠' && c <= L'٩') c = L'0' + (c - L'٠');
        if (c >= L'0' && c <= L'9') { any = true; if (dot) p += (c - L'0') * unit, unit /= 10; else p = p * 10 + (c - L'0'); }
        else if (c == L':' && !dot && any && parts < 3) v = (v + p) * 60, p = 0, ++parts, any = false;
        else if ((c == L'.' || c == L',' || c == L'٫') && parts == 1 && any && !dot) dot = true;
        else return 0;
        if (p > 1e6) return 0;
    }
    v = parts == 1 ? p * 60 : any && p < 60 ? v + p : 0;
    return v >= 1 && v <= 356400 ? std::floor(v + .5) : 0;
}

bool timers_any() { return timer_.on || !more_.empty() || watch.on; }
static const Timer_* first_of(int& n, int& at);
bool timers_near(wstring& t, float& full) { // what the island shows: the one that ends first
    int n, at;
    const Timer_* best = first_of(n, at);
    if (best) t = mmss(best->now()), full = (float)(best->now() / std::max(1.0, best->total));
    else if (watch.on) { double s = watch_now(watch); t = mmss(std::floor(s)), full = (float)(fmod(s, 60) / 60); }
    else return false;
    if (int rest = n - 1 + (best && watch.on); rest > 0) t += fmt(L"  +%d", rest);
    return true;
}
static const Timer_* first_of(int& n, int& at) { // at: -1 the one of the island, else which of the others
    const Timer_* best = nullptr;
    n = 0, at = -1;
    auto look = [&](const Timer_& x, int i) { if (!x.on) return; ++n; if (!best || (best->paused && !x.paused) || (best->paused == x.paused && x.now() < best->now())) best = &x, at = i; };
    look(timer_, -1);
    for (size_t i = 0; i < more_.size(); ++i) look(more_[i].t, (int)i);
    return best;
}
Near timers_first() {
    if (demo) return demo_isle ? Near{true, false, false, false, T(L"Tea", L"الشاي"), L"4:12", .42f, 0} : Near{};
    int n, at;
    Near o;
    if (const Timer_* t = first_of(n, at)) o.on = true, o.paused = t->paused, o.focus = t->focus, o.name = at < 0 ? L"" : more_[at].name, o.t = mmss(t->now()), o.full = (float)(t->now() / std::max(1.0, t->total)), o.more = n - 1;
    else if (watch.on) { double s = watch_now(watch); o.on = o.watch = true, o.t = mmss(std::floor(s)), o.full = (float)(fmod(s, 60) / 60); }
    return o;
}
void timers_do(int what) {
    int n, at;
    const Timer_* t = first_of(n, at);
    if (!t) { if (watch.on && what != 1) { watch.sum = watch_now(watch), watch.on = false; save(), shell_update(), island_touch_all(); } return; }
    Timer_& x = const_cast<Timer_&>(*t);
    if (what == 0) pause(x); else if (what == 1) longer(x); else if (at < 0) timer_start(0, false), save(); else drop(at);
    island_touch_all();
}
void timers_more(double sec) { if (timer_.on) add(L"", sec); else timer_start(sec, false), save(); island_touch_all(); }
static vector<Over> tell; // they have ended and it was not said yet
static bool late = false; // Barq was not running then
static void say(const Over& o) {
    wstring title = o.name.empty() ? T(L"Time is up", L"خلص الوقت") : o.name + T(L": time is up", L": خلص الوقت"), sub = long_text(o.total);
    if (late) {
        FILETIME f;
        ULONGLONG x = (ULONGLONG)(o.at + 11644473600000ll) * 10000;
        SYSTEMTIME u, l;
        f.dwLowDateTime = (DWORD)x, f.dwHighDateTime = (DWORD)(x >> 32);
        FileTimeToSystemTime(&f, &u), SystemTimeToTzSpecificLocalTime(nullptr, &u, &l);
        sub = T(L"at ", L"الساعة ") + clock_text(l.wHour * 60 + l.wMinute) + T(L", while Barq was closed", L"، وبرق مسكّر");
    }
    note_ask({L"⏰", 0, title, sub}, late ? 12000 : 45000, {{T(L"All right", L"تمام"), [] { note_drop(); }, true}, {T(L"5 minutes more", L"كمان 5 دقايق"), [n = o.name] { note_drop(), add(n, 300); }}}, [] { note_drop(), clock_open(0); });
    if (!late) banner_show(L"⏰", title, sub, 8000, !cfg.b("island.on", true));
}
void timers_tick() {
    bool rang = false;
    for (size_t i = 0; i < more_.size();) {
        auto& t = more_[i].t;
        if (t.paused || t.now() > 0) { ++i; continue; }
        tell.push_back({more_[i].name, t.total, wall_ms()}), late = false, rang = true;
        more_.erase(more_.begin() + i);
    }
    if (rang) {
        halo(HALO_TIMER);
#ifndef BARQ_PROF // tests are silent
        MessageBeep(MB_ICONASTERISK);
#endif
        shell_update(), panels_touch();
    }
    save();
    if (!tell.empty() && !note_busy()) say(tell[0]), tell.erase(tell.begin());
    clock_touch();
}
void timers_init() {
    All a;
    auto over = unpack(read_file(file_()), wall_ms(), a);
    if (a.main.on && !timer_.on) timer_ = a.main, focus_resume(a.part, a.round);
    more_ = a.more, watch = a.w;
    std::erase_if(over, [](auto& o) { return wall_ms() - o.at > 43200000; }); // half a day later nobody wants to know
    if (!over.empty()) tell = over, late = true;
}
void timers_end() { save(); }

// ================================================================ the window
namespace {
struct ClockWin : WinFrame {
    int tab = 0;
    Edit name_, min_, city;
    ClockWin() : WinFrame(0xE916, T(L"Clock", L"الساعة")) {
        min_.put(L"10");
        name_.enter = min_.enter = [this] { go(); };
        city.changed = [this] { scroll = 0; };
    }
    void closed() override;
    void go() { double s = sec_of(min_.t); if (s > 0) add(name_.t, s), name_.put(L""); }
    static Timer_* nth(int i) { return i < 0 ? &timer_ : i < (int)more_.size() ? &more_[i].t : nullptr; } // looked up again at the click: the list may have moved
    void one(uint64_t k, Rc c, const wstring& n, int i, std::function<void()> stop) {
        Timer_& t = *nth(i);
        Col a = t.paused ? th.dim : th.accent;
        fill(c, 16 * th.radius, th.fill);
        ring(c.x + 38, c.cy(), 20, 5, (float)(t.now() / std::max(1.0, t.total)), a, th.fill2);
        text(n, {c.x + 76, c.y + 11, c.w - 330, 22}, 15, th.text, LEFT, 650);
        SYSTEMTIME st;
        GetLocalTime(&st);
        int m = st.wHour * 60 + st.wMinute + (int)((st.wSecond + t.now()) / 60);
        text(t.paused ? wstring(T(L"paused", L"موقّف مؤقتًا")) + L"  ·  " + long_text(t.total) : long_text(t.total) + T(L"  ·  until ", L"  ·  لحد ") + clock_text(m % 1440), {c.x + 76, c.y + 34, c.w - 330, 20}, 12.5f, th.dim);
        text(mmss(t.now()), {c.r() - 256, c.y, 128, c.h}, 26, t.paused ? th.dim : th.text, RIGHT, 650);
        iconbtn(k, {c.r() - 118, c.cy() - 17, 34, 34}, 0xE710, [i] { if (auto* t = nth(i)) longer(*t); }, T(L"One minute more", L"زيد دقيقة"));
        iconbtn(k + 1, {c.r() - 82, c.cy() - 17, 34, 34}, t.paused ? 0xE768 : 0xE769, [i] { if (auto* t = nth(i)) pause(*t); }, t.paused ? T(L"Go on", L"كمّل") : T(L"Pause", L"وقّف مؤقتًا"));
        iconbtn(k + 2, {c.r() - 46, c.cy() - 17, 34, 34}, 0xE711, std::move(stop), T(L"Stop", L"وقّف"));
    }
    void timers(Rc r) {
        double s = sec_of(min_.t);
        field(id("tn"), {r.x, r.y, r.w - 284, 42}, name_, T(L"Name, for example tea", L"الاسم، مثلًا شاي"), 0xE70F);
        field(id("tm"), {r.r() - 276, r.y, 130, 42}, min_, T(L"10 or 1:30", L"10 أو 1:30"), 0xE916);
        button(id("tgo"), {r.r() - 138, r.y, 138, 42}, 0xE768, s > 0 ? T(L"Start ", L"ابدأ ") + mmss(s) : wstring(T(L"Minutes?", L"كم دقيقة؟")), [this] { go(); }, s > 0 && more_.size() < MOST);
        static const int quick[] = {1, 3, 5, 10, 15, 20, 30, 45, 60};
        float w = (r.w - 8 * 6) / 9;
        for (int i = 0; i < 9; ++i) button(id("tq", i), {r.x + i * (w + 6), r.y + 50, w, 34}, 0, fmt(T(L"%d min", L"%d د"), quick[i]), [this, m = quick[i]] { add(name_.t, m * 60), name_.put(L""); });
        Rc l{r.x, r.y + 98, r.w, r.h - 98};
        size_t n = more_.size() + timer_.on;
        if (!n) {
            glyph(0xE916, {l.x, l.cy() - 60, l.w, 40}, 30, th.dim);
            text(T(L"No timer is running. As many as you like can run at once, each with its name", L"ما في مؤقت شغّال. بتقدر تشغّل أكثر من واحد مع بعض، وكل واحد باسمه"), {l.x + 70, l.cy() - 8, l.w - 140, 60}, 13.5f, th.dim, CENTER, 500, TF_WRAP | TF_TOP);
            return;
        }
        const float H = 74;
        most = std::max(0.f, n * H - l.h), scroll = std::min(scroll, most);
        float at = to(id("ty"), scroll, 24), y = l.y - at;
        clip(l);
        size_t from = hits.size();
        if (timer_.on) one(id("t0"), {l.x, y, l.w, H - 8}, timer_.focus ? T(L"Focus", L"تركيز") : T(L"Timer", L"مؤقت"), -1, [] { timer_start(0, false), save(); }), y += H;
        for (size_t i = 0; i < more_.size(); ++i, y += H) one(id("tt", i * 8), {l.x, y, l.w, H - 8}, name_of(more_[i].name), (int)i, [i] { drop(i); });
        trim_hits(from, l), unclip(), bar_(l, at);
    }
    void laps(Rc r) {
        double s = watch_now(watch);
        int cs = (int)(s * 100) % 100;
        wstring big = mmss(std::floor(s));
        Rc c{r.x, r.y, r.w, 168};
        fill(c, 20 * th.radius, th.fill);
        pic(c, c.w, [&](Pic& p) {
            const wchar_t* f = font_there(L"Segoe UI Variable Display") ? L"Segoe UI Variable Display" : L"Segoe UI Light";
            Type y{f, 104, 300, th.text, RIGHT}, z{f, 44, 300, watch.on ? th.accent : th.dim, LEFT};
            wstring same = big; // the width of zeros, so that it does not tremble
            for (auto& ch : same) if (iswdigit(ch)) ch = L'0';
            float a = type_w(same, y), b = type_w(L".00", z), x = c.w / 2 + (a - b) / 2, base = 112;
            float dx = x; // digit by digit, each in a place of the same width
            float dw = type_w(L"0", y) + 5;
            for (size_t i = big.size(); i--;) {
                bool colon = big[i] == L':';
                Type q = y;
                q.align = CENTER;
                float cw = colon ? dw * .5f : dw;
                type_at(p, wstring(1, big[i]), dx - cw / 2, base - (colon ? 9 : 0), q), dx -= cw;
            }
            float zw = type_w(L"0", z) + 3;
            z.align = CENTER;
            type_at(p, L".", x + 9, base, z), type_at(p, std::to_wstring(cs / 10), x + 17 + zw / 2, base, z), type_at(p, std::to_wstring(cs % 10), x + 17 + zw * 1.5f, base, z);
        });
        float bw = 150;
        button(id("wgo"), {r.cx() - bw - 6, r.y + 184, bw, 44}, watch.on ? 0xE769 : 0xE768, watch.on ? T(L"Pause", L"وقّف") : s > 0 ? T(L"Go on", L"كمّل") : T(L"Start", L"ابدأ"), [] {
            if (watch.on) watch.sum = watch_now(watch), watch.on = false; else watch.from = qpc(), watch.on = true;
            save(), shell_update(), clock_touch();
        }, true);
        if (watch.on || s <= 0) button(id("wlap"), {r.cx() + 6, r.y + 184, bw, 44}, 0xE7C1, T(L"Lap", L"لفة"), [this] { if (watch.on && watch.laps.size() < 200) watch.laps.push_back(watch_now(watch)), save(), scroll = 0; });
        else button(id("wnull"), {r.cx() + 6, r.y + 184, bw, 44}, 0xE72C, T(L"Back to zero", L"صفّر"), [] { watch = {}, save(), shell_update(); });
        Rc l{r.x, r.y + 244, r.w, r.h - 244};
        size_t n = watch.laps.size();
        if (!n) { text(T(L"The laps are listed here. The space bar starts and stops, L takes a lap", L"اللفات بتطلع هون. المسطرة بتشغّل وبتوقّف، وحرف L بياخد لفة"), {l.x + 40, l.y + 20, l.w - 80, 40}, 13, th.dim, CENTER, 500, TF_WRAP | TF_TOP); return; }
        auto len = [&](size_t i) { return watch.laps[i] - (i ? watch.laps[i - 1] : 0); };
        size_t fast = 0, slow = 0;
        for (size_t i = 1; i < n; ++i) { if (len(i) < len(fast)) fast = i; if (len(i) > len(slow)) slow = i; }
        auto t = [](double v) { return mmss(std::floor(v)) + fmt(L".%02d", (int)(v * 100) % 100); };
        const float H = 40;
        most = std::max(0.f, n * H - l.h), scroll = std::min(scroll, most);
        float at = to(id("ly"), scroll, 24), y = l.y - at;
        clip(l);
        for (size_t k = n; k--; y += H) {
            if (y > l.b() || y < l.y - H) continue;
            Col a = n > 2 && k == fast ? rgb(0x4cc38a) : n > 2 && k == slow ? rgb(0xff7a5e) : th.text;
            fill({l.x, y, l.w, H - 5}, 11 * th.radius, th.fill);
            text(fmt(T(L"Lap %d", L"لفة %d"), (int)k + 1), {l.x + 16, y, 120, H - 6}, 13.5f, th.text, LEFT, 600);
            if (n > 2 && (k == fast || k == slow)) text(k == fast ? T(L"fastest", L"الأسرع") : T(L"slowest", L"الأبطأ"), {l.x + 130, y, 100, H - 6}, 12, a);
            text(t(len(k)), {l.r() - 270, y, 120, H - 6}, 14.5f, a, RIGHT, 650), text(t(watch.laps[k]), {l.r() - 136, y, 120, H - 6}, 13.5f, th.dim, RIGHT);
        }
        unclip(), bar_(l, at);
    }
    bool key(WPARAM k) override {
        if (tab == 1 && !focus && (k == VK_SPACE || k == 'L')) {
            if (k == 'L') { if (watch.on && watch.laps.size() < 200) watch.laps.push_back(watch_now(watch)), save(); }
            else { if (watch.on) watch.sum = watch_now(watch), watch.on = false; else watch.from = qpc(), watch.on = true; save(), shell_update(); }
            return touch(), clock_touch(), true;
        }
        return WinFrame::key(k);
    }
    void paint() override {
        Rc r = frame_();
        most = 0;
        segs(id("tabs"), {r.x, r.y, r.w, 38}, {T(L"Timers", L"المؤقتات"), T(L"Stopwatch", L"ساعة توقيف"), T(L"Cities", L"مدن")}, tab, [this](int n) { tab = n, scroll = 0, focus = nullptr, clock_touch(); });
        Rc c{r.x, r.y + 52, r.w, r.h - 52};
        if (tab == 0) timers(c);
        else if (tab == 1) laps(c);
        else cities_paint(*this, c, city, scroll, most), bar_({c.x, c.y + 52, c.w, c.h - 52}, scroll);
    }
};
}
static ClockWin* win = nullptr;
void ClockWin::closed() { dead = true; if (win == this) win = nullptr; clock_touch(); }
void clock_open(int tab) {
    if (!win) win = new ClockWin, win->tab = tab, win->start(640, 640, T(L"Clock", L"الساعة"));
    else if (win->tab != tab) win->tab = tab, win->scroll = 0;
    win->show(true), activate(win->h), clock_touch();
}
void clock_touch() { // the stopwatch wants to be painted often, but only while it runs and is seen
    static UINT every = 0;
    UINT want = 0;
    if (win && !win->dead && IsWindowVisible(win->h) && !IsIconic(win->h)) {
        win->touch();
        if (win->tab == 1 && watch.on) want = GetForegroundWindow() == win->h ? 33 : 250;
    }
    if (want == every) return;
    if (every = want; !want) { KillTimer(host, 270); return; }
    SetTimer(host, 270, want, [](HWND, UINT, UINT_PTR, DWORD) {
        if (win && !win->dead && IsWindowVisible(win->h) && !IsIconic(win->h) && win->tab == 1 && watch.on) win->touch();
        else clock_touch();
    });
}

// ================================================================ in the home panel, below its own timer
static bool watch_seen() { return watch.on || watch_now(watch) > 0; }
int timers_home_h() { return (int)(std::min<size_t>(3, more_.size()) + watch_seen()) * 46; }
void timers_home(Surface& u, float x, float y, float w) {
    for (size_t i = 0; i < more_.size() && i < 3; ++i, y += 46) {
        auto& t = more_[i].t;
        Rc c{x, y, w, 40};
        u.fill(c, 13 * th.radius, th.fill), u.ring(c.x + 27, c.cy(), 9, 3, (float)(t.now() / std::max(1.0, t.total)), t.paused ? th.dim : th.accent, th.fill2);
        u.text(mmss(t.now()), {c.x + 54, c.y, 80, c.h - 1}, 15, t.paused ? th.dim : th.text, LEFT, 650);
        wstring n = name_of(more_[i].name);
        if (i == 2 && more_.size() > 3) n += fmt(L"  +%d", (int)more_.size() - 3);
        u.text(n, {c.x + 130, c.y, c.w - 216, c.h - 1}, 13, th.dim);
        u.hit(id("hmt", i), {c.x, c.y, c.w - 84, c.h}, [](const Ev&) { panels_close(), clock_open(0); });
        u.iconbtn(id("hmp", i), {c.r() - 82, c.y + 4, 32, 32}, t.paused ? 0xE768 : 0xE769, [i] { if (i < more_.size()) pause(more_[i].t); }, L"", 13);
        u.iconbtn(id("hms", i), {c.r() - 46, c.y + 4, 32, 32}, 0xE711, [i] { drop(i); }, T(L"Stop", L"وقّف"), 12);
    }
    if (!watch_seen()) return;
    Rc c{x, y, w, 40};
    u.fill(c, 13 * th.radius, th.fill), u.glyph(0xE916, {c.x + 14, c.y, 26, c.h}, 15, watch.on ? th.accent : th.dim);
    u.text(mmss(std::floor(watch_now(watch))), {c.x + 54, c.y, 80, c.h - 1}, 15, watch.on ? th.text : th.dim, LEFT, 650), u.text(T(L"Stopwatch", L"ساعة توقيف"), {c.x + 130, c.y, c.w - 216, c.h - 1}, 13, th.dim);
    u.hit(id("hmw"), {c.x, c.y, c.w - 84, c.h}, [](const Ev&) { panels_close(), clock_open(1); });
    u.iconbtn(id("hmwp"), {c.r() - 82, c.y + 4, 32, 32}, watch.on ? 0xE769 : 0xE768, [] { if (watch.on) watch.sum = watch_now(watch), watch.on = false; else watch.from = qpc(), watch.on = true; save(), shell_update(); }, L"", 13);
    u.iconbtn(id("hmws"), {c.r() - 46, c.y + 4, 32, 32}, 0xE711, [] { watch = {}, save(), shell_update(); }, T(L"Back to zero", L"صفّر"), 12);
}

bool selftest_timers() {
    bool ok = sec_of(L"10") == 600 && sec_of(L"1:30") == 90 && sec_of(L"1:00:05") == 3605 && sec_of(L"٥") == 300 && sec_of(L"2.5") == 150 && sec_of(L" 90 ") == 5400;
    for (const wchar_t* b : {L"", L"0", L"x", L"1:", L":5", L"1:75", L"1:2:3:4", L"-5", L"99999999999", L"5 min", L"1.5:20", L"."}) ok &= sec_of(b) == 0;
    const long long W = 1800000000000;
    All a, b;
    a.main = {true, false, true, 1500, 1200, GetTickCount64()}, a.part = 1, a.round = 2;
    a.more = {{L"شاي", {true, false, false, 300, 120, GetTickCount64()}}, {L"", {true, true, false, 600, 450, GetTickCount64()}}, {L"Soup", {true, false, false, 60, 5, GetTickCount64()}}};
    a.w.on = true, a.w.sum = 100, a.w.from = qpc(), a.w.laps = {30, 70.5};
    string s = pack(a, W);
    auto near_ = [](double x, double y) { return std::abs(x - y) < .2; };
    auto over = unpack(s, W, b);
    ok &= over.empty() && b.more.size() == 3 && b.more[0].name == L"شاي" && near_(b.more[0].t.now(), 120) && b.main.focus && b.part == 1 && b.round == 2 && near_(b.main.now(), 1200) && b.more[1].t.paused && near_(b.more[1].t.now(), 450);
    ok &= b.w.on && near_(watch_now(b.w), 100) && b.w.laps.size() == 2 && near_(b.w.laps[1], 70.5);
    over = unpack(s, W + 60000, b); // Barq was away for a minute
    ok &= over.size() == 1 && over[0].name == L"Soup" && near_((over[0].at - W) / 1000.0, 5) && b.more.size() == 2 && near_(b.more[0].t.now(), 60) && near_(b.more[1].t.now(), 450) && near_(watch_now(b.w), 160) && near_(b.main.now(), 1140);
    over = unpack(s, W + 86400000, b);
    ok &= over.size() == 3 && !b.main.on && b.more.size() == 1;
    unpack(s, W - 3600000, b), ok &= near_(b.main.now(), 1500); // the clock was set back
    a = {}, ok &= pack(a, W).empty(), a.w.sum = 7.25, unpack(pack(a, W), W + 5000, b), ok &= !b.w.on && near_(watch_now(b.w), 7.25);
    for (const char* bad : {"", "main", "timer|r|0|x|y|z\n|||||\nwatch|r", "timer|p|0|-5|-5|a", "watch|p|abc|,,,"}) unpack(bad, W, b), ok &= !b.main.on && b.more.empty();
    return ok;
}
#ifdef BARQ_PROF
void test_timers(int n) { // made-up ones; each number adds or shows something
    if (n == 1) add(T(L"Tea", L"شاي"), 242), add(T(L"Laundry", L"الغسيل"), 2700), add(L"", 905), pause(more_.back().t);
    else if (n == 2) watch.sum = 83.47, watch.on = false, watch.laps = {21.4, 40.02, 63.9}, save();
    else if (n == 3) watch.from = qpc(), watch.on = true, save(), shell_update();
    else if (n == 4) add(T(L"Eggs", L"البيض"), 2), add(L"", 3);
    else if (n == 5) panels_close(), panel_open(L"home", {900, 0, 1000, 30}, MonitorFromPoint({5, 5}, MONITOR_DEFAULTTOPRIMARY));
    else if (n >= 10) clock_open(n - 10);
}
#endif
