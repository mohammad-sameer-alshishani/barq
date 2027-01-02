// Football: the matches of the teams and leagues somebody follows, on the board, in a window and while one is played in the
// island. They come from the public pages behind espn.com, which ask for no account and no key, but promise nothing either:
// when they change, this stays empty and nothing else breaks. What is asked for is only "this league, these days".
// Off until somebody chooses a team. No request while the PC is locked or a game has it.
#include "core.h"
#include <unknwn.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <ctime>
namespace js = winrt::Windows::Data::Json;

namespace {
struct League { const wchar_t *id, *en, *arb; };
struct Team { int id; const wchar_t *en, *arb; int home; }; // home: 0 to 5 its league, 9 a country
struct Side { int id = 0; wstring name, abb; int score = 0, pens = -1; unsigned col = 0; };
struct Match { wstring id, league, word; long long at = 0; int state = 0; Side h, a; }; // state: 0 to come, 1 is played, 2 over; word: "61'", "HT"
}
static const League leagues[] = {{L"esp.1", L"Spain", L"الدوري الإسباني"}, {L"eng.1", L"England", L"الدوري الإنجليزي"}, {L"ita.1", L"Italy", L"الدوري الإيطالي"}, {L"ger.1", L"Germany", L"الدوري الألماني"}, {L"fra.1", L"France", L"الدوري الفرنسي"}, {L"ksa.1", L"Saudi Arabia", L"الدوري السعودي"},
    {L"uefa.champions", L"Champions League", L"دوري أبطال أوروبا"}, {L"uefa.europa", L"Europa League", L"الدوري الأوروبي"}, {L"afc.champions", L"AFC Champions League", L"دوري أبطال آسيا"}, {L"afc.asian.cup", L"Asian Cup", L"كأس آسيا"}, {L"caf.nations", L"Africa Cup", L"كأس أمم أفريقيا"},
    {L"fifa.world", L"World Cup", L"كأس العالم"}, {L"fifa.worldq.afc", L"World Cup, Asia qualifying", L"تصفيات كأس العالم، آسيا"}, {L"fifa.friendly", L"Friendlies", L"مباريات ودية"}, {L"uefa.nations", L"Nations League", L"دوري الأمم"}, {L"uefa.euro", L"Euro", L"كأس أوروبا"}, {L"esp.copa_del_rey", L"Copa del Rey", L"كأس ملك إسبانيا"}, {L"eng.fa", L"FA Cup", L"كأس الاتحاد الإنجليزي"}};
static const Team teams[] = {
    {86, L"Real Madrid", L"ريال مدريد", 0}, {83, L"Barcelona", L"برشلونة", 0}, {1068, L"Atlético Madrid", L"أتلتيكو مدريد", 0},
    {364, L"Liverpool", L"ليفربول", 1}, {382, L"Manchester City", L"مانشستر سيتي", 1}, {360, L"Manchester United", L"مانشستر يونايتد", 1}, {359, L"Arsenal", L"أرسنال", 1}, {363, L"Chelsea", L"تشيلسي", 1}, {367, L"Tottenham", L"توتنهام", 1},
    {111, L"Juventus", L"يوفنتوس", 2}, {103, L"AC Milan", L"ميلان", 2}, {110, L"Inter", L"إنتر", 2}, {114, L"Napoli", L"نابولي", 2}, {104, L"Roma", L"روما", 2},
    {132, L"Bayern Munich", L"بايرن ميونخ", 3}, {124, L"Borussia Dortmund", L"دورتموند", 3}, {160, L"Paris Saint-Germain", L"باريس سان جيرمان", 4},
    {929, L"Al Hilal", L"الهلال", 5}, {817, L"Al Nassr", L"النصر", 5}, {2276, L"Al Ittihad", L"الاتحاد", 5}, {8346, L"Al Ahli", L"الأهلي السعودي", 5},
    {2917, L"Jordan", L"الأردن", 9}, {6167, L"Palestine", L"فلسطين", 9}, {655, L"Saudi Arabia", L"السعودية", 9}, {2620, L"Egypt", L"مصر", 9}, {2869, L"Morocco", L"المغرب", 9}, {4375, L"Iraq", L"العراق", 9}, {4398, L"Qatar", L"قطر", 9}, {4380, L"Syria", L"سوريا", 9},
    {202, L"Argentina", L"الأرجنتين", 9}, {205, L"Brazil", L"البرازيل", 9}, {482, L"Portugal", L"البرتغال", 9}, {164, L"Spain", L"إسبانيا", 9}, {478, L"France", L"فرنسا", 9}, {448, L"England", L"إنجلترا", 9}, {481, L"Germany", L"ألمانيا", 9}, {162, L"Italy", L"إيطاليا", 9},
};
static const std::pair<int, const wchar_t*> others[] = { // whom they play against
    {96, L"ألافيس"}, {93, L"أتلتيك بلباو"}, {85, L"سيلتا فيغو"}, {90, L"ديبورتيفو"}, {3751, L"إلتشي"}, {88, L"إسبانيول"}, {2922, L"خيتافي"}, {1538, L"ليفانتي"}, {99, L"مالاغا"}, {97, L"أوساسونا"}, {87, L"راسينغ سانتاندير"}, {101, L"رايو فاييكانو"}, {244, L"ريال بيتيس"}, {89, L"ريال سوسيداد"}, {243, L"إشبيلية"}, {94, L"فالنسيا"}, {102, L"فياريال"}, {9812, L"جيرونا"},
    {349, L"بورنموث"}, {362, L"أستون فيلا"}, {337, L"برينتفورد"}, {331, L"برايتون"}, {388, L"كوفنتري"}, {384, L"كريستال بالاس"}, {368, L"إيفرتون"}, {370, L"فولهام"}, {306, L"هال سيتي"}, {373, L"إيبسويتش"}, {357, L"ليدز"}, {361, L"نيوكاسل"}, {393, L"نوتنغهام فورست"}, {366, L"سندرلاند"}, {371, L"وست هام"},
    {105, L"أتالانتا"}, {107, L"بولونيا"}, {2925, L"كالياري"}, {2572, L"كومو"}, {109, L"فيورنتينا"}, {4057, L"فروزينوني"}, {3263, L"جنوى"}, {112, L"لاتسيو"}, {113, L"ليتشي"}, {4007, L"مونزا"}, {115, L"بارما"}, {3997, L"ساسولو"}, {239, L"تورينو"}, {118, L"أودينيزي"}, {17530, L"فينيسيا"},
    {598, L"يونيون برلين"}, {131, L"ليفركوزن"}, {268, L"مونشنغلادباخ"}, {125, L"فرانكفورت"}, {3841, L"أوغسبورغ"}, {122, L"كولن"}, {127, L"هامبورغ"}, {2950, L"ماينز"}, {11420, L"لايبزيغ"}, {126, L"فرايبورغ"}, {133, L"شالكه"}, {7911, L"هوفنهايم"}, {134, L"شتوتغارت"}, {137, L"فيردر بريمن"},
    {172, L"أوكسير"}, {174, L"موناكو"}, {7868, L"أنجيه"}, {6997, L"بريست"}, {3236, L"لو هافر"}, {175, L"لانس"}, {166, L"ليل"}, {273, L"لوريان"}, {167, L"ليون"}, {176, L"مارسيليا"}, {2502, L"نيس"}, {6851, L"باريس إف سي"}, {169, L"رين"}, {180, L"ستراسبورغ"}, {179, L"تولوز"},
    {21833, L"أبها"}, {131746, L"الدرعية"}, {8363, L"الاتفاق"}, {21446, L"الفيصلي"}, {13033, L"الفتح"}, {21827, L"الفيحاء"}, {21964, L"الحزم"}, {21829, L"الخليج"}, {22028, L"الخلود"}, {22022, L"القادسية"}, {21965, L"الرياض"}, {793, L"الشباب"}, {18459, L"التعاون"}, {130899, L"نيوم"},
    {1929, L"بنفيكا"}, {437, L"بورتو"}, {2250, L"سبورتينغ لشبونة"}, {436, L"فنربخشة"}, {432, L"غلطة سراي"}, {1895, L"بشكتاش"}, {7128, L"العين"}, {7135, L"السد"}, {7129, L"الغرافة"}, {8365, L"الوصل"}, {790, L"شباب الأهلي"}, {20912, L"القوة الجوية"}, {10207, L"الأهلي المصري"}, {8392, L"الزمالك"},
    {628, L"أستراليا"}, {4381, L"البحرين"}, {658, L"الصين"}, {4895, L"إندونيسيا"}, {469, L"إيران"}, {627, L"اليابان"}, {841, L"الكويت"}, {6724, L"قيرغيزستان"}, {4860, L"كوريا الشمالية"}, {2841, L"عُمان"}, {4384, L"سنغافورة"}, {451, L"كوريا الجنوبية"}, {6723, L"طاجيكستان"}, {4396, L"تايلاند"}, {4397, L"الإمارات"}, {2570, L"أوزبكستان"}, {7349, L"فيتنام"}, {6014, L"اليمن"}, {4388, L"لبنان"}, {4385, L"الهند"},
    {624, L"الجزائر"}, {659, L"تونس"}, {2621, L"ليبيا"}, {4319, L"السودان"}, {656, L"الكاميرون"}, {657, L"نيجيريا"}, {654, L"السنغال"}, {4789, L"ساحل العاج"}, {4469, L"غانا"}, {2849, L"مالي"}, {467, L"جنوب أفريقيا"}, {8940, L"موريتانيا"}, {2850, L"الكونغو الديمقراطية"},
    {474, L"النمسا"}, {459, L"بلجيكا"}, {477, L"كرواتيا"}, {450, L"التشيك"}, {479, L"الدنمارك"}, {480, L"المجر"}, {449, L"هولندا"}, {471, L"بولندا"}, {580, L"اسكتلندا"}, {6757, L"صربيا"}, {475, L"سويسرا"}, {465, L"تركيا"}, {457, L"أوكرانيا"}, {466, L"السويد"}, {464, L"النرويج"}, {455, L"اليونان"},
    {203, L"المكسيك"}, {660, L"أمريكا"}, {206, L"كندا"}, {208, L"كولومبيا"}, {212, L"الأوروغواي"}, {209, L"الإكوادور"}, {210, L"الباراغواي"},
};
static wstring team_name(const Side& s) {
    for (auto& t : teams) if (t.id == s.id) return T(t.en, t.arb);
    if (ar) for (auto& [i, n] : others) if (i == s.id) return n;
    return s.name;
}
static wstring league_name(const wstring& id) { for (auto& l : leagues) if (id == l.id) return T(l.en, l.arb); return id; }

// ================================================================ who is followed
static vector<wstring> my_teams() { return cfg.list("match.teams", L""); }
static vector<wstring> my_leagues() { return cfg.list("match.leagues", L""); }
static bool follows(int id) { auto v = my_teams(); return std::find(v.begin(), v.end(), std::to_wstring(id)) != v.end(); }
static bool mine(const Match& m) { return follows(m.h.id) || follows(m.a.id); }
static bool wanted(const Match& m) { auto v = my_leagues(); return mine(m) || std::find(v.begin(), v.end(), m.league) != v.end(); }
bool match_wanted() { return cfg.b("match.on", true) && (!my_teams().empty() || !my_leagues().empty()); }
static vector<wstring> to_ask() { // which leagues their matches are in
    vector<wstring> v;
    auto add = [&](const wstring& l) { if (std::find(v.begin(), v.end(), l) == v.end() && std::any_of(std::begin(leagues), std::end(leagues), [&](auto& x) { return l == x.id; })) v.push_back(l); };
    for (auto& l : my_leagues()) add(l);
    for (auto& t : teams) {
        if (!follows(t.id)) continue;
        if (t.home < 6) add(leagues[t.home].id);
        if (t.home < 5) add(L"uefa.champions"), add(L"uefa.europa");
        if (t.home == 0) add(L"esp.copa_del_rey");
        if (t.home == 1) add(L"eng.fa");
        if (t.home == 5) add(L"afc.champions");
        if (t.home != 9) continue;
        bool europe = t.id == 482 || t.id == 164 || t.id == 478 || t.id == 448 || t.id == 481 || t.id == 162, africa = t.id == 2620 || t.id == 2869, south = t.id == 202 || t.id == 205;
        add(L"fifa.friendly"), add(L"fifa.world");
        if (europe) add(L"uefa.nations"), add(L"uefa.euro");
        else if (africa) add(L"caf.nations");
        else if (!south) add(L"afc.asian.cup"), add(L"fifa.worldq.afc");
    }
    return v;
}

// ================================================================ what the site says
static long long now_s() { return (long long)time(nullptr); }
static long long utc_of(const wstring& s) { // "2027-01-01T16:30:00Z"
    tm t{};
    if (swscanf_s(s.c_str(), L"%d-%d-%dT%d:%d", &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour, &t.tm_min) != 5) return 0;
    t.tm_year -= 1900, --t.tm_mon;
    return (long long)_mkgmtime(&t);
}
static bool answer(const string& s, const wstring& league, vector<Match>& out) { // false: that was no answer
    try {
        auto j = js::JsonObject::Parse(wide(s));
        auto sports = j.GetNamedArray(L"sports", js::JsonArray());
        if (!sports.Size()) return false;
        auto ls = sports.GetObjectAt(0).GetNamedArray(L"leagues", js::JsonArray());
        if (!ls.Size()) return true; // nothing on these days
        auto text = [](js::JsonObject const& o, const wchar_t* k) { auto v = o.GetNamedValue(k, nullptr); return v && v.ValueType() == js::JsonValueType::String ? wstring(v.GetString()) : v && v.ValueType() == js::JsonValueType::Number ? fmt(L"%.0f", v.GetNumber()) : wstring(); };
        for (auto const& x : ls.GetObjectAt(0).GetNamedArray(L"events", js::JsonArray())) try {
            auto e = x.GetObject();
            Match m;
            m.id = text(e, L"id"), m.league = league, m.at = utc_of(text(e, L"date"));
            auto f = e.GetNamedObject(L"fullStatus", js::JsonObject()).GetNamedObject(L"type", js::JsonObject());
            wstring st = f.HasKey(L"state") ? text(f, L"state") : text(e, L"status"), kind = text(f, L"name");
            m.state = st == L"in" ? 1 : st == L"post" ? 2 : 0;
            m.word = text(f, L"shortDetail");
            if (kind == L"STATUS_POSTPONED" || kind == L"STATUS_CANCELED" || kind == L"STATUS_ABANDONED") m.word = L"off", m.state = 2;
            for (auto const& q : e.GetNamedArray(L"competitors")) {
                auto c = q.GetObject();
                Side& d = text(c, L"homeAway") == L"home" ? m.h : m.a;
                d.id = _wtoi(text(c, L"id").c_str()), d.name = text(c, L"displayName"), d.abb = text(c, L"abbreviation"), d.score = std::clamp(_wtoi(text(c, L"score").c_str()), 0, 99);
                wstring p = text(c, L"shootoutScore"), col = text(c, L"color");
                d.pens = p.empty() ? -1 : std::clamp(_wtoi(p.c_str()), 0, 99), d.col = (unsigned)wcstoul(col.c_str(), nullptr, 16) & 0xffffff;
                for (auto* n : {&d.name, &d.abb}) { std::erase_if(*n, [](wchar_t c) { return c < 32 || c == L'|'; }); if (n->size() > 60) n->resize(60); }
            }
            if (m.at && !m.h.name.empty() && !m.a.name.empty()) out.push_back(m);
        } catch (...) {}
        return true;
    } catch (...) { return false; }
}
static vector<Match> all;                  // everything of the days around today, the earliest first
static std::map<wstring, ULONGLONG> due;   // when this league is to be asked again
static bool asking = false;
static int failed = 0;
static wstring file_() { return data_dir() + L"\\matches.txt"; }
static string text_of(const vector<Match>& v) {
    wstring o;
    for (auto& m : v) {
        o += m.id + L"|" + m.league + fmt(L"|%lld|%d|", m.at, m.state) + (m.word.empty() ? L"-" : m.word);
        for (auto* s : {&m.h, &m.a}) o += fmt(L"|%d|", s->id) + s->name + L"|" + (s->abb.empty() ? L"-" : s->abb) + fmt(L"|%d|%d|%06x", s->score, s->pens, s->col);
        o += L"\n";
    }
    return utf8(o);
}
static vector<Match> parse(const string& s) {
    vector<Match> v;
    for (auto& raw : split(wide(s), L'\n')) {
        auto f = split(trim(raw), L'|');
        if (f.size() != 17) continue;
        Match m{f[0], f[1], f[4] == L"-" ? L"" : f[4], _wtoi64(f[2].c_str()), std::clamp(_wtoi(f[3].c_str()), 0, 2)};
        int i = 5;
        for (auto* d : {&m.h, &m.a}) *d = {_wtoi(f[i].c_str()), f[i + 1], f[i + 2] == L"-" ? L"" : f[i + 2], _wtoi(f[i + 3].c_str()), _wtoi(f[i + 4].c_str()), (unsigned)wcstoul(f[i + 5].c_str(), nullptr, 16) & 0xffffff}, i += 6;
        v.push_back(m);
    }
    return v;
}
static wstring word_of(const Match& m) {
    if (m.word == L"off") return T(L"Not played", L"تأجلت");
    if (m.state == 2) return m.word == L"FT-Pens" || m.h.pens >= 0 ? T(L"After penalties", L"بضربات الترجيح") : m.word == L"AET" ? T(L"After extra time", L"بعد الأشواط الإضافية") : T(L"Over", L"انتهت");
    if (m.word == L"HT") return T(L"Half time", L"بين الشوطين");
    return m.word.empty() ? T(L"Now", L"هسا") : L"\u2066" + m.word + L"\u2069";
}
static wstring score_of(const Match& m) { return ar ? fmt(L"%d - %d", m.a.score, m.h.score) : fmt(L"%d - %d", m.h.score, m.a.score); } // written beside the names, from left to right
static wstring line_of(const Match& m) { // "Real Madrid 2 - 1 Barcelona"
    return ar ? L"\u2068" + team_name(m.h) + fmt(L"\u2069 %d - %d \u2068", m.h.score, m.a.score) + team_name(m.a) + L"\u2069" : team_name(m.h) + fmt(L" %d - %d ", m.h.score, m.a.score) + team_name(m.a);
}
static void news(const Match& was, const Match& m) { // what has happened since the last time
    if (!mine(m) || demo) return;
    int g = m.h.score + m.a.score - was.h.score - was.a.score;
    bool over = was.state == 1 && m.state == 2;
    wstring line = line_of(m);
    const wchar_t* emo = L"\u26BD";
    wstring t, sub = line;
    if (g > 0 && m.state && cfg.b("match.goal", true)) {
        const Side& s = m.h.score > was.h.score ? m.h : m.a;
        t = m.h.score > was.h.score && m.a.score > was.a.score ? wstring(T(L"Goals!", L"أهداف!")) : fmt(T(L"Goal for %s", L"جول لـ \u2068%s\u2069!"), team_name(s).c_str()), sub = line + L"  ·  " + word_of(m);
    } else if (over && cfg.b("match.goal", true)) t = T(L"The match is over", L"خلصت المباراة"), emo = L"\U0001F3C1";
    else return;
    note_ask({emo, 0, t, sub}, 9000, {}, [] { note_drop(), match_open(); });
}
static void touch_all_() { extern void match_touch(); match_touch(), side_touch("side.match"), settings_touch(); }
static void take(const wstring& league, const vector<Match>& v, bool whole) { // whole: all of its days, not only today
    for (auto& m : v) {
        auto i = std::find_if(all.begin(), all.end(), [&](auto& x) { return x.id == m.id; });
        if (i != all.end() && i->state < 2) { Match was = *i; *i = m; if (was.state || m.state == 1) news(was, m); }
        else if (i != all.end()) *i = m;
        else all.push_back(m);
    }
    long long n = now_s();
    std::erase_if(all, [&](auto& m) { return m.at < n - 2 * 86400 || (whole && m.league == league && std::none_of(v.begin(), v.end(), [&](auto& x) { return x.id == m.id; })); });
    std::stable_sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.at < b.at; });
    write_file(file_(), text_of(all));
}
static wstring day_utc(int plus) { time_t t = time(nullptr) + plus * 86400; tm g{}; gmtime_s(&g, &t); return fmt(L"%04d%02d%02d", g.tm_year + 1900, g.tm_mon + 1, g.tm_mday); }
static void ask(const wstring& league, bool whole) {
    asking = true;
    wstring url = L"https://site.web.api.espn.com/apis/v2/scoreboard/header?sport=soccer&league=" + league + L"&dates=" + (whole ? day_utc(-1) + L"-" + day_utc(7) : day_utc(-1) + L"-" + day_utc(0));
    bg([=] {
        vector<Match> v;
        string s = http_get(url, true);
        bool ok = !s.empty() && answer(s, league, v);
        ui([=] {
            asking = false;
            if (!match_wanted()) return;
            ULONGLONG t = GetTickCount64();
            if (!ok) { ++failed, due[league] = t + std::min(60, 2 << std::min(failed, 5)) * 60000ull; return touch_all_(); } // further and further apart
            failed = 0, take(league, v, whole);
            due[league] = t + 4 * 3600000ull, touch_all_();
        });
    });
}
static bool runs(const Match& m, long long n) { return m.state == 1 || (!m.state && m.at <= n + 60 && m.at > n - 3 * 3600); }
void match_tick(bool locked) {
    static unsigned n = 0;
    static bool read_ = false;
    if (++n % 5 || demo || !match_wanted()) return;
    if (!read_) read_ = true, all = parse(read_file(file_())), touch_all_();
    long long now = now_s();
    if (cfg.b("match.soon", true) && !locked && !play.on) for (auto& m : all) { // a quarter of an hour before
        static std::map<wstring, bool> told;
        if (m.state || !mine(m) || m.at - now > 900 || m.at - now < 120 || told[m.id]) continue;
        if (note_busy()) break;
        told[m.id] = true;
        note_ask({L"\u26BD", 0, fmt(T(L"%s against %s", L"\u2068%s\u2069 ضد \u2068%s\u2069"), team_name(m.h).c_str(), team_name(m.a).c_str()), fmt(T(L"In %d min, %s", L"بعد %d دقيقة، %s"), (int)((m.at - now + 30) / 60), league_name(m.league).c_str())}, 8000, {}, [] { note_drop(), match_open(); });
        break;
    }
    if (locked || play.on || asking) return;
#ifdef BARQ_PROF
    if (!cfg.b("test.net", false)) return;
#endif
    ULONGLONG t = GetTickCount64();
    for (auto& l : to_ask()) if (!due.count(l) || t >= due[l]) return ask(l, true); // one after the other, a few times a day
    static ULONGLONG last = 0;
    if (t - last < 60000 || failed) return;
    vector<wstring> live; // and once a minute what is played right now
    for (auto& m : all) if (wanted(m) && runs(m, now) && std::find(live.begin(), live.end(), m.league) == live.end()) live.push_back(m.league);
    static size_t turn = 0;
    if (!live.empty()) last = t - 60000 + 60000 / std::min<size_t>(live.size(), 3), ask(live[turn++ % live.size()], false);
}
void match_changed(const string& k) {
    if (k.empty() || k == "match.teams" || k == "match.leagues" || k == "match.on") {
        if (!match_wanted()) { if (!k.empty() && !all.empty()) all.clear(), due.clear(), DeleteFileW(file_().c_str()); }
        else for (auto& l : to_ask()) if (!due.count(l)) due[l] = 0;
    }
    if (k.empty() || k.rfind("match.", 0) == 0) touch_all_();
}

// ================================================================ how it looks
static void samples() {
    if (!demo || !all.empty()) return;
    long long n = now_s();
    auto side = [](int id, int score, unsigned col) { Side s{id, L"", L"", score, -1, col}; for (auto& t : teams) if (t.id == id) s.name = t.en; return s; };
    all = {{L"1", L"esp.1", L"61'", n - 4000, 1, side(86, 2, 0xffffff), side(83, 1, 0x990000)}, {L"2", L"eng.1", L"", n + 5400, 0, side(364, 0, 0xd11317), side(382, 0, 0x99c5ea)}, {L"3", L"ksa.1", L"FT", n - 14000, 2, side(929, 3, 0x1c31ce), side(817, 2, 0xf7f316)}, {L"4", L"afc.asian.cup", L"", n + 30 * 3600, 0, side(2917, 0, 0xe70000), side(655, 0, 0x0b7a43)}, {L"5", L"uefa.champions", L"", n + 54 * 3600, 0, side(132, 0, 0xdc052d), side(160, 0, 0x011f68)}};
}
static SYSTEMTIME local_of(long long t) { SYSTEMTIME s{}; tm l{}; time_t v = (time_t)t; if (!localtime_s(&l, &v)) s.wYear = (WORD)(l.tm_year + 1900), s.wMonth = (WORD)(l.tm_mon + 1), s.wDay = (WORD)l.tm_mday, s.wDayOfWeek = (WORD)l.tm_wday, s.wHour = (WORD)l.tm_hour, s.wMinute = (WORD)l.tm_min; return s; }
static int day_off(long long t) { // 0 today, 1 tomorrow
    SYSTEMTIME a = local_of(t), b = today();
    for (int i = -3; i < 30; ++i) { SYSTEMTIME c = day_plus(b, i); if (c.wYear == a.wYear && c.wMonth == a.wMonth && c.wDay == a.wDay) return i; }
    return 99;
}
static wstring day_word(long long t) {
    int d = day_off(t);
    if (d >= -1 && d <= 1) return d < 0 ? T(L"Yesterday", L"مبارح") : d ? T(L"Tomorrow", L"بكرا") : T(L"Today", L"اليوم");
    SYSTEMTIME s = local_of(t);
    wchar_t b[64]{};
    GetDateFormatEx(ar ? L"ar-JO" : L"en-GB", 0, &s, ar ? L"dddd، d MMMM" : L"dddd, d MMMM", b, 64, nullptr);
    return b;
}
static wstring hour_of(long long t) { SYSTEMTIME s = local_of(t); return clock_text(s.wHour * 60 + s.wMinute); }
static void shirt(Surface& u, float cx, float cy, float r, const Side& s, int align) { // its colour, with its first letters: no crests, they belong to the clubs
    Col c = rgb(s.col);
    float lum = c.r * .3f + c.g * .59f + c.b * .11f;
    Rc q{cx - r, cy - r, 2 * r, 2 * r};
    u.fill(q, r, c);
    if (th.light ? lum > .85f : lum < .1f) u.stroke(q, r, fade(th.text, .3f), 1);
    wstring n = team_name(s);
    if (ar && n.rfind(L"ال", 0) == 0 && n.size() > 4) n = n.substr(2);
    if (!ar && n.rfind(L"Al ", 0) == 0) n = n.substr(3);
    u.text(n.substr(0, 1), {q.x, q.y, q.w, q.h - 1}, r * .95f, lum > .55f ? rgb(0x14161c) : rgb(0xffffff), CENTER, 750);
    (void)align;
}
static void row_(Surface& u, Rc r, const Match& m, bool day) { // home, the middle, away
    bool big = r.h > 50;
    float mid = big ? 118.f : 92.f, sz = big ? 15.f : 13.5f, rad = big ? 13.f : 10.f;
    Rc c{r.cx() - mid / 2, r.y, mid, r.h};
    bool hw = m.state == 2 && m.h.score > m.a.score, aw = m.state == 2 && m.a.score > m.h.score;
    shirt(u, c.x - rad - 6, r.cy(), rad, m.h, LEFT), shirt(u, c.r() + rad + 6, r.cy(), rad, m.a, LEFT);
    u.text(team_name(m.h), {r.x + 8, r.y, c.x - 2 * rad - 22 - r.x, r.h - 1}, sz, aw ? th.dim : th.text, RIGHT, follows(m.h.id) ? 750 : 550);
    u.text(team_name(m.a), {c.r() + 2 * rad + 14, r.y, r.r() - c.r() - 2 * rad - 22, r.h - 1}, sz, hw ? th.dim : th.text, LEFT, follows(m.a.id) ? 750 : 550);
    bool off = m.word == L"off";
    wstring top = m.state && !off ? score_of(m) : hour_of(m.at), low = m.state ? word_of(m) : day ? day_word(m.at) : league_name(m.league);
    if (m.state == 2 && m.h.pens >= 0) low += ar ? fmt(L" \u200E%d-%d", m.a.pens, m.h.pens) : fmt(L" %d-%d", m.h.pens, m.a.pens);
    u.text(L"\u200E" + top, {c.x, r.cy() - (big ? 22 : 17), c.w, big ? 26.f : 20.f}, m.state ? big ? 20.f : 16.f : big ? 17.f : 14.f, m.state == 1 ? th.accent : th.text, CENTER, 750);
    u.text(low, {c.x - 8, r.cy() + (big ? 4 : 2), c.w + 16, 17}, big ? 11.5f : 10.5f, m.state == 1 ? th.accent : th.dim, CENTER, m.state == 1 ? 650 : 500);
}
static vector<const Match*> now_list(size_t n) { // what matters most: played now, today, then the next ones
    vector<const Match*> v;
    long long t = now_s();
    for (auto& m : all) if (demo || wanted(m)) if (m.state == 1 || m.at > t - 20 * 3600) v.push_back(&m);
    std::stable_sort(v.begin(), v.end(), [&](auto* a, auto* b) { auto k = [&](const Match* m) { return m->state == 1 ? mine(*m) ? 0 : 1 : day_off(m->at) == 0 ? 2 : m->at > t ? 3 : 4; }; return k(a) < k(b); });
    if (v.size() > n) v.resize(n);
    return v;
}
void match_paint(Surface& u, Rc r, bool) { // a part of the board
    samples();
    u.emoji(L"\u26BD", {r.x + 20, r.y + 16, 26, 26}, 17), u.text(T(L"Football", L"المباريات"), {r.x + 54, r.y + 16, r.w - 80, 26}, 17, th.text, LEFT, 700);
    if (!demo && !match_wanted()) {
        u.text(T(L"Choose your teams, and their matches are here", L"اختار فرقك وبتطلع مبارياتهم هون"), {r.x + 20, r.y + 50, r.w - 40, r.h - 110}, 14, th.dim, CENTER, 500, TF_WRAP);
        u.button(id("mapick"), {r.cx() - 80, r.b() - 54, 160, 36}, 0, T(L"Choose teams", L"اختار الفرق"), [] { settings_open(L"day:match"); }, true);
        return;
    }
    size_t room = (size_t)std::max(1.f, (r.h - 58) / 56);
    auto v = now_list(room);
    float h = std::min(70.f, (r.h - 62) / std::max<size_t>(1, v.size()));
    for (size_t i = 0; i < v.size(); ++i) row_(u, {r.x + 14, r.y + 50 + i * h, r.w - 28, h - 4}, *v[i], day_off(v[i]->at) != 0);
    if (v.empty()) u.text(failed ? T(L"The site does not answer. Barq asks again later.", L"الموقع ما بيرد. برق بيرجع يسأله بعد شوي.") : asking || due.empty() ? T(L"Looking...", L"بشوف...") : T(L"No matches in the next days", L"ما في مباريات بهاليومين"), {r.x + 20, r.y + 50, r.w - 40, r.h - 70}, 14, th.dim, CENTER, 500, TF_WRAP);
    u.hit(id("maopen"), {r.x + 10, r.y + 48, r.w - 20, r.h - 58}, [](const Ev&) { match_open(); });
}
wstring match_short() { // for the small one
    if (cfg.b("match.isl", true) && match_wanted()) for (auto& m : all) if (m.state == 1 && mine(m)) return fmt(ar ? L"\u200E%d - %d" : L"%d - %d", m.h.score, m.a.score);
    return L"";
}
wstring match_line() { // for the resting island
    if (!cfg.b("match.isl", true) || !match_wanted()) return L"";
    for (auto& m : all) if (m.state == 1 && mine(m)) {
        auto shorter = [](const Side& s) { wstring n = team_name(s); return n.size() > 14 && !s.abb.empty() && !ar ? s.abb : n.size() > 14 ? n.substr(0, 13) + L"…" : n; };
        return ar ? L"\u2068" + shorter(m.h) + fmt(L"\u2069 %d - %d \u2068", m.h.score, m.a.score) + shorter(m.a) + L"\u2069" : shorter(m.h) + fmt(L" %d - %d ", m.h.score, m.a.score) + shorter(m.a);
    }
    return L"";
}

// ================================================================ the window
namespace {
struct MatchWin : WinFrame {
    MatchWin() : WinFrame(0xE805, T(L"Football", L"المباريات")) {}
    void closed() override;
    void paint() override {
        samples();
        Rc r = frame_();
        iconbtn(id("mset"), {r.r() - 64, r.y - 52, 34, 34}, 0xE713, [] { settings_open(L"day:match"); }, T(L"Teams and leagues", L"الفرق والدوريات"), 14);
        Rc l{r.x, r.y, r.w, r.h - 26};
        size_t from = hits.size();
        float at = to(id("y"), scroll, 24), y = l.y - at;
        clip(l);
        int day = -99;
        bool any = false;
        for (auto& m : all) {
            if (!demo && !wanted(m)) continue;
            int d = day_off(m.at);
            if (d != day) { y += any ? 10 : 0, text(day_word(m.at), {l.x + 4, y, l.w, 26}, 14, d == 0 ? th.accent : th.dim, LEFT, 700), y += 30, day = d; }
            Rc q{l.x, y, l.w - 10, 60};
            if (q.b() > l.y && q.y < l.b()) fill(q, 16 * th.radius, mine(m) && !demo ? th.fill2 : th.fill), row_(*this, q, m, false), hit(idw("ma", m.id), q, nullptr, CLICK, league_name(m.league));
            y += 66, any = true;
        }
        most = std::max(0.f, y + at - l.y - l.h), scroll = std::min(scroll, most);
        trim_hits(from, l), unclip(), bar_(l, at);
        if (!any) {
            bool on = match_wanted();
            emoji(L"\u26BD", {l.cx() - 30, l.y + 110, 60, 60}, 40);
            text(!on ? T(L"Choose the teams you follow", L"اختار الفرق اللي بتتابعها") : failed ? T(L"The site does not answer now", L"الموقع ما بيرد هسا") : T(L"No matches in the next days", L"ما في مباريات بهالأيام"), {l.x, l.y + 180, l.w, 30}, 17, th.text, CENTER, 650);
            if (!on) button(id("mago"), {l.cx() - 90, l.y + 224, 180, 40}, 0, T(L"Choose teams", L"اختار الفرق"), [] { settings_open(L"day:match"); }, true);
        }
        text(T(L"From espn.com, without any promise: now and then a match is missing or late.", L"من espn.com وبدون ضمان: ممكن مرات تنقص مباراة أو تتأخر النتيجة."), {r.x + 4, r.b() - 18, r.w - 8, 18}, 11.5f, th.dim);
    }
};
}
static MatchWin* win = nullptr;
void MatchWin::closed() { dead = true; if (win == this) win = nullptr; }
void match_touch() { if (win) win->touch(); }
void match_open() {
    if (!win) win = new MatchWin, win->start(680, 640, T(L"Football", L"المباريات"));
    win->show(true), activate(win->h);
}
void match_end() {}
static void flip(const char* k, const wstring& id_) {
    auto v = cfg.list(k, L"");
    auto i = std::find(v.begin(), v.end(), id_);
    if (i != v.end()) v.erase(i); else v.push_back(id_);
    cfg.setlist(k, v);
}
static void chips_(Surface& u, Rows& s, const vector<std::pair<wstring, wstring>>& v, const char* k) { // those that are chosen are filled
    auto on = cfg.list(k, L"");
    float cx = s.x;
    for (auto& [i, n] : v) {
        float w = u.tw(n, 13, 600) + 30;
        if (cx + w > s.x + s.w) cx = s.x, s.y += 40;
        Rc r{cx, s.y, w, 34};
        uint64_t q = idw(k, i);
        bool yes = std::find(on.begin(), on.end(), i) != on.end();
        if (row_heard) row_heard(LK_BUTTON, n, L"", r);
        u.fill(r, 17 * th.radius, yes ? th.accent : mix(th.fill, th.fill2, u.hov(q)));
        u.text(n, {r.x, r.y, r.w, r.h - 1}, 13, yes ? th.on_accent : th.text, CENTER, 600);
        u.hit(q, r, [k, i](const Ev&) { flip(k, i); });
        cx += w + 8;
    }
    s.y += 46;
}
void match_rows(Surface& u, Rows& s) {
    s.head(T(L"Football", L"المباريات"));
    u.text(T(L"Touch the teams you follow. Their matches are on the board and in Start, and the island shows the score while they play.", L"اكبس على الفرق اللي بتتابعها. مبارياتهم بتطلع عاللوحة وبقائمة ابدأ، والجزيرة بتعرض النتيجة وهمّ بيلعبوا."), {s.x + 4, s.y, s.w - 8, 42}, 12.5f, th.dim, LEFT, 400, TF_WRAP), s.y += 46;
    vector<std::pair<wstring, wstring>> t, l;
    for (auto& x : teams) t.push_back({std::to_wstring(x.id), T(x.en, x.arb)});
    chips_(u, s, t, "match.teams");
    u.text(T(L"And every match of", L"وكل مباريات"), {s.x + 4, s.y, s.w, 24}, 13, th.dim, LEFT, 650), s.y += 28;
    for (auto& x : leagues) l.push_back({x.id, T(x.en, x.arb)});
    chips_(u, s, l, "match.leagues");
    if (demo || match_wanted()) {
        s.sw(T(L"Tell me about goals", L"خبّرني لما يجي جول"), T(L"And when the match of one of my teams is over", L"ولما تخلص مباراة واحد من فرقي"), "match.goal", true);
        s.sw(T(L"A quarter of an hour before", L"ذكّرني قبل بربع ساعة"), T(L"When one of my teams is about to play", L"لما يكون واحد من فرقي رح يلعب"), "match.soon", true);
        s.sw(T(L"The score in the island", L"النتيجة بالجزيرة"), T(L"In place of the date, while one of my teams plays", L"مكان التاريخ، طول ما واحد من فرقي بيلعب"), "match.isl", true);
        u.button(id("maoo"), {s.x, s.y + 4, 220, 38}, 0xE805, T(L"Show the matches", L"ورجيني المباريات"), match_open), s.y += 54;
    }
    u.text(T(L"Asks espn.com for the leagues of your teams a few times a day, and once a minute while they play. Free and without an account, but nobody promises that it stays. The Jordanian league is not there.", L"بيسأل espn.com عن دوريات فرقك كم مرة باليوم، ومرة بالدقيقة وهمّ بيلعبوا. ببلاش وبدون حساب، بس ما في ضمان إنه يضل. والدوري الأردني مش موجود عندهم."), {s.x + 4, s.y, s.w - 8, 42}, 12, th.dim, LEFT, 400, TF_WRAP), s.y += 50;
}

bool selftest_match() {
    string s = R"({"sports":[{"leagues":[{"events":[
{"id":"1","date":"2027-01-01T16:30:00Z","status":"in","fullStatus":{"type":{"name":"STATUS_SECOND_HALF","state":"in","shortDetail":"61'"}},"competitors":[{"id":"929","homeAway":"away","displayName":"Al Hilal","abbreviation":"HIL","score":"1","color":"1c31ce"},{"id":"817","homeAway":"home","displayName":"Al Na|ssr","score":"0","color":"f7f316"}]},
{"id":"2","date":"2027-01-02T12:50:00Z","status":"pre","competitors":[{"id":"1","homeAway":"home","displayName":"A"},{"id":"2","homeAway":"away","displayName":"B"}]},
{"id":"3","date":"rubbish","competitors":[]},{"id":"4"}]}]}]})";
    vector<Match> v;
    bool ok = answer(s, L"ksa.1", v) && v.size() == 2 && v[0].state == 1 && v[0].word == L"61'" && v[0].a.score == 1 && v[0].h.name == L"Al Nassr" && v[0].a.col == 0x1c31ce && v[0].at == 1798821000 && !v[1].state;
    auto b = parse(text_of(v));
    ok &= b.size() == 2 && b[0].h.id == 817 && b[0].a.abb == L"HIL" && b[1].h.abb.empty() && b[0].word == L"61'" && b[0].a.pens == -1;
    vector<Match> none;
    ok &= !answer("{\"code\":400}", L"x", none) && !answer("<html>", L"x", none) && answer("{\"sports\":[{\"leagues\":[]}]}", L"x", none) && none.empty();
    for (auto& a : teams) { int n = 0; for (auto& c : teams) n += a.id == c.id; for (auto& [i, w] : others) n += i == a.id; ok &= n == 1; }
    return ok;
}
#ifdef BARQ_PROF
void test_match(int l) { // 0 the window; 1 somebody plays now; 2 a goal; 3 over
    if (!l) return match_open();
    string f = utf8(fmt(L"1|ksa.1|%lld|%d|%s|817|Al Nassr|NSR|%d|-1|f7f316|929|Al Hilal|HIL|1|-1|1c31ce\n", now_s() - 4000, l == 3 ? 2 : 1, l == 3 ? L"FT" : L"61'", l > 1 ? 1 : 0));
    take(L"ksa.1", parse(f), true), touch_all_(), island_touch();
}
#endif
