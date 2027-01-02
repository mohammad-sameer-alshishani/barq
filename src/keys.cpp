// Shortcuts of their own: any combination of keys opens a program, a folder, a website or something Barq does.
// Also the window where one presses the keys and picks what they open; the quick wheel uses it as well.
#include "filewin.h"
#include <shldisp.h>

enum { HK_WHEEL = 240, HK_ASK = 241, HK_FIRST = 245, HK_MOST = 25 };
static constexpr UINT CA = MOD_CONTROL | MOD_ALT;

// ================================================================ combinations
Combo combo_read(const wstring& s) {
    Combo c;
    size_t p = s.find(L':');
    if (p == wstring::npos) return c;
    for (size_t i = 0; i < p; ++i) c.mods |= s[i] == L'C' ? MOD_CONTROL : s[i] == L'A' ? MOD_ALT : s[i] == L'S' ? MOD_SHIFT : s[i] == L'W' ? MOD_WIN : 0;
    c.vk = (UINT)_wtoi(s.c_str() + p + 1);
    return c.vk > 0 && c.vk < 255 ? c : Combo{};
}
wstring combo_write(const Combo& c) {
    if (!c.vk) return L"";
    wstring o;
    for (auto& [m, l] : {std::pair{MOD_CONTROL, L'C'}, {MOD_ALT, L'A'}, {MOD_SHIFT, L'S'}, {MOD_WIN, L'W'}}) if (c.mods & m) o += l;
    return o + fmt(L":%u", c.vk);
}
static wstring key_name(UINT vk) {
    if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) return wstring(1, (wchar_t)vk);
    if (vk >= VK_F1 && vk <= VK_F24) return fmt(L"F%u", vk - VK_F1 + 1);
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return fmt(L"Num %u", vk - VK_NUMPAD0);
    static const std::pair<UINT, const wchar_t*> l[] = {{VK_SPACE, L"Space"}, {VK_RETURN, L"Enter"}, {VK_TAB, L"Tab"}, {VK_ESCAPE, L"Esc"}, {VK_BACK, L"Backspace"}, {VK_DELETE, L"Del"}, {VK_INSERT, L"Ins"}, {VK_HOME, L"Home"}, {VK_END, L"End"},
        {VK_PRIOR, L"PgUp"}, {VK_NEXT, L"PgDn"}, {VK_LEFT, L"←"}, {VK_UP, L"↑"}, {VK_RIGHT, L"→"}, {VK_DOWN, L"↓"}, {VK_SNAPSHOT, L"PrtSc"}, {VK_PAUSE, L"Pause"}, {VK_SCROLL, L"ScrLk"}, {VK_CAPITAL, L"Caps"}, {VK_NUMLOCK, L"NumLk"}, {VK_APPS, L"Menu"},
        {VK_ADD, L"Num +"}, {VK_SUBTRACT, L"Num -"}, {VK_MULTIPLY, L"Num *"}, {VK_DIVIDE, L"Num /"}, {VK_DECIMAL, L"Num ."}, {VK_VOLUME_MUTE, L"Mute"}, {VK_VOLUME_DOWN, L"Vol -"}, {VK_VOLUME_UP, L"Vol +"}, {VK_MEDIA_NEXT_TRACK, L"Next"},
        {VK_MEDIA_PREV_TRACK, L"Prev"}, {VK_MEDIA_STOP, L"Stop"}, {VK_MEDIA_PLAY_PAUSE, L"Play"}, {VK_BROWSER_HOME, L"Web"}, {VK_LAUNCH_MAIL, L"Mail"}, {VK_LAUNCH_APP2, L"Calc"}};
    for (auto& [k, n] : l) if (k == vk) return n;
    if (UINT c = MapVirtualKeyW(vk, MAPVK_VK_TO_CHAR) & 0x7fff; c > 32) return wstring(1, (wchar_t)towupper((wchar_t)c)); // ; , / and so on, as on the keyboard
    return fmt(L"%u", vk);
}
static vector<wstring> key_names(const Combo& c) {
    vector<wstring> v;
    if (c.mods & MOD_WIN) v.push_back(L"Win");
    if (c.mods & MOD_CONTROL) v.push_back(L"Ctrl");
    if (c.mods & MOD_ALT) v.push_back(L"Alt");
    if (c.mods & MOD_SHIFT) v.push_back(L"Shift");
    if (c.vk) v.push_back(key_name(c.vk));
    return v;
}
wstring combo_text(const Combo& c) {
    wstring o;
    for (auto& n : key_names(c)) o += (o.empty() ? L"" : L"+") + n;
    return L"\u200E" + o + L"\u200E";
}
float combo_caps(Surface& u, float x, float cy, const Combo& c, float size, float a, bool paint) {
    auto v = key_names(c);
    if (u.rtl) std::reverse(v.begin(), v.end()); // on the screen always from left to right, as on the keyboard
    const float h = std::round(size * 1.9f), gap = size * .45f, x0 = x;
    for (size_t i = 0; i < v.size(); ++i) {
        float w = std::max(h, u.tw(v[i], size, 650) + size * 1.1f);
        if (paint) {
            Rc r{x, cy - h / 2, w, h};
            u.fill(r, size * .5f, fade(th.light ? rgb(0, .22f) : rgb(0xffffff, .10f), a)), u.fill({r.x, r.y, r.w, r.h - size * .16f}, size * .5f, fade(th.light ? rgb(0xffffff, .95f) : rgb(0xffffff, .16f), a));
            u.stroke({r.x, r.y, r.w, r.h}, size * .5f, fade(th.line, a)), u.text(v[i], {r.x, r.y - size * .1f, r.w, r.h - size * .1f}, size, fade(th.text, a), CENTER, 650);
        }
        x += w + (i + 1 < v.size() ? gap : 0);
    }
    return x - x0;
}

// ---------------------------------------------------------------- which ones are not to be had
int combo_bad(const Combo& c) {
    UINT k = c.vk, m = c.mods;
    if (!k) return COMBO_NONE;
    bool ctrl = m & MOD_CONTROL, alt = m & MOD_ALT, win = m & MOD_WIN, shift = m & MOD_SHIFT;
    if (win && k == 'L') return COMBO_WINDOWS;
    if (alt && !win && (k == VK_TAB || k == VK_ESCAPE || k == VK_F4 || (k == VK_SPACE && !ctrl))) return COMBO_WINDOWS;
    if (ctrl && !win && (k == VK_ESCAPE || (alt && k == VK_DELETE))) return COMBO_WINDOWS;
    if (win && k == VK_TAB) return COMBO_WINDOWS;
    if (m == CA && ((k >= '1' && k <= '9') || (k < 128 && strchr("BOTCWPLHDMSXGV", (int)k)))) return COMBO_BARQ;
    if (k == VK_SNAPSHOT && !alt && !win && !shift && cfg.s("shot.key", L"s") == (ctrl ? L"ctrlprint" : L"print")) return COMBO_BARQ;
    if (win && !ctrl && !alt && !shift && k == 'V' && cfg.b("keys.win", true)) return COMBO_BARQ;
    bool extra = (k >= VK_F1 && k <= VK_F24) || (k >= VK_BROWSER_BACK && k <= VK_LAUNCH_APP2) || k == VK_PAUSE || k == VK_SCROLL || k == VK_SNAPSHOT; // keys nobody writes with
    if (!ctrl && !alt && !win) return extra ? COMBO_OK : COMBO_TYPING;
    if (ctrl && !alt && !win) { // copying, jumping from word to word
        if (!extra && (k <= VK_DELETE || (k >= VK_LWIN && k <= VK_APPS))) return COMBO_EDIT;
        if (k < 128 && strchr("ACVXZY", (int)k)) return COMBO_EDIT;
    }
    if (alt && !ctrl && !win && (k <= VK_DELETE || (k >= VK_NUMPAD0 && k <= VK_NUMPAD9)) && !extra) return COMBO_EDIT; // Alt with numbers writes letters, with arrows it goes back
    return COMBO_OK;
}
const wchar_t* combo_why(int bad) {
    switch (bad) {
    case COMBO_TYPING: return T(L"That is needed for typing. Add Ctrl, Alt or the Windows key.", L"هاد بلزمك بالكتابة. زيد معه Ctrl أو Alt أو زر الويندوز.");
    case COMBO_EDIT: return T(L"Every program needs that one for writing and moving around. Try another.", L"هاد بتستعمله كل البرامج بالكتابة والتنقل. جرّب غيره.");
    case COMBO_BARQ: return T(L"Barq uses that one itself. Try another.", L"هاد برق نفسه ماخذه. جرّب غيره.");
    case COMBO_WINDOWS: return T(L"Windows keeps that one for itself. Try another.", L"هاد ويندوز ما بيعطيه لحدا. جرّب غيره.");
    }
    return L"";
}
// On some keyboards Ctrl+Alt is the same as AltGr, and writes a letter.
static wstring combo_writes(const Combo& c) {
    if ((c.mods & ~MOD_SHIFT) != CA) return L"";
    HKL l[16];
    int n = GetKeyboardLayoutList(16, l);
    BYTE st[256]{};
    st[VK_CONTROL] = st[VK_LCONTROL] = st[VK_MENU] = st[VK_RMENU] = 0x80;
    if (c.mods & MOD_SHIFT) st[VK_SHIFT] = st[VK_LSHIFT] = 0x80;
    for (int i = 0; i < n; ++i) {
        wchar_t b[8]{};
        if (ToUnicodeEx(c.vk, MapVirtualKeyExW(c.vk, MAPVK_VK_TO_VSC, l[i]), st, b, 8, 4, l[i]) > 0 && b[0] > 32) return wstring(1, b[0]);
    }
    return L"";
}
bool keys_ours() {
#ifdef BARQ_PROF
    if (cfg.b("hotkey.test", false)) return true;
#endif
    return !demo && !try_mode;
}
bool combo_free(const Combo& c) {
    if (!c.vk || !RegisterHotKey(host, HK_ASK, c.mods | MOD_NOREPEAT, c.vk)) return false;
    UnregisterHotKey(host, HK_ASK);
    return true;
}

// ================================================================ what they open
wstring apps_write(const vector<App>& v) { // name>target>key>arguments|...
    wstring o;
    for (auto& a : v) {
        wstring n = a.name, l;
        std::erase_if(n, [](wchar_t c) { return c == L'>' || c < 32; });
        l = n + L" >" + a.target + L" >" + a.key + L" >" + a.args; // a space, or an empty one would be lost
        for (auto& c : l) if (c == L'|') c = 1; else if (c < 32) c = L' ';
        o += (o.empty() ? L"" : L"|") + l;
    }
    return o;
}
vector<App> apps_read(const wstring& s) {
    vector<App> v;
    for (auto& e : split(s, L'|')) {
        wstring l = e, p[4];
        for (auto& c : l) if (c == 1) c = L'|';
        size_t at = 0;
        for (int i = 0; i < 4; ++i) { size_t b = i < 3 ? l.find(L'>', at) : wstring::npos; p[i] = trim(l.substr(at, b == wstring::npos ? b : b - at)); if (b == wstring::npos) break; at = b + 1; }
        if (!p[1].empty()) v.push_back({p[0], p[1], p[3], p[2], lower(p[0])});
    }
    return v;
}
static const Kind own_acts[] = {
    {L"barq:start", L"Start", L"قائمة ابدأ", 0xE945}, {L"barq:quick", L"Quick settings", L"الإعدادات السريعة", 0xE767}, {L"barq:home", L"Home: player, timer, calendar", L"اللوحة: موسيقى ومؤقت وتقويم", 0xE80F},
    {L"barq:clip", L"Clipboard", L"الحافظة", 0xE77F}, {L"barq:shelf", L"Shelf for files", L"رف الملفات", 0xE838}, {L"barq:settings", L"Barq settings", L"إعدادات برق", 0xE713},
    {L"barq:shot", L"Screenshot", L"لقطة شاشة", 0xE722}, {L"barq:text", L"Copy text from the screen", L"نسخ نص من الشاشة", 0xE8D2}, {L"barq:color", L"Pick a colour", L"لاقط ألوان", 0xEF3C},
    {L"barq:tabs", L"All open windows", L"كل النوافذ المفتوحة", 0xE7C4}, {L"barq:desktop", L"Show the desktop", L"إظهار سطح المكتب", 0xE8FC}, {L"barq:hide", L"Hide everything", L"إخفاء كل إشي", 0xED1A},
    {L"barq:top", L"This window always in front", L"هالنافذة دايماً فوق", 0xE718}, {L"barq:layout", L"Windows to their places", L"النوافذ لأماكنها", 0xE737}, {L"barq:dim", L"Dim the other screens", L"تعتيم الشاشات الثانية", 0xE793},
    {L"barq:play", L"Music: play or pause", L"الموسيقى: تشغيل أو وقف", 0xE768}, {L"barq:next", L"Next song", L"الأغنية اللي بعدها", 0xE893}, {L"barq:prev", L"Previous song", L"الأغنية اللي قبلها", 0xE892},
    {L"barq:mute", L"Sound on or off", L"كتم الصوت أو تشغيله", 0xE74F}, {L"barq:focus", L"Focus on or off", L"التركيز: بدء أو وقف", 0xE7C8}, {L"barq:dark", L"Windows dark or light", L"ويندوز غامق أو فاتح", 0xE708},
    {L"barq:wmax", L"Window: large or as before", L"النافذة: تكبير أو زي ما كانت", 0xE922}, {L"barq:wmin", L"Window: minimise", L"النافذة: تصغير", 0xE921}, {L"barq:wclose", L"Window: close", L"النافذة: إغلاق", 0xE8BB},
    {L"barq:wback", L"Page back", L"الصفحة اللي قبل", 0xE72B}, {L"barq:wnext", L"Page forward", L"الصفحة اللي بعد", 0xE72A}, {L"barq:wfresh", L"Load again (F5)", L"تحديث (F5)", 0xE72C},
    {L"barq:wtab", L"Close the tab", L"إغلاق التبويب", 0xE894}, {L"barq:wuntab", L"Bring back the closed tab", L"رجّع التبويب اللي تسكّر", 0xE7A7}, {L"barq:wtabnext", L"Next tab", L"التبويب اللي بعده", 0xE76C}, {L"barq:wtabprev", L"Tab before", L"التبويب اللي قبله", 0xE76B},
    {L"barq:timer", L"Timer: how many minutes?", L"مؤقت: كم دقيقة؟", 0xE916}, {L"barq:sound", L"Another sound device", L"بدّل جهاز الصوت", 0xE7F6}, {L"barq:hush", L"Barq keeps quiet, or no longer", L"برق ما يزعجك، أو يرجع", 0xE7ED},
    {L"barq:twist", L"Text in the wrong language: turn it round", L"نص باللغة الغلط: اقلبه", 0xE8C1},
    {L"barq:monitor", L"Game monitor", L"مراقب الألعاب", 0xE7FC}, {L"barq:calm", L"Calm screen", L"شاشة الهدوء", 0xE7F8}, {L"barq:pclock", L"Lock the PC", L"قفل الجهاز", 0xE72E}, {L"barq:sleep", L"Sleep", L"سكون", 0xE708},
};
static wchar_t page_icon(const wstring& u) {
    static const std::pair<const wchar_t*, wchar_t> l[] = {{L"barq:tasks", 0xE9D9}, {L"barq:month", 0xE9D2}, {L"barq:slow", 0xE7E8}, {L"barq:matches", 0xE805}, {L"barq:long", 0xE722}, {L"barq:tapes", 0xE7C8}, {L"barq:record", 0xE7C8}, {L"barq:usage", 0xE9D2}, {L"barq:mic", 0xE720}, {L"barq:back", 0xE7A7}, {L"barq:reminders", 0xEA8F}, {L"barq:adhkar", 0xE734}, {L"barq:draw", 0xEDC6}, {L"barq:gif", 0xE8B2},
        {L"barq:pictures", 0xEB9F}, {L"barq:rename", 0xE8AC}, {L"barq:twins", 0xE8C8}, {L"barq:side", 0xE7F4}, {L"barq:tidy", 0xE896}, {L"barq:disk", 0xEDA2}, {L"barq:health", 0xE95E}, {L"barq:games", 0xE7FC}, {L"barq:ping", 0xEC05}, {L"barq:uses", 0xE722}, {L"barq:helper", 0xE945}, {L"barq:lock", 0xE72E}, {L"barq:listen", 0xE720}, {L"barq:board", 0xE70F}, {L"barq:find", 0xE721}, {L"barq:mycards", 0xF246}, {L"barq:float", 0xE840}, {L"barq:readqr", 0xED14}, {L"barq:sessions", 0xE916}, {L"barq:backup", 0xE777}, {L"barq:workshop", 0xE790}, {L"barq:groups", 0xE737}, {L"barq:updates", 0xE895}, {L"barq:line", 0xE8FD}, {L"barq:pip", 0xE8A7}, {L"barq:nest", 0xE80F}};
    for (auto& [k, i] : l) if (u == k) return i;
    return 0xE945;
}
struct Act { App a; wchar_t icon; };
static const vector<Act>& acts() { // asked for by every row that is painted, so it is kept for a second
    static vector<Act> v;
    static ULONGLONG at = 0;
    static bool l = false;
    if (ULONGLONG n = GetTickCount64(); !v.empty() && l == ar && n - at < 1000) return v; else at = n, l = ar, v.clear();
    auto add = [&](const wstring& u, const wstring& n, wchar_t i) { v.push_back({{n, u, L"", u, lower(n)}, i}); };
    for (auto& k : own_acts) add(k.id, T(k.en, k.arb), k.icon);
    for (auto& k : barq_pages()) add(k.id, T(k.en, k.arb), page_icon(k.id));
    for (auto& n : tapes_names()) add(L"barq:tape:" + n, wstring(T(L"Do again: ", L"عيد: ")) + n, 0xE7C8);
    for (auto& m : modes_list()) add(L"barq:mode:" + m.id, wstring(T(L"Mode: ", L"وضع: ")) + m.name, m.icon);
    return v;
}
vector<App> acts_all() { vector<App> v; for (auto& a : acts()) v.push_back(a.a); return v; }
static bool is_act(const App& a) { return a.target.rfind(L"barq:", 0) == 0; }
static bool is_web(const App& a) { return a.target.find(L"://") != wstring::npos; }
wstring act_name(const App& a) {
    if (is_act(a)) for (auto& x : acts()) if (x.a.target == a.target) return x.a.name;
    return a.name.empty() ? a.target : a.name;
}
void act_icon(Surface& u, const App& a, Rc r, Col c, float al) {
    wchar_t g = is_web(a) ? 0xE774 : 0;
    if (is_act(a)) { g = 0xE945; for (auto& x : acts()) if (x.a.target == a.target) g = x.icon; }
    if (g) u.glyph(g, r, r.h * .74f, fade(c, al));
    else if (auto* p = icon(a.target)) u.img(p, r, 0, al);
    else u.glyph(0xE8FC, r, r.h * .7f, fade(c, al));
}
#ifdef BARQ_PROF
bool only_said(const wstring& w) { wstring f = data_dir() + L"\\said.txt"; write_file(f, read_file(f) + utf8(w) + "\n"); return true; }
#else
bool only_said(const wstring&) { return false; }
#endif
static void act_barq(const wstring& w) {
    auto is = [&](const wchar_t* x) { return w == x; };
    for (auto* p : {L"start", L"quick", L"home", L"clip", L"shelf"}) if (is(p)) return panel_toggle_key(p);
    if (is(L"settings")) return settings_open();
    if (is(L"tasks")) return tasks_open();
    if (is(L"shot")) return shot_open();
    if (is(L"text") || is(L"color")) return lens_open(is(L"color"));
    if (is(L"tabs")) return corner_go(L"windows");
    if (is(L"calm")) return corner_go(w);
    if (is(L"top")) return wintools_key(140);
    if (is(L"dim")) return cfg.set("dim.on", !cfg.b("dim.on", false));
    if (is(L"monitor")) return cfg.set("overlay.on", !cfg.b("overlay.on", false));
    if (is(L"focus")) return timer_.on && timer_.focus ? timer_start(0, false) : focus_start();
    if (is(L"timer") || is(L"sound")) {
        POINT p;
        GetCursorPos(&p);
        HMONITOR m = MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST);
        return is(L"timer") ? isle_open(PG_TIMER, m) : isle_sound(m);
    }
    if (is(L"hush")) {
        bool on = !hushed();
        cfg.set("mode.hush", on);
        return note_say({L"", 0xE7ED, on ? T(L"Barq keeps quiet", L"برق ساكت هسا") : T(L"Barq speaks up again", L"برق رجع يحكيلك"), L"", {0, 0, 0, 0}, true}, 1800);
    }
    if (is(L"layout")) return layouts.empty() ? settings_open(L"wins") : layout_apply(0);
    for (auto* p : {L"desktop", L"hide", L"play", L"next", L"prev", L"mute", L"dark", L"pclock", L"sleep"}) if (is(p) && only_said(w)) return; // these reach beyond Barq
    if (is(L"desktop")) { // not with Win+D: the keys of the shortcut are still down
        ComPtr<IShellDispatch4> d;
        if (SUCCEEDED(CoCreateInstance(CLSID_Shell, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&d)))) d->ToggleDesktop();
        return;
    }
    if (is(L"hide")) return hide_all();
    if (is(L"play") || is(L"next") || is(L"prev")) return media_cmd(is(L"play") ? 0 : is(L"next") ? 1 : -1);
    if (is(L"mute")) return set_mute(!sound.mute);
    if (is(L"dark")) return set_dark_mode(!dark_mode());
    if (is(L"pclock")) return power(0);
    if (is(L"sleep")) return power(1);
    if (!day_go(L"barq:" + w)) barq_go(w);
}
void act_go(const App& a) {
    if (a.target.empty()) return;
    if (is_act(a)) return act_barq(a.target.substr(5));
    if (cfg.b("hotkey.front", true) && !is_web(a) && !a.key.empty() && !PathIsDirectoryW(a.target.c_str())) { // it is open already: its window comes to the front
        wins_refresh();
        HWND f = GetForegroundWindow();
        for (auto& w : wins) if (w.key == a.key && w.h == f) { f = nullptr; break; } // in front already, then they want another one
        if (f) for (auto& w : wins) if (w.key == a.key) return activate(w.h);
    }
    launch(a);
}

// ================================================================ the list
struct Way { Combo c; App a; };
static vector<Way> ways;
static vector<bool> got; // Windows gave them to us
static vector<Way> ways_read(const wstring& s) { // CA:75>name>target>...
    vector<Way> v;
    for (auto& e : split(s, L'|')) {
        size_t p = e.find(L'>');
        if (p == wstring::npos) continue;
        Combo c = combo_read(trim(e.substr(0, p)));
        auto a = apps_read(e.substr(p + 1));
        if (combo_bad(c) || a.size() != 1 || v.size() >= HK_MOST || std::any_of(v.begin(), v.end(), [&](auto& w) { return w.c == c; })) continue;
        v.push_back({c, a[0]});
    }
    return v;
}
static wstring ways_write(const vector<Way>& v) {
    wstring o;
    for (auto& w : v) o += (o.empty() ? L"" : L"|") + combo_write(w.c) + L">" + apps_write({w.a});
    return o;
}
static void ways_drop() { for (int i = 0; i < HK_MOST; ++i) UnregisterHotKey(host, HK_FIRST + i); }
static void ways_take() {
    ways_drop(), ways = ways_read(cfg.s("hotkey.list")), got.assign(ways.size(), true);
    if (!keys_ours() || !cfg.b("hotkey.on", true)) return;
    for (size_t i = 0; i < ways.size(); ++i) got[i] = RegisterHotKey(host, HK_FIRST + (int)i, ways[i].c.mods | MOD_NOREPEAT, ways[i].c.vk);
}
static void ways_keep(const vector<Way>& v) { cfg.set("hotkey.list", ways_write(v)); }
void ways_init() { if (!demo) ways_take(), wheel_keys(); }
void ways_changed(const string& k) {
    auto is = [&](const char* p) { return k.empty() || k.rfind(p, 0) == 0; };
    if (is("wheel.")) wheel_keys(); // first: a shortcut may have been freed
    if (is("hotkey.")) ways_take();
    if (is("island.waves") || is("look.song")) song_tick(), shell_update();
}
void ways_tick() {
    song_tick();
    static unsigned n = 0;
    if (++n % 60 || !keys_ours() || !cfg.b("hotkey.on", true)) return;
    for (size_t i = 0; i < ways.size(); ++i) // the program that had it may be gone
        if (!got[i] && RegisterHotKey(host, HK_FIRST + (int)i, ways[i].c.mods | MOD_NOREPEAT, ways[i].c.vk)) got[i] = true, settings_touch();
}
void ways_key(int n) {
    if (n == HK_WHEEL) return wheel_open(true);
    if (n >= HK_FIRST && n < HK_FIRST + (int)ways.size()) act_go(App(ways[n - HK_FIRST].a));
}
void ways_end() { ways_drop(), UnregisterHotKey(host, HK_WHEEL), waves_end(), tones_end(); }

// ================================================================ press the keys, pick what they open
namespace {
struct AskWin : WinFrame {
    int what;
    Combo c, was;
    App a;
    std::function<void(const Combo&, const App&)> done;
    Edit q;
    bool rec = false, taken = false, fresh = false; // fresh: a combination was just pressed, its keys may still be down
    UINT held_ = 0;    // the keys beside the main one that are down now
    wstring says;      // about the keys
    int bad = 0;
    struct Row { App a; const wchar_t* head = nullptr; };
    vector<Row> rows;
    unsigned gen = 0;
    float top = 0;     // where the list begins
    static AskWin* rec_win;
    static HHOOK hook;

    AskWin(int w, const wstring& t, const Combo& c0, const App& a0) : WinFrame(w == ASK_WHAT ? 0xE710 : 0xE765, t.c_str()), what(w), c(c0), was(c0), a(a0) {
        q.changed = [this] { scroll = 0, fill_rows(); };
        q.enter = [this] { if (q.t.empty() || rows.empty()) return; if (what != ASK_WHAT && a.target == rows[0].a.target) end(); else choose(rows[0].a); };
        apps_scan(), fill_rows();
    }
    ~AskWin() { stop(); }
    void closed() override;

    // While keys are waited for they come from a hook: a combination that another program has would never arrive here otherwise, and that program would start.
    static LRESULT CALLBACK on_key(int code, WPARAM w, LPARAM l) {
        auto* k = (KBDLLHOOKSTRUCT*)l;
        if (code == HC_ACTION && rec_win && !(k->flags & LLKHF_INJECTED) && GetForegroundWindow() == rec_win->h) { rec_win->press(k->vkCode, w == WM_KEYDOWN || w == WM_SYSKEYDOWN); return 1; }
        return CallNextHookEx(nullptr, code, w, l);
    }
    void listen() {
        rec = true, held_ = 0, focus = nullptr, rec_win = this, touch();
        if (!hook) hook = SetWindowsHookExW(WH_KEYBOARD_LL, on_key, GetModuleHandleW(nullptr), 0);
    }
    void stop() {
        if (rec_win == this) rec_win = nullptr;
        if (hook && !rec_win) UnhookWindowsHookEx(hook), hook = nullptr;
        rec = false, held_ = 0;
    }
    void press(UINT vk, bool down) {
        UINT m = vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL ? MOD_CONTROL : vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU ? MOD_ALT : vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT ? MOD_SHIFT : vk == VK_LWIN || vk == VK_RWIN ? MOD_WIN : 0;
        touch();
        if (m) { if (down && !(held_ & m)) fresh = false; held_ = down ? held_ | m : held_ & ~m; if (!rec && !held_) stop(); return; }
        if (!rec || !down || vk == VK_PACKET || vk >= 0xE5) return;
        if (vk == VK_ESCAPE && !held_) { c = was, judge(), stop(); return; }
        c = {held_, vk}, fresh = true, judge();
        rec = bad == COMBO_TYPING || bad == COMBO_EDIT || bad == COMBO_WINDOWS || bad == COMBO_BARQ || taken; // then they press another one
        if (!rec && !held_) stop(); // otherwise the hook goes when the last key is up
    }
    void judge() {
        bad = combo_bad(c), taken = false, says.clear();
        if (bad) { says = combo_why(bad); return; }
        if (c == was) return;
        if (c == combo_read(cfg.s("wheel.key", L"CA:81")) && cfg.b("wheel.on", true)) { taken = true, says = T(L"That one opens the quick wheel.", L"هاد بيفتح الدولاب السريع."); return; }
        for (auto& w : ways) if (w.c == c) { taken = true, says = T(L"It opens this already: ", L"هاد أصلاً بيفتح: ") + act_name(w.a); return; }
        if (!combo_free(c)) taken = true, says = T(L"Another program has this one already. Try another.", L"في برنامج ثاني ماخذ هالاختصار. جرّب غيره.");
        else if (auto x = combo_writes(c); !x.empty()) says = fmt(T(L"It works, but on one of your keyboards it writes %s", L"بيشتغل، بس على واحد من كيبورداتك هاد بيكتب %s"), x.c_str());
        else says = T(L"Nobody else has it", L"ما حدا ماخذه، وصار إلك");
    }
    LRESULT message(UINT m, WPARAM w, LPARAM l, bool& d) override {
        if (rec_win == this && (m == WM_KEYDOWN || m == WM_SYSKEYDOWN || m == WM_KEYUP || m == WM_SYSKEYUP)) return press((UINT)w, m == WM_KEYDOWN || m == WM_SYSKEYDOWN), d = true, 0;
        if (rec_win == this && (m == WM_CHAR || m == WM_SYSCHAR || m == WM_SYSCOMMAND)) return d = true, 0;
        if (m == WM_ACTIVATE && LOWORD(w) == WA_INACTIVE && rec_win == this) stop(), touch();
        return WinFrame::message(m, w, l, d);
    }

    void fill_rows() {
        rows.clear(), gen = apps_gen;
        wstring s_;
        for (auto& w : words_of(q.t)) s_ += (s_.empty() ? L"" : L" ") + w;
        auto fits = [&](const wstring& n) { if (s_.empty()) return true; wstring o; for (auto& w : words_of(n)) o += w + L" "; return o.find(s_) != wstring::npos; };
        if (wstring u; [&] { bool link; return qr_typed(q.t, u, link) && link; }()) rows.push_back({{u.substr(u.find(L"://") + 3), u, L"", u, L""}, T(L"Website", L"موقع")});
        auto part = [&](const wchar_t* h_, const vector<App>& v) { bool first = true; for (auto& x : v) if (fits(x.name)) rows.push_back({x, first ? h_ : nullptr}), first = false; };
        part(T(L"Barq", L"برق"), acts_all()), part(T(L"Programs", L"البرامج"), all_apps);
    }
    void choose(const App& x) {
        a = x, touch();
        if (what == ASK_WHAT) end();
    }
    bool good() const { return (!(what & ASK_KEYS) || (c.vk && !bad && !taken)) && (!(what & ASK_WHAT) || !a.target.empty()); }
    void end() {
        if (!good()) return;
        auto f = done;
        stop(), hide(true);
        if (f) f(c, a);
    }
    void from_disk(bool folder) {
        auto v = files_ask(h, !folder);
        if (v.empty()) return;
        wstring n = name_of(v[0]);
        if (!folder) if (Win w{nullptr, L"", app_key(v[0]), v[0]}; lower(v[0]).ends_with(L".exe")) n = app_name(w);
        choose({n, v[0], L"", folder ? L"" : app_key(v[0]), lower(n)});
    }
    void wheel(int d) override { if (what & ASK_WHAT) scroll = std::clamp(scroll - d * 88.f, 0.f, most); }

    void paint() override {
        Rc r = frame_();
        if (gen != apps_gen) fill_rows();
        float y = r.y;
        if (what & ASK_KEYS) {
            Rc b{r.x, y, r.w, 104};
            bool on = rec_win == this && rec;
            fill(b, 16 * th.radius, mix(th.fill, th.fill2, on ? .6f : hov(id("rec")))), stroke(b, 16 * th.radius, on ? th.accent : th.line, on ? 2.f : 1.f);
            const bool part_ = held_ && rec && !fresh;
            Combo show = part_ ? Combo{held_, 0} : c;
            float cy = b.y + (says.empty() && !on ? b.h / 2 : 40);
            if (show.mods || show.vk) { float w_ = combo_caps(*this, 0, 0, show, 19, 1, false); combo_caps(*this, b.cx() - w_ / 2, cy, show, 19); }
            else text(on ? T(L"Press the keys now, all together", L"اكبس الأزرار هسا، كلها مع بعض") : T(L"Click here, then press the keys", L"اكبس هون، وبعدها اكبس الأزرار"), {b.x + 20, cy - 16, b.w - 40, 32}, 17, on ? th.text : th.dim, CENTER, 600);
            bool no = bad > COMBO_NONE || taken;
            wstring sub = part_ ? wstring(T(L"and one more key...", L"وكمان زر...")) : !says.empty() ? says : on ? wstring(T(L"For example Ctrl+Alt and a letter. Esc leaves it as it was.", L"مثلاً Ctrl+Alt وحرف. وEsc بيخليه زي ما كان.")) : L"";
            text(sub, {b.x + 16, b.y + 70, b.w - 32, 24}, 13, part_ ? th.dim : no ? rgb(th.light ? 0xc93636 : 0xff7b7b) : !says.empty() ? th.accent : th.dim, CENTER, 600);
            hit(id("rec"), b, [this](const Ev&) { if (rec_win == this && rec) stop(); else listen(); });
            y += b.h + 16;
        }
        const float foot = 50;
        if (what & ASK_WHAT) {
            if (what & ASK_KEYS) {
                text(T(L"What does it open?", L"شو بيفتح؟"), {r.x + 4, y, 200, 26}, 14, th.text, LEFT, 650);
                if (!a.target.empty()) {
                    wstring n = act_name(a);
                    float nw = std::min(r.w - 250, tw(n, 13.5f, 650)), bx = r.r() - nw - 44;
                    fill({bx, y - 2, nw + 44, 30}, 15 * th.radius, fade(th.accent, .22f)), act_icon(*this, a, {bx + 10, y + 3, 20, 20}, th.accent);
                    text(n, {bx + 36, y - 2, nw + 2, 29}, 13.5f, th.text, LEFT, 650);
                }
                y += 34;
            }
            field(id("q"), {r.x, y, r.w, 42}, q, T(L"Search, or type a website: youtube.com", L"دوّر، أو اكتب موقع: youtube.com"), 0xE721);
            y += 50;
            Rc l{r.x, y, r.w, r.b() - foot - y - 8};
            size_t from = hits.size();
            clip(l);
            float ry = l.y - to(id("scroll"), scroll, 24), y0 = ry;
            for (size_t i = 0; i < rows.size(); ++i) {
                auto& x = rows[i];
                if (x.head) { if (ry < l.b() && ry > l.y - 30) text(x.head, {l.x + 6, ry + 4, l.w, 22}, 12.5f, th.accent, LEFT, 700); ry += 28; }
                if (ry < l.b() && ry > l.y - 40) {
                    Rc c_{l.x, ry, l.w - 8, 40};
                    uint64_t k = idw("askrow", x.a.target);
                    bool on = x.a.target == a.target;
                    fill(c_.in(0, 1), 11 * th.radius, on ? fade(th.accent, .22f) : fade(th.fill2, hov(k)));
                    act_icon(*this, x.a, {c_.x + 12, c_.y + 9, 22, 22}, on ? th.accent : th.dim);
                    text(x.a.name, {c_.x + 46, c_.y, c_.w - 90, c_.h - 1}, 13.5f, th.text, LEFT, on ? 650 : 500);
                    if (on) glyph(0xE73E, {c_.r() - 34, c_.y, 24, c_.h}, 13, th.accent);
                    hit(k, c_, [this, z = x.a](const Ev&) { choose(z); });
                }
                ry += 40;
            }
            most = std::max(0.f, ry - y0 - l.h), scroll = std::min(scroll, most);
            if (rows.empty()) text(T(L"Nothing is called that", L"ما في إشي بهالاسم"), {l.x, l.y + 30, l.w, 30}, 13.5f, th.dim, CENTER);
            unclip(), trim_hits(from, l), bar_(l, scroll);
        }
        float by = r.b() - 40;
        if (what & ASK_WHAT) {
            button(id("dir"), {r.x, by, 118, 40}, 0xE8B7, T(L"A folder", L"مجلد"), [this] { from_disk(true); });
            button(id("file"), {r.x + 126, by, 118, 40}, 0xE8E5, T(L"A file", L"ملف"), [this] { from_disk(false); });
        }
        if (what & ASK_KEYS) {
            bool g = good();
            if (g) button(id("save"), {r.r() - 130, by, 130, 40}, 0xE73E, T(L"Save", L"احفظ"), [this] { end(); }, true);
            else fill({r.r() - 130, by, 130, 40}, 10 * th.radius, th.fill), text(T(L"Save", L"احفظ"), {r.r() - 130, by, 130, 40}, 13, fade(th.dim, .6f), CENTER, 600);
        }
    }
};
AskWin* AskWin::rec_win = nullptr;
HHOOK AskWin::hook = nullptr;
}
static AskWin* ask = nullptr;
void AskWin::closed() { stop(), dead = true; if (ask == this) ask = nullptr; }
void act_ask(int what, const wstring& title, const Combo& c, const App& a, std::function<void(const Combo&, const App&)> done) {
    if (ask) ask->hide();
    ask = new AskWin(what, title, c, a);
    ask->done = std::move(done);
    ask->start(560, what == ASK_KEYS ? 300 : what == ASK_WHAT ? 600 : 700, title.c_str());
    ask->show(true), activate(ask->h);
    if ((what & ASK_KEYS) && !c.vk) ask->listen();
}

// ================================================================ the settings
static void way_edit(int i) { // -1: a new one
    if (i >= (int)ways.size()) return;
    Way w = i < 0 ? Way{} : ways[i];
    act_ask(ASK_KEYS | ASK_WHAT, i < 0 ? T(L"New shortcut", L"اختصار جديد") : T(L"Change the shortcut", L"تغيير الاختصار"), w.c, w.a, [w](const Combo& c, const App& a) {
        auto v = ways;
        auto at = std::find_if(v.begin(), v.end(), [&](auto& x) { return w.c.vk && x.c == w.c; });
        if (at != v.end()) *at = {c, a}; else v.push_back({c, a});
        ways_keep(v);
    });
}
void keys_rows(Surface& u, Rows& s) {
    if (demo && ways.empty()) ways = ways_read(cfg.s("hotkey.list")), got.assign(ways.size(), true);
    s.sw(T(L"Shortcuts of your own", L"اختصارات من عندك"), T(L"Any keys open a program, a folder, a website or something Barq does", L"أي أزرار بتفتح برنامج أو مجلد أو موقع أو أي إشي بيعمله برق"), "hotkey.on", true);
    if (!cfg.b("hotkey.on", true)) return;
    for (size_t i = 0; i < ways.size(); ++i) {
        auto& w = ways[i];
        float cw = combo_caps(u, 0, 0, w.c, 13, 1, false);
        Rc r = s.row(L"", L"", 50, 60);
        uint64_t k = id("way", i);
        u.fill(r, 14 * th.radius, fade(th.fill2, u.hov(k) * .6f)), u.hit(k, r, [i](const Ev&) { way_edit((int)i); }, CLICK, T(L"Click to change it", L"اكبس لتغيّره"));
        act_icon(u, w.a, {r.x + 16, r.cy() - 11, 22, 22}, th.accent);
        float tw_ = r.w - cw - 130;
        if (got[i]) u.text(act_name(w.a), {r.x + 50, r.y, tw_, r.h - 1}, 14, th.text, LEFT, 600);
        else u.text(act_name(w.a), {r.x + 50, r.y + 5, tw_, 22}, 14, th.text, LEFT, 600), u.text(T(L"Does not work now: another program has these keys", L"ما بيشتغل هسا: برنامج ثاني ماخذ هالأزرار"), {r.x + 50, r.y + 25, tw_, 18}, 12, rgb(0xf5a524), LEFT, 600);
        combo_caps(u, r.r() - 56 - cw, r.cy(), w.c, 13);
        u.iconbtn(id("wayx", i), {r.r() - 44, r.cy() - 16, 32, 32}, 0xE711, [i] { auto v = ways; if (i < v.size()) v.erase(v.begin() + i), ways_keep(v); }, T(L"Remove", L"إزالة"), 11);
    }
    if (!ways.empty()) s.sw(T(L"What is open already comes to the front", L"اللي مفتوح أصلاً بيطلع لقدام"), T(L"Pressed once more, it opens another one", L"وإذا كبست كمان مرة بيفتح واحد ثاني"), "hotkey.front", true);
    if (ways.size() < HK_MOST) u.button(id("wayadd"), {s.x, s.y + 2, 200, 38}, 0xE710, T(L"Add a shortcut", L"أضف اختصار"), [] { way_edit(-1); }, true);
    else u.text(fmt(T(L"%d is the most.", L"أكثر إشي %d."), HK_MOST), {s.x + 4, s.y, s.w, 38}, 13, th.dim);
    s.y += 50;
}

bool selftest_keys() {
    bool ok = combo_read(L"CA:75") == Combo{CA, 'K'} && combo_write({MOD_WIN | MOD_SHIFT, VK_F5}) == L"SW:116" && combo_read(L"SW:116") == Combo{MOD_WIN | MOD_SHIFT, VK_F5};
    for (const wchar_t* b : {L"", L"CA", L"CA:", L":0", L"CA:999", L"CA:-3"}) ok &= combo_read(b) == Combo{};
    ok &= combo_text({CA | MOD_SHIFT, 'K'}) == L"\u200ECtrl+Alt+Shift+K\u200E";
    // nothing that is needed for typing
    for (UINT k = 1; k < 255; ++k) for (UINT m : {0u, (UINT)MOD_SHIFT}) {
        bool letter = (k >= '0' && k <= 'Z') || (k >= VK_NUMPAD0 && k <= VK_DIVIDE) || (k >= VK_OEM_1 && k <= VK_OEM_102) || k == VK_SPACE || k == VK_RETURN || k == VK_BACK || k == VK_TAB || (k >= VK_PRIOR && k <= VK_DOWN) || k == VK_DELETE;
        if (letter) ok &= combo_bad({m, k}) == COMBO_TYPING;
    }
    for (UINT k : std::initializer_list<UINT>{'C', 'V', 'X', 'Z', 'A', VK_LEFT, VK_BACK, VK_RETURN}) ok &= combo_bad({MOD_CONTROL, k}) == COMBO_EDIT;
    for (char k : {'B', 'O', 'T', 'C', 'W', 'P', 'L', 'H', 'D', 'M', 'S', 'X', 'G', 'V', '1', '9'}) ok &= combo_bad({CA, (UINT)k}) == COMBO_BARQ && !combo_bad({CA | MOD_SHIFT, (UINT)k});
    ok &= combo_bad({MOD_ALT, VK_TAB}) == COMBO_WINDOWS && combo_bad({MOD_ALT, VK_F4}) == COMBO_WINDOWS && combo_bad({CA, VK_DELETE}) == COMBO_WINDOWS && combo_bad({MOD_WIN, 'L'}) == COMBO_WINDOWS && combo_bad({MOD_CONTROL | MOD_SHIFT, VK_ESCAPE}) == COMBO_WINDOWS;
    for (Combo c : {Combo{CA, 'K'}, Combo{CA, '0'}, Combo{0, VK_F8}, Combo{MOD_SHIFT, VK_F8}, Combo{MOD_CONTROL | MOD_SHIFT, 'K'}, Combo{CA, VK_UP}, Combo{MOD_WIN, VK_F2}, Combo{0, VK_MEDIA_STOP}}) ok &= !combo_bad(c);
    // written and read again
    vector<Way> v = {{{CA, 'K'}, {L"محرر > نص", L"C:\\x y\\e.exe", L"--a=\"1|2\" >b", L"c:\\x y\\e.exe", L""}}, {{0, VK_F9}, {L"", L"https://a.com/?q=1|2", L"", L"", L""}}, {{CA, 'K'}, {L"twice", L"barq:shot", L"", L"", L""}}, {{0, 'K'}, {L"typing", L"barq:shot", L"", L"", L""}}};
    auto b = ways_read(ways_write(v));
    ok &= b.size() == 2 && b[0].c == v[0].c && b[0].a.name == L"محرر  نص" && b[0].a.target == v[0].a.target && b[0].a.args == v[0].a.args && b[0].a.key == v[0].a.key && b[1].a.target == v[1].a.target && b[1].a.args.empty();
    ok &= ways_read(L"rubbish|>|CA:75>|CA:75>x|CA:75>x>").empty();
    // every action has a name of its own in both languages
    bool was = ar;
    for (int l = 0; l < 2; ++l) {
        ar = l != 0;
        const auto& w = acts();
        for (size_t i = 0; i < w.size(); ++i) for (size_t j = i + 1; j < w.size(); ++j) ok &= w[i].a.target != w[j].a.target && !w[i].a.name.empty();
        ok &= w.size() > 40 && act_name({L"old", L"barq:shot"}) == (ar ? L"لقطة شاشة" : L"Screenshot");
    }
    ar = was;
    return ok;
}
#ifdef BARQ_PROF
void test_keys(int n) { // 0 a new one, 1.. change that one, -1 the state as a file, 1000 and more: this shortcut was pressed
    if (n == 0) way_edit(-1);
    if (n > 0 && n < 100) way_edit(n - 1);
    if (n >= 1000) ways_key(n - 1000);
    if (n == -1) {
        string o;
        for (size_t i = 0; i < ways.size(); ++i) o += utf8(combo_text(ways[i].c) + L" " + act_name(ways[i].a)) + (got[i] ? " | works\n" : " | taken\n");
        if (ask) o += "ask: " + utf8(combo_text(ask->c) + L" | " + ask->says + L" | " + ask->a.target) + (ask->good() ? " | good" : " | not yet") + (AskWin::hook ? " | hook" : "") + "\n";
        write_file(data_dir() + L"\\ways.txt", o);
    }
}
#endif
