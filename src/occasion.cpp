// Occasions of one's own, with a sign and a colour each, birthdays that come back every year, and a large
// card that counts down to one of them. They are kept where the "days that are coming" always were:
// soon.list = "name|5-6-2027" or, with more to say, "name|~sign,colour,y,added|5-6-2027".
#include "core.h"

static const wchar_t* const emos[] = {L"\U0001F4CC", L"\U0001F382", L"\U0001F393", L"\U0001F4DD", L"✈️", L"\U0001F48D", L"\U0001F476", L"\U0001F3E0", L"\U0001F54B", L"\U0001F389", L"⚽", L"\U0001F3AE", L"❤️", L"\U0001F4BC", L"\U0001F3D6️", L"\U0001FA7A"};
static const unsigned cols[] = {0, 0xff7a5e, 0xffb84d, 0x4cc38a, 0x3ab7f0, 0x8f7bff, 0xff6fae, 0xe5484d}; // 0: the accent of Barq
static const int EMOS = (int)std::size(emos), COLS = (int)std::size(cols);

static long long number_of(SYSTEMTIME t) { // of a day
    t.wHour = 12, t.wMinute = t.wSecond = t.wMilliseconds = 0;
    FILETIME f{};
    SystemTimeToFileTime(&t, &f);
    return (long long)(((ULONGLONG)f.dwHighDateTime << 32 | f.dwLowDateTime) / 864000000000ull);
}
static wstring day_text(const SYSTEMTIME& d) { return fmt(L"%d-%d-%d", d.wYear, d.wMonth, d.wDay); }
wstring Occ::key() const { return name + L"|" + day_text(day); }
const wchar_t* Occ::sign() const { return emos[std::clamp(emo, 0, EMOS - 1)]; }
bool occ_read(const wstring& e, Occ& o) {
    auto at = e.find_last_of(L'|');
    o = {};
    if (at == wstring::npos || !date_read(e.substr(at + 1), o.day)) return false;
    o.name = e.substr(0, at);
    if (auto m = o.name.rfind(L"|~"); m != wstring::npos) {
        auto f = split(o.name.substr(m + 2), L',');
        o.name.resize(m);
        if (f.size() > 0) o.emo = std::clamp(_wtoi(f[0].c_str()), 0, EMOS - 1);
        if (f.size() > 1) o.col = wcstoul(f[1].c_str(), nullptr, 16) & 0xffffff;
        if (f.size() > 2) o.yearly = f[2] == L"y";
        if (f.size() > 3) o.from = _wtoi(f[3].c_str());
    }
    return !o.name.empty();
}
wstring occ_write(const Occ& o) { return o.name + fmt(L"|~%d,%x,%s,%d|", o.emo, o.col, o.yearly ? L"y" : L"n", o.from) + day_text(o.day); }
int occ_next(const Occ& o, const SYSTEMTIME& now, SYSTEMTIME& d) { // when it comes, and in how many days; -1: it is over
    d = o.day;
    if (o.yearly) for (int y = std::max((int)now.wYear, (int)o.day.wYear);; ++y) {
        bool leap = (y % 4 == 0 && y % 100) || y % 400 == 0;
        SYSTEMTIME t{(WORD)y, o.day.wMonth, 0, (WORD)(o.day.wMonth == 2 && o.day.wDay == 29 && !leap ? 28 : o.day.wDay), 12};
        FILETIME f;
        SystemTimeToFileTime(&t, &f), FileTimeToSystemTime(&f, &d); // with its day of the week
        if (number_of(d) >= number_of(now)) break;
    }
    return (int)std::max(-1ll, number_of(d) - number_of(now));
}
Occ occ_new(const wstring& name, const SYSTEMTIME& d) { // a first guess from its name, all of it can be changed
    Occ o;
    SYSTEMTIME t = today();
    o.name = name, o.day = d, o.from = t.wYear * 10000 + t.wMonth * 100 + t.wDay;
    wstring n = lower(name);
    auto has = [&](std::initializer_list<const wchar_t*> l) { return std::any_of(l.begin(), l.end(), [&](auto* w) { return n.find(w) != wstring::npos; }); };
    if (has({L"birthday", L"ميلاد"})) o.emo = 1, o.yearly = true;
    else if (has({L"graduat", L"تخرج", L"تخرّج"})) o.emo = 2;
    else if (has({L"exam", L"امتحان", L"توجيهي", L"اختبار"})) o.emo = 3;
    else if (has({L"trip", L"travel", L"flight", L"سفر", L"رحلة"})) o.emo = 4;
    else if (has({L"wedding", L"عرس", L"زواج", L"خطبة"})) o.emo = 5;
    return o;
}
vector<Soon> occ_soon(const SYSTEMTIME& now) { // for soon_list()
    vector<Soon> v;
    for (auto& e : cfg.list("soon.list", L"", L';')) {
        Occ o;
        SYSTEMTIME d;
        if (!occ_read(e, o)) continue;
        int n = occ_next(o, now, d), span = 100;
        if (n < 0) continue;
        if (o.yearly) span = 365;
        else if (SYSTEMTIME f{(WORD)(o.from / 10000), (WORD)(o.from / 100 % 100), 0, (WORD)(o.from % 100), 12}; o.from) span = (int)std::max(1ll, number_of(o.day) - number_of(f));
        v.push_back({o.name, o.sign(), d, n, o.key(), o.col, std::max(span, n)});
    }
    return v;
}
static bool chosen(Soon& s) { // the one on the large card
    auto v = soon_list();
    if (v.empty()) return false;
    wstring k = cfg.s("occ.show");
    auto i = std::find_if(v.begin(), v.end(), [&](auto& x) { return x.key == k; });
    return s = i == v.end() ? v[0] : *i, true;
}

// ================================================================ the card
static const wchar_t* days_word(int n) { return ar ? n == 1 ? L"يوم" : n == 2 ? L"يومين" : n <= 10 ? L"أيام" : L"يوم" : n == 1 ? L"day" : L"days"; }
static const wchar_t* hours_word(int n) { return ar ? n == 1 ? L"ساعة" : n == 2 ? L"ساعتين" : n <= 10 ? L"ساعات" : L"ساعة" : n == 1 ? L"hour" : L"hours"; }
static const wchar_t* mins_word(int n) { return ar ? n == 1 ? L"دقيقة" : n == 2 ? L"دقيقتين" : n <= 10 ? L"دقايق" : L"دقيقة" : n == 1 ? L"minute" : L"minutes"; }
bool occ_size(const wstring& k, SIZE& z) { return k == L"days" ? z = {320, 372}, true : false; }
bool occ_card(Surface& u, const wstring& k, Rc r) {
    if (k != L"days") return false;
    Soon a;
    if (!chosen(a)) {
        u.emoji(L"\U0001F4C5", {r.x, r.cy() - 70, r.w, 60}, 40);
        u.text(T(L"Click to add a day you look forward to", L"اكبس لتضيف مناسبة بتستناها"), {r.x + 24, r.cy(), r.w - 48, 48}, 14.5f, th.dim, CENTER, 500, TF_WRAP | TF_TOP);
        return true;
    }
    SYSTEMTIME t = today();
    int left = 1440 - t.wHour * 60 - t.wMinute;
    Col c = a.col ? rgb(a.col) : th.accent;
    if (th.light && a.col) c = mix(c, rgb(0), .12f);
    float cx = r.cx(), cy = r.y + 146, R = 112;
    float full = a.days == 0 ? 1.f : std::clamp(1 - (a.days - 1 + left / 1440.f) / std::max(1, a.span), .012f, 1.f);
    u.pic(r, r.w, [&](Pic& p) {
        float x = cx - r.x, y = cy - r.y;
        p.glow(x, y, a.days ? 118.f : 160.f, fade(c, a.days ? .13f : .30f));
        if (!a.days) for (int i = 0; i < 26; ++i) { // it is today: paper in the air
            float an = i * 2.399963f, d = 122 + 22.f * ((i * 37) % 17) / 17;
            p.push(x + cosf(an) * d, y + sinf(an) * d, 1, 1, i * 47.f), p.rect({-4, -2, 8, 4}, rgb(cols[1 + i % (COLS - 1)], .9f), 1.5f), p.pop();
        }
    });
    u.ring(cx, cy, R, 13, full, c, th.fill2);
    int n = a.days > 1 ? a.days : a.days ? left > 60 ? (left + 59) / 60 : left : 0;
    if (a.days) {
        u.emoji(a.emo, {cx - 30, cy - 88, 60, 50}, 32);
        u.pic({cx - 96, cy - 46, 192, 78}, 192, [&](Pic& p) { type_mid(p, std::to_wstring(n), 96, 40, {L"Segoe UI Variable Display", n > 999 ? 74.f : 88.f, 350, th.text}); });
        u.text(a.days > 1 ? days_word(n) : left > 60 ? hours_word(n) : mins_word(n), {cx - 80, cy + 38, 160, 28}, 18, c, CENTER, 650);
    } else {
        u.emoji(a.emo, {cx - 60, cy - 74, 120, 92}, 66);
        u.text(T(L"Today!", L"اليوم!"), {cx - 90, cy + 26, 180, 40}, 27, c, CENTER, 700);
    }
    float nw = u.tw(a.name, 21, 650);
    u.text(a.name, {r.x + 18, r.b() - 88, r.w - 36, 32}, nw > r.w - 36 ? 17.f : 21.f, th.text, CENTER, 650);
    wchar_t d[96]{};
    GetDateFormatEx(ar ? L"ar-JO" : L"en-GB", 0, &a.day, ar ? L"dddd، d MMMM yyyy" : L"dddd, d MMMM yyyy", d, 96, nullptr);
    u.text(d, {r.x + 12, r.b() - 55, r.w - 24, 24}, 14, th.dim, CENTER, 500);
    return true;
}
bool occ_click(const wstring& k) { // which one it is
    if (k != L"days") return false;
    auto v = soon_list();
    if (v.empty()) return settings_open(L"days"), true;
    vector<std::pair<int, wstring>> m;
    Soon now;
    int at = -1;
    chosen(now);
    for (size_t i = 0; i < v.size() && i < 20; ++i) { if (v[i].key == now.key) at = (int)i + 1; m.push_back({(int)i + 1, v[i].name + L"  ·  " + days_text(v[i].days)}); }
    m.push_back({0, L""}), m.push_back({100, T(L"Add or change...", L"أضف أو غيّر...")});
    POINT p;
    GetCursorPos(&p);
    int c = popup(host, p, m, at);
    if (c == 100) settings_open(L"days");
    else if (c > 0) cfg.set("occ.show", v[c - 1].key), cards_tick(true);
    return true;
}

// ================================================================ in the settings, page "Prayer and days"
static wstring open_; // the one that is being changed
static void keep(size_t i, const Occ& o) {
    auto v = cfg.list("soon.list", L"", L';');
    Occ was;
    if (i >= v.size() || !occ_read(v[i], was)) return;
    if (cfg.s("occ.show") == was.key()) cfg.keep("occ.show", o.key());
    v[i] = occ_write(o), cfg.setlist("soon.list", v, L';'), cards_tick(true);
}
void occ_rows(Surface& u, Rows& s) {
    auto v = cfg.list("soon.list", L"", L';');
    for (size_t i = 0; i < v.size(); ++i) {
        Occ o;
        bool good = occ_read(v[i], o);
        if (!good) o.name = v[i];
        bool on = good && open_ == o.key();
        SYSTEMTIME d = o.day;
        int n = good ? occ_next(o, today(), d) : -1;
        wchar_t b[96]{};
        if (good) GetDateFormatEx(ar ? L"ar-JO" : L"en-GB", 0, &d, ar ? L"dddd، d MMMM yyyy" : L"dddd, d MMMM yyyy", b, 96, nullptr);
        Rc r = s.row(L"", L"", 54, 120);
        uint64_t k = id("occ", i);
        u.emoji(o.sign(), {r.x + 12, r.y, 34, r.h}, 20);
        u.text(o.name, {r.x + 56, r.cy() - 21, r.w - 220, 20}, 14, th.text, LEFT, 600);
        u.text(wstring(b) + (o.yearly ? T(L"  ·  every year", L"  ·  كل سنة") : L""), {r.x + 56, r.cy(), r.w - 220, 18}, 12, th.dim);
        u.text(n < 0 ? T(L"over", L"خلصت") : days_text(n).c_str(), {r.r() - 190, r.y, 96, r.h - 1}, 12.5f, o.col ? rgb(o.col) : th.accent, RIGHT, 600);
        if (good) u.iconbtn(k, {r.r() - 82, r.cy() - 16, 32, 32}, on ? 0xE70E : 0xE70F, [key = o.key(), on] { open_ = on ? L"" : key; }, T(L"Change", L"تغيير"), 12);
        u.iconbtn(k + 1, {r.r() - 44, r.cy() - 16, 32, 32}, 0xE711, [v, i]() mutable { v.erase(v.begin() + i), cfg.setlist("soon.list", v, L';'), cards_tick(true); }, T(L"Remove", L"إزالة"), 11);
        if (!on) continue;
        Rc q = s.row(L"", L"", 142, 0);
        float step = (q.w - 28) / EMOS;
        for (int e = 0; e < EMOS; ++e) {
            Rc c{q.x + 14 + e * step, q.y + 10, step, 36};
            uint64_t ke = id("occe", e);
            u.fill(c.in(2, 0), 10 * th.radius, e == o.emo ? th.fill2 : fade(th.fill2, u.hov(ke) * .7f));
            if (e == o.emo) u.stroke(c.in(2, 0), 10 * th.radius, th.accent, 1.5f);
            u.emoji(emos[e], c, 17);
            u.hit(ke, c, [i, o, e](const Ev&) mutable { o.emo = e, keep(i, o); });
        }
        for (int e = 0; e < COLS; ++e) {
            Rc c{q.x + 18 + e * 38.f, q.y + 57, 28, 28};
            uint64_t ke = id("occc", e);
            if (cols[e] == o.col) u.stroke(c.in(-3), 17, th.text, 1.6f);
            u.fill(c.in(1.5f - 1.5f * u.hov(ke)), 14, cols[e] ? rgb(cols[e]) : th.accent);
            u.hit(ke, c, [i, o, e](const Ev&) mutable { o.col = cols[e], keep(i, o); }, CLICK, e ? L"" : T(L"The accent of Barq", L"لون برق"));
        }
        u.text(T(L"Every year", L"كل سنة"), {q.r() - 220, q.y + 54, 146, 34}, 13.5f, th.text, RIGHT, 600);
        u.toggle(id("occy"), {q.r() - 62, q.y + 59, 44, 24}, o.yearly, [i, o](bool y) mutable { o.yearly = y, keep(i, o); });
        Soon now;
        bool card = chosen(now) && now.key == o.key();
        u.button(id("occs"), {q.x + 14, q.b() - 44, 230, 34}, card ? 0xE73E : 0xF0E2, card ? T(L"It is on the large card", L"هي اللي على الكرت الكبير") : T(L"Show it on the large card", L"خلّيها على الكرت الكبير"), [key = o.key()] { cfg.set("occ.show", key), cards_tick(true); });
    }
}
void occ_more_rows(Surface&, Rows& s) {
    s.sw(T(L"Say it in the island", L"خبّرني بالجزيرة"), T(L"The day before, and on the day itself", L"قبلها بيوم، وباليوم نفسه"), "occ.say", false);
}

// ================================================================ the day before, and the day
static bool words_for(const vector<Soon>& v, int days, wstring& title, wstring& sub, wstring& emo) {
    int n = 0;
    bool feast = false;
    title.clear(), sub.clear();
    for (auto& a : v) {
        if (a.days != days) continue;
        if (!n++) title = wstring(days ? T(L"Tomorrow: ", L"بكرة: ") : T(L"Today: ", L"اليوم: ")) + a.name, emo = a.emo, feast = !a.key.empty() && a.key[0] == L'@';
        else sub += (sub.empty() ? T(L"and ", L"وكمان ") : T(L", ", L"، ")) + a.name;
    }
    if (n && sub.empty()) {
        if (!days && feast) sub = T(L"A blessed day to you and yours", L"كل عام وأنتم بخير");
        else for (auto& a : v) if (a.days == days) { wchar_t d[96]{}; GetDateFormatEx(ar ? L"ar-JO" : L"en-GB", 0, &a.day, ar ? L"dddd، d MMMM" : L"dddd, d MMMM", d, 96, nullptr); sub = d; }
    }
    return n > 0;
}
void occ_tick() {
    static unsigned n = 0;
    if (++n % 20 != 5 || !cfg.b("occ.say", false) || !good_moment()) return;
    SYSTEMTIME t = today();
    wstring key = fmt(L"%04d%02d%02d", t.wYear, t.wMonth, t.wDay), said = cfg.s("occ.said"); // "20261231a": a the coming day is told, b this one as well
    if (t.wHour < 6) return;
    if (said.substr(0, 8) != key) said = key;
    for (int days : {0, 1}) {
        wchar_t m = days ? L'a' : L'b';
        if (said.find(m) != wstring::npos) continue;
        wstring a, b, e;
        if (!words_for(soon_list(), days, a, b, e)) continue;
        said += m, cfg.keep("occ.said", said);
        note_say({e, 0, a, b, {0, 0, 0, 0}, false, [] { settings_open(L"days"); }}, 12000, true);
        return;
    }
}

bool selftest_occasion() {
    Occ o;
    bool ok = occ_read(L"Exam|5-6-2027", o) && o.name == L"Exam" && !o.yearly && o.day.wMonth == 6 && !o.emo;
    ok &= occ_read(L"ميلاد سارة|~1,ff6fae,y,20261231|2001-2-29", o) == false && occ_read(L"ميلاد سارة|~1,ff6fae,y,20261231|29-2-2004", o) && o.yearly && o.emo == 1 && o.col == 0xff6fae && o.from == 20261231 && o.name == L"ميلاد سارة";
    Occ q;
    ok &= occ_read(occ_write(o), q) && q.name == o.name && q.yearly && q.col == o.col && q.from == o.from && q.key() == o.key();
    SYSTEMTIME d;
    ok &= occ_next(o, {2027, 2, 0, 27}, d) == 1 && d.wDay == 28 && occ_next(o, {2027, 3, 0, 1}, d) == 365 && d.wYear == 2028 && d.wDay == 29 && occ_next(o, {2028, 2, 0, 29}, d) == 0;
    ok &= occ_next(o, {2027, 12, 0, 31}, d) == 60 && d.wYear == 2028 && d.wDayOfWeek == 2; // over the end of the year
    ok &= occ_read(L"x|1-1-2027", q) && occ_next(q, {2026, 12, 0, 31}, d) == 1 && occ_next(q, {2027, 1, 0, 2}, d) == -1;
    for (const wchar_t* bad : {L"", L"x", L"|1-1-2027", L"x|~|1", L"x|31-2-2027"}) ok &= !occ_read(bad, q);
    ok &= occ_read(L"x|~99,zz|1-1-2027", q) && q.emo == EMOS - 1 && !q.col;
    ok &= occ_new(L"عيد ميلاد أحمد", d).yearly && occ_new(L"Exam", d).emo == 3 && !occ_new(L"Exam", d).yearly;
    wstring a, b, e;
    vector<Soon> v = {{L"Eid", L"E", d, 0, L"@10"}, {L"Sara", L"S", d, 1, L"Sara|1"}, {L"Exam", L"X", d, 1, L"Exam|1"}};
    ok &= words_for(v, 1, a, b, e) && a.ends_with(L"Sara") && b.ends_with(L"Exam") && e == L"S" && words_for(v, 0, a, b, e) && a.ends_with(L"Eid") && !words_for(v, 2, a, b, e);
    return ok;
}
