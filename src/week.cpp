// The report of the week: what Barq has kept on this PC, where it was switched on, beside the week before.
// Screen time, games and habits have their own files. Focus and the pages of the Quran were not kept by day
// until now: days.txt does that, "2026-12-31|focus|1500" and "2026-12-31|quran|4", only with week.keep.
#include "core.h"

static wstring stamp(const SYSTEMTIME& t) { return fmt(L"%04d-%02d-%02d", t.wYear, t.wMonth, t.wDay); }
static wstring days_file() { return data_dir() + L"\\days.txt"; }

// ================================================================ what is written down
static string days_put(const string& old, const wstring& day, const wstring& what, double v, bool add, const wstring& from) {
    wstring o;
    bool found = false;
    for (auto& raw : split(wide(old), L'\n')) {
        wstring l = trim(raw);
        auto f = split(l, L'|');
        if (f.size() < 3 || f[0] < from) continue; // too old, or not a line of ours
        if (f[0] == day && f[1] == what) {
            if (found) continue;
            found = true;
            double n = add ? _wtof(f[2].c_str()) + v : v;
            if (n <= 0) continue;
            l = day + L"|" + what + fmt(L"|%.0f", n);
        }
        o += l + L"\n";
    }
    if (!found && v > 0) o += day + L"|" + what + fmt(L"|%.0f\n", v);
    return utf8(o);
}
static void put(const wchar_t* what, double v, bool add) {
    string old = read_file(days_file()), now = days_put(old, stamp(today()), what, v, add, stamp(day_plus(today(), -400)));
    if (now != old) write_file(days_file(), now);
}
static double focused = 0; // seconds, not written yet
static void flush() { if (focused >= 1) put(L"focus", focused, true); focused = 0; }

double focus_of(int back) { // seconds of focus on that day; without the report the finished turns say it
    wstring d = stamp(day_plus(today(), -back));
    double s = 0;
    for (auto& l : split(wide(read_file(days_file())), L'\n')) if (l.rfind(d + L"|focus|", 0) == 0) s += _wtof(l.c_str() + 17);
    if (auto i = deeds().find(d); !s && i != deeds().end()) if (auto j = i->second.find(L"focus"); j != i->second.end()) s = j->second * cfg.f("focus.work", 25) * 60.;
    return s;
}

// ================================================================ the numbers
namespace {
struct Part { double day[7]{}, before = 0; bool any = false; double sum() const { double s = 0; for (double d : day) s += d; return s; } };
struct Report {
    SYSTEMTIME end{};
    Part use, play, focus, quran;
    vector<std::pair<wstring, double>> apps, games;
    struct H { wstring name; bool d[7]{}; int n = 0, before = 0; };
    vector<H> habits;
};
}
static Report make(const SYSTEMTIME& end, const wstring& use, const wstring& play_, const wstring& habits, const wstring& days) {
    Report r;
    r.end = end;
    std::map<wstring, int> at; // 0 to 6 is this week, -1 the one before
    for (int i = 0; i < 14; ++i) at[stamp(day_plus(end, i - 13))] = i < 7 ? -1 : i - 7;
    auto add = [&](Part& p, const wstring& d, double v) { auto i = at.find(d); if (i == at.end() || v <= 0) return false; p.any = true; if (i->second < 0) p.before += v; else p.day[i->second] += v; return i->second >= 0; };
    auto sums = [&](const wstring& all, Part& p, vector<std::pair<wstring, double>>& top) { // "day|file|name|sec"
        std::map<wstring, std::pair<wstring, double>> m;
        for (auto& raw : split(all, L'\n')) {
            auto f = split(trim(raw), L'|');
            if (f.size() < 4) continue; // games have more to say about it
            if (double s = _wtof(f[3].c_str()); add(p, f[0], s)) { auto& x = m[lower(f[1])]; x.first = f[2], x.second += s; }
        }
        for (auto& [k, x] : m) top.push_back(x);
        std::stable_sort(top.begin(), top.end(), [](auto& a, auto& b) { return a.second > b.second; });
    };
    sums(use, r.use, r.apps), sums(play_, r.play, r.games);
    for (auto& raw : split(days, L'\n')) {
        auto f = split(trim(raw), L'|');
        if (f.size() >= 3) if (f[1] == L"focus" || f[1] == L"quran") add(f[1] == L"focus" ? r.focus : r.quran, f[0], _wtof(f[2].c_str()));
    }
    for (auto& raw : split(habits, L'\n')) {
        auto f = split(trim(raw), L'|');
        if (f.empty() || trim(raw)[0] == L'|' || trim(f[0]).empty()) continue;
        Report::H h;
        h.name = trim(f[0]);
        if (f.size() > 1) for (auto& d : split(f[1], L',')) if (auto i = at.find(trim(d)); i != at.end()) { if (i->second < 0) ++h.before; else if (!h.d[i->second]) h.d[i->second] = true, ++h.n; }
        r.habits.push_back(h);
    }
    return r;
}
static Report read_week(int back) {
    flush();
    auto t = [](const wchar_t* f) { return wide(read_file(data_dir() + f)); };
    return make(day_plus(today(), -7 * back), wide(usage_text()), t(L"\\played.txt"), t(L"\\habits.txt"), t(L"\\days.txt"));
}

// ================================================================ how it looks; the window and the picture share it
static wstring date_(const SYSTEMTIME& d, const wchar_t* f) { wchar_t b[64]{}; GetDateFormatEx(ar ? L"ar-JO" : L"en-GB", 0, &d, f, b, 64, nullptr); return b; }
static wstring dur(double s) { return s < 60 ? wstring(T(L"0 min", L"0 د")) : span_text((int)s - 59); }
static wstring range_(const Report& r) { return date_(day_plus(r.end, -6), L"d MMMM") + T(L" to ", L" لـ ") + date_(r.end, L"d MMMM"); }
static wstring pages_(double n) { int k = (int)n; return ar ? k == 1 ? L"صفحة" : k == 2 ? L"صفحتين" : fmt(k <= 10 ? L"%d صفحات" : L"%d صفحة", k) : fmt(k == 1 ? L"%d page" : L"%d pages", k); }
static void delta(Surface& u, Rc r, double now, double was, int good, const std::function<wstring(double)>& say) { // good: 1 more is better, -1 less is, 0 neither
    if (was <= 0) { u.text(T(L"nothing yet to compare with", L"لسا ما في إشي نقارن معه"), r, 12, th.dim); return; }
    double d = now - was;
    bool same = std::abs(d) < was * .03;
    Col c = same || !good ? th.dim : (d > 0) == (good > 0) ? rgb(th.light ? 0x1f8a5b : 0x5fd39c) : rgb(th.light ? 0xb8651b : 0xf5b06a);
    if (!same) u.glyph(d > 0 ? 0xE74A : 0xE74B, {r.x, r.y, 14, r.h}, 11, c);
    u.text(same ? wstring(T(L"like the week before", L"زي الأسبوع اللي قبله")) : say(std::abs(d)) + (d > 0 ? T(L" more than the week before", L" أكثر من الأسبوع اللي قبله") : T(L" less than the week before", L" أقل من الأسبوع اللي قبله")), {r.x + (same ? 0 : 19), r.y, r.w - 19, r.h}, 12.5f, c, LEFT, 600);
}
static void bars(Surface& u, Rc r, const Report& w, const Part& p, uint64_t seed, const std::function<wstring(double)>& say) {
    double top = *std::max_element(p.day, p.day + 7);
    int best = (int)(std::max_element(p.day, p.day + 7) - p.day);
    float step = r.w / 7, bw = std::min(26.f, step * .56f), h = r.h - 38;
    for (int i = 0; i < 7; ++i) {
        SYSTEMTIME d = day_plus(w.end, i - 6);
        Rc c{r.x + i * step, r.y, step, r.h};
        uint64_t k = id("wb", seed * 8 + i);
        float f = top > 0 ? (float)(p.day[i] / top) : 0, x = c.cx() - bw / 2, y = r.y + 18;
        u.fill({x, y, bw, h}, std::min(7.f, bw / 2) * th.radius, fade(th.fill2, .55f));
        if (f > 0) { float hh = std::max(5.f, h * f); u.fill({x, y + h - hh, bw, hh}, std::min({7.f, bw / 2, hh / 2}) * std::max(.3f, th.radius), i == best ? th.accent : fade(th.accent, .5f + .3f * u.hov(k))); }
        if (i == best && top > 0) u.text(say(p.day[i]), {c.cx() - 45, r.y - 3, 90, 18}, 11.5f, th.text, CENTER, 650);
        static const wchar_t *de[] = {L"Su", L"Mo", L"Tu", L"We", L"Th", L"Fr", L"Sa"}, *da[] = {L"أحد", L"اثنين", L"ثلاثا", L"أربعا", L"خميس", L"جمعة", L"سبت"};
        u.text(T(de[d.wDayOfWeek], da[d.wDayOfWeek]), {c.x - 4, r.b() - 18, c.w + 8, 18}, step < 40 ? 10.f : 11.5f, th.dim, CENTER);
        u.hit(k, c, nullptr, CLICK, date_(d, ar ? L"dddd، d MMMM" : L"dddd, d MMMM") + L": " + (p.day[i] > 0 ? say(p.day[i]) : wstring(T(L"nothing", L"ولا إشي"))));
    }
}
static Rc card(Surface& u, Rc c, const wchar_t* emo, const wchar_t* t) {
    u.fill(c, 20 * th.radius, th.fill), u.emoji(emo, {c.x + 14, c.y + 11, 28, 28}, 17), u.text(t, {c.x + 48, c.y + 11, c.w - 60, 28}, 14, th.dim, LEFT, 650);
    return {c.x + 18, c.y + 44, c.w - 36, c.h - 58};
}
static void kind_(Surface& u, Rc r, const wchar_t* t, uint64_t k, const wchar_t* b, std::function<void()> f) { // it was never switched on, or there is nothing yet
    u.text(t, {r.x + 6, r.y + 2, r.w - 12, r.h - 46}, 13.5f, th.dim, CENTER, 500, TF_WRAP);
    if (b) { float w = std::min(r.w, u.tw(b, 13, 600) + 44); u.button(k, {r.cx() - w / 2, r.b() - 36, w, 34}, 0, b, std::move(f), true); }
}
static void rank(Surface& u, Rc r, const vector<std::pair<wstring, double>>& v, size_t most) {
    for (size_t i = 0; i < v.size() && i < most; ++i) {
        float y = r.y + i * 23;
        u.fill({r.x, y + 8, 7, 7}, 3.5f, fade(th.accent, 1 - .3f * i));
        u.text(v[i].first, {r.x + 15, y, r.w - 100, 22}, 13, th.text, LEFT, 500), u.text(dur(v[i].second), {r.r() - 90, y, 90, 22}, 12.5f, th.dim, RIGHT, 600);
    }
}
static const float HIGH = 212 + 10 + 206 + 10 + 196;
static void paint_(Surface& u, Rc r, const Report& w, bool live) { // live: with buttons
    auto btn = [&](const wchar_t* t) { return live ? t : nullptr; };
    { // screen time
        Rc c = card(u, {r.x, r.y, r.w, 212}, L"\U0001F4BB", T(L"Screen time", L"وقت الشاشة"));
        if (!w.use.any) {
            if (cfg.b("usage.on", false)) kind_(u, c, T(L"It is switched on. The first numbers are here soon", L"شغّال. وشوي وبتبلّش تطلع الأرقام"), 0, nullptr, {});
            else kind_(u, c, T(L"Barq does not write down your screen time yet. It would only keep the names of programs and minutes, on this PC", L"برق لسا ما بيسجّل وقت الشاشة. لو شغّلته بيحفظ بس أسماء البرامج والدقايق، وعلى جهازك"), id("wk1"), btn(T(L"Switch it on", L"شغّله")), [] { cfg.set("usage.on", true); });
        } else {
            u.text(dur(w.use.sum()), {c.x, c.y, 300, 40}, 31, th.text, LEFT, 700);
            delta(u, {c.x, c.y + 40, 320, 20}, w.use.sum(), w.use.before, -1, dur);
            rank(u, {c.x, c.y + 74, 270, 80}, w.apps, 3);
            bars(u, {c.x + 320, c.y - 22, c.w - 320, c.h + 26}, w, w.use, 1, dur);
        }
    }
    float hw = (r.w - 10) / 2, y = r.y + 222;
    { // games
        Rc c = card(u, {r.x, y, hw, 206}, L"\U0001F3AE", T(L"Games", L"ألعاب"));
        if (w.play.sum() <= 0) {
            if (!cfg.b("game.log", true) && !w.play.any) kind_(u, c, T(L"How long you play is not kept", L"مدة اللعب مش عم تتسجّل"), id("wk2"), btn(T(L"Keep it", L"سجّلها")), [] { cfg.set("game.log", true); });
            else kind_(u, c, T(L"No games in these seven days", L"ما لعبت بهالسبع أيام"), 0, nullptr, {});
        } else {
            u.text(dur(w.play.sum()), {c.x, c.y - 2, c.w, 34}, 25, th.text, LEFT, 700), delta(u, {c.x, c.y + 32, c.w, 20}, w.play.sum(), w.play.before, 0, dur);
            rank(u, {c.x, c.y + 66, c.w, 80}, w.games, 3);
        }
    }
    auto keep = [] { cfg.set("week.keep", true); };
    bool kept = cfg.b("week.keep", false);
    { // focus
        Rc c = card(u, {r.x + hw + 10, y, hw, 206}, L"\U0001F3AF", T(L"Focus", L"تركيز"));
        if (w.focus.sum() <= 0) {
            if (!kept && !w.focus.any) kind_(u, c, T(L"Barq does not keep yet how long you focus on each day", L"برق لسا ما بيحفظ كم ركّزت كل يوم"), id("wk3"), btn(T(L"Keep it from now on", L"احفظه من هسا")), keep);
            else kind_(u, c, T(L"No focus time in these seven days", L"ما في وقت تركيز بهالسبع أيام"), id("wk4"), btn(T(L"Start now", L"ابدأ هسا")), [] { focus_start(); });
        } else {
            u.text(dur(w.focus.sum()), {c.x, c.y - 2, c.w, 34}, 25, th.text, LEFT, 700), delta(u, {c.x, c.y + 32, c.w, 20}, w.focus.sum(), w.focus.before, 1, dur);
            bars(u, {c.x, c.y + 60, c.w, c.h - 56}, w, w.focus, 2, dur);
        }
    }
    y += 216;
    bool quran = w.quran.any || kept || pray_home() || cfg.b("pray.on", false);
    { // habits
        float ww = quran ? hw : r.w;
        Rc c = card(u, {r.x, y, ww, 196}, L"\U0001F331", T(L"Habits", L"عادات"));
        if (w.habits.empty()) kind_(u, c, T(L"You have not written down any habit yet. One small one is a good beginning", L"لسا ما كتبت ولا عادة. وحدة صغيرة بداية حلوة"), id("wk5"), btn(T(L"Add one", L"أضف وحدة")), [] { settings_open(L"day"); });
        else {
            int all = 0, was = 0;
            float tx = u.tw(T(L"Habits", L"عادات"), 14, 650);
            for (auto& h : w.habits) all += h.n, was += h.before;
            delta(u, {c.x + 44 + tx, c.y - 33, c.w - 44 - tx, 28}, all, was, 1, [](double n) { return std::to_wstring((int)n); });
            float cell = std::min(24.f, (c.w - 130) / 7);
            for (size_t i = 0; i < w.habits.size() && i < 5; ++i) {
                auto& h = w.habits[i];
                float yy = c.y + 4 + i * 27.f;
                u.text(h.name, {c.x, yy, c.w - 7 * cell - 34, 24}, 13, th.text, LEFT, 600);
                for (int d = 0; d < 7; ++d) {
                    float cx = c.r() - 26 - (7 - d) * cell + cell / 2;
                    if (h.d[d]) u.fill({cx - 8, yy + 4, 16, 16}, 8, th.accent), u.glyph(0xE73E, {cx - 8, yy + 4, 16, 16}, 8, th.on_accent);
                    else u.fill({cx - 8, yy + 4, 16, 16}, 8, fade(th.fill2, .7f));
                }
                u.text(std::to_wstring(h.n), {c.r() - 24, yy, 24, 24}, 13, th.dim, RIGHT, 650);
            }
        }
    }
    if (quran) {
        Rc c = card(u, {r.x + hw + 10, y, hw, 196}, L"\U0001F4D6", T(L"Daily portion of the Quran", L"وِرد القرآن"));
        if (w.quran.sum() <= 0) {
            if (!kept && !w.quran.any) kind_(u, c, T(L"Barq knows your page, but does not keep yet what you read on each day", L"برق بيعرف وين وصلت، بس لسا ما بيحفظ شو قرأت كل يوم"), id("wk6"), btn(T(L"Keep it from now on", L"احفظه من هسا")), keep);
            else kind_(u, c, T(L"Every day is a new beginning", L"كل يوم بداية جديدة"), id("wk7"), btn(T(L"To the daily portion", L"للوِرد")), [] { settings_open(L"days"); });
        } else {
            u.text(pages_(w.quran.sum()), {c.x, c.y - 2, c.w, 34}, 25, th.text, LEFT, 700), delta(u, {c.x, c.y + 32, c.w, 20}, w.quran.sum(), w.quran.before, 1, pages_);
            bars(u, {c.x, c.y + 60, c.w, c.h - 56}, w, w.quran, 3, [](double n) { return fmt(L"%.0f", n); });
        }
    }
}

// ================================================================ as a picture
namespace {
struct Poster : Surface { // never on the screen
    Report w;
    void paint() override {
        Rc r = Rc{0, 0, W(), H()}.in(34);
        u_head(r);
        paint_(*this, {r.x, r.y + 74, r.w, HIGH}, w, false);
    }
    void u_head(Rc r) {
        text(T(L"My week", L"أسبوعي"), {r.x + 4, r.y - 6, 340, 42}, 30, th.text, LEFT, 700), text(range_(w), {r.x + 4, r.y + 34, 400, 24}, 15, th.dim, LEFT, 550);
        Rc b{r.r() - 92, r.y + 6, 92, 30};
        fill(b, 15, th.fill), glyph(0xE945, {b.x + 10, b.y, 20, b.h}, 13, th.accent), text(T(L"Barq", L"برق"), {b.x + 34, b.y, 54, b.h - 1}, 14, th.text, LEFT, 700);
    }
};
}
static bool picture(const Report& w, const wstring& file) {
    const float k = 2;
    const int PW = 780, PH = (int)HIGH + 34 * 2 + 74;
    Poster p;
    p.w = w, p.rtl = ar, p.s = k, p.pw = (int)(PW * k), p.ph = (int)(PH * k);
    auto back = pic_pixels(p.pw, p.ph, [&](Pic& c) { // a calm ground of its own, not the wallpaper of the user
        float W_ = (float)p.pw, H_ = (float)p.ph;
        c.sky({0, 0, W_, H_}, th.light ? rgb(0xf4f6fb) : rgb(0x1b1e29), th.light ? rgb(0xe3e8f3) : rgb(0x101219));
        c.glow(W_ * .12f, H_ * .06f, W_ * .6f, fade(th.accent, .22f)), c.glow(W_ * .95f, H_ * .9f, W_ * .6f, fade(mix(th.accent, rgb(0xff7ab8), .5f), .16f));
    });
    for (auto& x : back) x |= 0xff000000;
    save_shot(file, {&p}, p.pw, p.ph, &back);
    return PathFileExistsW(file.c_str());
}

// ================================================================ the window
namespace {
struct WeekWin : WinFrame {
    int back_ = 0;
    ULONGLONG read = 0;
    Report w;
    WeekWin() : WinFrame(0xE9D2, T(L"Your week", L"أسبوعك")) {}
    void closed() override;
    void look() { w = read_week(back_), read = GetTickCount64(), touch(); }
    bool key(WPARAM k) override {
        if (k == VK_LEFT || k == VK_RIGHT) return go((k == VK_LEFT) != rtl ? 1 : -1), true;
        return WinFrame::key(k);
    }
    void go(int by) { back_ = std::clamp(back_ + by, 0, 7), look(); }
    void paint() override {
        Rc r = frame_();
        text(back_ ? range_(w) : T(L"The last seven days  ·  ", L"آخر سبع أيام  ·  ") + range_(w), {r.x + 4, r.y - 2, r.w - 270, 34}, 14, th.dim, LEFT, 600);
        button(id("wsave"), {r.r() - 176, r.y - 2, 176, 34}, 0xE91B, T(L"Save as a picture", L"احفظه كصورة"), [this] {
            wstring f = shot_name(L".png");
            if (picture(w, f)) note_ask({L"", 0xE91B, T(L"The picture is saved", L"انحفظت الصورة"), f.substr(f.find_last_of(L'\\') + 1)}, 9000, {{T(L"Open", L"افتحها"), [f] { note_drop(), run(f); }, true}, {T(L"Folder", L"المجلد"), [f] { note_drop(), run(L"explorer.exe", L"/select,\"" + f + L"\""); }}}, nullptr);
            else note_say({L"", 0xE783, T(L"This could not be saved", L"ما زبط الحفظ"), shot_dir(), {0, 0, 0, 0}, true}, 4000);
        });
        iconbtn(id("wn"), {r.r() - 216, r.y - 1, 32, 32}, rtl ? 0xE76B : 0xE76C, [this] { go(-1); }, T(L"Later", L"بعده"), 12);
        iconbtn(id("wp"), {r.r() - 250, r.y - 1, 32, 32}, rtl ? 0xE76C : 0xE76B, [this] { go(1); }, T(L"Earlier", L"قبله"), 12);
        Rc l{r.x, r.y + 44, r.w, r.h - 44};
        most = std::max(0.f, HIGH - l.h), scroll = std::min(scroll, most);
        float at = to(id("y"), scroll, 24);
        clip(l);
        size_t from = hits.size();
        paint_(*this, {l.x, l.y - at, l.w, HIGH}, w, true);
        trim_hits(from, l), unclip(), bar_(l, at);
    }
};
}
static WeekWin* win = nullptr;
void WeekWin::closed() { dead = true; if (win == this) win = nullptr; }
void week_open() {
    if (!win) win = new WeekWin, win->start(764, (int)HIGH + 36 + 90 + 46, T(L"Your week", L"أسبوعك"));
    win->look(), win->show(true), activate(win->h);
}
void week_changed() { if (win && !win->dead) win->look(); }

// ================================================================ every second
void week_tick() {
    if (cfg.b("week.keep", false)) {
        if (timer_.on && timer_.focus && !timer_.paused) { if (++focused >= 60) flush(); }
        else flush();
        static wstring seen = L"?";
        wstring day = cfg.s("quran.day"), k = day + L"/" + cfg.s("quran.was") + L"/" + stamp(today()); // read, or taken back
        if (k != seen) {
            seen = k;
            int from = (int)cfg.f("quran.was", 1), to = (int)cfg.f("quran.page", 1) - 1;
            if (to <= 0) to = 604;
            put(L"quran", day == stamp(today()) ? std::clamp(to - from + 1, 1, 40) : 0, false);
        }
    }
    if (win && !win->dead && GetTickCount64() - win->read > 60000 && IsWindowVisible(win->h) && !IsIconic(win->h)) win->look();
    static unsigned n = 0;
    wstring when = cfg.s("week.say", L"off");
    if (++n % 20 != 9 || when == L"off" || !good_moment()) return;
    SYSTEMTIME t = today();
    if (t.wDayOfWeek != (when == L"fri" ? 5 : 0) || t.wHour < 18 || cfg.s("week.said") == stamp(t)) return;
    cfg.keep("week.said", stamp(t));
    note_ask({L"\U0001F4CA", 0, T(L"Your week is ready", L"تقرير أسبوعك جاهز"), T(L"Screen time, games, focus and habits", L"وقت الشاشة، الألعاب، التركيز والعادات")}, 20000, {{T(L"Show me", L"ورجيني"), [] { note_drop(), week_open(); }, true}, {T(L"Later", L"بعدين"), [] { note_drop(); }}}, [] { note_drop(), week_open(); });
}
void week_end() { flush(); }
void week_rows(Surface& u, Rows& s) {
    s.head(T(L"The report of the week", L"تقرير الأسبوع"));
    s.sw(T(L"Keep focus and Quran by day", L"احفظ التركيز والوِرد كل يوم"), T(L"For the report. Only minutes and pages, only on this PC", L"عشان التقرير. بس دقايق وصفحات، وعلى جهازك بس"), "week.keep", false);
    s.pick(T(L"Tell me when it is ready", L"خبّرني لما يجهز"), T(L"In the evening, once", L"المسا، مرة وحدة"), "week.say", L"off", {{L"off", T(L"No", L"لأ")}, {L"fri", T(L"Friday", L"الجمعة")}, {L"sun", T(L"Sunday", L"الأحد")}}, 300);
    u.button(id("wkopen"), {s.x, s.y, 220, 38}, 0xE9D2, T(L"Show my week", L"ورجيني أسبوعي"), week_open), s.y += 46;
}

bool selftest_week() {
    SYSTEMTIME end{2027, 1, 0, 3, 12}; // over the end of a year
    Report r = make(end, L"2027-01-03|c:\\a.exe|A|600\n2026-12-28|c:\\b.exe|B|1200\n2026-12-28|C:\\A.EXE|A|900\n2026-12-27|c:\\a.exe|A|50\n2026-12-20|c:\\a.exe|A|7\nrubbish\n2027-01-04|c:\\a.exe|A|9",
        L"2027-01-01|g.exe|G|3600\n2026-12-21|g.exe|G|1800\n2026-12-20|g.exe|G|99", L"Walk|2026-12-27,2026-12-28,2027-01-03,2027-01-03\nRead|\n|x", L"2027-01-02|focus|1500\n2027-01-02|quran|4\n2026-12-22|quran|20\n2027-01-02|later|5|6");
    bool ok = r.use.sum() == 2700 && r.use.before == 50 && r.use.day[0] == 2100 && r.use.day[6] == 600 && r.apps.size() == 2 && r.apps[0].second == 1500 && r.apps[1].first == L"B";
    ok &= r.play.sum() == 3600 && r.play.before == 1800 && r.focus.sum() == 1500 && r.quran.day[5] == 4 && r.quran.before == 20 && r.habits.size() == 2 && r.habits[0].n == 2 && r.habits[0].before == 1 && r.habits[1].n == 0;
    Report none = make(end, L"", L"", L"", L"");
    ok &= !none.use.any && none.habits.empty();
    string s = days_put("", L"2027-01-01", L"focus", 60, true, L"2026-01-01");
    s = days_put(s, L"2027-01-01", L"focus", 30, true, L"2026-01-01"), ok &= s == "2027-01-01|focus|90\n";
    s = days_put(s, L"2027-01-01", L"quran", 4, false, L"2026-01-01"), s = days_put(s, L"2027-01-01", L"quran", 0, false, L"2026-01-01"), ok &= s == "2027-01-01|focus|90\n"; // taken back
    s = days_put("2020-01-01|focus|5\n2027-01-01|new|1|2\n" + s, L"2027-01-02", L"focus", 5, true, L"2026-01-01"), ok &= s == "2027-01-01|new|1|2\n2027-01-01|focus|90\n2027-01-02|focus|5\n";
    return ok;
}
#ifdef BARQ_PROF
void test_week(int n) {
    if (n == 0) week_open();
    else if (n == 1) picture(read_week(0), data_dir() + L"\\week.png");
    else if (n == 2) quran_read();
    else if (n == 3) timer_.on ? timer_start(0, false) : focus_start();
}
#endif
