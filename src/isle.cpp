// What can be done from the island itself: a row of buttons that the user chose, others that belong to what is going
// on (a call, a game), the timer, a line that moves with the voice during a call, what to do with something that was
// just copied, and the small second island. shell.cpp paints the island and asks here; every part has its switch.
#include "core.h"
#include <mmdeviceapi.h>
#include <endpointvolume.h>

static constexpr UINT_PTR T_PAGE = 502, T_VOICE = 503, T_AWAY = 504;
wstring isle_way(const wstring& s) { // the island runs from left to right, an Arabic sentence in it must not
    for (wchar_t c : s) { if (c >= 0x590 && c < 0x700) return L"\u202B" + s + L"\u202C"; if (iswalpha(c)) break; }
    return s;
}
bool demo_isle = false;
static bool has_word(const wstring& list, const wchar_t* w) { auto v = split(list, L','); return std::any_of(v.begin(), v.end(), [&](auto& x) { return trim(x) == w; }); }
static bool in_call() { return (uses_now & 2) != 0; }

// ================================================================ the buttons
enum { SET_ALWAYS, SET_CALL, SET_GAME, SETS };
static const char* const set_keys[SETS] = {"isle.items", "isle.call", "isle.game"};
static constexpr size_t MOST = 9;
static vector<App> usual(int set) {
    auto act = [](const wchar_t* t) { return App{L"", t, L"", t, L""}; };
    if (set == SET_CALL) return {act(L"barq:mic"), act(L"barq:sound")};
    if (set == SET_GAME) return {act(L"barq:monitor"), act(L"barq:timer")};
    return {act(L"barq:mic"), act(L"barq:sound"), act(L"barq:shot"), act(L"barq:timer"), act(L"barq:hush"), act(L"barq:pclock")};
}
static vector<App> items(int set) {
    if (!cfg.v.count(set_keys[set])) return usual(set);
    auto v = apps_read(cfg.s(set_keys[set]));
    if (v.size() > MOST) v.resize(MOST);
    return v;
}
static void keep(int set, const vector<App>& v) { cfg.set(set_keys[set], apps_write(v)); }
// What belongs to the moment comes first, and nothing is there twice. cut: how many of them belong to it
static vector<App> merged(const vector<App>& now, const vector<App>& always, size_t& cut) {
    vector<App> v;
    auto add = [&](const App& a) { if (v.size() < MOST && std::none_of(v.begin(), v.end(), [&](auto& x) { return x.target == a.target && x.args == a.args; })) v.push_back(a); };
    for (auto& a : now) add(a);
    cut = v.size();
    for (auto& a : always) add(a);
    return v;
}
static vector<App> row_now(size_t& cut) {
    vector<App> now;
    if (cfg.b("isle.smart", true)) {
        if (in_call()) now = items(SET_CALL);
        if (play.on) for (auto& a : items(SET_GAME)) now.push_back(a);
    }
    return merged(now, items(SET_ALWAYS), cut);
}
static ULONGLONG call_from = 0, heard_at = 0;
static bool beats = false; // the line moves
static bool deaf() { // for a while nothing at all has come from it. Said for a minute only: a program may just keep it open
    ULONGLONG t = GetTickCount64() - std::max(call_from, heard_at);
    return beats && !mic_muted() && t > 20000 && t < 80000;
}
namespace { struct Sign { wchar_t icon = 0; bool on = false, bad = false; wstring tip; }; }
static Sign sign_of(const App& a) { // how it stands now
    Sign s;
    s.tip = act_name(a);
    const wstring& t = a.target;
    if (t == L"barq:mic") s.bad = mic_muted(), s.icon = s.bad ? 0xF781 : 0xE720, s.tip = s.bad ? T(L"Nobody hears you. Click to speak.", L"ما حدا سامعك. اكبس لتحكي.") : deaf() ? T(L"For a while nothing has come from your microphone. Is it the right one?", L"صار وقت وما وصل ولا صوت من المايك. متأكد إنه هو الصح؟") : T(L"Mute the microphone", L"اكتم المايك");
    else if (t == L"barq:sound") s.tip += sound.name.empty() ? L"" : L"  ·  " + sound.name;
    else if (t == L"barq:hush") s.on = hushed(), s.tip = s.on ? T(L"Barq keeps quiet. Click to hear from it again.", L"برق ساكت. اكبس ليرجع يحكيلك.") : T(L"Barq keeps quiet", L"برق ما يزعجك");
    else if (t == L"barq:mute") s.on = sound.mute, s.icon = s.on ? 0xE74F : 0xE767;
    else if (t == L"barq:play") s.icon = media.playing ? 0xE769 : 0xE768;
    else if (t == L"barq:focus") s.on = timer_.on && timer_.focus;
    else if (t == L"barq:timer") s.on = timers_first().on;
    else if (t == L"barq:dim") s.on = cfg.b("dim.on", false);
    else if (t == L"barq:monitor") s.on = cfg.b("overlay.on", false);
    else if (t == L"barq:line") s.on = line_on();
    return s;
}
bool isle_shows = false;
static ULONGLONG away_until = 0;
bool isle_away() { return GetTickCount64() < away_until; } // it makes itself small for a picture of the screen
static void press(const App& a, HMONITOR m) {
    const wstring& t = a.target;
    if (t == L"barq:timer") return isle_open(PG_TIMER, m);
    if (t == L"barq:sound") return isle_sound(m);
    if (t == L"barq:hush") return cfg.set("mode.hush", !hushed());
    for (auto* p : {L"barq:shot", L"barq:text", L"barq:color", L"barq:gif", L"barq:readqr", L"barq:long", L"barq:draw"}) if (t == p) { // it must not be in the picture
        static App then;
        then = a, away_until = GetTickCount64() + 700, island_touch_all();
        SetTimer(host, T_AWAY, 350, [](HWND h, UINT, UINT_PTR i, DWORD) { KillTimer(h, i), act_go(App(then)); });
        return;
    }
    ui([a] {
        isle_shows = a.target == L"barq:mic" && mic_any(); // the button turns red, that says it
        act_go(a), isle_shows = false;
    });
}
static wstring short_of(const App& a) { // there is not much room under a button
    static const struct { const wchar_t *t, *en, *ar_; } s[] = {{L"mic", L"Mic", L"المايك"}, {L"sound", L"Sound", L"الصوت"}, {L"shot", L"Shot", L"لقطة"}, {L"timer", L"Timer", L"مؤقت"}, {L"hush", L"Quiet", L"هدوء"}, {L"pclock", L"Lock", L"قفل"}, {L"monitor", L"Monitor", L"المراقب"},
        {L"mute", L"Mute", L"كتم"}, {L"play", L"Song", L"الأغنية"}, {L"focus", L"Focus", L"تركيز"}, {L"dim", L"Dim", L"تعتيم"}, {L"line", L"In a row", L"ورا بعض"}, {L"text", L"Text", L"نص"}, {L"color", L"Colour", L"لون"}, {L"gif", L"GIF", L"GIF"}, {L"draw", L"Draw", L"رسم"}, {L"tasks", L"Tasks", L"المهام"}, {L"sleep", L"Sleep", L"نوم"}};
    if (a.target.rfind(L"barq:", 0) == 0) for (auto& x : s) if (a.target.compare(5, wstring::npos, x.t) == 0) return ar ? x.ar_ : x.en;
    return act_name(a);
}
float isle_row_h() {
    if (!cfg.b("isle.row", true)) return 0;
    size_t cut;
    return row_now(cut).empty() ? 0.f : cfg.b("isle.names", false) ? 64.f : 50.f;
}
static void one_button(Surface& u, uint64_t k, Rc c, const App& a, float al, bool live) { // a round one
    Sign s = live ? sign_of(a) : Sign{};
    float o = live ? u.hov(k) : 0, on = u.to(k ^ 21, s.on ? 1.f : 0.f, 24);
    Col back = s.bad ? mix(rgb(0xe5484d), rgb(0xff7378), o) : mix(mix(th.fill, th.fill2, .35f + .65f * o), th.accent, on);
    u.fill(c, c.h / 2, fade(back, al));
    Col ink = s.bad ? rgb(0xffffff) : mix(th.text, th.on_accent, on);
    float z = c.h * .44f;
    if (s.icon) u.glyph(s.icon, c, z, fade(ink, al));
    else { float q = a.target.rfind(L"barq:", 0) == 0 || a.target.find(L"://") != wstring::npos ? c.h * .6f : c.h * .58f; act_icon(u, a, {c.cx() - q / 2, c.cy() - q / 2, q, q}, ink, al); }
}
float isle_row_w() {
    size_t cut, n = row_now(cut).size();
    return std::clamp(n * (cfg.b("isle.names", false) ? 62.f : 44.f) + 34, 390.f, 580.f);
}
void isle_row(Surface& u, Rc r, float a, HMONITOR m) {
    size_t cut;
    auto v = row_now(cut);
    if (v.empty()) return;
    const bool names = cfg.b("isle.names", false);
    const float z = 34, n = (float)v.size(), split_ = cut && cut < v.size() ? 14.f : 0.f;
    float gap = std::min(names ? 28.f : 14.f, (r.w - 28 - n * z - split_) / std::max(1.f, n - 1)), x = r.cx() - (n * z + (n - 1) * gap + split_) / 2;
    u.line(r.x + 18, r.y, r.r() - 18, r.y, fade(th.line, a), 1);
    for (size_t i = 0; i < v.size(); ++i) {
        if (split_ && i == cut) u.line(x + split_ / 2 - gap / 2, r.y + 14, x + split_ / 2 - gap / 2, r.y + 36, fade(th.line, a), 1), x += split_;
        uint64_t k = id("isb", i);
        float al = std::clamp(a * 1.6f - i * .07f, 0.f, 1.f); // one after the other
        Rc c{x, r.y + 8 + (1 - al) * 8, z, z};
        one_button(u, k, c, v[i], al, true);
        if (names) u.text(isle_way(short_of(v[i])), {c.x - gap / 2, c.b() + 2, z + gap, 15}, 10.5f, fade(th.dim, al), CENTER);
        u.hit(k, c.in(-std::min(4.f, gap / 2), -5), [b = v[i], m](const Ev& e) { if (e.kind == RCLICK) settings_open(L"isle"); else press(b, m); }, CLICK | RCLICK, sign_of(v[i]).tip);
        x += z + gap;
    }
}

// ================================================================ the timer in it
float isle_strip_h() { return cfg.b("isle.timer", true) && timers_first().on ? 44.f : 0.f; }
static void timer_buttons(Surface& u, uint64_t k, float x, float cy, float z, const Near& n, float a) { // pause, a minute more, stop
    struct { int what; wchar_t icon; const wchar_t* tip; } b[] = {
        {0, (wchar_t)(n.paused ? 0xE768 : 0xE769), n.paused ? T(L"Go on", L"كمّل") : T(L"Pause", L"وقّف مؤقتًا")}, {1, 0, T(L"One minute more", L"زيد دقيقة")}, {2, 0xE711, T(L"Stop", L"وقّف")}};
    for (auto& q : b) {
        if (n.watch && q.what == 1) continue;
        Rc c{x, cy - z / 2, q.what == 1 ? z + 8 : z, z};
        uint64_t i = k + q.what;
        u.fill(c, z / 2, fade(mix(th.fill, th.fill2, .3f + .7f * u.hov(i)), a));
        if (q.icon) u.glyph(q.icon, c, z * .40f, fade(th.text, a)); else u.text(L"\u200E+1", {c.x, c.y, c.w, c.h - 1}, z * .42f, fade(th.text, a), CENTER, 650);
        u.hit(i, c.in(-2, -4), [w = q.what](const Ev&) { timers_do(w); }, CLICK, q.tip);
        x += c.w + 6;
    }
}
void isle_strip(Surface& u, Rc r, float a) {
    Near n = timers_first();
    u.line(r.x + 18, r.y, r.r() - 18, r.y, fade(th.line, a), 1);
    u.ring(r.x + 31, r.cy(), 9.5f, 3, n.full, fade(n.paused ? th.dim : th.accent, a), fade(th.fill2, a));
    wstring same = n.t;
    for (auto& c : same) if (iswdigit(c)) c = L'0';
    float w = u.tw(same, 18, 650) + 4;
    u.text(n.t, {r.x + 50, r.y, w, r.h - 1}, 18, fade(n.paused ? th.dim : th.text, a), LEFT, 650);
    wstring name = n.paused ? wstring(T(L"paused", L"موقّف مؤقتًا")) : !n.name.empty() ? n.name : n.focus ? T(L"Focus", L"تركيز") : n.watch ? T(L"Stopwatch", L"ساعة توقيف") : T(L"Timer", L"مؤقت");
    if (n.more) name += fmt(L"  \u200E+%d", n.more);
    float bx = r.r() - 16 - (n.watch ? 2 * 30 + 6 : 3 * 30 + 8 + 12);
    Rc q{r.x + 54 + w, r.y, bx - 10 - r.x - 54 - w, r.h - 1};
    u.text(isle_way(name), q, 12.5f, fade(th.dim, a));
    u.hit(id("isclk"), {r.x + 14, r.y + 4, q.r() - r.x - 14, r.h - 8}, [](const Ev&) { barq_go(L"clock"); }, CLICK, T(L"All timers", L"كل المؤقتات"));
    timer_buttons(u, id("istb"), bx, r.cy(), 30, n, a);
}

// ================================================================ pages that open in it: how long, and where the sound goes
static int page = 0;
static HMONITOR page_on = nullptr;
static ULONGLONG page_until = 0;
static int mins = 10;
int isle_page(HMONITOR m) { return page && page_on == m ? page : 0; }
static void page_close() { if (page) page = 0, KillTimer(host, T_PAGE), island_touch_all(); }
void isle_open(int p, HMONITOR m) {
    if (!island_seen_on(m)) { // there is none to open it in
        if (p == PG_TIMER) barq_go(L"clock"); else panel_toggle_key(L"quick");
        return;
    }
    page = p, page_on = m, page_until = GetTickCount64() + 5000, island_touch_all();
    SetTimer(host, T_PAGE, 200, [](HWND, UINT, UINT_PTR, DWORD) {
        ULONGLONG n = GetTickCount64();
        if (island_hot(page_on)) page_until = std::max(page_until, n + 900);
        else if (n > page_until) page_close();
    });
}
static vector<int> minutes() {
    vector<int> v;
    for (auto& s : split(cfg.s("isle.mins", L"1,3,5,10,15,25,45"), L',')) if (int n = _wtoi(s.c_str()); n > 0 && n <= 600 && v.size() < 8) v.push_back(n);
    return v;
}
static void sound_to(const wstring& dev) {
    wstring n;
    for (auto& o : sound.outs) if (o.first == dev) n = o.second;
    if (!only_said(L"sound " + dev)) set_output(dev);
    else sound.dev = dev, sound.name = n;
    if (!page) note_say({L"", 0xE7F6, T(L"The sound goes here now", L"الصوت صار هون"), n, {0, 0, 0, 0}, true}, 2500);
}
void isle_sound(HMONITOR m) { // with two devices there is nothing to ask
    auto& v = sound.outs;
    if (v.size() < 2) return note_say({L"", 0xE7F6, v.empty() ? T(L"No sound device", L"ما في جهاز صوت") : T(L"This is the only one", L"ما في غير هالجهاز"), v.empty() ? L"" : v[0].second, {0, 0, 0, 0}, true}, 2500);
    if (v.size() == 2) return sound_to(v[v[0].first == sound.dev ? 1 : 0].first);
    isle_open(PG_SOUND, m);
}
P2 isle_page_size() { return page == PG_SOUND ? P2{340, 50 + 34.f * std::min<size_t>(6, sound.outs.size()) + 40} : P2{390, 106}; }
void isle_page_paint(Surface& u, Rc r, float a) {
    Col t = fade(th.text, a), d = fade(th.dim, a);
    if (page == PG_SOUND) {
        u.text(isle_way(T(L"Where should the sound go?", L"وين بدك الصوت؟")), {r.x + 18, r.y + 9, r.w - 36, 26}, 14, t, ar ? RIGHT : LEFT, 650);
        float y = r.y + 40;
        for (size_t i = 0; i < sound.outs.size() && i < 6; ++i, y += 34) {
            auto& o = sound.outs[i];
            bool now = o.first == sound.dev;
            uint64_t k = id("iso", i);
            Rc c{r.x + 10, y, r.w - 20, 32};
            u.fill(c, 11 * th.radius, fade(mix(th.fill, th.accent, now ? .9f : 0), a * (now ? 1 : u.hov(k))));
            u.glyph(now ? 0xE73E : 0xE7F5, {c.x + 8, c.y, 20, c.h}, 12.5f, fade(now ? th.on_accent : th.dim, a));
            u.text(isle_way(o.second), {c.x + 36, c.y, c.w - 46, c.h - 1}, 13, fade(now ? th.on_accent : th.text, a), LEFT, now ? 650 : 400);
            u.hit(k, c, [dev = o.first](const Ev&) { sound_to(dev), page_until = GetTickCount64() + 700; });
        }
        Rc b{r.x + 46, y + 14, r.w - 102, 6};
        u.glyph(sound.mute ? 0xE74F : 0xE767, {r.x + 16, y + 6, 20, 22}, 13, t);
        u.slider(id("isv"), b, sound.mute ? 0 : sound.vol, [](float v) { set_volume(v); });
        u.text(fmt(L"%.0f", sound.vol * 100), {r.r() - 48, y + 6, 32, 21}, 12.5f, d, RIGHT, 600);
        return;
    }
    u.hit(id("ispw"), r, [](const Ev& e) { mins = std::clamp(mins + (e.wheel > 0 ? 1 : -1) * (mins + (e.wheel > 0) > 30 ? 5 : 1), 1, 180), island_touch_all(); }, WHEEL);
    u.glyph(0xE916, {r.x + 16, r.y + 12, 26, 36}, 19, fade(th.accent, a));
    wstring big = std::to_wstring(mins);
    float w = u.tw(big, 30, 600);
    u.text(big, {r.x + 52, r.y + 8, w + 4, 42}, 30, t, LEFT, 600);
    u.text(T(L"min", L"دقيقة"), {r.x + 58 + w, r.y + 20, 50, 24}, 13, d);
    for (int i = 0; i < 2; ++i) {
        Rc c{r.x + 176 + i * 40.f, r.y + 13, 34, 34};
        uint64_t k = id("ispm", i);
        u.fill(c, 17, fade(mix(th.fill, th.fill2, .4f + .6f * u.hov(k)), a)), u.glyph(i ? 0xE710 : 0xE738, c, 13, t);
        u.hit(k, c, [i](const Ev&) { int s = mins > 30 || (i && mins == 30) ? 5 : 1; mins = std::clamp(mins + (i ? s : -s), 1, 180), island_touch_all(); });
    }
    if (a > .3f) u.button(id("ispg"), {r.r() - 126, r.y + 12, 112, 36}, 0xE768, T(L"Start", L"ابدأ"), [] { timers_more(mins * 60.), page_close(); }, true);
    auto v = minutes();
    float gap = 6, bw = (r.w - 28 - gap * (v.size() - 1)) / std::max<size_t>(1, v.size());
    for (size_t i = 0; i < v.size(); ++i) {
        Rc c{r.x + 14 + i * (bw + gap), r.y + 60, bw, 32};
        uint64_t k = id("ispc", i);
        u.fill(c, 11 * th.radius, fade(mix(th.fill, th.fill2, .25f + .75f * u.hov(k)), a)), u.text(std::to_wstring(v[i]), {c.x, c.y, c.w, c.h - 1}, 13.5f, t, CENTER, 600);
        u.hit(k, c, [n = v[i]](const Ev&) { mins = n, timers_more(n * 60.), page_close(); }, CLICK, fmt(T(L"%d min, right away", L"%d دقيقة، فورًا"), v[i]));
    }
}

// ================================================================ does the microphone hear me?
// Windows keeps one number for every microphone that a program has open: how loud it is. Only that number is asked
// for, and only while a program has one open. Barq opens none itself, so nothing can be heard or kept here.
static vector<ComPtr<IAudioMeterInformation>> meters;
static ULONGLONG meters_at = 0;
static float voice_at = 0;
#ifdef BARQ_PROF
float test_voice = -1;
#endif
static float voice_level() {
#ifdef BARQ_PROF
    if (test_voice < 0) return 0;
    return test_voice * (.55f + .45f * sinf(GetTickCount64() * .011f)); // a test hears nothing of the user's
#else
    ULONGLONG n = GetTickCount64();
    if (meters.empty() || n - meters_at > 5000) { // headphones may have come or gone
        meters.clear(), meters_at = n;
        ComPtr<IMMDeviceEnumerator> en;
        ComPtr<IMMDeviceCollection> all;
        UINT c = 0;
        if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&en))) && SUCCEEDED(en->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE, &all))) all->GetCount(&c);
        for (UINT i = 0; i < c && i < 12; ++i) {
            ComPtr<IMMDevice> d;
            ComPtr<IAudioMeterInformation> m;
            if (SUCCEEDED(all->Item(i, &d)) && SUCCEEDED(d->Activate(__uuidof(IAudioMeterInformation), CLSCTX_ALL, nullptr, (void**)m.GetAddressOf()))) meters.push_back(m);
        }
    }
    float top = 0, v = 0;
    for (auto& m : meters) if (SUCCEEDED(m->GetPeakValue(&v))) top = std::max(top, v);
    return top;
#endif
}
static bool voice_wanted() { return in_call() && cfg.b("isle.level", true) && !demo && !waves_hold && !calm_on && (!play.on || cfg.b("isle.level.game", false)); }
static void CALLBACK voice_beat(HWND, UINT, UINT_PTR, DWORD) {
    if (!voice_wanted() || !islands_level(false)) {
        KillTimer(host, T_VOICE), beats = false, meters.clear(), waves_voice(0, 0), island_touch_all();
        return;
    }
    static ULONGLONG last = 0;
    static bool was = false;
    ULONGLONG n = GetTickCount64();
    float l = mic_muted() ? 0 : voice_level(), dt = std::clamp((n - last) / 1000.f, .001f, .12f);
    last = n, voice_at = l;
    if (l > .0002f) heard_at = n; // also a silent room is not quite silent
    if (waves_voice(l, dt)) islands_level(true);
    if (bool d = deaf(); d != was) was = d, island_touch_all();
}
void isle_tick() { // once a second
    bool call = in_call();
    static bool was = false;
    if (call != was) was = call, call_from = GetTickCount64(), heard_at = 0, island_touch_all();
    if (!beats && voice_wanted() && islands_level(false)) beats = true, call_from = GetTickCount64(), SetTimer(host, T_VOICE, 60, voice_beat), island_touch_all();
}
float isle_level(Surface* s, float right, float cy, float a) { // beside the sign of the microphone
    bool show = demo ? (uses_now & 2) != 0 : beats && voice_wanted();
    if (!show) return 0;
    const float w = 34;
    if (!s) return w;
    Rc r{right - w, cy - 11, w - 4, 22};
    uint64_t k = id("islvl");
    bool off = mic_muted(), no = !off && deaf();
    Col c = no ? rgb(th.light ? 0x9a5200 : 0xffb83d) : off ? th.dim : rgb(th.light ? 0x0b7a4b : 0x3ddc97);
    s->fill(r, 11, fade(c, a * (.13f + .12f * s->hov(k))));
    if (no) s->text(T(L"?", L"؟"), {r.x, r.y, r.w, r.h - 1}, 14, fade(c, a), CENTER, 700);
    else waves_paint(*s, r.x + 6.5f, cy, 15, fade(c, a), 3, 1);
    s->hit(k, r, [](const Ev& e) { if (e.kind == RCLICK) uses_open(); else mic_toggle(); }, CLICK | RCLICK,
           off ? T(L"Muted: nobody hears you", L"مكتوم: ما حدا سامعك") : no ? T(L"For a while nothing has come from your microphone. Is it the right one?", L"صار وقت وما وصل ولا صوت من المايك. متأكد إنه هو الصح؟") : T(L"This moves with your voice: you are heard", L"هاد بيتحرك مع صوتك: يعني إنت مسموع"));
    return w;
}

// ================================================================ something was copied
IsleCopy isle_copy;
enum { C_NONE, C_LINK, C_MAIL, C_PHONE, C_FILE, C_FOLDER, C_COLOUR, C_SUM, C_WORD };
namespace { struct Found { int kind = C_NONE; wstring show, use; Col col{0, 0, 0, 0}; }; }
static wstring phone_of(const wstring& s, bool jordan) { // only digits with the country in front, or nothing
    wstring o;
    bool plus = false;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] >= L'0' && s[i] <= L'9') o += s[i];
        else if (s[i] == L'+' && !i) plus = true;
        else if (!wcschr(L" -()\u200E\u202A\u202C\u00A0", s[i])) return L"";
    }
    if (!plus && o.rfind(L"00", 0) == 0) o = o.substr(2), plus = true;
    if (!plus && jordan && o.size() == 10 && o.rfind(L"07", 0) == 0) o = L"962" + o.substr(1), plus = true;
    return plus && o.size() >= 9 && o.size() <= 15 ? o : L"";
}
static Found look_at(const wstring& text, bool jordan, const std::function<int(const wstring&)>& there) { // there: 1 a file, 2 a folder
    wstring s = trim(text);
    if (s.empty() || s.size() > 2300) return {};
    bool line = s.find_first_of(L"\r\n\t") == wstring::npos;
    if (!line) return {};
    size_t at = s.find(L'@');
    if (at != wstring::npos && at > 0 && s.size() < 120 && s.find(L'@', at + 1) == wstring::npos && s.find_first_of(L" /:,;<>\"") == wstring::npos && s.find(L'.', at + 2) != wstring::npos && s.back() != L'.') return {C_MAIL, s, L"mailto:" + s};
    if (s.size() == 7 && s[0] == L'#' && s.find_first_not_of(L"0123456789abcdefABCDEF", 1) == wstring::npos) {
        unsigned v = wcstoul(s.c_str() + 1, nullptr, 16);
        return {C_COLOUR, s, fmt(L"rgb(%u, %u, %u)", v >> 16, v >> 8 & 255, v & 255), rgb(v)};
    }
    wstring p = s.size() > 2 && s.front() == L'"' && s.back() == L'"' ? s.substr(1, s.size() - 2) : s;
    if (p.size() > 2 && p.size() < 260 && iswalpha(p[0]) && p[1] == L':' && (p[2] == L'\\' || p[2] == L'/')) { // only on a drive of this PC: asking for one in the network may take long
        for (auto& c : p) if (c == L'/') c = L'\\';
        if (int k = there(p)) { wstring q = p; while (q.size() > 3 && q.back() == L'\\') q.pop_back(); return {k == 2 ? C_FOLDER : C_FILE, q.size() > 3 ? q.substr(q.find_last_of(L'\\') + 1) : q, q}; }
        return {};
    }
    if (is_link(s)) {
        wstring l = s.find(L"://") == wstring::npos ? L"https://" + s : s, h = l.substr(l.find(L"://") + 3);
        h = h.substr(0, h.find_first_of(L"/?#"));
        if (size_t u = h.find(L'@'); u != wstring::npos) h = h.substr(u + 1); // what stands before it only pretends to be the address
        if (h.rfind(L"www.", 0) == 0) h = h.substr(4);
        return {C_LINK, h, l};
    }
    if (wstring n = phone_of(s, jordan); !n.empty()) return {C_PHONE, L"+" + n, n};
    if (s.size() <= 60) {
        double v;
        if (calc_typed(s, v)) { wstring n = fmt(L"%.10g", v); return {C_SUM, L"= " + n, n}; }
        wstring q = norm(s);
        if (auto u = units_find(q); !u.empty()) return {C_SUM, u[0].out, u[0].out};
        if (MoneyHit m; money_typed(q, m) && !m.ask) return {C_SUM, m.out, m.out};
    }
    int words = 1;
    for (wchar_t c : s) words += c == L' ';
    bool letters = std::any_of(s.begin(), s.end(), [](wchar_t c) { return iswalpha(c); });
    if (letters && s.size() <= 90 && words <= 10) return {C_WORD, L"", s};
    return {};
}
static bool arabic(const wstring& s) { return std::any_of(s.begin(), s.end(), [](wchar_t c) { return c >= 0x600 && c < 0x700; }); }
static void open_(const wstring& what, const wstring& args = L"") { isle_drop(); if (!only_said(L"open " + what + (args.empty() ? L"" : L" " + args))) run(what, args); }
static const wchar_t* const COPY_ALL = L"open,qr,search,translate,sum,chat";
static wstring own_copy; // what one of these buttons put into the clipboard itself
static void copy_again(const wstring& t) { own_copy = t, clip_use(t, false); }
static IsleCopy offer(const Found& f, const wstring& want) { // what can be done with it
    IsleCopy c;
    auto w = [&](const wchar_t* k) { return has_word(want, k); };
    auto add = [&](const wchar_t* t, std::function<void()> go) { c.acts.push_back({t, std::move(go), c.acts.empty()}); };
    auto qr = [&] { if (w(L"qr")) add(L"QR", [t = f.use] { isle_drop(), qr_open(t); }); };
    c.t = f.show, c.col = f.col;
    switch (f.kind) {
    case C_LINK: c.icon = 0xE71B; if (w(L"open")) add(T(L"Open it", L"افتحه"), [l = f.use] { open_(l); }); qr(); break;
    case C_MAIL: c.icon = 0xE715; if (w(L"open")) add(T(L"Write to them", L"اكتبله"), [l = f.use] { open_(l); }); break;
    case C_PHONE: c.icon = 0xE717; if (w(L"chat")) add(T(L"WhatsApp", L"واتساب"), [n = f.use] { open_(L"https://wa.me/" + n); }); if (w(L"qr")) add(T(L"Call by QR", L"اتصل بالـ QR"), [n = f.use] { isle_drop(), qr_open(L"tel:+" + n); }); break;
    case C_FILE: c.icon = 0xE8A5; if (w(L"open")) add(T(L"Show it", L"ورجيني إياه"), [p = f.use] { open_(L"explorer.exe", L"/select,\"" + p + L"\""); }); break; // not opened: it could be a program
    case C_FOLDER: c.icon = 0xE838; if (w(L"open")) add(T(L"Open it", L"افتحه"), [p = f.use] { open_(p); }); break;
    case C_COLOUR: if (w(L"sum")) add(L"rgb", [t = f.use] { copy_again(t), isle_drop(); }); break;
    case C_SUM: c.icon = 0xE8EF; if (w(L"sum")) add(T(L"Copy it", L"انسخه"), [t = f.use] { copy_again(t), isle_drop(); }); break;
    case C_WORD:
        c.icon = 0xE8C8;
        if (w(L"search")) add(T(L"Search for it", L"ابحث عنه"), [t = f.use] { open_(cfg.s("start.web", L"https://www.google.com/search?q=") + url_encode(t)); });
        if (w(L"translate")) add(T(L"Translate", L"ترجمه"), [t = f.use] { open_(wstring(L"https://translate.google.com/?sl=auto&op=translate&tl=") + (arabic(t) ? L"en" : L"ar") + L"&text=" + url_encode(t)); });
        break;
    }
    if (c.acts.empty()) return {};
    return c;
}
static bool at_home_in_jordan() {
    static int j = -1;
    if (j < 0) { wchar_t g[16]{}; GetUserDefaultGeoName(g, 16), j = !wcscmp(g, L"JO"); }
    return j == 1;
}
bool isle_copied(const wstring& t) { // true: there is more to say than "copied"
    isle_copy = {};
    if (!cfg.b("isle.copy", true) || t == std::exchange(own_copy, L"")) return false;
    isle_copy = offer(look_at(t, at_home_in_jordan(), [](const wstring& p) {
        wchar_t d[] = {p[0], L':', L'\\', 0};
        UINT k = GetDriveTypeW(d);
        if (k != DRIVE_FIXED && k != DRIVE_REMOVABLE) return 0;
        DWORD a = GetFileAttributesW(p.c_str());
        return a == INVALID_FILE_ATTRIBUTES ? 0 : a & FILE_ATTRIBUTE_DIRECTORY ? 2 : 1;
    }), cfg.s("isle.copy.what", COPY_ALL));
    return !isle_copy.acts.empty();
}
int isle_copy_ms() { return (int)(std::clamp(cfg.f("isle.copy.secs", 4), 2.f, 12.f) * 1000); }
static float chip_w(Surface& u, const wstring& t) { return std::max(34.f, u.tw(t, 12.5f, 650) + 22); }
float isle_copy_w(Surface& u) {
    float w = 46 + (isle_copy.t.empty() ? u.tw(T(L"Copied", L"انتسخ"), 13, 600) : std::min(190.f, u.tw(isle_copy.t, 13, 600))) + 8;
    for (auto& a : isle_copy.acts) w += chip_w(u, a.t) + 6;
    return w + 4;
}
void isle_copy_paint(Surface& u, Rc r, float a) {
    auto& c = isle_copy;
    if (c.col.a > 0) u.fill({r.x + 12, r.cy() - 9, 18, 18}, 9, fade(c.col, a)), u.stroke({r.x + 12, r.cy() - 9, 18, 18}, 9, fade(th.line, a));
    else u.glyph(c.icon, {r.x + 12, r.y, 20, r.h}, 14, fade(th.accent, a));
    float x = r.r() - 6;
    for (size_t i = c.acts.size(); i-- > 0;) {
        float w = chip_w(u, c.acts[i].t);
        Rc b{x - w, r.cy() - 13, w, 26};
        uint64_t k = id("iscp", i);
        bool first = c.acts[i].main;
        u.fill(b, 13, fade(first ? mix(th.accent, th.text, u.hov(k) * .18f) : mix(th.fill, th.fill2, .4f + .6f * u.hov(k)), a));
        u.text(isle_way(c.acts[i].t), {b.x, b.y, b.w, b.h - 1}, 12.5f, fade(first ? th.on_accent : th.text, a), CENTER, 650);
        u.hit(k, b, [f = c.acts[i].f](const Ev&) { f(); });
        x -= w + 6;
    }
    u.text(c.t.empty() ? T(L"Copied", L"انتسخ") : isle_way(c.t), {r.x + 40, r.y, x - r.x - 42, r.h - 1}, 13, fade(th.text, a), LEFT, 600);
}

// ---------------------------------------------------------------- a picture, of Barq or from anywhere else
static const wchar_t* const SHOT_ALL = L"draw,text,pin,folder";
void isle_picture(vector<uint32_t> px, int w, int h, const wstring& title, const wstring& sub, const wstring& file) { // file: where it was saved
    auto p = std::make_shared<vector<uint32_t>>(std::move(px));
    vector<NoteAct> v;
    wstring want = cfg.b("isle.shot", true) ? cfg.s("isle.shot.what", SHOT_ALL) : L"";
    if (!p->empty()) {
        if (has_word(want, L"draw") && shot_fits(w, h)) v.push_back({T(L"Draw on it", L"ارسم عليها"), [=] { note_drop(), shot_edit(std::move(*p), w, h); }, true});
        if (has_word(want, L"text")) v.push_back({T(L"Copy its text", L"انسخ نصها"), [=] { note_drop(), text_from(std::move(*p), w, h); }, v.empty()});
        if (has_word(want, L"pin")) v.push_back({T(L"Keep it in front", L"ثبّتها فوق"), [=] { note_drop(), float_pixels(std::move(*p), w, h, nullptr); }, v.empty()});
    }
    if (!file.empty() && has_word(want, L"folder")) v.push_back({T(L"Its folder", L"مجلدها"), [file] { note_drop(); if (!only_said(L"folder " + file)) run(L"explorer.exe", L"/select,\"" + file + L"\""); }, v.empty()});
    Note n{L"", 0xE722, title, sub};
    if (v.empty() || hushed()) return note_say(n, file.empty() ? 3000 : 4000);
    note_ask(n, 8000, std::move(v), [] { note_drop(); }, false);
}
void isle_copied_picture() { // somebody else put one into the clipboard: the keys of Windows, a browser. It is only read when a button is pressed
    if (!cfg.b("isle.shot", true) || !cfg.b("isle.copy", true) || note_busy() || hushed()) return;
    wstring want = cfg.s("isle.shot.what", SHOT_ALL);
    isle_copy = {};
    isle_copy.icon = 0xE8B9, isle_copy.t = T(L"Picture", L"صورة");
    auto add = [&](const wchar_t* k, const wchar_t* t, std::function<void(vector<uint32_t>, int, int)> f) {
        if (has_word(want, k)) isle_copy.acts.push_back({t, [f] { isle_drop(); int w = 0, h = 0; auto px = clip_pixels(w, h); if (!px.empty()) f(std::move(px), w, h); }, isle_copy.acts.empty()});
    };
    add(L"draw", T(L"Draw", L"ارسم"), [](auto px, int w, int h) { if (shot_fits(w, h)) shot_edit(std::move(px), w, h); else note_say({L"", 0xE722, T(L"Larger than the screen", L"أكبر من الشاشة"), T(L"It can be kept in front instead", L"بتقدر تثبّتها فوق بدالها"), {0, 0, 0, 0}, true}, 3000); });
    add(L"text", T(L"Its text", L"نصها"), [](auto px, int w, int h) { text_from(std::move(px), w, h); });
    add(L"pin", T(L"In front", L"ثبّتها"), [](auto px, int w, int h) { float_pixels(std::move(px), w, h, nullptr); });
    if (!isle_copy.acts.empty()) island_say(4);
}

// ================================================================ the second island
static int turn = 0;
static vector<Second> seconds() { // what could stand there
    vector<Second> v;
    wstring want = cfg.s("isle.two.what", L"timer,match,down");
    if (demo) return demo_isle ? vector<Second>{{1, L"4:12", L"", .42f}} : vector<Second>{};
    for (auto& k : split(want, L',')) {
        if (k == L"timer") { if (Near n = timers_first(); n.on) v.push_back({1, n.t + (n.more ? fmt(L" +%d", n.more) : L""), L"", n.full, n.paused}); }
        else if (k == L"match") { if (wstring m = match_line(); !m.empty()) v.push_back({2, match_short(), m}); }
        else if (k == L"down") { if (wstring d = down_line(); !d.empty()) v.push_back({3, down_short(), d}); }
    }
    return v;
}
Second isle_second(bool music) {
    wstring how = cfg.s("isle.two", L"song");
    if (how == L"off" || (how == L"song" && !music)) return {};
    auto v = seconds();
    return v.empty() ? Second{} : v[(turn % (int)v.size() + (int)v.size()) % v.size()];
}
float isle_second_w(Surface& u, const Second& s, bool open) {
    if (!s.kind) return 0;
    if (!open) return 36 + std::ceil(u.tw(s.t, 13, 650) / 8) * 8 + 10;
    return s.kind == 1 ? 44 + u.tw(s.t, 13, 650) + 104 : std::min(330.f, 44 + u.tw(s.tip, 13, 600) + 8);
}
bool isle_is_second(uint64_t k) { return k && (k == id("isec") || k == id("istw") || k == id("istw") + 1 || k == id("istw") + 2); }
void isle_second_paint(Surface& u, Rc r, float a, const Second& s, bool open) {
    u.hit(id("isec"), r, [k = s.kind](const Ev& e) {
        if (e.kind == WHEEL) { turn += e.wheel > 0 ? -1 : 1, island_touch_all(); return; }
        if (e.kind == RCLICK) return settings_open(L"isle");
        if (k == 1) timers_do(0); else if (k == 2) match_open(); else if (!only_said(L"open downloads")) run(downloads_dir());
    }, CLICK | RCLICK | WHEEL, s.kind == 1 ? s.paused ? T(L"Go on", L"كمّل") : T(L"Pause", L"وقّف مؤقتًا") : L"");
    Rc i{r.x + 8, r.cy() - 11, 22, 22};
    if (s.kind == 1) { u.ring(i.cx(), i.cy(), 7.5f, 2.6f, s.full, fade(s.paused ? th.dim : th.accent, a), fade(th.fill2, a)); if (s.paused) u.glyph(0xE769, i, 7, fade(th.text, a)); }
    else if (s.kind == 2) u.emoji(L"\u26BD", i, 13);
    else u.glyph(0xE896, i, 12, fade(th.accent, a));
    const wstring& t = open && s.kind > 1 ? s.tip : s.t;
    u.text(t, {r.x + 36, r.y, r.w - 42, r.h - 1}, 13, fade(s.paused ? th.dim : th.text, a), LEFT, 650);
    if (open && s.kind == 1) timer_buttons(u, id("istw"), r.r() - 102, r.cy(), 26, timers_first(), a);
}

// ================================================================ the settings
static void several(Surface& u, Rows& s, const wchar_t* t, const wchar_t* sub, const char* k, const wchar_t* def, const vector<std::pair<const wchar_t*, wstring>>& o) { // any of them
    vector<std::pair<float, float>> at;
    float x = 0, y = 0, wide_ = s.w - 8;
    for (auto& [v, n] : o) { float w = u.tw(n, 13, 600) + 30; if (x && x + w > wide_) x = 0, y += 38; at.push_back({x, y}), x += w + 8; }
    s.row(t, sub, *sub ? 58.f : 46.f, 0);
    const Rc r{s.x + 4, s.y, wide_, y + 32};
    s.y += r.h + 12;
    wstring now = cfg.s(k, def);
    for (size_t i = 0; i < o.size(); ++i) {
        auto& [v, n] = o[i];
        bool on = has_word(now, v);
        uint64_t q = id(k, i);
        Rc c{r.x + at[i].first, r.y + at[i].second, u.tw(n, 13, 600) + 30, 32};
        float f = u.to(q, on ? 1.f : 0.f, 24);
        u.fill(c, 16, mix(mix(th.fill, th.fill2, .3f + .7f * u.hov(q)), th.accent, f)), u.text(n, {c.x, c.y, c.w, c.h - 1}, 13, mix(th.text, th.on_accent, f), CENTER, 600);
        u.hit(q, c, [k, now, on, me = wstring(v), all = [&] { vector<wstring> l; for (auto& e : o) l.push_back(e.first); return l; }()](const Ev&) {
            wstring n;
            for (auto& e : all) if (e == me ? !on : has_word(now, e.c_str())) n += (n.empty() ? L"" : L",") + e;
            cfg.set(k, n.empty() ? wstring(L"-") : n);
        });
    }
}
static int tab = 0, picked = 0;
static struct { int from = -1, at = -1; float x = 0, grab = 0; bool moved = false; } pull; // a button that is being moved
static void choose(int set, int i) {
    auto v = items(set);
    act_ask(ASK_WHAT, T(L"What should the button do?", L"شو بدك الكبسة تعمل؟"), {}, i < (int)v.size() ? v[i] : App{}, [set, i](const Combo&, const App& a) {
        auto v = items(set);
        for (auto& x : v) if (x.target == a.target && x.args == a.args) return; // it is there already
        if (i < (int)v.size()) v[i] = a; else if (v.size() < MOST) v.push_back(a), picked = (int)v.size() - 1;
        keep(set, v);
    });
}
static void editor(Surface& u, Rows& s) {
    u.segs(id("istab"), {s.x, s.y, s.w, 38}, {T(L"Always", L"دايماً"), T(L"In a call", L"بالمكالمة"), T(L"In a game", L"باللعبة")}, tab, [](int i) { tab = i, picked = 0; }), s.y += 46;
    auto v = items(tab);
    const int n = (int)v.size();
    picked = std::clamp(picked, 0, std::max(0, n - 1));
    Rc b{s.x, s.y, s.w, 150};
    u.fill(b, 14 * th.radius, th.fill);
    // as it will stand in the island: from left to right in both languages
    const float z = 42, gap = 14, all = (n + (n < (int)MOST)) * (z + gap) - gap, w = std::max(200.f, all + 40), x0 = b.cx() - w / 2, y0 = b.y + 16;
    auto left = [&](float x, float wide_) { return u.rtl ? 2 * b.cx() - x - wide_ : x; };
    Rc pill{x0, y0, w, 62};
    u.fill(pill, 26 * th.radius, th.light ? rgb(0xffffff, .8f) : rgb(0x08080a, .9f)), u.stroke(pill, 26 * th.radius, th.line);
    float start = b.cx() - all / 2;
    for (int i = 0; i < n; ++i) {
        uint64_t k = id("ised", tab * 16 + i);
        float x = start + i * (z + gap);
        bool held = pull.from >= 0 && pull.at == i;
        if (held) x = std::clamp(pull.x - pull.grab, start - 6, start + (n - 1) * (z + gap) + 6);
        const uint64_t g = idw("isw", v[i].target + v[i].args) + tab; // it glides to its new place
        if (held) u.set_to(g, x); else x = u.to(g, x, 26);
        Rc c{left(x, z), pill.cy() - z / 2 - (held ? 3.f : 0.f), z, z};
        one_button(u, k, c, v[i], 1, false);
        if (i == picked) u.stroke(c.in(-3), z / 2 + 3, th.accent, 2);
        u.hit(k, {left(start + i * (z + gap), z), c.y, z, z}, [i, n, start, z, gap, rtl = u.rtl, cx = b.cx()](const Ev& e) {
            float x = rtl ? 2 * cx - e.x : e.x; // the same as if the window ran from left to right
            if (e.kind == DOWN) { picked = i, pull = {i, i, x, x - (start + i * (z + gap)), false}; return; }
            if (pull.from < 0) return;
            if (e.kind == DRAG) {
                pull.x = x, pull.moved |= std::abs(x - pull.grab - (start + pull.from * (z + gap))) > 5;
                int to_ = std::clamp((int)std::lround((x - pull.grab - start) / (z + gap)), 0, n - 1);
                if (to_ != pull.at) { auto v = items(tab); auto a = v[pull.at]; v.erase(v.begin() + pull.at), v.insert(v.begin() + to_, a), pull.at = picked = to_, keep(tab, v); }
                return;
            }
            pull = {};
        }, DOWN | DRAG | UP, act_name(v[i]));
    }
    if (n < (int)MOST) {
        Rc c{left(start + n * (z + gap), z), pill.cy() - z / 2, z, z};
        uint64_t k = id("isadd");
        u.fill(c, z / 2, mix(th.fill, th.fill2, u.hov(k))), u.stroke(c, z / 2, th.line), u.glyph(0xE710, c, 15, th.dim);
        u.hit(k, c, [n](const Ev&) { choose(tab, n); }, CLICK, T(L"Add a button", L"أضف كبسة"));
    }
    float y = b.y + 98;
    if (n) {
        act_icon(u, v[picked], {b.x + 18, y + 5, 26, 26}, th.accent);
        u.text(act_name(v[picked]), {b.x + 54, y, b.w - 380, 36}, 14.5f, th.text, LEFT, 650);
        u.button(id("isch"), {b.r() - 318, y, 150, 36}, 0xE70F, T(L"Something else", L"بدّلها"), [] { choose(tab, picked); });
        u.button(id("isrm"), {b.r() - 160, y, 146, 36}, 0xE74D, T(L"Take it out", L"شيلها"), [] { auto v = items(tab); if (picked < (int)v.size()) v.erase(v.begin() + picked), keep(tab, v); });
    } else u.text(tab == SET_ALWAYS ? T(L"No buttons. Add the first one with the plus.", L"ما في كبسات. أضف أول وحدة بالزائد.") : T(L"Nothing extra here", L"ما في إشي زيادة هون"), {b.x + 18, y, b.w - 36, 36}, 13, th.dim);
    s.y += 158;
    u.text(T(L"Hold one and move it to change the order.", L"امسك وحدة وحرّكها لتغيّر ترتيبها."), {s.x + 4, s.y - 4, s.w - 260, 24}, 12.5f, th.dim);
    if (cfg.v.count(set_keys[tab])) u.button(id("isdef"), {s.x + s.w - 220, s.y - 2, 220, 34}, 0xE7A7, T(L"The usual ones back", L"رجّع الأصليات"), [] { cfg.v.erase(set_keys[tab]), cfg.dirty = true, picked = 0, config_changed(set_keys[tab]); });
    s.y += 42;
}
void isle_rows(Surface& u, Rows& s) {
    s.head(T(L"Buttons in the island", L"كبسات بالجزيرة"));
    s.sw(T(L"A row of buttons when you point at it", L"صف كبسات لما توقف عليها"), T(L"You choose which, and in which order. A right click on one brings you here.", L"إنت بتختار شو هي وشو ترتيبها. ورايت كليك على أي وحدة بيجيبك هون."), "isle.row", true);
    if (cfg.b("isle.row", true)) {
        s.sw(T(L"With their names", L"مع أساميها"), L"", "isle.names", false);
        s.sw(T(L"More of them by what you are doing", L"وزيادة حسب اللي بتعمله"), T(L"In a call and in a game their own come first", L"بالمكالمة وباللعبة بيجوا كبساتهم أول"), "isle.smart", true);
        editor(u, s);
    }
    s.head(T(L"The timer in the island", L"المؤقت بالجزيرة"));
    s.sw(T(L"Pause, one minute more, stop", L"وقّف، زيد دقيقة، الغي"), T(L"When you point at the island and a timer runs", L"لما توقف عالجزيرة وفي مؤقت شغّال"), "isle.timer", true);
    vector<std::pair<const wchar_t*, wstring>> m;
    for (auto* n : {L"1", L"2", L"3", L"5", L"10", L"15", L"20", L"25", L"30", L"45", L"60", L"90"}) m.push_back({n, n});
    several(u, s, T(L"Minutes to choose from", L"الدقايق اللي بتختار منها"), T(L"With the timer button, up to eight", L"بكبسة المؤقت، لحد ثمانية"), "isle.mins", L"1,3,5,10,15,25,45", m);
    s.head(T(L"Does the microphone hear you?", L"المايك سامعك؟"));
    s.sw(T(L"A small line that moves with your voice", L"خط صغير بيتحرك مع صوتك"), cfg.b("uses.on", true) ? T(L"Only during a call. Barq asks Windows how loud it is and records nothing.", L"بس وقت المكالمة. برق بيسأل ويندوز قديش عالي الصوت، وما بيسجّل إشي.")
         : T(L"Needs \"Who uses the camera and the microphone\" on the page Privacy and safety", L"بدها \"مين بيستعمل الكاميرا والمايك\" من صفحة الخصوصية والأمان"), "isle.level", true);
    if (cfg.b("isle.level", true)) s.sw(T(L"During games as well", L"وقت اللعب كمان"), T(L"On the screen without the game", L"عالشاشة اللي ما عليها اللعبة"), "isle.level.game", false);
    s.head(T(L"When you copy", L"لما تنسخ"));
    s.sw(T(L"Buttons for what you copied", L"كبسات للي نسخته"), T(L"A link, a word, a sum, a phone number. Nothing goes online before you click.", L"رابط أو كلمة أو حسبة أو رقم تلفون. وما بيطلع إشي عالنت قبل ما تكبس."), "isle.copy", true);
    if (cfg.b("isle.copy", true)) {
        several(u, s, T(L"Which ones", L"شو منها"), L"", "isle.copy.what", COPY_ALL, {{L"open", T(L"Open links and folders", L"افتح الروابط والمجلدات")}, {L"qr", T(L"QR for the phone", L"QR للتلفون")}, {L"search", T(L"Search for it", L"ابحث عنه")},
            {L"translate", T(L"Translate", L"ترجمه")}, {L"sum", T(L"Work it out", L"احسبه")}, {L"chat", T(L"WhatsApp for numbers", L"واتساب للأرقام")}});
        s.num(T(L"How long they stay", L"قديش بتضل"), T(L"Seconds, and as long as you point at them", L"ثواني، وطول ما إنت واقف عليها"), "isle.copy.secs", 2, 12, 4, L"%.0f", 1);
    }
    s.sw(T(L"After a screenshot", L"بعد لقطة الشاشة"), T(L"Those of Barq, and pictures you copy anywhere", L"لقطات برق، والصور اللي بتنسخها من أي مكان"), "isle.shot", true);
    if (cfg.b("isle.shot", true)) several(u, s, T(L"What you can do with it", L"شو بتقدر تعمل فيها"), L"", "isle.shot.what", SHOT_ALL, {{L"draw", T(L"Draw on it", L"ارسم عليها")}, {L"text", T(L"Copy its text", L"انسخ نصها")}, {L"pin", T(L"Keep it in front", L"ثبّتها فوق الكل")}, {L"folder", T(L"Its folder", L"مجلدها")}});
    s.head(T(L"Two islands at once", L"جزيرتين مع بعض"));
    s.pick(T(L"A small one beside the large one", L"وحدة صغيرة جنب الكبيرة"), T(L"The song in one, the rest in the other", L"الأغنية بوحدة، والباقي بالثانية"), "isle.two", L"song", {{L"off", T(L"Never", L"أبداً")}, {L"song", T(L"With a song", L"مع أغنية")}, {L"always", T(L"Always", L"دايماً")}}, 300);
    if (cfg.s("isle.two", L"song") != L"off") {
        several(u, s, T(L"What may stand in it", L"شو بيطلع فيها"), T(L"With several of them the wheel turns from one to the next", L"ولما يكونوا أكثر من واحد، بتقلّب بينهم بالسكرول"), "isle.two.what", L"timer,match,down", {{L"timer", T(L"Timer", L"المؤقت")}, {L"match", T(L"Match", L"المباراة")}, {L"down", T(L"Download", L"التنزيل")}});
        s.pick(T(L"On which side", L"بأي جهة"), L"", "isle.two.side", L"right", {{L"left", T(L"Left", L"شمال")}, {L"right", T(L"Right", L"يمين")}});
    }
}

bool selftest_isle() {
    auto act = [](const wchar_t* t) { return App{L"", t, L"", t, L""}; };
    size_t cut = 0;
    auto v = merged({act(L"barq:mic"), act(L"barq:sound")}, {act(L"barq:shot"), act(L"barq:mic"), act(L"barq:pclock")}, cut);
    bool ok = v.size() == 4 && cut == 2 && v[2].target == L"barq:shot" && v[3].target == L"barq:pclock";
    vector<App> lots;
    for (int i = 0; i < 20; ++i) lots.push_back(act(fmt(L"barq:x%d", i).c_str()));
    ok &= merged({}, lots, cut).size() == MOST && cut == 0;
    for (int i = 0; i < SETS; ++i) for (auto& a : usual(i)) ok &= act_name(a) != a.target; // every one of them has a name
    auto none = [](const wstring&) { return 0; };
    auto is = [&](const wchar_t* t, int k, const wchar_t* use = nullptr) { auto f = look_at(t, true, none); return f.kind == k && (!use || f.use == use); };
    ok &= is(L"https://www.example.com/a?b=c", C_LINK, L"https://www.example.com/a?b=c") && is(L"  www.example.com ", C_LINK, L"https://www.example.com") && look_at(L"https://bank.com@evil.example/x", true, none).show == L"evil.example";
    ok &= is(L"someone@example.com", C_MAIL, L"mailto:someone@example.com") && is(L"a@b", C_WORD) && is(L"#ff8800", C_COLOUR, L"rgb(255, 136, 0)") && !is(L"#ff88zz", C_COLOUR);
    ok &= is(L"12*7+3", C_SUM, L"87") && !is(L"2024", C_SUM) && is(L"+962 7 9012 3456", C_PHONE, L"962790123456") && is(L"0790123456", C_PHONE, L"962790123456") && look_at(L"0790123456", false, none).kind != C_PHONE && !is(L"12345", C_PHONE);
    ok &= is(L"lightning", C_WORD) && is(L"برق", C_WORD) && is(L"two\nlines", C_NONE) && is(L"", C_NONE) && is(L"!!!", C_NONE) && is(wstring(3000, L'a').c_str(), C_NONE);
    ok &= look_at(L"\"C:\\x\\My file.txt\"", true, [](const wstring& p) { return p == L"C:\\x\\My file.txt" ? 1 : 0; }).show == L"My file.txt" && look_at(L"C:/x/", true, [](const wstring&) { return 2; }).kind == C_FOLDER && is(L"C:\\gone", C_NONE);
    Found link{C_LINK, L"example.com", L"https://example.com"};
    ok &= offer(link, L"open,qr").acts.size() == 2 && offer(link, L"qr").acts.size() == 1 && offer(link, L"qr").acts[0].main && offer(link, L"-").acts.empty() && offer(Found{}, COPY_ALL).acts.empty();
    return ok;
}
#ifdef BARQ_PROF
void test_isle(int l) { // 0 the page for the timer, 1 for the sound, 2 a call begins or ends, 3 a picture that was just taken, 10+ how loud the voice is
    HMONITOR m = MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY);
    if (l == 0 || l == 1) { if (l) sound.outs = {{L"{desk}", L"Speakers (Realtek)"}, {L"{head}", L"Headphones"}, {L"{tv}", L"Monitor (HDMI)"}}, sound.dev = L"{desk}"; isle_open(l ? PG_SOUND : PG_TIMER, m); }
    else if (l == 2) uses_now ^= 2, island_touch_all();
    else if (l == 3) { vector<uint32_t> px(400 * 240, 0xff336699); isle_picture(std::move(px), 400, 240, T(L"Screenshot copied", L"انتسخت اللقطة"), L"\u200E400 × 240\u200E", L""); }
    else if (l == 4) page_close();
    else if (l == 5) { heard_at = 0, call_from = GetTickCount64() - 21000; }
    else if (l >= 10) test_voice = (l - 10) / 100.f;
}
#endif
