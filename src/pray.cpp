// Prayer times, the Hijri date, words of remembrance, days that are coming, and the colours of
// the sky. All of it is worked out here from the place of the town: no service is asked.
#include "core.h"

// ================================================================ the sun
static double fix(double a, double b) { a = std::fmod(a, b); return a < 0 ? a + b : a; }
static double sind(double d) { return std::sin(d * 3.14159265358979323846 / 180); }
static double cosd(double d) { return std::cos(d * 3.14159265358979323846 / 180); }
static double deg(double r) { return r * 180 / 3.14159265358979323846; }
struct Sun { double decl, eqt; };
static Sun sun_at(double jd) { // the short formulas of the Astronomical Almanac, good to a few seconds
    double d = jd - 2451545, g = fix(357.529 + .98560028 * d, 360), q = fix(280.459 + .98564736 * d, 360);
    double l = fix(q + 1.915 * sind(g) + .020 * sind(2 * g), 360), e = 23.439 - .00000036 * d;
    double ra = fix(deg(std::atan2(cosd(e) * sind(l), cosd(l))) / 15, 24), t = q / 15 - ra;
    return {deg(std::asin(sind(e) * sind(l))), t > 12 ? t - 24 : t < -12 ? t + 24 : t};
}
static double julian(int y, int m, int d) {
    if (m <= 2) --y, m += 12;
    double a = std::floor(y / 100.);
    return std::floor(365.25 * (y + 4716)) + std::floor(30.6001 * (m + 1)) + d + 2 - a + std::floor(a / 4) - 1524.5;
}

const vector<Method> pray_methods = {
    {L"jordan", L"Jordan, Ministry of Awqaf", L"الأردن، وزارة الأوقاف", 18, 18, 0, 5},
    {L"makkah", L"Umm al-Qura, Makkah", L"أم القرى، مكة", 18.5, 0, 90, 0},
    {L"egypt", L"Egypt, Survey Authority", L"مصر، هيئة المساحة", 19.5, 17.5, 0, 0},
    {L"mwl", L"Muslim World League", L"رابطة العالم الإسلامي", 18, 17, 0, 0},
    {L"gulf", L"Gulf", L"الخليج", 19.5, 0, 90, 0},
    {L"kuwait", L"Kuwait", L"الكويت", 18, 17.5, 0, 0},
    {L"qatar", L"Qatar", L"قطر", 18, 0, 90, 0},
    {L"turkey", L"Turkey", L"تركيا", 18, 17, 0, 0},
    {L"morocco", L"Morocco", L"المغرب", 19, 17, 0, 0},
    {L"algeria", L"Algeria", L"الجزائر", 18, 17, 0, 0},
    {L"tunisia", L"Tunisia", L"تونس", 18, 18, 0, 0},
    {L"karachi", L"Karachi", L"كراتشي", 18, 18, 0, 0},
    {L"singapore", L"South East Asia", L"جنوب شرق آسيا", 20, 18, 0, 0},
    {L"isna", L"North America (ISNA)", L"أمريكا الشمالية (ISNA)", 15, 15, 0, 0},
    {L"france", L"France", L"فرنسا", 12, 12, 0, 0},
};
static const wstring& zone_name() {
    static wstring n = [] { DYNAMIC_TIME_ZONE_INFORMATION z{}; GetDynamicTimeZoneInformation(&z); return wstring(z.TimeZoneKeyName); }();
    return n;
}
static const wchar_t* zone_method() { // what people around here go by
    static const std::pair<const wchar_t*, const wchar_t*> z[] = {
        {L"Jordan Standard Time", L"jordan"}, {L"Arab Standard Time", L"makkah"}, {L"Egypt Standard Time", L"egypt"}, {L"Sudan Standard Time", L"egypt"}, {L"Libya Standard Time", L"egypt"},
        {L"Arabian Standard Time", L"gulf"}, {L"Arabic Standard Time", L"mwl"}, {L"Syria Standard Time", L"mwl"}, {L"Middle East Standard Time", L"mwl"}, {L"West Bank Standard Time", L"mwl"},
        {L"Turkey Standard Time", L"turkey"}, {L"Morocco Standard Time", L"morocco"}, {L"W. Central Africa Standard Time", L"algeria"},
        {L"Pakistan Standard Time", L"karachi"}, {L"Bangladesh Standard Time", L"karachi"}, {L"Afghanistan Standard Time", L"karachi"}};
    for (auto& [a, b] : z) if (zone_name() == a) return b;
    return nullptr;
}
bool pray_home() { return demo || ar || zone_method(); } // on from the start only where most people will want it
bool pray_ready() { return demo || cfg.v.count("weather.lat") || zone_name() == L"Jordan Standard Time"; } // without a town the times would be wrong

// Minutes after midnight: Fajr, sunrise, Dhuhr, Asr, Maghrib, Isha.
void pray_calc(int y, int m, int d, double lat, double lon, double zone, const Method& k, bool hanafi, bool ramadan, int out[6]) {
    double jd = julian(y, m, d) - lon / 360, day = 12;
    auto noon = [&](double t) { return fix(12 - sun_at(jd + t / 24).eqt, 24); };
    auto at = [&](double angle, double t, int side) {
        double dec = sun_at(jd + t / 24).decl, c = (-sind(angle) - sind(dec) * sind(lat)) / (cosd(dec) * cosd(lat));
        return noon(t) + side * deg(std::acos(c)) / 15; // not a number where the sun never gets that low
    };
    auto asr = [&](double t) {
        double dec = sun_at(jd + t / 24).decl;
        return at(-deg(std::atan(1 / ((hanafi ? 2 : 1) + std::tan(std::abs(lat - dec) * 3.14159265358979323846 / 180)))), t, 1);
    };
    double rise = at(.833, 6, -1), set = at(.833, 18, 1);
    if (std::isnan(rise) || std::isnan(set)) rise = 6, set = 18;
    double f = at(k.fajr, 5, -1), i = k.isha > 0 ? at(k.isha, 18, 1) : set + (ramadan && !wcscmp(k.id, L"makkah") ? 120 : k.isha_min) / 60.;
    double night = 24 - (set - rise); // far north the twilight can last all night: then a share of the night counts
    if (std::isnan(f) || (lat > 48 && rise - f > night * k.fajr / 60)) f = rise - night * k.fajr / 60;
    if (std::isnan(i) || (lat > 48 && k.isha > 0 && i - set > night * k.isha / 60)) i = set + night * k.isha / 60;
    double v[6] = {f, rise, noon(day), asr(13), set + k.maghrib_min / 60., i};
    for (int n = 0; n < 6; ++n) out[n] = (int)std::floor((v[n] + zone - lon / 15) * 60 + .5);
}

// ================================================================ today
#ifdef BARQ_PROF
int test_sec = -1; // for tests: this second of the day
int test_day = 0;  // and this day, 20270208
#endif
SYSTEMTIME today() {
    if (demo) return {2027, 1, 4, 14, 9, 41};
    SYSTEMTIME t;
    GetLocalTime(&t);
#ifdef BARQ_PROF
    SYSTEMTIME n;
    if (test_day) t = day_plus({(WORD)(test_day / 10000), (WORD)(test_day / 100 % 100), 0, (WORD)(test_day % 100), 12}, 0), GetLocalTime(&n), t.wHour = n.wHour, t.wMinute = n.wMinute, t.wSecond = n.wSecond;
    if (test_sec >= 0) t.wHour = (WORD)(test_sec / 3600), t.wMinute = (WORD)(test_sec / 60 % 60), t.wSecond = (WORD)(test_sec % 60);
#endif
    return t;
}
SYSTEMTIME day_plus(SYSTEMTIME t, int days) {
    FILETIME f;
    t.wHour = 12, t.wMinute = t.wSecond = t.wMilliseconds = 0;
    SystemTimeToFileTime(&t, &f);
    ULONGLONG n = ((ULONGLONG)f.dwHighDateTime << 32 | f.dwLowDateTime) + days * 864000000000ll;
    f = {(DWORD)n, (DWORD)(n >> 32)};
    FileTimeToSystemTime(&f, &t);
    return t;
}
static int day_key(const SYSTEMTIME& t) { return t.wYear * 10000 + t.wMonth * 100 + t.wDay; }
static double zone_of(const SYSTEMTIME& t) { // hours from UTC on that day, summer time included
    if (demo) return 3;
    SYSTEMTIME l = t, u;
    l.wHour = 12, l.wMinute = l.wSecond = l.wMilliseconds = 0;
    FILETIME a, b;
    if (!TzSpecificLocalTimeToSystemTime(nullptr, &l, &u) || !SystemTimeToFileTime(&l, &a) || !SystemTimeToFileTime(&u, &b)) return 0;
    return (double)((LONGLONG)((ULONGLONG)a.dwHighDateTime << 32 | a.dwLowDateTime) - (LONGLONG)((ULONGLONG)b.dwHighDateTime << 32 | b.dwLowDateTime)) / 36e9;
}
const Method& pray_method() {
    wstring want = cfg.s("pray.method", L"auto");
    if (want == L"auto") want = demo ? L"jordan" : zone_method() ? zone_method() : L"mwl";
    for (auto& m : pray_methods) if (want == m.id) return m;
    return pray_methods[3];
}
static const char* fix_key[] = {"pray.fix0", "pray.fix1", "pray.fix2", "pray.fix3", "pray.fix4", "pray.fix5"};
static void times_of(const SYSTEMTIME& t, int out[6]) {
    pray_calc(t.wYear, t.wMonth, t.wDay, cfg.f("weather.lat", 31.955f), cfg.f("weather.lon", 35.945f), zone_of(t), pray_method(), cfg.b("pray.hanafi", false), hijri_of(t).m == 9, out);
    for (int n = 0; n < 6; ++n) out[n] += (int)cfg.f(fix_key[n], 0);
}
// The iqamah: every mosque has its own habit, so these are only a start.
static const char* iq_key[] = {"iqama.0", "iqama.1", "iqama.2", "iqama.3", "iqama.4", "iqama.5", "iqama.6"};
int iqama_min(int n, bool friday) {
    static const int usual[] = {20, 0, 15, 15, 10, 15, 30}; // the last one on Fridays, after the sermon
    if (n == 2 && friday) n = 6;
    return n == 1 || !cfg.b("iqama.on", true) ? 0 : (int)cfg.f(iq_key[n], (float)usual[n]);
}
int iqama_at(const PrayNow& p, int n) {
    SYSTEMTIME t = today();
    int i = iqama_min(n, t.wDayOfWeek == 5);
    return i > 0 ? p.m[n] + i : -1;
}
static int adhan_min() { return (int)cfg.f("pray.adhan", 4); }
struct Stage { int n = -1, what = 0, left = 0; float part = 0; };
static Stage stage_at(int sec, const int at[6], const int iq[6], int adhan) {
    for (int n : {5, 4, 3, 2, 0}) { // the last one that has begun
        int a = at[n] * 60, i = a + iq[n] * 60, e = a + adhan * 60;
        if (sec < a) continue;
        if (iq[n]) e = std::min(e, i);
        float part = std::clamp((float)(sec - a) / std::max(1, (iq[n] ? i : e) - a), 0.f, 1.f);
        if (sec < e) return {n, 1, (iq[n] ? i : e) - sec, part};
        if (sec < i) return {n, 2, i - sec, part};
        if (iq[n] && sec < i + 180) return {n, 3, 0, 1};
        break;
    }
    return {};
}
// What has to be said now about one prayer, or -1. Every word is said once.
static int word_at(int sec, int at, int iq, int before, int adhan, int near_, unsigned& said) {
    int a = at * 60, i = a + iq * 60;
    struct { int what, when, wait; bool on; } w[] = {{SAY_IQAMA, i, 90, iq > 0}, {SAY_NEAR, i - near_ * 60, 60, iq > 0 && near_ > 0 && near_ < iq - adhan}, {SAY_TOGO, a + adhan * 60, 60, iq > adhan},
        {SAY_ADHAN, a, 90, true}, {SAY_SOON, a - before * 60, 60, before > 0}};
    for (auto& x : w) if (x.on && sec >= x.when && sec < x.when + x.wait) return said >> x.what & 1 ? -1 : (said |= 1u << x.what, x.what);
    return -1;
}
static int seen_day; // 0: work it out again
void pray_reset() { seen_day = 0; }
PrayNow pray_now() {
    static int now_[6], next_[6];
    SYSTEMTIME t = today();
    if (int k = day_key(t); k != seen_day) seen_day = k, times_of(t, now_), times_of(day_plus(t, 1), next_);
    PrayNow p;
    std::copy(now_, now_ + 6, p.m);
    int sec = t.wHour * 3600 + t.wMinute * 60 + t.wSecond, before = next_[5] * 60 - 172800;
    p.next = -1;
    for (int n : {0, 2, 3, 4, 5}) {
        if (now_[n] * 60 > sec) { p.next = n, p.left = now_[n] * 60 - sec, p.part = (float)(sec - before) / std::max(1, now_[n] * 60 - before); break; }
        before = now_[n] * 60;
    }
    if (p.next < 0) p.next = 0, p.left = 86400 - sec + next_[0] * 60, p.part = (float)(sec - before) / std::max(1, 86400 + next_[0] * 60 - before), p.m[0] = next_[0];
    p.part = std::clamp(p.part, 0.f, 1.f);
    int iq[6];
    for (int n = 0; n < 6; ++n) iq[n] = iqama_min(n, t.wDayOfWeek == 5);
    Stage s = stage_at(sec, now_, iq, adhan_min());
    p.stage = s.what, p.cur = s.n, p.togo = s.left, p.done = s.part;
    return p;
}
wstring pray_words(const PrayNow& p, bool seconds) {
    if (p.stage == 1) return T(L"time for the call", L"حان وقت الأذان");
    if (p.stage == 2) return T(L"iqamah in ", L"باقي للإقامة ") + (seconds ? mmss(p.togo) : span_text(p.togo));
    if (p.stage == 3) return T(L"iqamah now", L"حان وقت الإقامة");
    return left_text(p.left);
}
bool pray_watch(PrayNow& p) {
    if (demo || !cfg.b("pray.isl", true) || !cfg.b("pray.on", pray_home()) || !pray_ready()) return false;
    p = pray_now();
    int before = (int)cfg.f("pray.before", 10);
    return p.stage || p.left <= (before > 0 ? before : 10) * 60;
}
const wchar_t* pray_name(int n, bool today_) {
    static const wchar_t *en[] = {L"Fajr", L"Sunrise", L"Dhuhr", L"Asr", L"Maghrib", L"Isha"}, *a[] = {L"الفجر", L"الشروق", L"الظهر", L"العصر", L"المغرب", L"العشاء"};
    if (n == 2 && today_ && today().wDayOfWeek == 5) return T(L"Jumu'ah", L"الجمعة");
    return T(en[n], a[n]);
}
wstring span_text(int sec) { // "1 h 12 min"
    int m = (sec + 59) / 60;
    if (m >= 60 && m % 60 == 0) return fmt(T(L"%d h", L"%d س"), m / 60);
    return m >= 60 ? fmt(T(L"%d h %d min", L"%d س %d د"), m / 60, m % 60) : fmt(T(L"%d min", L"%d د"), m);
}
wstring left_text(int sec) { return T(L"in ", L"بعد ") + span_text(sec); }
wstring town() { return cfg.s("weather.city", T(L"Amman", L"عمّان")); }

void pray_say(int n, int what, int minutes, bool really) { // minutes: how long until then
    PrayNow p = pray_now();
    wstring name = pray_name(n), t, city = town();
    int iq = iqama_at(p, n);
    wstring at_iq = iq < 0 ? L"" : T(L"iqamah ", L"الإقامة ") + clock_text(iq);
    wstring sub = clock_text(p.m[n]) + L" · " + (what == SAY_ADHAN && iq >= 0 ? at_iq : city.substr(0, city.find(L',')));
    if (what == SAY_SOON) t = fmt(T(L"%s in %d min", L"%s بعد %d د"), name.c_str(), minutes);
    else if (what == SAY_ADHAN) t = fmt(T(L"It is time for %s", L"حان وقت أذان %s"), name.c_str());
    else if (what == SAY_IQAMA) t = fmt(T(L"Iqamah for %s", L"حان وقت إقامة %s"), name.c_str()), sub = clock_text(std::max(0, iq));
    else t = fmt(T(L"Iqamah in %d min", L"باقي للإقامة %d د"), minutes), sub = name + L" · " + at_iq;
    if (what == SAY_ADHAN && n == 4 && iftar_now()) t = T(L"Time for iftar, Maghrib", L"حان وقت الإفطار"), sub = ar ? L"ذهب الظمأ وابتلّت العروق وثبت الأجر إن شاء الله" : sub;
    bool main = what == SAY_ADHAN || what == SAY_IQAMA;
    bool now = !really || cfg.b("mode.pray", true);
    note_say({L"\U0001F54C", 0, t, sub, {0, 0, 0, 0}, now}, what == SAY_ADHAN ? 30000 : main ? 20000 : 10000, true);
    if (cfg.b("pray.game", true) && (now || !hushed())) banner_show(L"\U0001F54C", t, sub, main ? 12000 : 7000, !really);
    if (now || !hushed()) halo(main ? HALO_PRAY : HALO_SOON);
    if (really && what == SAY_ADHAN && cfg.b("pray.pause", true)) media_pause();
}
void pray_tick() {
    static int day = 0;
    static unsigned said[6]{};
    if (demo || !cfg.b("pray.on", pray_home()) || !pray_ready()) return;
    SYSTEMTIME t = today();
    if (int k = day_key(t); k != day) day = k, std::fill(said, said + 6, 0u);
    int sec = t.wHour * 3600 + t.wMinute * 60 + t.wSecond;
    PrayNow p = pray_now();
    auto off = cfg.list("pray.not");
    for (int n : {0, 2, 3, 4, 5}) {
        if (std::find(off.begin(), off.end(), std::to_wstring(n)) != off.end()) continue;
        if (n == 0 && p.next == 0 && sec > 43200) continue; // already that of tomorrow
        int iq = iqama_min(n, t.wDayOfWeek == 5), w = word_at(sec, p.m[n], iq, (int)cfg.f("pray.before", 10), adhan_min(), (int)cfg.f("iqama.near", 5), said[n]);
        if (w >= 0) pray_say(n, w, ((w == SAY_SOON ? p.m[n] : p.m[n] + iq) * 60 - sec + 30) / 60, true);
    }
}

// ================================================================ the Hijri date
Hijri hijri_of(const SYSTEMTIME& g) { // Windows knows the calendar of Umm al-Qura; the moon may be seen a day later
    SYSTEMTIME t = day_plus(g, (int)cfg.f("hijri.shift", 0));
    wchar_t b[32]{};
    Hijri h{1448, 1, 1};
    for (DWORD f : {0ul, (DWORD)DATE_USE_ALT_CALENDAR}) { // the second for Saudi PCs that were set to the western calendar
        if (GetDateFormatEx(L"ar-SA", f, &t, L"yyyy-M-d", b, 32, nullptr)) swscanf_s(b, L"%d-%d-%d", &h.y, &h.m, &h.d);
        if (h.y < 1700) break;
    }
    return h;
}
const wchar_t* hijri_month(int m) {
    static const wchar_t *en[] = {L"Muharram", L"Safar", L"Rabi I", L"Rabi II", L"Jumada I", L"Jumada II", L"Rajab", L"Sha'ban", L"Ramadan", L"Shawwal", L"Dhu al-Qa'dah", L"Dhu al-Hijjah"},
                         *a[] = {L"محرم", L"صفر", L"ربيع الأول", L"ربيع الآخر", L"جمادى الأولى", L"جمادى الآخرة", L"رجب", L"شعبان", L"رمضان", L"شوال", L"ذو القعدة", L"ذو الحجة"};
    return T(en[std::clamp(m, 1, 12) - 1], a[std::clamp(m, 1, 12) - 1]);
}
bool hijri_on() { return cfg.b("hijri.on", pray_home()); }
wstring hijri_text(bool year) {
    Hijri h = hijri_of(today());
    return fmt(L"%d ", h.d) + hijri_month(h.m) + (year ? fmt(L" %d", h.y) : L"");
}

// ================================================================ days that are coming
bool date_read(const wstring& s, SYSTEMTIME& o) { // 5/6/2027, 5-6-2027, 2027-6-5
    int a, b, c;
    wchar_t x, y;
    if (swscanf_s(trim(s).c_str(), L"%d%c%d%c%d", &a, &x, 1, &b, &y, 1, &c) != 5 || x != y || (x != L'/' && x != L'-' && x != L'.')) return false;
    if (a > 31) std::swap(a, c);
    if (c < 100) c += 2000;
    SYSTEMTIME t{(WORD)c, (WORD)b, 0, (WORD)a, 12};
    FILETIME f;
    if (c < 1970 || c > 2200 || !SystemTimeToFileTime(&t, &f)) return false;
    FileTimeToSystemTime(&f, &o);
    return true;
}
vector<Soon> soon_list() {
    static vector<Soon> islam;
    static int for_day = 0;
    SYSTEMTIME t = today();
    int key = day_key(t) * 10 + (int)cfg.f("hijri.shift", 0) + (ar ? 5000 : 0);
    if (key != for_day) {
        for_day = key, islam.clear();
        struct { int m, d; const wchar_t *en, *a; const wchar_t* e; } f[] = {{9, 1, L"Ramadan", L"رمضان", L"\U0001F319"}, {10, 1, L"Eid al-Fitr", L"عيد الفطر", L"\U0001F36C"}, {12, 10, L"Eid al-Adha", L"عيد الأضحى", L"\U0001F411"}};
        for (int n = 0; n < 390 && islam.size() < 3; ++n) {
            SYSTEMTIME x = day_plus(t, n);
            Hijri h = hijri_of(x);
            for (auto& q : f) if (h.m == q.m && h.d == q.d && std::none_of(islam.begin(), islam.end(), [&](auto& i) { return i.name == T(q.en, q.a); })) islam.push_back({T(q.en, q.a), q.e, x, n, fmt(L"@%d", h.m)});
        }
    }
    vector<Soon> v;
    if (cfg.b("soon.islam", pray_home())) v = islam;
    if (demo) v.push_back({T(L"Graduation", L"التخرّج"), L"\U0001F393", day_plus(t, 12), 12});
    for (auto& e : occ_soon(t)) v.push_back(e);
    std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.days < b.days; });
    return v;
}
wstring days_text(int n) {
    if (!ar) return n == 0 ? L"today" : n == 1 ? L"tomorrow" : fmt(L"in %d days", n);
    return n == 0 ? L"اليوم" : n == 1 ? L"بكرة" : n == 2 ? L"بعد يومين" : fmt(n <= 10 ? L"بعد %d أيام" : L"بعد %d يوم", n);
}

// ================================================================ words of remembrance
static const wchar_t* zikr_any[] = {
    L"سبحان الله وبحمده، سبحان الله العظيم",
    L"لا إله إلا الله وحده لا شريك له، له الملك وله الحمد، وهو على كل شيء قدير",
    L"أستغفر الله وأتوب إليه",
    L"اللهم صلِّ وسلِّم على نبينا محمد",
    L"لا حول ولا قوة إلا بالله",
    L"سبحان الله، والحمد لله، ولا إله إلا الله، والله أكبر",
    L"حسبي الله لا إله إلا هو، عليه توكلت وهو رب العرش العظيم",
    L"ربنا آتنا في الدنيا حسنة وفي الآخرة حسنة وقنا عذاب النار",
    L"لا إله إلا أنت سبحانك إني كنت من الظالمين",
};
static const wchar_t* zikr_both[] = { // morning and evening
    L"بسم الله الذي لا يضر مع اسمه شيء في الأرض ولا في السماء وهو السميع العليم",
    L"رضيت بالله ربًّا، وبالإسلام دينًا، وبمحمد ﷺ نبيًّا",
    L"يا حي يا قيوم برحمتك أستغيث، أصلح لي شأني كله، ولا تكلني إلى نفسي طرفة عين",
};
static const wchar_t *zikr_am = L"اللهم بك أصبحنا، وبك أمسينا، وبك نحيا، وبك نموت، وإليك النشور",
                     *zikr_pm = L"اللهم بك أمسينا، وبك أصبحنا، وبك نحيا، وبك نموت، وإليك المصير";
static int zikr_skip = 0;
static int part_of_day() { // 1 morning, 2 evening, 0 in between
    int m[6];
    sun_times(m);
    SYSTEMTIME t = today();
    int n = t.wHour * 60 + t.wMinute;
    return n >= m[0] && n < m[2] ? 1 : n >= m[3] && n < m[5] + 60 ? 2 : 0;
}
void zikr_next() { ++zikr_skip; }
wstring zikr_text(wstring& head) {
    vector<wstring> v;
    int p = part_of_day();
    if (p) v.push_back(p == 1 ? zikr_am : zikr_pm);
    if (p) for (auto* z : zikr_both) v.push_back(z);
    for (auto* z : zikr_any) v.push_back(z);
    for (auto& z : cfg.list("zikr.mine", L"", L'|')) v.push_back(z);
    head = p == 1 ? L"أذكار الصباح" : p == 2 ? L"أذكار المساء" : L"ذكر";
    SYSTEMTIME t = today();
    int turn = (t.wDay * 1440 + t.wHour * 60 + t.wMinute) / std::max(1, (int)cfg.f("zikr.min", 10));
    return v[(size_t)(demo ? 0 : turn + zikr_skip) % v.size()];
}
Beads beads() { // the counter after prayers: 33, 33, 34. Or simply up to 100.
    static const wchar_t* w[] = {L"سبحان الله", L"الحمد لله", L"الله أكبر"};
    int n = demo ? 21 : (int)cfg.f("zikr.n", 0);
    Beads b;
    b.today = demo ? 121 : cfg.s("zikr.day") == std::to_wstring(day_key(today())) ? (int)cfg.f("zikr.all", 0) : 0;
    if (cfg.s("zikr.mode", L"after") == L"free") { b.word = L"تسبيح", b.n = n, b.of = 100, b.step = 0; return b; }
    b.step = n < 33 ? 0 : n < 66 ? 1 : 2;
    b.n = n - b.step * 33, b.of = b.step == 2 ? 34 : 33, b.word = w[b.step];
    return b;
}
void beads_count(int by) { // 0: back to the start
    int n = by ? (int)cfg.f("zikr.n", 0) + by : 0, all = beads().today + by;
    if (n >= 100) n = 0;
    cfg.keep("zikr.n", std::to_wstring(n)), cfg.keep("zikr.all", std::to_wstring(all)), cfg.keep("zikr.day", std::to_wstring(day_key(today())));
}

// ================================================================ the sky decides about light and colour
void sun_times(int m[6]) {
    if (pray_ready()) { auto p = pray_now(); std::copy(p.m, p.m + 6, m); return; }
    static const int plain[] = {300, 390, 720, 930, 1080, 1170};
    std::copy(plain, plain + 6, m);
}
bool day_light() {
    int m[6];
    sun_times(m);
    SYSTEMTIME t = today();
    int n = t.wHour * 60 + t.wMinute;
    return n >= m[1] && n < m[4];
}
Col sky_colour() {
    int m[6];
    sun_times(m);
    SYSTEMTIME t = today();
    float n = t.wHour * 60.f + t.wMinute;
    struct { float at; unsigned c; } k[] = {{0, 0x6a86ff}, {m[0] - 40.f, 0x6a86ff}, {(float)m[0], 0x9a7bff}, {(float)m[1], 0xff9478}, {m[1] + 80.f, 0x58b8ff}, {(float)m[2], 0x3aa5ff}, {(float)m[3], 0x5cc3e8},
        {m[4] - 50.f, 0xffbd55}, {(float)m[4], 0xff7a5e}, {(float)m[5], 0xa471f2}, {m[5] + 90.f, 0x6a86ff}, {3000, 0x6a86ff}};
    for (int i = 1; i < 12; ++i)
        if (n < k[i].at) return mix(rgb(k[i - 1].c), rgb(k[i].c), std::clamp((n - k[i - 1].at) / std::max(1.f, k[i].at - k[i - 1].at), 0.f, 1.f));
    return rgb(0x6a86ff);
}
void sky_tick(bool now) { // once a minute, and when one of the switches changes
    if (demo) return;
    static int n = 0;
    bool turn = false;
    if (cfg.b("look.auto", false)) {
        wstring is = day_light() ? L"day" : L"night";
        if (cfg.s("auto.was") != is) { // only when it turns, so that a choice by hand lasts until then
            cfg.keep("auto.was", is), turn = true;
            if (cfg.b("look.autowin", false) && dark_mode() != (is == L"night")) set_dark_mode(is == L"night");
        }
    } else if (cfg.v.count("auto.was")) cfg.v.erase("auto.was"), turn = true;
    if (turn || now || (cfg.b("look.time", false) && ++n % 5 == 0)) theme_update(), touch_all();
}

// ================================================================ checks
bool selftest_pray() {
    // Amman, checked against api.aladhan.com with the method of the Jordanian ministry; one minute of rounding is allowed.
    struct { int y, m, d; int t[6]; } a[] = {{2026, 12, 30, {369, 456, 759, 923, 1066, 1149}}, {2027, 2, 8, {362, 445, 770, 953, 1101, 1179}}, {2027, 3, 21, {318, 399, 763, 970, 1133, 1210}},
        {2027, 6, 21, {230, 331, 758, 978, 1190, 1285}}, {2027, 9, 22, {303, 384, 749, 957, 1118, 1195}}};
    bool ok = true;
    for (auto& x : a) {
        int o[6];
        pray_calc(x.y, x.m, x.d, 31.955, 35.945, 3, pray_methods[0], false, false, o);
        for (int i = 0; i < 6; ++i) ok &= std::abs(o[i] - x.t[i]) <= 1;
    }
    int n[6]; // Oslo at midsummer: every time exists and they are in order
    pray_calc(2027, 6, 21, 59.91, 10.75, 2, pray_methods[3], false, false, n);
    for (int i = 1; i < 6; ++i) ok &= n[i] > n[i - 1];
    // a whole day, second by second: Asr at 15:23 with the iqamah 15 minutes later, Maghrib 5 minutes, Isha without one
    int at[6] = {369, 456, 759, 923, 1066, 1149}, iq[6] = {20, 0, 15, 15, 5, 0};
    unsigned said[6]{};
    vector<int> heard;
    for (int s = 0; s < 86400; ++s) {
        for (int k : {0, 2, 3, 4, 5}) if (int w = word_at(s, at[k], iq[k], 10, 4, 5, said[k]); w >= 0) heard.push_back(k * 10 + w), ok &= s == (w == SAY_SOON ? at[k] - 10 : w == SAY_ADHAN ? at[k] : w == SAY_TOGO ? at[k] + 4 : w == SAY_NEAR ? at[k] + iq[k] - 5 : at[k] + iq[k]) * 60;
        Stage g = stage_at(s, at, iq, 4);
        int m = s / 60, want = m >= 923 && m < 927 ? 1 : m >= 927 && m < 938 ? 2 : m >= 938 && m < 941 ? 3 : 0;
        if (m > 800 && m < 1060) ok &= g.what == want && (!want || g.n == 3) && (want != 2 || g.left == 938 * 60 - s);
        if (m >= 1149) ok &= g.what == (m < 1153 ? 1 : 0);
    }
    ok &= heard == vector<int>{0, 1, 2, 3, 4, 20, 21, 22, 23, 24, 30, 31, 32, 33, 34, 40, 41, 42, 44, 50, 51};
    return ok;
}
bool selftest_dates() {
    Hijri h = hijri_of({2027, 2, 0, 8}), g = hijri_of({2026, 12, 0, 30});
    SYSTEMTIME d;
    bool ok = h.y == 1448 && h.m == 9 && h.d == 1 && g.m == 7 && g.d == 21;
    ok &= date_read(L"5/6/2027", d) && d.wDay == 5 && d.wMonth == 6 && d.wYear == 2027 && date_read(L"2027-06-05", d) && d.wDay == 5;
    ok &= !date_read(L"31/2/2027", d) && !date_read(L"soon", d) && !date_read(L"5/6", d);
    return ok;
}
