// Small things for the day: work and rest in turns, a break for the eyes, switching off after a while,
// habits, the daily portion of the Quran, and the weather hour by hour.
#include "core.h"

// ================================================================ work and rest in turns
static int part = 0, round_ = 0; // part: 1 work, 2 rest
static ULONGLONG mine = 0;       // the timer that was started here
static void run_part(int p, float min) { timer_start(min * 60, p == 1), part = p, mine = timer_.at; }
void focus_start() { round_ = 0, run_part(1, cfg.f("focus.work", 25)); }
int focus_round() { return timer_.on && timer_.at == mine ? round_ + 1 : 0; }
void focus_state(int& p, int& r) { p = timer_.on && timer_.at == mine ? part : 0, r = round_; }
void focus_resume(int p, int r) { if (p > 0 && p < 3) part = p, round_ = std::clamp(r, 0, 99), mine = timer_.at; }
bool focus_over() { // a timer has run out; true if the turn that follows was told already
    if (!part || timer_.at != mine || !cfg.b("focus.cycle", true)) { part = 0; return false; }
    if (part == 1) {
        deed(L"focus");
        bool big = ++round_ % 4 == 0;
        float m = cfg.f(big ? "focus.long" : "focus.rest", big ? 15.f : 5.f);
        run_part(2, m);
        note_say({L"☕", 0, T(L"Well done. Rest a little.", L"يعطيك العافية. ارتاح شوي."), fmt(T(L"%.0f minutes. Round %d is done.", L"%.0f دقايق. خلصت الجولة %d."), m, round_), {0, 0, 0, 0}, true}, 9000, true);
    } else if (cfg.b("focus.again", true)) {
        run_part(1, cfg.f("focus.work", 25));
        note_say({L"\U0001F3AF", 0, T(L"Back to it", L"نرجع نركّز"), fmt(T(L"Round %d", L"الجولة %d"), round_ + 1), {0, 0, 0, 0}, true}, 6000, true);
    } else { part = 0; return false; }
    return true;
}

// ================================================================ a break for the eyes
static void eyes_tick() {
    static int seen = 0, late = 0; // seconds in front of the screen
    if (!cfg.b("eyes.on", false)) { seen = 0; return; }
    LASTINPUTINFO li{sizeof li};
    GetLastInputInfo(&li);
    DWORD idle = GetTickCount() - li.dwTime;
    if (idle > 180000) { seen = 0; return; } // that was a break
    ++seen;
    if (seen < (int)cfg.f("eyes.every", 20) * 60) return;
    if (play.on || full_screen(MonitorFromWindow(GetForegroundWindow(), MONITOR_DEFAULTTOPRIMARY)) || hushed()) { if (++late < 600) return; } // not in the middle of something, but no more than ten minutes later
    seen = late = 0;
    int s = (int)cfg.f("eyes.secs", 20);
    note_say({L"\U0001F440", 0, T(L"Rest your eyes", L"ريّح عيونك"), fmt(T(L"Look at something far away for %d seconds", L"اطّلع على إشي بعيد %d ثانية"), s)}, s * 1000, true);
}

// ================================================================ off after a while
static ULONGLONG off_at = 0;
static int off_what = 3, off_told = 0;
int off_left() { return off_at ? std::max(0, (int)(((long long)off_at - (long long)GetTickCount64()) / 1000)) : 0; }
static const wchar_t* off_name() { return off_what == 1 ? T(L"Sleep", L"سكون") : off_what == 2 ? T(L"Restart", L"إعادة تشغيل") : T(L"Switch off", L"إطفاء"); }
wstring off_words() { int s = off_left(); return !off_at ? L"" : wstring(off_name()) + fmt(s >= 3600 ? T(L" in %d:%02d h", L" بعد %d:%02d ساعة") : T(L" in %d:%02d min", L" بعد %d:%02d دقيقة"), s >= 3600 ? s / 3600 : s / 60, s >= 3600 ? s / 60 % 60 : s % 60); }
void off_cancel() { if (off_at) off_at = 0, note_say({L"", 0xE73E, T(L"The PC stays on", L"الجهاز بضل شغّال"), L"", {0, 0, 0, 0}, true}, 2500, true), settings_touch(); }
void off_in(int minutes, int what) {
    if (minutes <= 0) return off_cancel();
    off_what = what ? what : std::clamp((int)cfg.f("off.what", 3), 1, 3), off_at = GetTickCount64() + minutes * 60000ull, off_told = minutes > 5 ? 0 : minutes > 1 ? 1 : 2;
    note_say({L"", 0xE7E8, off_words(), T(L"You can call it off any time", L"وبتقدر تلغيه بأي وقت"), {0, 0, 0, 0}, true}, 4000), settings_touch();
}
static void off_tick() {
    if (!off_at) return;
    int s = off_left();
    settings_touch(); // the time that is left
    if ((off_told == 0 && s <= 300) || (off_told == 1 && s <= 60)) {
        off_told = s <= 60 ? 2 : 1;
        wstring w = T(L"Click here to call it off", L"اكبس هون لتلغيه");
        note_say({L"", 0xE7E8, off_words(), w, rgb(0xff8a5c), true, off_cancel}, s <= 60 ? 60000 : 15000, true);
        banner_show(L"⏻", off_words(), T(L"Settings, Your day, to call it off", L"الإعدادات، يومك، لتلغيه"), 9000, false);
    }
    if (s <= 0) {
        off_at = 0;
#ifdef BARQ_PROF
        note_say({L"", 0xE7E8, L"TEST: off", L"", {0, 0, 0, 0}, true}, 5000, true);
#else
        power(off_what);
#endif
    }
}

// ================================================================ habits
// habits.txt: "name|2026-12-30,2026-12-31"
struct Habit { wstring name; vector<wstring> days; };
static vector<Habit> habits;
static bool habits_read = false;
static wstring day_of(int back) { SYSTEMTIME d = day_plus(today(), -back); return fmt(L"%04d-%02d-%02d", d.wYear, d.wMonth, d.wDay); }
static vector<Habit> habits_parse(const wstring& all) {
    vector<Habit> v;
    for (auto& l : split(all, L'\n')) {
        auto f = split(trim(l), L'|');
        if (f.empty() || trim(l)[0] == L'|' || trim(f[0]).empty() || v.size() >= 12) continue;
        Habit h{trim(f[0])};
        if (f.size() > 1) for (auto& d : split(f[1], L',')) if (d.size() == 10) h.days.push_back(d);
        v.push_back(h);
    }
    return v;
}
static void habits_load() {
    if (habits_read) return;
    habits_read = true;
    if (demo) {
        habits = {{T(L"Drink water", L"شرب المي")}, {T(L"Walk", L"مشي")}, {T(L"Read", L"قراءة")}};
        for (int i = 0; i < 9; ++i) { habits[0].days.push_back(day_of(i)); if (i % 3) habits[1].days.push_back(day_of(i)); if (i > 0 && i < 6) habits[2].days.push_back(day_of(i)); }
        return;
    }
    habits = habits_parse(wide(read_file(data_dir() + L"\\habits.txt")));
}
static void habits_save() {
    if (demo) return;
    wstring o, old = day_of(400);
    for (auto& h : habits) {
        o += h.name + L"|";
        std::sort(h.days.begin(), h.days.end()), std::erase_if(h.days, [&](auto& d) { return d < old; });
        for (size_t i = 0; i < h.days.size(); ++i) o += (i ? L"," : L"") + h.days[i];
        o += L"\n";
    }
    write_file(data_dir() + L"\\habits.txt", utf8(o)), cards_tick(true), settings_touch();
}
static bool did(const Habit& h, const wstring& d) { return std::find(h.days.begin(), h.days.end(), d) != h.days.end(); }
static int streak(const Habit& h) { // today does not break it before it is over
    int n = 0, i = did(h, day_of(0)) ? 0 : 1;
    while (did(h, day_of(i++))) ++n;
    return n;
}
vector<wstring> habit_names() { habits_load(); vector<wstring> v; for (auto& h : habits) v.push_back(h.name); return v; }
int habit_run() { habits_load(); int m = 0; for (auto& h : habits) m = std::max(m, streak(h)); return m; }
bool habit_all() { habits_load(); return habits.size() > 2 && std::all_of(habits.begin(), habits.end(), [](auto& h) { return did(h, day_of(0)); }); }
void habit_add(wstring n) {
    habits_load();
    std::erase_if(n, [](wchar_t c) { return c == L'|' || c == L'\n'; }), n = trim(n);
    if (!n.empty() && habits.size() < 12 && std::none_of(habits.begin(), habits.end(), [&](auto& h) { return h.name == n; })) habits.push_back({n}), habits_save();
}
void habit_drop(size_t i) { habits_load(); if (i < habits.size()) habits.erase(habits.begin() + i), habits_save(); }

// ================================================================ the daily portion of the Quran
// The pages of the mushaf of Madinah, 604 of them. Where each surah begins:
static const short surah_at[114] = {1,2,50,77,106,128,151,177,187,208,221,235,249,255,262,267,282,293,305,312,322,332,342,350,359,367,377,385,396,404,411,415,418,428,434,440,446,453,458,467,477,483,489,496,499,502,507,511,515,518,520,523,526,528,531,534,537,542,545,549,551,553,554,556,558,560,562,564,566,568,570,572,574,575,577,578,580,582,583,585,586,587,587,589,590,591,591,592,593,594,595,595,596,596,597,597,598,598,599,599,600,600,601,601,601,602,602,602,603,603,603,604,604,604};
static const wchar_t* surahs = L"الفاتحة,البقرة,آل عمران,النساء,المائدة,الأنعام,الأعراف,الأنفال,التوبة,يونس,هود,يوسف,الرعد,إبراهيم,الحجر,النحل,الإسراء,الكهف,مريم,طه,الأنبياء,الحج,المؤمنون,النور,الفرقان,الشعراء,النمل,القصص,العنكبوت,الروم,لقمان,السجدة,الأحزاب,سبأ,فاطر,يس,الصافات,ص,الزمر,غافر,فصلت,الشورى,الزخرف,الدخان,الجاثية,الأحقاف,محمد,الفتح,الحجرات,ق,الذاريات,الطور,النجم,القمر,الرحمن,الواقعة,الحديد,المجادلة,الحشر,الممتحنة,الصف,الجمعة,المنافقون,التغابن,الطلاق,التحريم,الملك,القلم,الحاقة,المعارج,نوح,الجن,المزمل,المدثر,القيامة,الإنسان,المرسلات,النبأ,النازعات,عبس,التكوير,الانفطار,المطففين,الانشقاق,البروج,الطارق,الأعلى,الغاشية,الفجر,البلد,الشمس,الليل,الضحى,الشرح,التين,العلق,القدر,البينة,الزلزلة,العاديات,القارعة,التكاثر,العصر,الهمزة,الفيل,قريش,الماعون,الكوثر,الكافرون,النصر,المسد,الإخلاص,الفلق,الناس";
static int surah_of(int page) { // the one that this page goes on with, or the first one that begins at its top
    int s = 0;
    while (s < 113 && surah_at[s + 1] <= page) ++s;
    while (s && surah_at[s] == page && surah_at[s - 1] == page) --s;
    return s;
}
static int juz_of(int page) { return page < 22 ? 1 : std::min(30, (page - 2) / 20 + 1); }
struct Ward { int from, to; bool done; };
static Ward ward() {
    int n = std::clamp((int)cfg.f("quran.pages", 4), 1, 40), p = std::clamp((int)cfg.f("quran.page", 1), 1, 604);
    bool done = cfg.s("quran.day", L"") == day_of(0);
    return done ? Ward{std::clamp((int)cfg.f("quran.was", 1), 1, 604), p == 1 ? 604 : p - 1, true} : Ward{p, std::min(604, p + n - 1), false};
}
void quran_read() { // today's portion is read, or was not after all
    Ward w = ward();
    deed(L"quran", w.done ? -1 : 1);
    if (w.done) { cfg.v["quran.day"] = L"", cfg.set("quran.page", (float)w.from); return; }
    cfg.v["quran.was"] = std::to_wstring(w.from), cfg.v["quran.day"] = day_of(0);
    if (w.to >= 604) cfg.v["quran.times"] = std::to_wstring((int)cfg.f("quran.times", 0) + 1), note_say({L"\U0001F319", 0, L"مبارك ختم القرآن", L"تقبّل الله منك", {0, 0, 0, 0}, true}, 9000, true);
    cfg.set("quran.page", w.to >= 604 ? 1.f : w.to + 1.f);
}

// ================================================================ on the desktop
bool daily_size(const wstring& k, SIZE& z) {
    if (k == L"hours") z = {340, 170};
    else if (k == L"quran") z = {340, 190};
    else if (k == L"habit") habits_load(), z = {340, (LONG)(64 + std::max<size_t>(2, habits.size()) * 38)};
    else return false;
    return true;
}
bool daily_click(const wstring& k) {
    if (k == L"habit") settings_open(L"day");
    else if (k == L"quran") settings_open(L"days");
    else return false;
    return true;
}
bool daily_card(Surface& u, const wstring& kind, Rc r) {
    if (kind == L"hours") {
        if (weather.hours.empty()) { u.text(T(L"Looking at the sky...", L"بشوف الجو..."), r, 14, th.dim, CENTER); return true; }
        auto& h = weather.hours;
        int n = std::min(8, (int)h.size() / 2 + (int)h.size() % 2);
        float lo = 1e9f, hi = -1e9f, cw = (r.w - 24) / std::max(1, n);
        for (int i = 0; i < n; ++i) lo = std::min(lo, h[i * 2].t), hi = std::max(hi, h[i * 2].t);
        u.text(weather.city, {r.x + 18, r.y + 10, r.w * .5f, 22}, 13.5f, th.text, LEFT, 650), u.text(T(L"Hour by hour", L"ساعة بساعة"), {r.cx(), r.y + 10, r.w / 2 - 18, 22}, 12, th.dim, RIGHT);
        P2 was;
        for (int i = 0; i < n; ++i) {
            auto& q = h[i * 2];
            float x = r.x + 12 + i * cw, y = r.y + 104 - (hi - lo > .5f ? (q.t - lo) / (hi - lo) : .5f) * 22;
            u.emoji(weather_emoji(q.code, q.day), {x, r.y + 36, cw, 26}, 17);
            u.text(fmt(L"%.0f°", q.t), {x, y - 20, cw, 17}, 12.5f, th.text, CENTER, 650);
            if (i) u.line(was.x, was.y, x + cw / 2, y, fade(th.accent, .8f), 2);
            was = {x + cw / 2, y};
            u.text(q.rain >= 15 ? fmt(L"%d%%", q.rain) : L"", {x, r.y + 112, cw, 16}, 11, rgb(0x6db8ff), CENTER, 600);
            u.text(i ? clock_text(q.hour * 60).substr(0, clock_text(q.hour * 60).find(L':')) : wstring(T(L"now", L"هسا")), {x, r.y + 130, cw, 18}, 12, i ? th.dim : th.accent, CENTER, i ? 500 : 650);
        }
        for (int i = 0; i < n; ++i) { auto& q = h[i * 2]; float y = r.y + 104 - (hi - lo > .5f ? (q.t - lo) / (hi - lo) : .5f) * 22; u.fill({r.x + 12 + i * cw + cw / 2 - 3, y - 3, 6, 6}, 3, th.accent); }
        return true;
    }
    if (kind == L"quran") {
        Ward w = ward();
        static const vector<wstring> names = split(surahs, L',');
        int a = surah_of(w.from), b = surah_of(w.to);
        u.text(L"وِرد اليوم", {r.x + 20, r.y + 12, 160, 22}, 13, th.accent, LEFT, 650), u.text(fmt(L"الجزء %d", juz_of(w.from)), {r.r() - 140, r.y + 12, 120, 22}, 12.5f, th.dim, RIGHT, 600);
        u.text(a == b ? L"سورة " + names[a] : names[a] + L" – " + names[b], {r.x + 20, r.y + 36, r.w - 40, 34}, 23, th.text, LEFT, 650);
        u.text(w.from == w.to ? fmt(L"صفحة %d", w.from) : fmt(L"من صفحة %d لصفحة %d", w.from, w.to), {r.x + 20, r.y + 70, r.w - 40, 22}, 13.5f, th.dim);
        Rc p{r.x + 20, r.y + 102, r.w - 40, 5};
        float done = (w.done ? w.to : w.from - 1) / 604.f;
        u.fill(p, 3, th.fill2), u.fill({p.x, p.y, std::max(5.f, p.w * u.to(id("qp"), done, 12)), p.h}, 3, th.accent);
        Rc b1{r.x + 20, r.y + 122, r.w - 40 - 104, 42}, b2{r.r() - 20 - 96, r.y + 122, 96, 42};
        u.button(id("qd"), b1, w.done ? 0xE73E : 0, w.done ? L"تقبّل الله" : L"قرأته", quran_read, !w.done);
        u.button(id("qo"), b2, 0xE736, L"افتحها", [n = w.from] { run(fmt(L"https://quran.com/page/%d", n)); });
        return true;
    }
    if (kind == L"habit") {
        habits_load();
        u.text(T(L"Habits", L"عادات"), {r.x + 20, r.y + 12, 140, 26}, 17, th.text, LEFT, 700);
        for (int d = 0; d < 7; ++d) { // the names of the last seven days
            SYSTEMTIME t = day_plus(today(), d - 6);
            const wchar_t *e[] = {L"S", L"M", L"T", L"W", L"T", L"F", L"S"}, *a[] = {L"ح", L"ن", L"ث", L"ر", L"خ", L"ج", L"س"};
            u.text(T(e[t.wDayOfWeek], a[t.wDayOfWeek]), {r.r() - 20 - (7 - d) * 23.f, r.y + 17, 23, 18}, 11.5f, d == 6 ? th.accent : th.dim, CENTER, 600);
        }
        if (habits.empty()) u.text(T(L"Click to add what you want to do every day", L"اكبس لتضيف إشي بدك تعمله كل يوم"), {r.x + 20, r.y + 46, r.w - 40, 60}, 13.5f, th.dim, CENTER, 400, TF_WRAP);
        for (size_t i = 0; i < habits.size(); ++i) {
            auto& h = habits[i];
            float y = r.y + 46 + i * 38.f;
            int n = streak(h);
            Rc q{r.x + 10, y, r.w - 20, 34};
            uint64_t k = id("hb", (int)i);
            u.fill(q, 11 * th.radius, fade(th.fill, u.hov(k)));
            float left = q.r() - 10 - 7 * 23.f;
            u.text(h.name, {q.x + 10, y, left - q.x - (n > 1 ? 52 : 16), 33}, 14, th.text, LEFT, 550);
            if (n > 1) u.emoji(L"\U0001F525", {left - 48, y, 20, 33}, 11), u.text(std::to_wstring(n), {left - 28, y, 24, 33}, 12, th.accent, LEFT, 650);
            for (int d = 0; d < 7; ++d) {
                bool on = did(h, day_of(6 - d));
                Rc c{left + d * 23.f + 3.5f, y + 9, 16, 16};
                float v = u.to(k + 100 + d, on ? 1.f : 0.f, 20);
                u.fill(c, 8, mix(th.fill2, th.accent, v));
                if (d == 6 && !on) u.stroke(c, 8, fade(th.accent, .8f), 1.4f);
                if (v > .4f) u.glyph(0xE73E, c, 8, fade(th.on_accent, v));
            }
            u.hit(k, q, [i](const Ev&) { // today, done or not
                if (i >= habits.size()) return;
                wstring d = day_of(0);
                bool was = did(habits[i], d);
                if (was) std::erase(habits[i].days, d); else habits[i].days.push_back(d);
                habits_save(), deed(L"habit", was ? -1 : 1);
            });
        }
        return true;
    }
    return false;
}

void daily_tick() { eyes_tick(), off_tick(); }
bool selftest_daily() {
    auto v = habits_parse(L"Walk|2026-12-30,2026-12-31,bad\n|2026-01-01\n  Read  \n");
    bool ok = v.size() == 2 && v[0].days.size() == 2 && v[1].name == L"Read";
    Habit h{L"x", {day_of(1), day_of(2), day_of(4)}};
    ok &= streak(h) == 2;
    h.days.push_back(day_of(0)), ok &= streak(h) == 3;
    ok &= split(surahs, L',').size() == 114 && surah_of(1) == 0 && surah_of(2) == 1 && surah_of(49) == 1 && surah_of(50) == 2 && surah_of(604) == 111 && surah_of(603) == 108 && juz_of(1) == 1 && juz_of(21) == 1 && juz_of(22) == 2 && juz_of(582) == 30 && juz_of(604) == 30 && juz_of(581) == 29;
    for (int i = 1; i < 114; ++i) ok &= surah_at[i] >= surah_at[i - 1];
    return ok;
}
