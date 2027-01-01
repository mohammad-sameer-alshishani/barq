// The story of a month or a year: how long the PC was used, with what, the longest day, games, focus and habits, as one
// card that can be kept as a picture. Everything comes from files that are there already, where keeping them is switched on.
#include "core.h"

namespace {
struct Top { wstring path, name; double sec = 0; };
struct Story {
    int y = 0, m = 0;                      // m: 0 is the whole year
    double use = 0, before = 0, play = 0, focus = 0, quran = 0;
    vector<Top> apps, games;
    wstring longest;                       // "2026-12-24"
    double longest_sec = 0, play_best = 0;
    wstring play_day, habit;
    int habit_n = 0, days = 0;             // days: on how many there was something
    vector<double> bars;                   // a day of the month, or a month of the year
};
}
static wstring ym(int y, int m) { return fmt(L"%04d-%02d", y, m); }
static int month_days(int y, int m) { static const int n[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31}; return n[m - 1] + (m == 2 && ((y % 4 == 0 && y % 100) || y % 400 == 0)); }
static Story tell(int y, int m, const wstring& use, const wstring& months, const wstring& played, const wstring& days, const wstring& habits) {
    Story s;
    s.y = y, s.m = m, s.bars.assign(m ? month_days(y, m) : 12, 0);
    wstring in = m ? ym(y, m) : fmt(L"%04d", y), was = m ? ym(m > 1 ? y : y - 1, m > 1 ? m - 1 : 12) : fmt(L"%04d", y - 1);
    auto of = [](const wstring& d, const wstring& p) { return d.rfind(p, 0) == 0; };
    std::map<wstring, Top> apps, games;
    std::map<wstring, double> by_day, plays;
    for (auto& raw : split(use, L'\n')) { // the days that are still there
        auto f = split(trim(raw), L'|');
        if (f.size() != 4) continue;
        double n = _wtof(f[3].c_str());
        if (of(f[0], was)) s.before += n;
        if (!of(f[0], in) || n <= 0) continue;
        auto& a = apps[app_key(f[1])];
        a.path = f[1], a.name = f[2], a.sec += n, s.use += n, by_day[f[0]] += n;
        size_t at = _wtoi(f[0].c_str() + (m ? 8 : 5)) - 1;
        if (at < s.bars.size()) s.bars[at] += n;
    }
    for (auto& [d, n] : by_day) if (n > s.longest_sec) s.longest_sec = n, s.longest = d;
    for (auto& raw : split(months, L'\n')) { // and the sums of those that went
        auto f = split(trim(raw), L'|');
        if (f.size() != 4) continue;
        double n = _wtof(f[3].c_str());
        if (f[1] == L"*") { if (of(f[0], in) && n > s.longest_sec) s.longest_sec = n, s.longest = f[2]; continue; }
        if (of(f[0], was)) s.before += n;
        if (!of(f[0], in) || n <= 0) continue;
        auto& a = apps[app_key(f[1])];
        if (a.name.empty()) a.path = f[1], a.name = f[2];
        a.sec += n, s.use += n;
        if (!m) { size_t at = _wtoi(f[0].c_str() + 5) - 1; if (at < 12) s.bars[at] += n; }
    }
    for (auto& raw : split(played, L'\n')) {
        auto f = split(trim(raw), L'|');
        if (f.size() < 4 || !of(f[0], in)) continue;
        double n = _wtof(f[3].c_str());
        auto& a = games[lower(f[1])];
        a.path = f[1], a.name = f[2], a.sec += n, s.play += n, plays[f[0]] += n;
    }
    for (auto& [d, n] : plays) if (n > s.play_best) s.play_best = n, s.play_day = d;
    for (auto& raw : split(days, L'\n')) {
        auto f = split(trim(raw), L'|');
        if (f.size() < 3 || !of(f[0], in)) continue;
        if (f[1] == L"focus") s.focus += _wtof(f[2].c_str());
        if (f[1] == L"quran") s.quran += _wtof(f[2].c_str());
    }
    for (auto& raw : split(habits, L'\n')) {
        auto f = split(trim(raw), L'|');
        if (f.size() < 2) continue;
        int n = 0;
        for (auto& d : split(f[1], L',')) n += of(trim(d), in);
        if (n > s.habit_n) s.habit_n = n, s.habit = trim(f[0]);
    }
    for (auto* p : {&apps, &games}) {
        auto& to = p == &apps ? s.apps : s.games;
        for (auto& [k, a] : *p) to.push_back(a);
        std::stable_sort(to.begin(), to.end(), [](auto& a, auto& b) { return a.sec > b.sec; });
    }
    s.days = (int)by_day.size();
    return s;
}
static Story read_(int y, int m) {
    if (demo) { // sample numbers for the pictures
        Story s;
        s.y = y, s.m = m, s.use = m ? 541800 : 6040000, s.before = s.use * .88, s.play = s.use * .31, s.focus = s.use * .12, s.quran = 88;
        const wchar_t* n[] = {L"Chrome", L"Visual Studio Code", L"Discord", L"Spotify", L"Photoshop"};
        for (int i = 0; i < 5; ++i) s.apps.push_back({L"", n[i], s.use * (.34 - .065 * i)});
        s.games = {{L"", L"Rocket League", s.play * .58}, {L"", L"Minecraft", s.play * .27}, {L"", L"FIFA", s.play * .15}};
        s.longest = fmt(L"%04d-%02d-18", y, m ? m : 7), s.longest_sec = 40200, s.play_best = 21600, s.play_day = s.longest, s.habit = T(L"Walk", L"مشي"), s.habit_n = m ? 23 : 241;
        int c = m ? month_days(y, m) : 12;
        for (int i = 0; i < c; ++i) s.bars.push_back(s.use / c * (.55 + .9 * std::abs(sinf(i * 1.7f + 1))));
        return s;
    }
    auto t = [](const wchar_t* f) { return wide(read_file(data_dir() + f)); };
    return tell(y, m, wide(usage_text()), wide(usage_months()), t(L"\\played.txt"), t(L"\\days.txt"), t(L"\\habits.txt"));
}

// ================================================================ how it looks; the window and the picture share it
static wstring date_(SYSTEMTIME d, const wchar_t* f) { wchar_t b[64]{}; d = day_plus(d, 0); GetDateFormatEx(ar ? L"ar-JO" : L"en-GB", 0, &d, f, b, 64, nullptr); return b; }
static SYSTEMTIME day_of(const wstring& d) { SYSTEMTIME t{}; t.wYear = (WORD)_wtoi(d.c_str()), t.wMonth = (WORD)_wtoi(d.c_str() + 5), t.wDay = (WORD)std::max(1, d.size() > 8 ? _wtoi(d.c_str() + 8) : 1); return t; }
static wstring name_of(int y, int m) { return m ? date_(day_of(ym(y, m) + L"-01"), L"MMMM yyyy") : std::to_wstring(y); }
static wstring hours(double sec) { // large numbers say nothing with minutes
    int h = (int)std::lround(sec / 3600);
    if (sec < 36000) return span_text(std::max(0, (int)sec - 30));
    return ar ? fmt(h % 100 >= 3 && h % 100 <= 10 ? L"%d ساعات" : L"%d ساعة", h) : fmt(L"%d hours", h);
}
static const float HIGH = 196 + 10 + 250 + 10 + 128;
static bool empty_(const Story& s) { return s.use < 60 && s.play < 60 && s.focus < 60 && !s.habit_n && s.quran <= 0; }
static void ranks(Surface& u, Rc c, const wchar_t* emo, const wchar_t* t, const vector<Top>& v, double all, const wchar_t* none) {
    u.fill(c, 22 * th.radius, th.fill), u.emoji(emo, {c.x + 16, c.y + 13, 28, 28}, 17), u.text(t, {c.x + 50, c.y + 13, c.w - 66, 28}, 14, th.dim, LEFT, 650);
    if (v.empty()) return u.text(none, {c.x + 22, c.y + 50, c.w - 44, c.h - 70}, 13.5f, th.dim, CENTER, 500, TF_WRAP);
    for (size_t i = 0; i < v.size() && i < 5; ++i) {
        float y = c.y + 52 + i * 38.f;
        ID2D1Bitmap* p = v[i].path.empty() ? nullptr : icon(v[i].path);
        if (p) u.img(p, {c.x + 18, y + 2, 26, 26});
        else u.fill({c.x + 18, y + 2, 26, 26}, 8 * th.radius, fade(th.accent, .25f)), u.text(v[i].name.substr(0, 1), {c.x + 18, y + 2, 26, 25}, 14, th.text, CENTER, 700);
        u.text(v[i].name, {c.x + 54, y - 3, c.w - 150, 21}, 13.5f, th.text, LEFT, 600), u.text(hours(v[i].sec), {c.r() - 108, y - 3, 92, 21}, 12.5f, th.dim, RIGHT, 600);
        float w = c.w - 70;
        u.fill({c.x + 54, y + 21, w, 5}, 2.5f, fade(th.fill2, .7f)), u.fill({c.x + 54, y + 21, std::max(5.f, w * (float)std::min(1., v[i].sec / std::max(1., all ? v[0].sec : 1))), 5}, 2.5f, fade(th.accent, 1 - .13f * i));
    }
}
static void paint_(Surface& u, Rc r, const Story& s, bool live) {
    Rc c{r.x, r.y, r.w, 196};
    u.fill(c, 24 * th.radius, th.fill);
    u.text(T(L"Time at the PC", L"وقتك على الجهاز"), {c.x + 24, c.y + 18, 260, 22}, 14, th.dim, LEFT, 650);
    u.text(s.use >= 60 ? hours(s.use) : L"-", {c.x + 24, c.y + 40, 300, 56}, 44, th.text, LEFT, 750);
    if (s.before >= 3600 && s.use >= 60) {
        double d = s.use / s.before - 1;
        u.text(std::abs(d) < .03 ? wstring(s.m ? T(L"like the month before", L"زي الشهر اللي قبله") : T(L"like the year before", L"زي السنة اللي قبلها"))
            : fmt(s.m ? d > 0 ? T(L"%.0f%% more than the month before", L"أكثر من الشهر اللي قبله بـ %.0f%%") : T(L"%.0f%% less than the month before", L"أقل من الشهر اللي قبله بـ %.0f%%")
                      : d > 0 ? T(L"%.0f%% more than the year before", L"أكثر من السنة اللي قبلها بـ %.0f%%") : T(L"%.0f%% less than the year before", L"أقل من السنة اللي قبلها بـ %.0f%%"), std::abs(d) * 100),
            {c.x + 24, c.y + 98, 320, 20}, 12.5f, th.dim);
    }
    if (s.longest_sec >= 60) u.emoji(L"\U0001F3C6", {c.x + 22, c.y + 140, 28, 28}, 18), u.text(T(L"The longest day", L"أطول يوم"), {c.x + 58, c.y + 134, 270, 20}, 12.5f, th.dim, LEFT, 600),
        u.text(date_(day_of(s.longest), ar ? L"dddd، d MMMM" : L"dddd, d MMMM") + L"  ·  " + hours(s.longest_sec), {c.x + 58, c.y + 153, 300, 22}, 14, th.text, LEFT, 650);
    double top = s.bars.empty() ? 0 : *std::max_element(s.bars.begin(), s.bars.end());
    if (top > 0) { // the days of the month, or the months of the year
        Rc b{c.x + 372, c.y + 24, c.w - 396, c.h - 62};
        float step = b.w / s.bars.size(), bw = std::min(24.f, step * .66f);
        for (size_t i = 0; i < s.bars.size(); ++i) {
            float h = std::max(3.f, b.h * (float)(s.bars[i] / top)), x = b.x + step * (i + .5f) - bw / 2;
            bool best = s.bars[i] == top;
            u.fill({x, b.b() - h, bw, h}, std::min(bw / 2, 6.f) * th.radius, s.bars[i] <= 0 ? th.fill2 : best ? th.accent : fade(th.accent, .5f));
            if (s.m ? i == 0 || (i + 1) % 5 == 0 : true) u.text(std::to_wstring(i + 1), {x - 10, b.b() + 5, bw + 20, 18}, 11, th.dim, CENTER);
            if (live && s.bars[i] > 0) u.hit(id("stb", i), {x - 2, b.y, bw + 4, b.h + 20}, nullptr, CLICK, (s.m ? date_(day_of(ym(s.y, s.m) + fmt(L"-%02d", (int)i + 1)), ar ? L"dddd، d MMMM" : L"dddd, d MMMM") : name_of(s.y, (int)i + 1)) + L": " + hours(s.bars[i]));
        }
    }
    float hw = (r.w - 10) / 2, y = c.b() + 10;
    ranks(u, {r.x, y, hw, 250}, L"\U0001F4BB", T(L"Most used", L"أكثر البرامج"), s.apps, s.use, cfg.b("usage.on", false) ? T(L"Nothing was written down in this time", L"ما في إشي مسجّل بهالفترة") : T(L"Barq only knows this when screen time is switched on", L"برق بيعرفهم بس إذا كان وقت الشاشة شغّال"));
    ranks(u, {r.x + hw + 10, y, hw, 250}, L"\U0001F3AE", T(L"Most played", L"أكثر الألعاب"), s.games, s.play, T(L"No games in this time", L"ما في ألعاب بهالفترة"));
    y += 260;
    struct S { const wchar_t* emo; wstring big, small_; };
    vector<S> v;
    if (s.play >= 60) v.push_back({L"\U0001F579\uFE0F", hours(s.play), T(L"of playing", L"لعب")});
    if (s.focus >= 60) v.push_back({L"\U0001F3AF", hours(s.focus), T(L"of focus", L"تركيز")});
    if (s.habit_n) v.push_back({L"\U0001F331", ar ? s.habit_n == 1 ? wstring(L"مرة") : s.habit_n == 2 ? wstring(L"مرتين") : fmt(s.habit_n % 100 >= 3 && s.habit_n % 100 <= 10 ? L"%d مرات" : L"%d مرة", s.habit_n) : fmt(s.habit_n == 1 ? L"%d time" : L"%d times", s.habit_n), s.habit});
    if (s.quran > 0) v.push_back({L"\U0001F4D6", ar ? fmt((int)s.quran % 100 >= 3 && (int)s.quran % 100 <= 10 ? L"%.0f صفحات" : L"%.0f صفحة", s.quran) : fmt(L"%.0f pages", s.quran), T(L"of the Quran", L"من القرآن")});
    if (v.size() < 3 && s.apps.size() > 2) v.push_back({L"\U0001F9E9", ar ? fmt(s.apps.size() % 100 >= 3 && s.apps.size() % 100 <= 10 ? L"%d برامج" : L"%d برنامج", (int)s.apps.size()) : fmt(L"%d programs", (int)s.apps.size()), T(L"were used", L"استخدمتهم")});
    float w = v.empty() ? 0 : (r.w - 10 * (v.size() - 1)) / v.size();
    for (size_t i = 0; i < v.size(); ++i) {
        Rc q{r.x + i * (w + 10), y, w, 128};
        u.fill(q, 22 * th.radius, th.fill), u.emoji(v[i].emo, {q.cx() - 18, q.y + 14, 36, 34}, 24);
        u.text(v[i].big, {q.x + 8, q.y + 52, q.w - 16, 32}, 22, th.text, CENTER, 700), u.text(v[i].small_, {q.x + 10, q.y + 86, q.w - 20, 22}, 13, th.dim, CENTER, 550);
    }
}
namespace {
struct Poster : Surface { // never on the screen
    Story w;
    void paint() override {
        Rc r = Rc{0, 0, W(), H()}.in(36);
        text(w.m ? T(L"My month", L"شهري") : T(L"My year", L"سنتي"), {r.x + 4, r.y - 8, 400, 46}, 34, th.text, LEFT, 750), text(name_of(w.y, w.m), {r.x + 4, r.y + 38, 400, 26}, 17, th.dim, LEFT, 600);
        Rc b{r.r() - 92, r.y + 8, 92, 30};
        fill(b, 15, th.fill), glyph(0xE945, {b.x + 10, b.y, 20, b.h}, 13, th.accent), text(T(L"Barq", L"برق"), {b.x + 34, b.y, 54, b.h - 1}, 14, th.text, LEFT, 700);
        paint_(*this, {r.x, r.y + 80, r.w, HIGH}, w, false);
    }
};
}
static bool picture(const Story& w, const wstring& file) {
    const float k = 2;
    const int PW = 800, PH = (int)HIGH + 36 * 2 + 80;
    Poster p;
    p.w = w, p.rtl = ar, p.s = k, p.pw = (int)(PW * k), p.ph = (int)(PH * k);
    auto back = pic_pixels(p.pw, p.ph, [&](Pic& c) {
        float W_ = (float)p.pw, H_ = (float)p.ph;
        c.sky({0, 0, W_, H_}, th.light ? rgb(0xf6f3fb) : rgb(0x1e1a2c), th.light ? rgb(0xe2e9f4) : rgb(0x0f121c));
        c.glow(W_ * .88f, H_ * .05f, W_ * .62f, fade(th.accent, .26f)), c.glow(W_ * .05f, H_ * .95f, W_ * .6f, fade(mix(th.accent, rgb(0x58d6c0), .6f), .17f));
    });
    for (auto& x : back) x |= 0xff000000;
    save_shot(file, {&p}, p.pw, p.ph, &back);
    return PathFileExistsW(file.c_str());
}

// ================================================================ the window
namespace {
struct StoryWin : WinFrame {
    bool year = false;
    int y = 0, m = 0;
    Story w;
    StoryWin() : WinFrame(0xE9D2, T(L"Your month and your year", L"ملخص شهرك وسنتك")) { SYSTEMTIME t = today(); y = t.wYear, m = t.wMonth; if (t.wDay < 4) go(1); }
    void closed() override;
    void look() { w = read_(y, year ? 0 : m), scroll = 0, touch(); }
    void go(int back_) {
        SYSTEMTIME t = today();
        int now = t.wYear * 12 + t.wMonth - 1, at = y * 12 + m - 1 - back_ * (year ? 12 : 1);
        at = std::clamp(at, now - 24, now), y = at / 12, m = at % 12 + 1;
    }
    bool key(WPARAM k) override {
        if (k == VK_LEFT || k == VK_RIGHT) return go((k == VK_LEFT) != rtl ? 1 : -1), look(), true;
        return WinFrame::key(k);
    }
    void paint() override {
        Rc r = frame_();
        segs(id("sy"), {r.x, r.y - 2, 170, 34}, {T(L"Month", L"شهر"), T(L"Year", L"سنة")}, year, [this](int i) { year = i, look(); });
        iconbtn(id("sp"), {r.x + 184, r.y - 1, 32, 32}, rtl ? 0xE76C : 0xE76B, [this] { go(1), look(); }, T(L"Earlier", L"قبله"), 12);
        text(name_of(y, year ? 0 : m), {r.x + 218, r.y - 2, 150, 34}, 15, th.text, CENTER, 650);
        iconbtn(id("sn"), {r.x + 370, r.y - 1, 32, 32}, rtl ? 0xE76B : 0xE76C, [this] { go(-1), look(); }, T(L"Later", L"بعده"), 12);
        bool none = empty_(w);
        if (!none) button(id("ssave"), {r.r() - 176, r.y - 2, 176, 34}, 0xE91B, T(L"Save as a picture", L"احفظه كصورة"), [this] {
            wstring f = shot_name(L".png");
            if (picture(w, f)) note_ask({L"", 0xE91B, T(L"The picture is saved", L"انحفظت الصورة"), f.substr(f.find_last_of(L'\\') + 1)}, 9000, {{T(L"Open", L"افتحها"), [f] { note_drop(), run(f); }, true}, {T(L"Folder", L"المجلد"), [f] { note_drop(), run(L"explorer.exe", L"/select,\"" + f + L"\""); }}}, {});
            else note_say({L"", 0xE783, T(L"This could not be saved", L"ما زبط الحفظ"), shot_dir(), {0, 0, 0, 0}, true}, 4000);
        });
        Rc l{r.x, r.y + 46, r.w, r.h - 46};
        if (none) {
            glyph(0xE9D2, {l.x, l.y + 130, l.w, 60}, 42, th.dim);
            text(cfg.b("usage.on", false) ? T(L"Nothing was written down in this time", L"ما في إشي مسجّل بهالفترة") : T(L"Barq does not write down your time yet", L"برق لسا ما بيسجّل وقتك"), {l.x, l.y + 200, l.w, 30}, 17, th.text, CENTER, 650);
            text(T(L"Switch on screen time, and the month tells itself. Names and minutes only, and only on this PC.", L"شغّل وقت الشاشة والشهر بيحكي لحاله. أسماء ودقايق بس، وعلى جهازك بس."), {l.x + 90, l.y + 234, l.w - 180, 50}, 13.5f, th.dim, CENTER, 400, TF_WRAP);
            if (!cfg.b("usage.on", false)) button(id("son"), {l.cx() - 90, l.y + 296, 180, 40}, 0, T(L"Switch it on", L"شغّله"), [this] { cfg.set("usage.on", true), look(); }, true);
            most = 0;
            return;
        }
        most = std::max(0.f, HIGH - l.h), scroll = std::min(scroll, most);
        float at = to(id("y"), scroll, 24);
        clip(l);
        size_t from = hits.size();
        paint_(*this, {l.x, l.y - at, l.w, HIGH}, w, true);
        trim_hits(from, l), unclip(), bar_(l, at);
    }
};
}
static StoryWin* win = nullptr;
void StoryWin::closed() { dead = true; if (win == this) win = nullptr; icons_trim(); }
void story_open() {
    if (!win) win = new StoryWin, win->start(784, (int)HIGH + 36 + 90 + 48, T(L"Your month and your year", L"ملخص شهرك وسنتك"));
    win->look(), win->show(true), activate(win->h);
}
void story_tick() { // on the first days of a month: the one that is over can be told
    static unsigned n = 0;
    if (++n % 30 != 17 || demo || !cfg.b("story.say", true) || !cfg.b("usage.on", false)) return;
    SYSTEMTIME t = today();
    if (t.wDay > 3 || !good_moment()) return;
    int y = t.wMonth > 1 ? t.wYear : t.wYear - 1, m = t.wMonth > 1 ? t.wMonth - 1 : 12;
    if (cfg.s("story.said") == ym(y, m)) return;
    cfg.keep("story.said", ym(y, m));
    Story s = read_(y, m);
    if (s.use < 20 * 3600) return; // too little to tell
    note_ask({L"\U0001F4D6", 0, fmt(T(L"%s is over", L"خلص %s"), name_of(y, m).c_str()), fmt(T(L"%s at the PC, mostly %s", L"%s على الجهاز، وأكثر إشي \u2068%s\u2069"), hours(s.use).c_str(), s.apps[0].name.c_str())}, 20000, {{T(L"Show me", L"ورجيني"), [] { note_drop(), story_open(); }, true}, {T(L"Later", L"بعدين"), note_drop}}, [] { note_drop(), story_open(); });
}
void story_rows(Surface& u, Rows& s) {
    s.head(T(L"The month and the year", L"ملخص الشهر والسنة"));
    s.sw(T(L"Keep one sum for each month", L"احفظ مجموع كل شهر"), T(L"When the days themselves are deleted. For two years, only on this PC.", L"لما الأيام نفسها تنمسح. لمدة سنتين، وعلى جهازك بس."), "story.keep", true);
    s.sw(T(L"Tell me when a month is over", L"خبّرني لما يخلص الشهر"), T(L"Once, when screen time is switched on", L"مرة وحدة، إذا وقت الشاشة شغّال"), "story.say", true);
    u.button(id("stopen"), {s.x, s.y, 240, 38}, 0xE9D2, T(L"Show my month", L"ورجيني شهري"), story_open), s.y += 50;
}

bool selftest_story() {
    wstring use = L"2026-12-30|c:\\a.exe|A|3600\n2026-12-31|c:\\b.exe|B|7200\n2026-12-31|C:\\A.exe|A|600\n2027-01-01|c:\\a.exe|A|50\nrubbish", months = L"2026-12|c:\\a.exe|A|1000\n2026-12|*|2026-12-02|9000\n2026-11|c:\\b.exe|B|500\n2026-11|*|2026-11-05|500\n2025-12|c:\\a.exe|A|9";
    wstring play_ = L"2026-12-03|g.exe|G|3600|1|3600|21:40\n2026-12-04|g.exe|G|1800\n2026-12-04|h.exe|H|100\n2027-01-01|g.exe|G|5", days = L"2026-12-03|focus|1500\n2026-11-03|focus|10\n2026-12-03|quran|4", habits = L"Walk|2026-12-01,2026-12-02\nRead|2026-12-01,2026-11-01,2026-10-01\n|x";
    Story d = tell(2026, 12, use, months, play_, days, habits), y = tell(2026, 0, use, months, play_, days, habits), none = tell(2020, 2, use, months, play_, days, habits);
    bool ok = d.use == 12400 && d.before == 500 && d.apps.size() == 2 && d.apps[0].name == L"B" && d.apps[1].sec == 5200 && d.longest == L"2026-12-02" && d.longest_sec == 9000 && d.bars.size() == 31 && d.bars[30] == 7800;
    ok &= d.play == 5500 && d.games[0].sec == 5400 && d.play_day == L"2026-12-03" && d.focus == 1500 && d.quran == 4 && d.habit == L"Walk" && d.habit_n == 2;
    ok &= y.use == 12900 && y.before == 9 && y.bars.size() == 12 && y.bars[11] == 12400 && y.bars[10] == 500 && y.habit == L"Read" && y.habit_n == 3 && y.focus == 1510;
    return ok && empty_(none) && none.bars.size() == 29 && !empty_(d);
}
#ifdef BARQ_PROF
void test_story(int l) { // 1 a month back, 2 the year, 3 the picture
    if (!win) return story_open();
    if (l == 1) win->go(1), win->look();
    if (l == 2) win->year = !win->year, win->look();
    if (l == 3) picture(win->w, data_dir() + L"\\story.png");
}
#endif
