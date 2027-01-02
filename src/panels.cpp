// What opens from the bar: Start, quick settings, home, clipboard, background apps.
// A panel exists only while it is open. Closing it gives all of its memory back.
#include "core.h"
#include <lmcons.h>
#define SECURITY_WIN32
#include <security.h>

static constexpr float SH = 20; // room for the shadow around a panel

struct Panel : Surface {
    wstring which;
    float scroll = 0, max_scroll = 0;
    int armed = 0; // restart and shut down want a second click
    Panel() { panel = focusable = true, rtl = ar; }
    virtual SIZE size() = 0;
    RECT anchor{};
    int room = 2000; // how high it may be here
    void put() {
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(mon, &mi);
        if (demo) mi.rcMonitor = {0, 0, 1920, 1080};
        RECT& r = mi.rcMonitor;
        bool top = anchor.top + anchor.bottom < r.top + r.bottom;
        room = (int)((top ? r.bottom - anchor.bottom : anchor.top - r.top) / s) - 24;
        SIZE z = size();
        int w = (int)((z.cx + 2 * SH) * s), h_ = (int)((std::min((int)z.cy, room) + 2 * SH) * s), e = (int)((SH - 8) * s);
        int x = std::clamp((int)(anchor.left + anchor.right - w) / 2, (int)r.left - e, std::max((int)r.left - e, (int)r.right - w + e));
        place(x, top ? anchor.bottom - e : anchor.top - h_ + e, w, h_);
    }
    void grow() { // the content got longer or shorter
        SIZE z = size();
        if (std::abs((z.cy + 2 * SH) * s - ph) > 2) put();
    }
    void wheel(int d) override { scroll = std::clamp(scroll - d * 72.f, 0.f, max_scroll); }
    void closed() override { dead = true; }
    void back(Rc r) { shadow(r, 24 * th.radius, SH, .10f), glass(r, 24 * th.radius, .22f), hit(id("panelback"), r, [this](const Ev&) { focus = nullptr; }); }
    void head(const wstring& t, float x, float y) { text(t, {x, y, 300, 20}, 12.5f, th.dim, LEFT, 600); }
    void footer_power(float x, float y) { // from the end of the line
        static const wchar_t ic[] = {0xE7E8, 0xE777, 0xE708, 0xE72E};
        const wchar_t* n[] = {T(L"Shut down", L"إيقاف التشغيل"), T(L"Restart", L"إعادة تشغيل"), T(L"Sleep", L"سكون"), T(L"Lock", L"قفل")};
        static const int what[] = {3, 2, 1, 0};
        for (int i = 0; i < 4; ++i) {
            Rc b{x - 36 * (i + 1.f), y, 34, 34};
            if (armed == i + 1) {
                wstring q = T(L"Sure?", L"أكيد؟");
                float w = tw(q, 12.5f, 600) + 24;
                Rc c{x - 36 * 4 - w - 8, y + 2, w, 30};
                fill(c, 15 * th.radius, rgb(0xff5c5c));
                text(q, c, 12.5f, rgb(0xffffff), CENTER, 600);
                hit(id("sure"), c, [i](const Ev&) { panels_close(), power(what[i]); });
            }
            iconbtn(id("pow", i), b, ic[i], [this, i] {
                if (what[i] >= 2 && armed != i + 1) { armed = i + 1; return; }
                panels_close(), power(what[i]);
            }, n[i], 15);
        }
    }
};
static vector<Panel*> open_panels() {
    vector<Panel*> v;
    for (auto* s : surfaces) if (s->panel) if (auto* p = dynamic_cast<Panel*>(s)) v.push_back(p);
    return v;
}

static const wstring& focus_name() { static wstring n; return n = fmt(T(L"Focus %.0f", L"تركيز %.0f"), cfg.f("focus.work", 25)); }

// ================================================================ Start
wstring norm(const wstring& s) { // Arabic letters people mix up count as the same
    wstring o;
    for (wchar_t c : lower(s)) {
        if (c == L'أ' || c == L'إ' || c == L'آ') c = L'ا';
        if (c == L'ة') c = L'ه';
        if (c == L'ى') c = L'ي';
        if (c < 0x64B || c > 0x652) o += c;
    }
    return o;
}
static int score(const wstring& name, const wstring& q) {
    wstring n = norm(name);
    size_t at = n.find(q);
    if (at == 0) return n.size() == q.size() ? 120 : 100;
    if (at != wstring::npos) return n[at - 1] == L' ' ? 80 : 40;
    wstring ini;
    for (size_t i = 0; i < n.size(); ++i) if (!i || n[i - 1] == L' ') ini += n[i];
    if (ini.find(q) == 0) return 70;
    size_t k = 0;
    for (wchar_t c : n) if (k < q.size() && c == q[k]) ++k;
    return q.size() > 2 && k == q.size() ? 12 : 0;
}
wstring window_title(wstring t, const wstring& app) { // "Inbox - Mail - Google Chrome" without the name of the program, which stands beside it
    t = trim(t);
    wstring l = lower(t), a = lower(app);
    if (l == a) return L"";
    if (!a.empty() && l.size() > a.size() + 3 && l.ends_with(a))
        if (size_t at = t.find_last_not_of(L" -\u2013\u2014|\u00B7:", t.size() - a.size() - 1); at != wstring::npos && at + 1 < t.size() - a.size()) return trim(t.substr(0, at + 1));
    return t;
}
bool pin_on(const wstring& on, const wstring& me, bool main, const vector<wstring>& there); // apps.cpp
bool selftest_pins13() {
    const vector<wstring> there{L"A", L"B"};
    bool ok = pin_on(L"", L"B", false, there) && pin_on(L"B", L"B", false, there) && !pin_on(L"B", L"A", true, there) && pin_on(L"A,B", L"A", true, there);
    ok &= pin_on(L"C", L"A", true, there) && !pin_on(L"C", L"B", false, there); // its screen is not connected
    return ok && window_title(L"Inbox - Mail - Google Chrome", L"Google Chrome") == L"Inbox - Mail" && window_title(L"Notepad", L"Notepad").empty() && window_title(L"My Chrome", L"Chrome") == L"My Chrome" && window_title(L" a ", L"") == L"a";
}
struct Calc { // 2*(3+4)^2, 15% , and so on
    const wchar_t* p;
    bool ok = true, op = false;
    void sp() { while (*p == L' ') ++p; }
    double atom() {
        sp();
        if (*p == L'(') { ++p; double v = sum(); sp(); if (*p == L')') ++p; else ok = false; return v; }
        if (*p == L'-') { ++p; return -atom(); }
        wchar_t* e;
        double v = wcstod(p, &e);
        if (e == p || iswalpha(*p)) { ok = false; return 0; }
        p = e, sp();
        if (*p == L'%') ++p, v /= 100, op = true;
        return v;
    }
    double pow_() { double v = atom(); sp(); if (*p == L'^') ++p, op = true, v = pow(v, pow_()); return v; }
    double mul() { double v = pow_(); for (;;) { sp(); if (*p == L'*' || *p == L'×' || *p == L'x') ++p, op = true, v *= pow_(); else if (*p == L'/' || *p == L'÷') ++p, op = true, v /= pow_(); else return v; } }
    double sum() { double v = mul(); for (;;) { sp(); if (*p == L'+') ++p, op = true, v += mul(); else if (*p == L'-') ++p, op = true, v -= mul(); else return v; } }
    static bool eval(const wstring& s, double& v) { Calc c{s.c_str()}; v = c.sum(); c.sp(); return c.ok && c.op && !*c.p && std::isfinite(v); }
};
namespace { struct Page { const wchar_t *uri, *en, *arb; }; }
static const Page pages[] = {
    {L"barq:tasks", L"Task Manager", L"مدير المهام"}, {L"barq:usage", L"Screen time", L"وقت الشاشة"}, {L"barq:mic", L"Mute the microphone", L"كتم المايك"}, {L"barq:back", L"Back from the mode", L"ارجع من الوضع"},
    {L"barq:reminders", L"Reminders", L"التذكيرات"}, {L"barq:adhkar", L"Adhkar", L"أذكار الصباح والمساء"},
    {L"barq:arrange", L"Arrange bar, dock and cards by dragging", L"تعديل البار والدوك والكروت بالسحب"},
    {L"barq:draw", L"Draw on the screen", L"الرسم على الشاشة"}, {L"barq:gif", L"Record a GIF of the screen", L"تسجيل GIF من الشاشة"},
    {L"barq:pictures", L"Smaller pictures, JPG and PNG", L"تصغير الصور وتحويلها"}, {L"barq:rename", L"Rename many files", L"تغيير أسماء ملفات كثيرة"}, {L"barq:tidy", L"Tidy Downloads", L"ترتيب التنزيلات"},
    {L"barq:disk", L"What takes up the disk", L"شو ماخذ مساحة القرص"}, {L"barq:health", L"Disk health", L"صحة الأقراص"},
    {L"barq:games", L"Game library", L"مكتبة الألعاب"}, {L"barq:ping", L"Connection check (ping)", L"فحص النت (بنج)"}, {L"barq:uses", L"Who uses the camera and microphone", L"مين بيستخدم الكاميرا والمايك"},
    {L"barq:morning", L"Good morning card", L"بطاقة صباح الخير"}, {L"barq:fun", L"Small games: 2048, snake, mines, pairs", L"ألعاب صغيرة: 2048 والأفعى والألغام وأزواج"}, {L"barq:badges", L"Badges", L"الشارات"}, {L"barq:grow", L"The character that grows with you", L"الشخصية اللي بتكبر معك"},
    {L"barq:helper", L"Make room for a game", L"فضّي الجهاز للعبة"}, {L"barq:lock", L"Lock the programs with a PIN again", L"اقفل البرامج اللي عليها رقم سري"},
    {L"barq:screens", L"Mouse between screens", L"الماوس بين الشاشات"}, {L"barq:check", L"Check a file before opening it", L"افحص ملف قبل ما تفتحه"},
    {L"barq:clock", L"Clock: timers, stopwatch, cities", L"الساعة: مؤقتات وساعة توقيف ومدن"}, {L"barq:voice", L"Voice notes", L"ملاحظات صوتية"}, {L"barq:week", L"Report of the week", L"تقرير الأسبوع"},
    {L"barq:remote", L"Phone as a remote", L"الموبايل ريموت"}, {L"barq:send", L"Send a file to another PC", L"ابعت ملف لجهاز ثاني"}, {L"barq:rules", L"Rules: when this, do that", L"القواعد: لما يصير هيك، اعمل هيك"}, {L"barq:past", L"Time machine for windows", L"آلة الزمن للنوافذ"},
    {L"barq:online", L"Who was online so far", L"مين فات عالنت لهسا"},
    {L"barq:programs", L"Uninstall programs", L"إزالة البرامج"},
    {L"barq:sounds", L"Sounds to focus by", L"أصوات للتركيز: مطر وموج ونار"},
    {L"barq:board", L"Whiteboard", L"لوح الرسم"}, {L"barq:mycards", L"Make a desktop card", L"صمّم كرت لسطح المكتب"}, {L"barq:find", L"Text inside screenshots", L"نص جوّا اللقطات"}, {L"barq:listen", L"Say a command (voice)", L"احكي أمر بالصوت"},
    {L"barq:float", L"Floating picture above all windows", L"صورة طافية فوق النوافذ"}, {L"barq:readqr", L"Read a QR code from the screen", L"اقرأ رمز QR من الشاشة"}, {L"barq:sessions", L"Game sessions", L"جلسات اللعب"}, {L"barq:backup", L"Backup of all settings", L"نسخة احتياط للإعدادات"},
    {L"barq:workshop", L"Workshop for moving wallpapers", L"ورشة الخلفيات المتحركة"}, {L"barq:groups", L"Groups of windows (tabs)", L"مجموعات النوافذ (تبويبات)"},
    {L"barq:month", L"Your month and your year", L"ملخص شهرك وسنتك"}, {L"barq:slow", L"Why does it start slowly?", L"ليش الإقلاع بطيء؟"}, {L"barq:matches", L"Football matches", L"مباريات اليوم"},
    {L"barq:long", L"Long screenshot that scrolls by itself", L"لقطة شاشة طويلة"}, {L"barq:tapes", L"Record once, do it again", L"سجّل وعيد: تسجيلاتي"}, {L"barq:record", L"Record clicks and typing, begin or end", L"تسجيل الكبسات والكتابة: ابدأ أو وقّف"},
    {L"barq:twins", L"Files that are there twice", L"ملفات مكررة"}, {L"barq:side", L"Screen as a board, on or off", L"شاشة كلوحة: تشغيل أو إطفاء"},
    {L"barq:updates", L"Updates of programs", L"تحديث البرامج"}, {L"barq:line", L"Copy one after another, on or off", L"نسخ ورا بعض: تشغيل أو إطفاء"}, {L"barq:pip", L"Small live window", L"نافذة مصغّرة حيّة"}, {L"barq:nest", L"The home of this program is here", L"بيت هالبرنامج هون"},
    {L"ms-settings:display", L"Display settings", L"إعدادات الشاشة"}, {L"ms-settings:nightlight", L"Night light", L"الإضاءة الليلية"},
    {L"ms-settings:sound", L"Sound settings", L"إعدادات الصوت"}, {L"ms-settings:network", L"Network and internet", L"الشبكة والإنترنت"},
    {L"ms-settings:network-wifi", L"Wi-Fi", L"واي فاي"}, {L"ms-settings:bluetooth", L"Bluetooth and devices", L"بلوتوث والأجهزة"},
    {L"ms-settings:personalization-background", L"Change wallpaper", L"تغيير الخلفية"}, {L"ms-settings:colors", L"Colours", L"الألوان"},
    {L"ms-settings:appsfeatures", L"Installed apps, uninstall", L"التطبيقات المثبتة وإزالة البرامج"}, {L"ms-settings:startupapps", L"Startup apps", L"برامج بدء التشغيل"},
    {L"ms-settings:defaultapps", L"Default apps", L"التطبيقات الافتراضية"}, {L"ms-settings:storagesense", L"Storage", L"التخزين"},
    {L"ms-settings:windowsupdate", L"Windows Update", L"تحديث ويندوز"}, {L"ms-settings:regionlanguage", L"Language and keyboard", L"اللغة والكيبورد"},
    {L"ms-settings:dateandtime", L"Date and time", L"التاريخ والوقت"}, {L"ms-settings:mousetouchpad", L"Mouse", L"الماوس"},
    {L"ms-settings:notifications", L"Notification settings", L"إعدادات الإشعارات"}, {L"ms-settings:powersleep", L"Power and sleep", L"الطاقة والسكون"},
    {L"ms-settings:about", L"About this PC", L"حول هذا الجهاز"}, {L"ms-settings:printers", L"Printers", L"الطابعات"},
    {L"ms-settings:privacy", L"Privacy", L"الخصوصية"}, {L"control", L"Control Panel", L"لوحة التحكم"},
};
bool calc_typed(const wstring& s, double& v) { return Calc::eval(s, v); }
vector<Kind> barq_pages() { vector<Kind> v; for (auto& p : pages) if (!wcsncmp(p.uri, L"barq:", 5)) v.push_back({p.uri, p.en, p.arb, 0}); return v; }
static std::unordered_map<wstring, int> used;
static void used_load() {
    if (!used.empty() || demo) return;
    for (auto& l : split(wide(read_file(data_dir() + L"\\used.txt")), L'\n')) {
        size_t a = l.find(L' ');
        if (a != wstring::npos) used[trim(l.substr(a + 1))] = _wtoi(l.c_str());
    }
}
static void used_add(const wstring& k) {
    ++used[k];
    string o;
    for (auto& [a, n] : used) o += std::to_string(n) + " " + utf8(a) + "\n";
    write_file(data_dir() + L"\\used.txt", o);
}

static wchar_t letter_of(const wstring& name) { // under which letter a program is found, # for numbers
    wchar_t c = 0, b[8]{};
    for (wchar_t x : name) if (IsCharAlphaNumericW(x)) { c = x; break; }
    if (!c || !FoldStringW(MAP_COMPOSITE, &c, 1, b, 8)) return L'#';
    c = (wchar_t)(UINT_PTR)CharUpperW((LPWSTR)(UINT_PTR)b[0]);
    if (c == 0x39c || c == 0x3bc || c == 0xb5) return L'U'; // µTorrent
    if (c == L'ة') c = L'ه';
    if (c == L'ى') c = L'ي';
    return IsCharAlphaW(c) ? c : L'#';
}
static bool arabic(wchar_t c) { return c >= 0x600 && c < 0x700; }
static wstring ltr(const wstring& s) { return std::any_of(s.begin(), s.end(), arabic) ? s : L"\u200E" + s + L"\u200E"; } // "12 GB" stays "12 GB" in an Arabic line
static vector<wchar_t> letters_of(const vector<App>& v) { // in the order of the list; the language of the interface comes first
    vector<wchar_t> o;
    for (auto& a : v) if (wchar_t c = letter_of(a.name); std::find(o.begin(), o.end(), c) == o.end()) o.push_back(c);
    auto rank = [](wchar_t c) { return c == L'#' ? 0 : arabic(c) ? (ar ? 1 : 3) : c <= L'Z' ? 2 : 4; };
    std::sort(o.begin(), o.end(), [&](wchar_t a, wchar_t b) { return rank(a) != rank(b) ? rank(a) < rank(b) : a < b; });
    return o;
}

struct Start : Panel {
    struct Sec { wchar_t ch; vector<int> app; float y = 0; };
    vector<Sec> secs;    // the programs under their letters
    vector<wchar_t> abc; // the letters at the side, also those without a program
    unsigned gen = 0;
    wchar_t went = 0;    // the letter that was chosen last
    Edit q;
    struct Res { App a; wstring sub; wchar_t icon = 0; int sc = 0; bool file = false; wstring pic = L""; };
    vector<Res> res;
    vector<FileHit> files;
    int sel = 0;
    vector<App> usual;   // what is usually opened at this hour: found once, or the list would jump
    bool usual_done = false;
    Start() {
        which = L"start", focus = &q;
        q.changed = [this] { find(); };
        q.enter = [this] { if (res.empty()) return; if (res[sel].file) open_file(res[sel].a.target, GetKeyState(VK_CONTROL) < 0); else go(res[sel].a); };
        used_load();
        apps_scan(), games_look();
    }
    void group() {
        if (gen == apps_gen) return;
        gen = apps_gen, secs.clear();
        for (wchar_t c : letters_of(all_apps)) secs.push_back({c});
        for (int i = 0; i < (int)all_apps.size(); ++i)
            for (auto& s_ : secs) if (s_.ch == letter_of(all_apps[i].name)) { s_.app.push_back(i); break; }
        abc.clear();
        for (auto& s_ : secs) abc.push_back(s_.ch);
        for (wchar_t c = L'A'; c <= L'Z' && abc.size() < 34; ++c) // the whole alphabet, as long as there is room
            if (std::find(abc.begin(), abc.end(), c) == abc.end()) {
                auto at = std::find_if(abc.begin(), abc.end(), [&](wchar_t x) { return x > c && x <= L'Z'; });
                if (at == abc.end()) { at = abc.begin(); for (auto i = abc.begin(); i != abc.end(); ++i) if (*i <= L'Z') at = i + 1; }
                abc.insert(at, c);
            }
    }
    void jump(float my_, float top, float lh) { // to the letter under the mouse, or the next one that has programs
        int n = std::clamp((int)((my_ - top) / lh), 0, (int)abc.size()) - 1;
        if (n < 0) { scroll = 0, went = 0; return; }
        for (int d = 0; d < (int)abc.size(); ++d)
            for (int i : {n + d, n - d})
                if (i >= 0 && i < (int)abc.size())
                    for (auto& s_ : secs)
                        if (s_.ch == abc[i]) {
                            if (went != s_.ch) went = s_.ch, set_to(id("flash", s_.ch), 1);
                            scroll = std::clamp(s_.y, 0.f, max_scroll);
                            return;
                        }
    }
    void letters(Rc z) {
        float lh = std::min(18.f, z.h / (abc.size() + 1)), top = z.cy() - lh * (abc.size() + 1) / 2;
        wchar_t now = went;
        if (!now) for (auto& s_ : secs) if (s_.y <= scroll + 40) now = s_.ch;
        if (!secs.empty() && !went && scroll < secs[0].y - 40) now = 0;
        auto grow_ = [&](int i) { return hov(id("abc", i)) + .4f * (hov(id("abc", i - 1)) + hov(id("abc", i + 1))); };
        for (int i = 0; i <= (int)abc.size(); ++i) {
            Rc c{z.x, top + i * lh, z.w, lh};
            float g = grow_(i), size = std::min(12.f, lh * .72f) * (1 + .4f * g);
            if (!i) glyph(0xE718, c, size, now ? mix(th.dim, th.text, g) : th.accent);
            else {
                wchar_t ch = abc[i - 1];
                bool has = std::any_of(secs.begin(), secs.end(), [&](auto& s_) { return s_.ch == ch; });
                text(wstring(1, ch), c.in(-4), size, now == ch ? th.accent : has ? mix(th.dim, th.text, .4f + .6f * std::min(1.f, g)) : fade(th.dim, .35f), CENTER, now == ch ? 800 : 600);
            }
            hit(id("abc", i), c, [this, top, lh](const Ev&) { jump(my, top, lh); }, DOWN | DRAG, i ? L"" : T(L"To the top", L"لأول القائمة"));
        }
    }
    void wheel(int d) override { went = 0, Panel::wheel(d); }
    ~Start() { files_stop(), ui([] { icons_trim(); }); }
    SIZE size() override { return {640, 600}; }
    static bool is_order(const App& a) { return a.target.rfind(L"barq:order:", 0) == 0; }
    LRESULT message(UINT m, WPARAM w, LPARAM l, bool& done) override { // Enter that is held down is not a second Enter
        if (m == WM_KEYDOWN && w == VK_RETURN && (l & 0x40000000)) done = true;
        return 0;
    }
    void order(const wstring& t) {
        wstring n, at;
        wchar_t ic;
        bool sure;
        if (!order_typed(t, n, at, ic, sure)) return;
        if (sure && armed != 9) {
            armed = 9, touch();
            for (auto& r : res) if (is_order(r.a)) r.sub = T(L"Sure? Enter once more", L"أكيد؟ اكبس Enter كمان مرة");
            return;
        }
        panels_close(), order_go(t);
    }
    void go(const App& a, bool admin = false) {
        if (is_order(a)) return order(wstring(a.target.substr(11)));
        if (a.target == L"barq:tasks") tasks_open();
        else if (day_go(a.target)) {}
        else if (a.target.rfind(L"window:", 0) == 0) { HWND w = (HWND)_wtoi64(a.target.c_str() + 7); panels_close(); if (IsWindow(w)) activate(w); return; }
        else if (a.target.rfind(L"barq:", 0) == 0) { panels_close(), barq_go(a.target.substr(5)); return; }
        else if (a.target.rfind(L"copy:", 0) == 0) clip_use(a.target.substr(5), false);
        else if (a.target == L"control") run(L"control.exe");
        else launch(a, admin), used_add(a.key);
        panels_close();
    }
    void open_file(const wstring& path, bool folder) {
        if (folder) run(L"explorer.exe", L"/select,\"" + path + L"\"");
        else run(path);
        panels_close();
    }
    void show_files() { // between the programs and the two searches at the end
        size_t was = std::erase_if(res, [](auto& r) { return r.file; });
        if (!files.empty() && sel == 0) std::erase_if(res, [](auto& r) { return r.sc && r.sc < 38; }); // a file that is called so is worth more than a program with the same letters somewhere
        size_t at = res.size() - std::min<size_t>(2, res.size());
        auto files = this->files;
        if (auto o = std::find_if(res.begin(), res.end(), [](auto& r) { return is_order(r.a); }); o != res.end() && armed != 9) { // a file with exactly this name goes before a command
            wstring n = norm(trim(q.t));
            auto same = files;
            std::erase_if(same, [&](auto& f) { wstring x = norm(f.name); return x != n && x != n + L".lnk" && x != n + L".exe" && x != n + L".url"; }); // not every restart.png
            if (!same.empty()) files = same, at = o - res.begin();
        }
        if (sel > (int)at) sel = std::max((int)at, sel - (int)was) + (int)files.size();
        for (auto& f : files) res.insert(res.begin() + at++, {{f.name, f.path, L"", L"file", L""}, f.dir, 0, 0, true});
        sel = std::clamp(sel, 0, std::max(0, (int)res.size() - 1));
    }
    void find() {
        res.clear(), sel = 0, scroll = 0, armed = 0;
        wstring s_ = norm(trim(q.t));
        if (s_.empty()) { files.clear(), files_stop(); return; }
        double v;
        if (Calc::eval(q.t, v)) {
            wstring n = fmt(L"%.10g", v);
            res.push_back({{n, L"copy:" + n, L"", L"", L""}, T(L"Press Enter to copy", L"اكبس Enter للنسخ"), 0xE8EF, 1000});
        }
        if (wstring n, at; remind_typed(q.t, n, at)) res.push_back({{n, L"barq:remind:" + q.t, L"", L"", L""}, at, 0xEA8F, 1000});
        wstring what;
        if (bool link; qr_typed(q.t, what, link)) {
            if (link) res.push_back({{what, what, L"", L"web", L""}, T(L"Open the link", L"افتح الرابط"), 0xE71B, 1002});
            res.push_back({{L"QR  ·  " + what, L"barq:qr:" + what, L"", L"", L""}, T(L"Show it as a QR code, for a phone", L"ورجيه كرمز QR، ليقرأه الموبايل"), 0xED14, 1001});
        }
        for (auto& u : units_find(s_)) res.push_back({{u.out, L"copy:" + u.out, L"", L"", L""}, ltr(u.in) + (res.empty() ? T(L"  ·  Enter copies", L"\u200F  ·  Enter للنسخ") : L""), 0xE8AB, 1000});
        if (MoneyHit m; money_typed(s_, m)) res.push_back({{m.out, m.ask ? L"barq:money" : L"copy:" + m.out, L"", L"", L""}, m.ask ? m.sub : ltr(m.in) + (ar ? L"\u200F" : L"") + L"  ·  " + m.sub, 0xE8AB, m.ask ? 15 : 1000});
        for (auto& a : all_apps)
            if (int k = score(a.name, s_)) res.push_back({a, T(L"App", L"برنامج"), 0, k + std::min(25, used.count(a.key) ? used[a.key] * 3 : 0)});
        if (s_.size() > 1 && cfg.b("start.windows", true)) { // what is open already, by the name of the window
            vector<Res> open_;
            for (auto& w : wins) {
                if (lock_hides(w.h)) continue;
                wstring n = app_name(w), t = window_title(w.title, n);
                int k = std::max(t.empty() ? 0 : score(t, s_) + 4, score(n, s_) - 8);
                if (k >= 40) open_.push_back({{t.empty() ? n : t, fmt(L"window:%lld", (long long)w.h), L"", L"window", L""}, (t.empty() ? wstring() : n + L"  ·  ") + T(L"open window", L"نافذة مفتوحة"), 0, k, false, w.path});
            }
            std::stable_sort(open_.begin(), open_.end(), [](auto& a, auto& b) { return a.sc > b.sc; });
            if (open_.size() > 4) open_.resize(4);
            res.insert(res.end(), open_.begin(), open_.end());
        }
        for (auto& p : pages)
            if (int k = std::max(score(p.en, s_), score(p.arb, s_)); k > 12) res.push_back({{T(p.en, p.arb), p.uri, L"", p.uri, L""}, !wcsncmp(p.uri, L"barq:", 5) ? L"Barq" : T(L"Windows settings", L"إعدادات ويندوز"), 0xE713, k - 15});
        for (auto& n : tapes_names())
            if (int k = score(n, s_); k > 12) res.push_back({{n, L"barq:tape:" + n, L"", L"barq:tape", L""}, T(L"Do it again", L"عيد التسجيل"), 0xE7C8, k});
        for (auto& m : modes_list())
            if (int k = score(m.name, s_); k > 12) res.push_back({{m.name, L"barq:mode:" + m.id, L"", L"mode", L""}, T(L"Mode", L"وضع"), m.icon, k + 1});
        for (auto& g : games_find(s_, [&](const wstring& n) { return score(n, s_); })) // those without an entry of their own
            if (std::none_of(res.begin(), res.end(), [&](auto& r) { return norm(r.a.name) == norm(g.name); })) res.push_back({g.app, T(L"Game", L"لعبة") + (L"  ·  " + g.from), 0xE7FC, score(g.name, s_)});
        // Typed with the keyboard in the wrong language? Only where that finds something, and nothing was called so.
        if (wstring o; s_.size() > 1 && cfg.b("start.twist", true) && std::none_of(res.begin(), res.end(), [](auto& r) { return r.sc >= 70; }) && twist_guess(trim(q.t), o)) {
            const wstring g = norm(o), sub = wstring(L"  ·  ") + T(L"the keyboard was in the other language", L"الكيبورد كان عاللغة الثانية");
            vector<Res> more;
            auto put = [&](const App& a, const wchar_t* what, wchar_t ic, int k) { if (k >= 70) more.push_back({a, what + sub, ic, k}); };
            for (auto& a : all_apps) put(a, T(L"App", L"برنامج"), 0, [&] { int k = score(a.name, g); return k ? k + std::min(25, used.count(a.key) ? used[a.key] * 3 : 0) : 0; }());
            for (auto& p : pages) put({T(p.en, p.arb), p.uri, L"", p.uri, L""}, !wcsncmp(p.uri, L"barq:", 5) ? L"Barq" : T(L"Windows settings", L"إعدادات ويندوز"), 0xE713, std::max(score(p.en, g), score(p.arb, g)) - 5);
            for (auto& x : games_find(g, [&](const wstring& n) { return score(n, g); })) if (std::none_of(more.begin(), more.end(), [&](auto& r) { return norm(r.a.name) == norm(x.name); })) put(x.app, T(L"Game", L"لعبة"), 0xE7FC, score(x.name, g));
            std::stable_sort(more.begin(), more.end(), [](auto& a, auto& b) { return a.sc > b.sc; });
            if (more.size() > 4) more.resize(4);
            wchar_t ic = 0;
            bool sure;
            wstring n, at;
            if (order_typed(o, n, at, ic, sure)) more.insert(more.begin(), {{n, L"barq:order:" + o, L"", L"", L""}, at + sub, ic, 1000});
            if (!more.empty()) std::erase_if(res, [](auto& r) { return r.sc < 38; }), res.insert(res.end(), more.begin(), more.end());
        }
        std::stable_sort(res.begin(), res.end(), [](auto& a, auto& b) { return a.sc > b.sc; });
        if (res.size() > 8) res.resize(8);
        if (wstring n, at; [&] { wchar_t ic = 0; bool sure; if (!order_typed(q.t, n, at, ic, sure)) return false; // a command: after what is called exactly so
                size_t i = 0;
                while (i < res.size() && res[i].sc < 1000 && norm(res[i].a.name) == s_) ++i;
                return res.insert(res.begin() + i, {{n, L"barq:order:" + q.t, L"", L"", L""}, at, ic, 1000}), true; }()) {}
        if (cfg.b("seek.start", true)) for (auto& x : seek_for(q.t, 3)) res.push_back({{x.near_, L"barq:picture:" + x.path, L"", L"", L""}, T(L"In a screenshot", L"جوّا لقطة"), 0xEB9F});
        res.push_back({{q.t, L"search-ms:query=" + url_encode(q.t), L"", L"files", L""}, T(L"Search in files", L"ابحث بالملفات"), 0xE8B7});
        res.push_back({{q.t, cfg.s("start.web", L"https://www.google.com/search?q=") + url_encode(q.t), L"", L"web", L""}, T(L"Search the web", L"ابحث بالإنترنت"), 0xE774});
        std::erase_if(files, [&](auto& f) { return !file_fits(f.name, q.t); }), show_files();
        files_find(q.t, [this](vector<FileHit> v) { files = v, show_files(), touch(); });
    }
    float row_y(int i) { // where a result begins
        int f = (int)(std::find_if(res.begin(), res.end(), [](auto& r) { return r.file; }) - res.begin());
        return i * 46.f + (f < (int)res.size() && i >= f ? 28 : 0);
    }
    bool key(WPARAM w) override {
        if (w == VK_DOWN) sel = std::min(sel + 1, (int)res.size() - 1);
        else if (w == VK_UP) sel = std::max(sel - 1, 0);
        else return false;
        sel = std::max(sel, 0);
        scroll = std::clamp(scroll, std::max(0.f, row_y(sel) + 46 - (H() - 2 * SH - 130)), sel ? row_y(sel) : 0.f); // what is chosen can be seen
        return true;
    }
    P2 grab;
    bool pull(const Ev& e, const App& a, const wstring& pic = L"") { // out of Start: onto a screen it opens there, onto the dock it stays there
        if (e.kind == DOWN) return grab = {e.x, e.y}, true;
        if (e.kind != DRAG) return false;
        bool window = a.target.rfind(L"window:", 0) == 0;
        if (!toss_on() || demo || std::hypot(e.x - grab.x, e.y - grab.y) < 9 || (!window && (a.target.empty() || a.target == L"control" || a.target.rfind(L"barq:", 0) == 0 || a.target.rfind(L"copy:", 0) == 0))) return true;
        carry_begin({a.key == L"file" || a.key == L"web" || window || a.key.empty() ? 4 : 2, false, true, a.key, a.name, a, 0, this, false, pic}, e.screen);
        return true;
    }
    void tile(const App& a, Rc c, uint64_t k, bool guess = false) {
        float o = hov(k), z = 40 + 3 * o;
        fill(c.in(3), 13 * th.radius, fade(th.fill2, o));
        Rc i{c.cx() - z / 2, c.y + 32 - z / 2, z, z};
        if (auto* b = icon(a.target)) img(b, i);
        else fill(i, 11, th.fill), text(a.name.substr(0, 1), i, 17, th.dim, CENTER, 600);
        text(a.name, {c.x + 6, c.y + 57, c.w - 12, 20}, 11.5f, mix(th.dim, th.text, .5f + o / 2), CENTER);
        hit(k, c, [this, a, guess](const Ev& e) {
            if (pull(e, a)) return;
            if (e.kind == CLICK) return go(a);
            const App& p = a;
            bool on = pinned(p.key);
            vector<std::pair<int, wstring>> m{{1, T(L"Open", L"فتح")}, {2, T(L"Run as administrator", L"تشغيل كمسؤول")}, {0, L""}, {3, on ? T(L"Remove from dock", L"إزالة من الدوك") : T(L"Keep in dock", L"تثبيت بالدوك")}, {4, T(L"Uninstall...", L"إزالة البرنامج...")}};
            if (guess) m.push_back({5, T(L"Never suggest this", L"لا تقترحه أبدًا")});
            int r = popup(h, e.screen, m);
            if (r == 5) often_never(a.key), std::erase_if(usual, [&](auto& x) { return x.key == a.key; }), touch();
            if (r == 1) go(a);
            if (r == 2) go(a, true);
            if (r == 3) pin(p, !on), shell_update(true);
            if (r == 4) run(L"ms-settings:appsfeatures"), panels_close();
        }, CLICK | RCLICK | DOWN | DRAG, a.name.size() > 14 ? a.name : L"");
    }
    void paint() override {
        Rc r = Rc{0, 0, W(), H()}.in(SH);
        back(r);
        field(id("q"), {r.x + 18, r.y + 18, r.w - 36, 46}, q, T(L"Search apps, files and the web, sums, 5 kg to lb...", L"دوّر على برنامج أو ملف، أو احسب، أو حوّل 5 كيلو..."), 0xE721);
        Rc b{r.x + 14, r.y + 74, r.w - 28, r.h - 74 - 56};
        clip(b);
        float y = b.y - to(id("scroll"), scroll, 24);
        const int N = 7;
        size_t from = hits.size();
        float side = 26, cw = (b.w - side) / N;
        if (!trim(q.t).empty()) {
            max_scroll = std::max(0.f, row_y((int)res.size()) - b.h);
            for (int i = 0; i < (int)res.size(); ++i) {
                auto& x = res[i];
                if (x.file && (!i || !res[i - 1].file)) head(T(L"Files", L"ملفات"), b.x + 16, y + 6), y += 28;
                Rc c{b.x, y, b.w, 46};
                uint64_t k = id("res", i);
                float o = to(id("sel", i), sel == i ? 1.f : 0.f, 30);
                fill(c.in(2), 12 * th.radius, fade(th.fill2, std::max(o, hov(k) * .6f)));
                if (o > .02f) fill({c.x + 4, c.cy() - 9 * o, 3, 18 * o}, 2, th.accent);
                Rc ic{c.x + 16, c.y + 8, 30, 30};
                if (x.icon) glyph(x.icon, ic, 17, x.sc == 1000 ? th.accent : th.dim);
                else if (auto* bm = icon(x.pic.empty() ? x.a.target : x.pic)) img(bm, ic);
                bool ask = armed == 9 && is_order(x.a);
                float sw = std::min(x.file ? 190.f : 330.f, tw(x.sub, 12, ask ? 650 : 400)), end = x.file ? 38.f : 0.f;
                text(ltr(x.a.name), {c.x + 60, c.y, c.w - sw - 90 - end, c.h - 1}, x.sc == 1000 ? 18.f : 14.f, th.text, LEFT, i == sel ? 600 : 400);
                text(x.sub, {c.r() - sw - 16 - end, c.y, sw + 2, c.h}, 12, ask ? rgb(th.light ? 0xc93636 : 0xff7b7b) : th.dim, RIGHT, ask ? 650 : 400);
                if (x.file) {
                    hit(k, c, [this, p = x.a.target, a = x.a](const Ev& e) {
                        if (pull(e, a)) return;
                        int r = e.kind == CLICK ? 1 : popup(h, e.screen, {{1, T(L"Open", L"فتح")}, {2, T(L"Show in its folder", L"ورجيني إياه بمجلده")}, {3, T(L"Copy its path", L"نسخ المسار")}});
                        if (r == 1 || r == 2) open_file(p, r == 2);
                        if (r == 3) clip_use(p, false), panels_close();
                    }, CLICK | RCLICK | DOWN | DRAG, x.a.target);
                    iconbtn(k ^ 9, {c.r() - 44, c.y + 7, 32, 32}, 0xE838, [this, p = x.a.target] { open_file(p, true); }, T(L"Show in its folder", L"ورجيني إياه بمجلده"), 14);
                } else hit(k, c, [this, a = x.a, pic = x.pic](const Ev& e) { if (!pull(e, a, pic)) go(a); }, CLICK | DOWN | DRAG);
                y += 46;
            }
        } else {
            float y0 = y;
            if (int n = again_left()) { // what was open the last time
                Rc c{b.x + 4, y, b.w - side - 4, 50};
                fill(c, 14 * th.radius, th.fill);
                float bw_ = tw(T(L"Open them", L"افتحهم"), 13, 600) + 34, ix = c.x + 14;
                button(id("again"), {c.r() - bw_ - 8, c.y + 8, bw_, 34}, 0, T(L"Open them", L"افتحهم"), [] { panels_close(), again_open(); }, true);
                wstring t = fmt(T(L"Open last time: %d", L"كانوا مفتوحين آخر مرة: %d"), n);
                text(t, {ix, c.y, 220, c.h - 1}, 13, th.text, LEFT, 600), ix += tw(t, 13, 600) + 12;
                for (auto& a : again_apps()) {
                    if (ix + 26 > c.r() - bw_ - 18) break;
                    if (auto* p = icon(a.target)) img(p, {ix, c.cy() - 11, 22, 22});
                    ix += 28;
                }
                y += 60;
            }
            if (!usual_done && !all_apps.empty()) usual_done = true, usual = often_now(N);
            if (!usual.empty()) {
                head(T(L"Usual at this time", L"عادةً بهالوقت"), b.x + 8, y), y += 26;
                for (int n = 0; n < (int)usual.size(); ++n) if (y > b.y - 82) tile(usual[n], {b.x + n * cw, y, cw, 82}, id("usual", n), true);
                y += 92;
            }
            if (!pins.empty()) {
                head(T(L"Pinned", L"المثبتة"), b.x + 8, y), y += 26;
                int n = 0;
                for (auto& p : pins) {
                    if (n >= 2 * N) break;
                    float yy = y + (n / N) * 82.f;
                    if (yy < b.b() && yy > b.y - 82) tile(p, {b.x + (n % N) * cw, yy, cw, 82}, id("pin", n));
                    ++n;
                }
                y += ((n + N - 1) / N) * 82.f + 10;
            }
            if (all_apps.empty()) head(T(L"Looking for your apps...", L"بدوّر على برامجك..."), b.x + 8, y), y += 26;
            group();
            for (auto& s_ : secs) {
                s_.y = y - y0;
                if (y < b.b() && y > b.y - 30) {
                    float f = to(id("flash", s_.ch), 0, 2.6f);
                    fill({b.x + 6, y, 26, 24}, 8 * th.radius, fade(th.accent, f));
                    text(wstring(1, s_.ch), {b.x + 6, y, 26, 23}, 14, mix(th.accent, th.on_accent, f), CENTER, 700);
                    line(b.x + 42, y + 12, b.r() - side - 8, y + 12, th.line);
                }
                y += 28;
                for (int n = 0; n < (int)s_.app.size(); ++n) {
                    float yy = y + (n / N) * 82.f;
                    if (yy < b.b() && yy > b.y - 82) tile(all_apps[s_.app[n]], {b.x + (n % N) * cw, yy, cw, 82}, id("all", s_.app[n]));
                }
                y += ((int)s_.app.size() + N - 1) / N * 82.f + 6;
            }
            max_scroll = std::max(0.f, y - y0 - b.h);
        }
        unclip(), trim_hits(from, b);
        if (trim(q.t).empty() && !abc.empty()) letters({b.r() - 22, b.y, 22, b.h});
        float fy = r.b() - 48;
        line(r.x + 18, fy - 4, r.r() - 18, fy - 4, th.line);
        static wstring me;
        if (me.empty()) {
            wchar_t n[256]{};
            ULONG z = 256;
            if (!GetUserNameExW(NameDisplay, n, &z) || !n[0]) z = 256, GetUserNameW(n, &z);
            me = demo ? T(L"Layla", L"ليلى") : n;
        }
        fill({r.x + 20, fy + 5, 30, 30}, 15, th.accent), text(me.substr(0, 1), {r.x + 20, fy + 4, 30, 30}, 14, th.on_accent, CENTER, 700);
        text(me, {r.x + 60, fy, 200, 40}, 13.5f, th.text, LEFT, 600);
        footer_power(r.r() - 14, fy + 3);
        iconbtn(id("set"), {r.r() - 14 - 36 * 5, fy + 3, 34, 34}, 0xE713, [] { settings_open(), panels_close(); }, T(L"Barq settings", L"إعدادات برق"), 15);
    }
};

// ================================================================ quick settings
static float bright = -2;
static bool awake = false;
struct Quick : Panel {
    bool outs = false;
    Quick() {
        which = L"quick";
        if (!demo) radios_get();
        if (cfg.b("quick.apps", true)) vols_read();
        if (!demo) brightness_get([](float v) { bright = v, panels_touch(); });
    }
    void closed() override { vols_drop(), Panel::closed(); }
    bool modes() const { return cfg.b("mode.quick", true); }
    bool apps() const { return !outs && !vols.empty(); }
    SIZE size() override { return {372, 416 + (modes() ? 58 : 0) + (LONG)(bright >= 0 ? 50 : 0) + (LONG)(outs ? sound.outs.size() * 36 + 8 : 0) + (LONG)(apps() ? vols.size() * 34 + 10 : 0)}; }
    void big(uint64_t k, Rc c, wchar_t ic, const wstring& t, const wstring& sub, bool on, Fn fn) {
        float o = hov(k), v = to(k ^ 5, on ? 1.f : 0.f, 24);
        fill(c, 16 * th.radius, mix(th.fill, th.fill2, o));
        Rc d{c.x + 11, c.cy() - 17, 34, 34};
        fill(d, 17 * th.radius, mix(th.fill2, th.accent, v)), glyph(ic, d, 15, mix(th.text, th.on_accent, v));
        text(t, {c.x + 55, c.cy() - 18, c.w - 60, 19}, 13, th.text, LEFT, 600);
        text(sub, {c.x + 55, c.cy(), c.w - 60, 17}, 11.5f, th.dim);
        hit(k, c, fn, CLICK | RCLICK);
    }
    void paint() override {
        grow();
        Rc r = Rc{0, 0, W(), H()}.in(SH);
        back(r);
        float x = r.x + 16, y = r.y + 16, w = r.w - 32, hw = (w - 10) / 2;
        bool wifi = radios.wifi >= 0;
        big(id("net"), {x, y, hw, 58}, radios.wired || !wifi ? 0xE839 : 0xE701, radios.wired || !wifi ? T(L"Network", L"الشبكة") : L"Wi-Fi",
            radios.online ? radios.net : T(L"Not connected", L"غير متصل"), radios.online || radios.wifi == 1, [wifi](const Ev& e) {
                if (e.kind == CLICK && wifi && !radios.wired) radio_set(false, radios.wifi != 1);
                else run(L"ms-settings:network"), panels_close();
            });
        big(id("bt"), {x + hw + 10, y, hw, 58}, 0xE702, T(L"Bluetooth", L"بلوتوث"), radios.bt < 0 ? T(L"Not on this PC", L"غير موجود") : radios.bt ? T(L"On", L"شغّال") : T(L"Off", L"مطفي"), radios.bt == 1, [](const Ev& e) {
            if (e.kind == CLICK && radios.bt >= 0) radio_set(true, radios.bt != 1);
            else run(L"ms-settings:bluetooth"), panels_close();
        });
        y += 70;
        float mw = mic_any() ? 42.f : 0;
        if (mw) {
            bool m = mic_muted();
            Rc b{x + w - 80, y + 2, 36, 36};
            fill(b, 18, fade(rgb(0xe5484d), m ? 1.f : 0.f)), iconbtn(id("mic"), b, m ? 0 : 0xE720, [] { mic_toggle(); }, m ? T(L"Nobody hears you. Click to speak.", L"ما حدا سامعك. اكبس لتحكي.") : T(L"Mute the microphone", L"كتم المايك"), 15);
            if (m) glyph(0xF781, b, 15, rgb(0xffffff));
        }
        slider(id("vol"), {x, y, w - 46 - mw, 40}, sound.mute ? 0 : sound.vol, [](float v) { set_volume(v), shell_update(); }, sound.mute ? 0xE74F : 0xE995);
        text(fmt(L"%.0f", sound.vol * 100), {x + w - 100 - mw, y, 44, 40}, 12.5f, th.dim, RIGHT, 600);
        iconbtn(id("outs"), {x + w - 38, y + 2, 36, 36}, outs ? 0xE70E : 0xE70D, [this] { outs = !outs; }, sound.name, 13);
        y += 48;
        if (outs) {
            for (size_t i = 0; i < sound.outs.size(); ++i) {
                auto& o = sound.outs[i];
                Rc c{x, y, w, 34};
                uint64_t k = id("out", i);
                bool on = o.first == sound.dev;
                fill(c, 10 * th.radius, fade(th.fill2, on ? .8f : hov(k)));
                glyph(on ? 0xE73E : 0xE7F5, {c.x + 8, c.y, 20, c.h}, 13, on ? th.accent : th.dim);
                text(o.second, {c.x + 38, c.y, c.w - 46, c.h}, 12.5f, th.text);
                hit(k, c, [d = o.first](const Ev&) { set_output(d); });
                y += 36;
            }
            y += 8;
        }
        if (apps()) {
            for (size_t i = 0; i < vols.size(); ++i) {
                auto& a = vols[i];
                Rc c{x, y, w, 32};
                uint64_t k = idw("va", a.path);
                fill({c.x + 3, c.y + 2, 28, 28}, 9 * th.radius, fade(th.fill2, hov(k)));
                if (auto* p = icon(a.path)) img(p, {c.x + 7, c.y + 6, 20, 20}, 0, a.mute ? .35f : 1.f);
                else glyph(0xE767, {c.x + 7, c.y + 6, 20, 20}, 13, th.dim);
                if (a.mute) glyph(0xE74F, {c.x + 17, c.y + 15, 14, 14}, 10, th.text);
                hit(k, {c.x + 3, c.y + 2, 28, 28}, [i](const Ev&) { if (i < vols.size()) vol_mute(i, !vols[i].mute); }, CLICK, a.mute ? T(L"Sound on", L"شغّل الصوت") : T(L"Mute", L"كتم"));
                text(a.name, {c.x + 40, c.y, 104, c.h - 1}, 12.5f, th.text);
                slider(k + 1, {c.x + 152, c.cy() - 3, w - 200, 6}, a.mute ? 0 : a.vol, [i](float v) { vol_set(i, v); });
                text(fmt(L"%.0f", a.mute ? 0.f : a.vol * 100), {c.r() - 40, c.y, 36, c.h - 1}, 12, th.dim, RIGHT, 600);
                y += 34;
            }
            y += 10;
        }
        if (bright >= 0) {
            slider(id("bri"), {x, y, w, 40}, bright, [](float v) { bright = v, brightness_set(v); }, 0xE706);
            text(fmt(L"%.0f", bright * 100), {x + w - 56, y, 44, 40}, 12.5f, th.dim, RIGHT, 600);
            y += 50;
        }
        y += 2;
        struct T_ { wchar_t ic; const wchar_t* n; bool on; std::function<void(const Ev&)> f; };
        T_ t[] = {
            {0xE708, T(L"Dark mode", L"الوضع الداكن"), dark_mode(), [](const Ev&) { set_dark_mode(!dark_mode()); }},
            {0xF08C, T(L"Night light", L"إضاءة ليلية"), false, [](const Ev&) { run(L"ms-settings:nightlight"), panels_close(); }},
            {0xE7C8, focus_name().c_str(), timer_.on && timer_.focus, [](const Ev&) { timer_.on && timer_.focus ? timer_start(0, false) : focus_start(); }},
            {0xE7BA, T(L"Stay awake", L"ما ينام"), awake, [](const Ev&) { awake = !awake; SetThreadExecutionState(ES_CONTINUOUS | (awake ? ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED : 0)); }},
            {0xE722, T(L"Screenshot", L"لقطة شاشة"), false, [](const Ev&) { shot_soon(); }},
            {0xE7FC, T(L"Game monitor", L"مراقب الألعاب"), cfg.b("overlay.on", false), [](const Ev&) { cfg.set("overlay.on", !cfg.b("overlay.on", false)); }},
            {0xEC15, T(L"Cast", L"بث الشاشة"), false, [](const Ev&) { panels_close(), send_keys({VK_LWIN, 'K'}); }},
            {0xE7F8, T(L"Calm now", L"هدوء الآن"), false, [](const Ev&) { panels_close(), cfg.v["calm.now"] = L"1"; }},
            {0xE8D2, T(L"Copy text", L"نسخ نص"), false, [](const Ev&) { lens_soon(0); }},
            {0xEF3C, T(L"Pick colour", L"لاقط ألوان"), false, [](const Ev&) { lens_soon(1); }},
            {0xE7C4, T(L"Windows", L"النوافذ"), false, [](const Ev& e) { layout_menu(e.screen); }},
            {0xE945, T(L"Play mode", L"وضع اللعب"), play.on || play.force, [](const Ev&) { play.force = !play.force, play.on = play.force; }},
        };
        float tw_ = (w - 24) / 4;
        for (int i = 0; i < 12; ++i) {
            Rc c{x + (i % 4) * (tw_ + 8), y + (i / 4) * 74.f, tw_, 66};
            uint64_t k = id("tile", i);
            float v = to(k ^ 5, t[i].on ? 1.f : 0.f, 24);
            fill(c, 14 * th.radius, mix(mix(th.fill, th.fill2, hov(k)), th.accent, v));
            Col q = mix(th.text, th.on_accent, v);
            glyph(t[i].ic, {c.x, c.y + 8, c.w, 26}, 17, q);
            text(t[i].n, {c.x + 2, c.y + 39, c.w - 4, 18}, 11, q, CENTER);
            hit(k, c, t[i].f);
        }
        y += 226;
        if (modes()) mode_row(this, {x, y, w, 48}), y += 58;
        footer_power(x + w + 2, y);
        iconbtn(id("set"), {x - 2, y, 34, 34}, 0xE713, [] { settings_open(), panels_close(); }, T(L"Barq settings", L"إعدادات برق"), 15);
        iconbtn(id("wset"), {x + 34, y, 34, 34}, 0xE770, [] { run(L"ms-settings:"), panels_close(); }, T(L"Windows settings", L"إعدادات ويندوز"), 15);
        iconbtn(id("qdraw"), {x + 70, y, 34, 34}, 0xEDC6, [] { fun_soon(0); }, T(L"Draw on the screen", L"الرسم على الشاشة"), 15);
        iconbtn(id("qgif"), {x + 106, y, 34, 34}, 0xE8B2, [] { fun_soon(1); }, T(L"Record a GIF", L"تسجيل GIF"), 15);
        if (cfg.b("usage.on", false)) iconbtn(id("use"), {x + 142, y, 34, 34}, 0xE9D2, [] { usage_open(), panels_close(); }, T(L"Screen time", L"وقت الشاشة"), 15);
    }
};

// ================================================================ home
struct Home : Panel {
    Edit todo;
    int month = 0;
    Home() {
        which = L"home";
        todo.enter = [this] {
            wstring t = trim(todo.t);
            if (t.empty()) return;
            todos.insert(todos.begin(), {t, false}), todo.put(L""), todos_save(), cards_tick(true);
        };
    }
    int fixed() const { return 92 + (prayer() ? 98 : 0) + (fast_now().what ? 46 : 0) + (media.any ? 122 : 0) + 64 + also_home_h() + 92 + 268; }
    int rows() const { return std::min({5, (int)todos.size(), std::max(also_home_h() ? 0 : 5, (room - fixed()) / 34)}); } // the calendar stays in sight
    bool prayer() const { return cfg.b("pray.home", true) && cfg.b("pray.on", pray_home()) && pray_ready(); }
    SIZE size() override { return {420, fixed() + rows() * 34}; }
    void paint() override {
        grow();
        Rc r = Rc{0, 0, W(), H()}.in(SH);
        back(r);
        float x = r.x + 18, w = r.w - 36, y = r.y + 16;
        SYSTEMTIME st;
        GetLocalTime(&st);
        if (demo) st = today();
        text(st.wHour < 5 ? T(L"Good night", L"تصبح على خير") : st.wHour < 12 ? T(L"Good morning", L"صباح الخير") : T(L"Good evening", L"مساء الخير"), {x, y, 220, 30}, 21, th.text, LEFT, 650);
        text(date_text(ar ? L"dddd، d MMMM yyyy" : L"dddd, d MMMM yyyy"), {x, y + 30, 240, 20}, 13, th.dim);
        text(time_text(), {x + w - 160, y - 2, 160, 40}, 32, th.text, RIGHT, 650);
        if (weather.ok) {
            wstring t = fmt(L"%.0f°  ", weather.t) + weather_text(weather.code);
            text(t, {x + w - 160, y + 34, 160, 20}, 12.5f, th.dim, RIGHT);
        }
        y += 68;
        if (prayer()) {
            PrayNow p = pray_now();
            Rc c{x, y, w, 86};
            uint64_t k = id("pray");
            int one = p.stage ? p.cur : p.next, iq = iqama_at(p, one);
            fill(c, 16 * th.radius, mix(th.fill, th.fill2, hov(k) * .5f));
            hit(k, c, [](const Ev&) { settings_open(L"pray"), panels_close(); }, CLICK, wstring(pray_name(p.next, p.next != 0)) + L" " + left_text(p.left));
            text(wstring(pray_name(one, p.stage || one)) + (p.stage ? L" · " : L" ") + pray_words(p), {c.x + 16, c.y + 8, w * .6f, 20}, 13, p.stage ? th.accent : th.text, LEFT, 650);
            if (iq >= 0) text(T(L"iqamah ", L"الإقامة ") + clock_text(iq), {c.r() - 156, c.y + 8, 140, 20}, 12.5f, th.dim, RIGHT, 600);
            float cw_ = (w - 12) / 5;
            int at = 0;
            for (int n : {0, 2, 3, 4, 5}) {
                Rc q{x + 6 + at++ * cw_, y + 32, cw_, 50};
                bool on = n == one;
                if (on) fill(q.in(2, 0), 12 * th.radius, th.accent);
                text(pray_name(n), {q.x, q.y + 6, q.w, 18}, 12, on ? th.on_accent : th.dim, CENTER, on ? 650 : 400);
                text(clock_text(p.m[n]), {q.x, q.y + 24, q.w, 20}, 14, on ? th.on_accent : th.text, CENTER, 650);
            }
            y += 98;
        }
        if (fast_now().what) fast_row(*this, {x, y, w, 36}), y += 46;
        if (media.any) {
            Rc c{x, y, w, 110};
            fill(c, 18 * th.radius, mix(th.fill, fade(media.tint, .28f), .6f));
            Rc a{c.x + 12, c.y + 12, 86, 86};
            if (media.art) img(media.art.Get(), a, 14 * th.radius);
            else fill(a, 14 * th.radius, th.fill2), glyph(0xE8D6, a, 28, th.dim);
            float tx = a.r() + 14, tw_ = c.r() - tx - 14;
            text(media.title, {tx, c.y + 12, tw_, 21}, 14.5f, th.text, LEFT, 650);
            text(media.artist, {tx, c.y + 32, tw_, 18}, 12.5f, th.dim);
            hit(id("mcgo"), a, [](const Ev&) { panels_close(), song_go(); }, CLICK, T(L"To the program that plays it", L"روح عالبرنامج اللي مشغّلها")), hit(id("mcgo2"), {tx, c.y + 10, tw_, 42}, [](const Ev&) { panels_close(), song_go(); });
            float f = media.dur > 0 ? (float)(media.now() / media.dur) : 0;
            Rc b{tx, c.y + 58, tw_, 5};
            fill(b, 3, th.fill2), fill({b.x, b.y, std::max(5.f, b.w * f), b.h}, 3, th.accent);
            if (tunes.size() > 1) {
                int at = 0;
                for (size_t i = 0; i < tunes.size(); ++i) if (tunes[i].key == media.key) at = (int)i;
                hit(id("tunes"), c, [](const Ev& e) { media_step(-e.wheel); }, WHEEL);
                dots(c.r() - 9, c.cy(), (int)tunes.size(), at);
                hit(id("tunes1"), {c.r() - 13, c.y, 13, c.h}, [](const Ev&) { media_step(1); }, CLICK, T(L"Scroll to the next sound", L"اسكرول للصوت اللي بعده"));
            }
            hit(id("seek"), b.in(0, -6), [](const Ev& e) { if (media.dur > 0) media_seek(e.fx * media.dur); });
            text(mmss(media.now()), {tx, c.y + 72, 50, 26}, 11.5f, th.dim), text(mmss(media.dur), {c.r() - 64, c.y + 72, 50, 26}, 11.5f, th.dim, RIGHT);
            const wchar_t ic[] = {0xE892, (wchar_t)(media.playing ? 0xE769 : 0xE768), 0xE893};
            for (int n = 0; n < 3; ++n) {
                float z = n == 1 ? 34.f : 28.f;
                Rc q{tx + tw_ / 2 + (n - 1) * 42.f * (rtl ? -1 : 1) - z / 2, c.y + 84 - z / 2, z, z};
                uint64_t k = id("mc", n);
                fill(q, z / 2, n == 1 ? mix(th.text, th.accent, hov(k)) : fade(th.fill2, hov(k)));
                glyph(ic[n], q, n == 1 ? 14.f : 13.f, n == 1 ? (th.light ? rgb(0xffffff) : rgb(0x101014)) : th.text);
                hit(k, q, [n](const Ev&) { media_cmd(n - 1); });
            }
            y += 122;
        }
        // timer
        Rc c{x, y, w, 52};
        fill(c, 16 * th.radius, th.fill);
        if (timer_.on) {
            ring(c.x + 27, c.cy(), 13, 3.4f, (float)(timer_.now() / timer_.total), th.accent, th.fill2);
            text(mmss(timer_.now()), {c.x + 54, c.y, 100, c.h}, 20, th.text, LEFT, 650);
            text(timer_.focus ? T(L"Focus", L"تركيز") : T(L"Timer", L"مؤقت"), {c.x + 140, c.y, 80, c.h}, 13, th.dim);
            iconbtn(id("tadd"), {c.r() - 118, c.y + 10, 32, 32}, 0xE710, [] { timer_.left += 60, timer_.total = std::max(timer_.total, timer_.now()); }, T(L"One minute more", L"زيد دقيقة"));
            iconbtn(id("tpause"), {c.r() - 82, c.y + 10, 32, 32}, timer_.paused ? 0xE768 : 0xE769, [] {
                double n = timer_.now();
                timer_.left = n, timer_.at = GetTickCount64(), timer_.paused = !timer_.paused, shell_update();
            });
            iconbtn(id("tstop"), {c.r() - 46, c.y + 10, 32, 32}, 0xE711, [] { timer_start(0, false); });
        } else {
            glyph(0xE916, {c.x + 14, c.y, 20, c.h}, 16, th.dim);
            text(T(L"Timer", L"مؤقت"), {c.x + 44, c.y, 80, c.h}, 13.5f, th.text, LEFT, 600);
            struct { const wchar_t* n; int m; } t[] = {{L"5", 5}, {L"15", 15}, {L"45", 45}};
            float bx = c.r() - 10 - 104;
            button(id("tf"), {bx, c.y + 9, 104, 34}, 0xE7C8, focus_name().c_str(), [] { focus_start(); }, true);
            for (int i = 2; i >= 0; --i) bx -= 48, button(id("tm", i), {bx, c.y + 9, 42, 34}, 0, t[i].n, [m = t[i].m] { timer_start(m * 60, false); });
        }
        y += 64;
        also_home(*this, x, y, w), y += also_home_h();
        // to-dos
        head(T(L"To do", L"المهام"), x + 2, y), y += 24;
        field(id("todo"), {x, y, w, 40}, todo, T(L"Add something and press Enter", L"أضف مهمة واكبس Enter"), 0xE710), y += 46;
        for (int i = 0; i < rows(); ++i) {
            auto& t = todos[i];
            Rc q{x, y, w, 32};
            uint64_t k = id("td", i), kx = id("tdx", i);
            float o = std::max(hov(k), hov(kx)), v = to(k ^ 3, t.done ? 1.f : 0.f, 24);
            fill(q, 9 * th.radius, fade(th.fill, o));
            Rc b{q.x + 8, q.cy() - 9, 18, 18};
            fill(b, 6, mix(th.fill2, th.accent, v));
            if (v > .3f) glyph(0xE73E, b, 10, fade(th.on_accent, v));
            text(t.t, {q.x + 36, q.y, q.w - 70, q.h - 1}, 13.5f, t.done ? th.dim : th.text);
            hit(k, q, [i](const Ev&) { if (i < (int)todos.size()) todos[i].done = !todos[i].done, todos_save(), cards_tick(true); });
            if (o > .1f) iconbtn(kx, {q.r() - 30, q.y + 3, 26, 26}, 0xE711, [i] { if (i < (int)todos.size()) todos.erase(todos.begin() + i), todos_save(), cards_tick(true); }, L"", 10);
            y += 34;
        }
        y += 14;
        // calendar
        SYSTEMTIME m = st;
        m.wDay = 1;
        int mm = m.wMonth - 1 + month + m.wYear * 12;
        m.wYear = (WORD)(mm / 12), m.wMonth = (WORD)(mm % 12 + 1);
        FILETIME ft;
        SystemTimeToFileTime(&m, &ft), FileTimeToSystemTime(&ft, &m); // fills in the weekday
        wchar_t b[64];
        GetDateFormatEx(ar ? L"ar-JO" : L"en-GB", 0, &m, L"MMMM yyyy", b, 64, nullptr);
        text(b, {x + 2, y, 200, 26}, 14, th.text, LEFT, 650);
        if (hijri_on()) { // a month of the one calendar lies in two of the other
            SYSTEMTIME e = day_plus(m, 27);
            Hijri p = hijri_of(m), q = hijri_of(e);
            wstring t = hijri_month(p.m);
            if (q.m != p.m) t += wstring(L" / ") + hijri_month(q.m);
            float bw_ = tw(b, 14, 650);
            text(t + fmt(L" %d", q.y), {x + 14 + bw_, y + 1, w - 90 - bw_, 26}, 12, th.dim);
        }
        iconbtn(id("mn"), {x + w - 30, y, 28, 26}, rtl ? 0xE76B : 0xE76C, [this] { ++month; }, L"", 11);
        iconbtn(id("mp"), {x + w - 60, y, 28, 26}, rtl ? 0xE76C : 0xE76B, [this] { --month; }, L"", 11);
        y += 32;
        int first = cfg.b("general.sunday", true) ? 0 : 1; // the week begins on Sunday or Monday
        const wchar_t *de[] = {L"Su", L"Mo", L"Tu", L"We", L"Th", L"Fr", L"Sa"}, *da[] = {L"أحد", L"اثنين", L"ثلاثاء", L"أربعاء", L"خميس", L"جمعة", L"سبت"};
        float cw = w / 7;
        for (int i = 0; i < 7; ++i) text(T(de[(i + first) % 7], da[(i + first) % 7]), {x + i * cw, y, cw, 20}, 11, th.dim, CENTER);
        y += 22;
        int skip = (m.wDayOfWeek - first + 7) % 7;
        static const int len[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        int n = len[m.wMonth - 1] + (m.wMonth == 2 && ((m.wYear % 4 == 0 && m.wYear % 100) || m.wYear % 400 == 0));
        for (int d = 1; d <= n; ++d) {
            int at = d - 1 + skip;
            Rc q{x + (at % 7) * cw, y + (at / 7) * 30.f, cw, 30};
            bool now = !month && d == st.wDay;
            if (now) fill({q.cx() - 14, q.cy() - 14, 28, 28}, 14 * th.radius, th.accent);
            text(std::to_wstring(d), q, 13, now ? th.on_accent : th.text, CENTER, now ? 700 : 400);
            bool has = remind_day(m.wYear, m.wMonth, d) > 0;
            if (has) fill({q.cx() - 2, q.b() - 6, 4, 4}, 2, now ? th.on_accent : th.accent);
            if (cfg.b("remind.on", true)) hit(id("cal", d), q, [y_ = m.wYear, m_ = m.wMonth, d](const Ev&) { panels_close(), remind_open_day(y_, m_, d); }, CLICK, has ? T(L"Reminders", L"التذكيرات") : L"");
        }
    }
};

// ================================================================ clipboard
struct ClipPanel : Panel {
    ClipPanel() { which = L"clip"; }
    SIZE size() override { return {400, std::min(560, 76 + std::max(2, (int)clips.size()) * 58 + (float_clip_there() ? 52 : 0) + (line_on() ? 52 : 0))}; }
    void paint() override {
        grow();
        Rc r = Rc{0, 0, W(), H()}.in(SH);
        back(r);
        text(T(L"Clipboard", L"الحافظة"), {r.x + 20, r.y + 14, 200, 32}, 17, th.text, LEFT, 650);
        if (!clips.empty()) iconbtn(id("clr"), {r.r() - 48, r.y + 14, 32, 32}, 0xE74D, [] { std::erase_if(clips, [](auto& c) { return !c.pinned; }); }, T(L"Clear all but the pinned", L"امسح الكل ما عدا المثبت"));
        if (cfg.b("line.on", true)) iconbtn(id("lineb"), {r.r() - (clips.empty() ? 48 : 84), r.y + 14, 32, 32}, 0xE8FD, [] { panels_close(), line_flip(); }, line_on() ? T(L"Stop copying one after another", L"وقّف النسخ ورا بعض") : T(L"Copy one after another, then paste in the same order", L"انسخ ورا بعض، والصق بنفس الترتيب"));
        Rc b{r.x + 12, r.y + 56, r.w - 24, r.h - 68};
        if (line_on()) { // several things wait for their Ctrl+V
            Rc q{b.x, b.y, b.w, 46};
            int n = line_left();
            fill(q, 13 * th.radius, fade(th.accent, .22f)), glyph(0xE8FD, {q.x + 10, q.y, 24, q.h}, 14, th.accent);
            text(n ? fmt(T(L"%d wait. Next: ", L"بالقائمة %d. اللي بعده: "), n) + line_next() : T(L"Copy the first one", L"انسخ أول إشي"), {q.x + 42, q.y, q.w - 84, q.h - 1}, 13, th.text, LEFT, 600);
            iconbtn(id("linex"), {q.r() - 38, q.y + 8, 30, 30}, 0xE711, [] { line_stop(); }, T(L"Stop and empty the list", L"وقّف وفضّي القائمة"), 11);
            b.y += 52, b.h -= 52;
        }
        if (float_clip_there()) { // a picture was copied: it can float above the windows
            Rc q{b.x, b.y, b.w, 46};
            uint64_t k = id("clipfloat");
            fill(q, 13 * th.radius, mix(th.fill, th.fill2, hov(k))), glyph(0xEB9F, {q.x + 10, q.y, 24, q.h}, 14, th.accent);
            text(T(L"A picture. Click to float it above the windows.", L"صورة. اكبس لتطوف فوق النوافذ."), {q.x + 42, q.y, q.w - 84, q.h - 1}, 13, th.text), glyph(0xE840, {q.r() - 36, q.y, 24, q.h}, 14, th.dim);
            hit(k, q, [](const Ev&) { panels_close(), float_clip(); });
            b.y += 52, b.h -= 52;
        }
        if (clips.empty()) {
            glyph(0xE77F, {b.x, b.y, b.w, 50}, 24, th.dim);
            text(T(L"What you copy shows up here. It stays in memory and is gone when Barq closes.", L"أي إشي بتنسخه بيطلع هون. بضل بالذاكرة بس، وبيختفي لما يسكّر برق."), {b.x + 30, b.y + 48, b.w - 60, 50}, 12.5f, th.dim, CENTER, 400, TF_WRAP | TF_TOP);
            return;
        }
        max_scroll = std::max(0.f, clips.size() * 58.f - b.h);
        clip(b);
        size_t from = hits.size();
        float y = b.y - to(id("scroll"), std::min(scroll, max_scroll), 24);
        for (size_t i = 0; i < clips.size(); ++i, y += 58) {
            if (y > b.b() || y < b.y - 58) continue;
            auto& c = clips[i];
            Rc q{b.x, y, b.w, 54};
            uint64_t k = id("clip", i), kp = id("cp", i), kd = id("cd", i), ka = id("ca", i);
            float o = std::max({hov(k), hov(kp), hov(kd), hov(ka)});
            fill(q, 13 * th.radius, mix(th.fill, th.fill2, o));
            wstring t = c.t.substr(0, 300);
            for (auto& ch : t) if (ch < 32) ch = L' ';
            t = trim(t);
            bool link = t.rfind(L"http", 0) == 0 && t.find(L' ') == wstring::npos;
            glyph(link ? 0xE71B : 0xE8E9, {q.x + 10, q.y, 24, q.h}, 14, c.pinned ? th.accent : th.dim);
            bool code = is_link(t);
            uint64_t kq = id("cq", i);
            if (code) o = std::max(o, hov(kq));
            text(t, {q.x + 42, q.y + 8, q.w - 54 - (code ? 126 : 96) * o, q.h - 16}, 13, th.text, LEFT, 400, TF_WRAP);
            hit(k, q, [t2 = c.t, code](const Ev& e) { if (e.kind == RCLICK) { if (code) ui([t2] { qr_open(t2); }); return; } panels_close(), clip_use(t2, cfg.b("clip.paste", true)); }, code ? CLICK | RCLICK : CLICK);
            if (o > .05f) {
                Rc b_{q.r() - 96, q.y + 12, 30, 30};
                fill(b_, 9 * th.radius, fade(th.fill2, hov(ka))), text(L"Aa", b_, 13, mix(th.dim, th.text, hov(ka)), CENTER, 650);
                hit(ka, b_, [t2 = c.t](const Ev&) { panels_close(), plain_text(t2); }, CLICK, T(L"Paste as plain text; what you copied last stays", L"الصقه كنص عادي، وآخر إشي نسخته بضل زي ما هو"));
            }
            if (o > .05f || c.pinned) {
                if (code) iconbtn(kq, {q.r() - 126, q.y + 12, 30, 30}, 0xED14, [t2 = c.t] { ui([t2] { qr_open(t2); }); }, T(L"QR code, for a phone", L"رمز QR، ليقرأه الموبايل"), 13);
                iconbtn(kp, {q.r() - 66, q.y + 12, 30, 30}, c.pinned ? 0xE77A : 0xE718, [i] { if (i < clips.size()) clips[i].pinned = !clips[i].pinned; }, L"", 12);
                iconbtn(kd, {q.r() - 36, q.y + 12, 30, 30}, 0xE711, [i] { if (i < clips.size()) clips.erase(clips.begin() + i); }, L"", 11);
            }
        }
        unclip(), trim_hits(from, b);
    }
};

// ================================================================ the shelf
struct ShelfPanel : Panel {
    ShelfPanel() { which = L"shelf"; }
    SIZE size() override { return {380, std::min(560, 126 + std::max(1, (int)shelf.size()) * 50)}; }
    void paint() override {
        grow();
        Rc r = Rc{0, 0, W(), H()}.in(SH);
        back(r);
        text(T(L"Shelf", L"الرف"), {r.x + 20, r.y + 14, 200, 32}, 17, th.text, LEFT, 650);
        if (!shelf.empty() && cfg.b("send.on", false)) iconbtn(id("shsend"), {r.r() - 84, r.y + 14, 32, 32}, 0xE724, [] { auto v = shelf; panels_close(), send_open(v); }, T(L"Send to another PC", L"ابعت لجهاز ثاني"));
        if (!shelf.empty()) iconbtn(id("clr"), {r.r() - 48, r.y + 14, 32, 32}, 0xE74D, [] { shelf_remove(vector<wstring>(shelf)); }, T(L"Empty the shelf. The files stay where they are.", L"فضّي الرف. الملفات نفسها بتضل مكانها."));
        Rc b{r.x + 12, r.y + 56, r.w - 24, r.h - 122};
        if (shelf.empty()) {
            text(T(L"Drag files onto the island and they wait here.", L"اسحب ملفات على الجزيرة وبيستنوك هون."), {r.x + 20, r.y + 56, r.w - 40, 48}, 13, th.dim, CENTER, 400, TF_WRAP);
            return;
        }
        max_scroll = std::max(0.f, shelf.size() * 50.f - b.h);
        clip(b);
        size_t from = hits.size();
        float y = b.y - to(id("scroll"), std::min(scroll, max_scroll), 24);
        for (size_t i = shelf.size(); i-- > 0; y += 50) {
            if (y > b.b() || y < b.y - 50) continue;
            wstring f = shelf[i];
            Rc q{b.x, y, b.w, 46};
            uint64_t k = idw("shf", f), kx = k + 1;
            float o = std::max(hov(k), hov(kx));
            fill(q, 13 * th.radius, mix(th.fill, th.fill2, o));
            if (auto* p = icon(f)) img(p, {q.x + 10, q.y + 9, 28, 28});
            else glyph(0xE8A5, {q.x + 10, q.y, 28, q.h}, 18, th.dim);
            bool pic_ = float_can(f);
            text(shelf_name(f), {q.x + 48, q.y, q.w - (pic_ ? 150 : 120), q.h - 1}, 13, th.text, LEFT, 500);
            hit(k, q, [this, f](const Ev& e) { if (e.kind == DOWN) held = 0, shelf_pull(h, {f}); }, DOWN, f);
            if (cfg.b("check.shelf", true)) iconbtn(kx ^ 3, {q.r() - 68, q.y + 8, 30, 30}, 0xEA18, [f] { panels_close(), check_open(f); }, T(L"Check it before opening it", L"افحصه قبل ما تفتحه"), 13);
            if (pic_) iconbtn(kx ^ 5, {q.r() - 98, q.y + 8, 30, 30}, 0xE840, [f] { panels_close(), float_file(f); }, T(L"Float it above the windows", L"طوّفها فوق النوافذ"), 13);
            iconbtn(kx, {q.r() - 38, q.y + 8, 30, 30}, 0xE711, [f] { shelf_remove({f}); }, T(L"Take it off the shelf", L"شيله عن الرف"), 11);
        }
        unclip(), trim_hits(from, b);
        Rc a{r.x + 12, r.b() - 56, r.w - 24, 42};
        uint64_t k = id("shall");
        fill(a, 14 * th.radius, mix(th.accent, th.text, hov(k) * .15f));
        text(shelf.size() == 1 ? T(L"Hold and drag it out", L"امسكه واسحبه") : T(L"Hold here to drag all of them", L"امسك من هون واسحبهم كلهم"), a, 13.5f, th.on_accent, CENTER, 650);
        hit(k, a, [this](const Ev& e) { if (e.kind == DOWN) held = 0, shelf_pull(h, vector<wstring>(shelf)); }, DOWN);
    }
};

// ================================================================ background apps
struct TrayPanel : Panel {
    TrayPanel() { which = L"tray", rtl = false; }
    int count() { return (int)std::count_if(tray.begin(), tray.end(), [](auto& t) { return !t.hidden && t.bmp; }); }
    SIZE size() override { int n = std::max(1, count()); return {std::max(160, std::min(6, n) * 44 + 24), (n + 5) / 6 * 44 + 24}; }
    void paint() override {
        grow();
        Rc r = Rc{0, 0, W(), H()}.in(SH);
        back(r);
        if (!count()) {
            text(try_mode ? T(L"In your taskbar", L"بشريط الويندوز") : T(L"Nothing here", L"ما في إشي"), r, 13, th.dim, CENTER);
            return;
        }
        int n = 0;
        for (auto& t : tray) {
            if (t.hidden || !t.bmp) continue;
            Rc c{r.x + 12 + (n % 6) * 44.f, r.y + 12 + (n / 6) * 44.f, 44, 44};
            uint64_t k = id("tray", (uint64_t)t.h ^ t.uid);
            fill(c.in(2), 11 * th.radius, fade(th.fill2, hov(k)));
            img(t.bmp.Get(), {c.cx() - 10, c.cy() - 10, 20, 20});
            hit(k, c, [t](const Ev& e) { tray_click(t, e.kind == RCLICK); }, CLICK | RCLICK, t.tip);
            ++n;
        }
    }
};

// ================================================================
static Panel* make(const wstring& w) {
    if (w == L"start") return new Start;
    if (w == L"quick") return new Quick;
    if (w == L"home") return new Home;
    if (w == L"clip") return new ClipPanel;
    if (w == L"shelf") return new ShelfPanel;
    return new TrayPanel;
}
void panel_open(const wchar_t* which, RECT anchor, HMONITOR m) {
    bool same = panel_is(which);
    panels_close();
    if (same) return;
    tip_hide();
    Panel* p = make(which);
    p->mon = m, p->s = demo ? 1 : dpi_of(m), p->anchor = anchor;
    if (MONITORINFO mi{sizeof mi}; !demo && GetMonitorInfoW(m, &mi)) p->s = std::min(p->s, (mi.rcMonitor.right - mi.rcMonitor.left) / (p->size().cx + 16.f)); // a narrow, upright screen
    p->create(true);
    p->put();
    if (demo) return;
    p->show(true), tone(TONE_PANEL);
    activate(p->h);
}
void panel_toggle_key(const wchar_t* which) {
    POINT p;
    GetCursorPos(&p);
    HMONITOR m = MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(m, &mi);
    RECT& r = mi.rcMonitor;
    float s = dpi_of(m);
    bool low = !wcscmp(which, L"start") && cfg.b("dock.on", true);
    int y = low ? r.bottom - (int)((cfg.f("dock.size", 44) + 30) * s) : r.top + (int)((cfg.f("bar.h", 34) + 6) * s);
    panel_open(which, {(r.left + r.right) / 2 - 10, low ? y : r.top, (r.left + r.right) / 2 + 10, low ? r.bottom : y}, m);
}
void panel_todo() {
    if (!panel_is(L"home")) panel_toggle_key(L"home");
    for (auto* p : open_panels()) if (auto* h = dynamic_cast<Home*>(p)) h->focus = &h->todo, h->touch();
}
void panels_close() { for (auto* p : open_panels()) p->hide(true); }
void panels_touch() {
    for (auto* p : open_panels()) p->touch();
    settings_touch();
}
bool panel_is(const wchar_t* which) {
    for (auto* p : open_panels()) if (p->which == which && p->shown && !p->closing) return true;
    return false;
}
bool selftest_panels() {
    double v = 0;
    bool ok = Calc::eval(L"2*(3+4)^2", v) && v == 98;
    ok &= Calc::eval(L"200*15%", v) && std::abs(v - 30) < 1e-9;
    ok &= Calc::eval(L"-2+5", v) && v == 3;
    ok &= !Calc::eval(L"7zip", v) && !Calc::eval(L"2024", v) && !Calc::eval(L"1/0", v) && !Calc::eval(L"(1+2", v);
    ok &= score(L"Visual Studio Code", L"vsc") == 70 && score(L"Notepad", L"note") == 100 && score(L"Paint", L"zz") == 0;
    ok &= score(L"إعدادات الصوت", norm(L"اعدادات")) == 100;
    ok &= letter_of(L"brave") == L'B' && letter_of(L"7-Zip") == L'#' && letter_of(L"\"Éclair\"") == L'E' && letter_of(L"إعدادات") == L'ا' && letter_of(L"آلة") == L'ا' && letter_of(L"ى") == L'ي' && letter_of(L"--") == L'#' && letter_of(L"") == L'#';
    auto l = letters_of({{L"Zed"}, {L"برق"}, {L"2048"}, {L"apple"}, {L"أداة"}, {L"Ant"}});
    ok &= l == (ar ? vector<wchar_t>{L'#', L'ا', L'ب', L'A', L'Z'} : vector<wchar_t>{L'#', L'A', L'Z', L'ا', L'ب'});
    return ok;
}
