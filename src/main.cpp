// Start, the hidden window everything reports to, and the one slow heartbeat.
#include "core.h"
#include <psapi.h>
#include <wtsapi32.h>

int startup_main(int folder, int wow, int on, const wstring& name);
void settings_language();
void taskbar_again();

enum { T_TICK = 1, T_WINS, T_WALL, T_BUILD, T_SAVE, T_TRIM, T_EXPLORER, T_CARDS, T_GLASS, T_ALL, T_BATS, T_CALM };
static UINT shell_msg, taskbar_msg;
#ifdef BARQ_PROF
bool test_hold = false;
#endif
static bool locked = false, ready = false;

void language() {
    wstring l = cfg.s("general.lang", L"auto");
    ar = l == L"ar" || (l != L"en" && PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_ARABIC);
}
static bool on_bar(const wchar_t* k) {
    for (const char* z : {"bar.left", "bar.right"})
        for (auto& i : cfg.list(z, z[4] == 'l' ? bar_left : bar_right)) if (i == k) return true;
    return false;
}
static bool may_replace() {
#ifdef BARQ_PROF
    if (cfg.b("test.await", false)) return true; // on a desktop of its own, with a made-up Explorer
#endif
    return !try_mode;
}
static void replace(bool on) { // our bar instead of the one of Windows
    if (!may_replace()) return;
    if (!on) tray_stop(), taskbar_hide(false);
    else if (explorer_there()) taskbar_hide(true), tray_start(); // else when it comes: explorer_came()
}
static void explorer_came(int step) { // Barq was there first
    if (step == 1) { if (cfg.b("bar.replace", true)) replace(true); shell_room(); return; }
    shell_room(), cards_build(), live_sync(), icons_again();
    SetTimer(host, 501, 5000, [](HWND h, UINT, UINT_PTR i, DWORD) { // what Windows was not ready for a moment after the sign-in
        KillTimer(h, i), icons_again(), apps_scan(), media_again(), radios_get(), shell_room(), touch_all();
        if (!weather.ok) weather_load();
    });
}
static void trim() { // what a panel or a page needed goes back to Windows
    PROF("trim");
    text_trim(5000);
    HeapCompact(GetProcessHeap(), 0);
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
}

void config_soon() { if (ready) SetTimer(host, T_SAVE, 600, nullptr); }
static void tool_keys() {
    bool on = cfg.b("keys.tools", true);
    int n = 3;
    for (UINT k : {'T', 'C', 'W'}) {
        UnregisterHotKey(host, n);
        if (on) RegisterHotKey(host, n, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, k);
        ++n;
    }
}
void config_changed(const string& k) {
    if (!ready) return;
    auto is = [&](const char* p) { return k.empty() || k.rfind(p, 0) == 0; };
    SetTimer(host, T_SAVE, 600, nullptr);
    if (is("general.lang")) language(), settings_language(), SetTimer(host, T_CARDS, 10, nullptr), weather_load();
    if (is("pray.") || is("iqama.") || is("weather.") || is("hijri.")) pray_reset(), shell_update();
    if (is("look.auto") || is("look.time")) sky_tick(true);
    if (is("keys.tools")) tool_keys();
    if (is("start.early")) early_sync();
    if (is("mic.")) mic_init();
    if (is("mic.") || is("keys.modes") || is("mode.list")) own_keys();
    if (is("shot.key")) shot_keys();
    fun_config(k);
    more_changed(k);
    if (is("look.")) {
        if (is("look.blur")) SetTimer(host, T_WALL, 120, nullptr);
        theme_update();
        SetTimer(host, T_GLASS, 150, nullptr);
    }
    if (is("bar.replace")) replace(cfg.b("bar.replace", true));
    if (is("bar.join")) shell_full_screen();
    for (const char* p : {"bar.on", "bar.h", "bar.screens", "dock.on", "dock.size", "dock.mode", "dock.screens", "dock.mag", "island.on"})
        if (is(p)) { SetTimer(host, T_BUILD, 180, nullptr); break; }
    if (is("dock.")) shell_update(true);
    if (is("cards")) SetTimer(host, T_CARDS, 30, nullptr);
    if (is("glass.")) SetTimer(host, T_GLASS, 100, nullptr);
    if (is("overlay.")) overlay_build();
    if (is("weather.unit")) weather_load();
    if (is("news.on")) news_sync();
    if (is("zones.on") || is("corner.") || is("dim.") || is("top.key") || is("hide.key")) wintools_sync();
    if (is("live.")) SetTimer(host, T_WALL, 900, nullptr);
    if (is("down.") || is("downloads.")) files_sync();
    if ((is("keys.") || is("tasks.") || is("peekfile.")) && !try_mode) keys_start();
    // A slider sends sixty changes a second. The window it is in follows at once, all others a few times a second.
    settings_touch(), panels_touch();
    static ULONGLONG at = 0;
    ULONGLONG t = GetTickCount64();
    if (t - at > 110) at = t, SetTimer(host, T_ALL, 100, nullptr);
}

static void windows_changed() {
    PROF("windows");
    if (wins_refresh()) shell_update(true), glass_refresh(), panels_touch();
    usage_front(), game_fit();
    shell_full_screen(), wintools_windows(), more_windows();
}
static void tick() {
    static unsigned n = 0;
    static wstring last;
    ++n;
    PROF("tick");
    pray_tick();
    day_tick(locked), hours_tick();
    live_tick(locked || calm_on || play.on), news_tick();
    usage_tick(locked), more_tick(locked);
    if (locked) return; // nobody is looking
    update_tick(), daily_tick(), fun_tick(), files_tick();
    bool two = n % 2 == 0, over = cfg.b("overlay.on", false);
    if (two) play_tick();
    again_tick();
    bool rest = play.on && cfg.b("game.on", true); // the PC belongs to the game: once in ten seconds is enough
    static bool rested = false;
    if (rest != rested && (rested = rest)) SetTimer(host, T_TRIM, 1500, nullptr); // and so does the memory
    bool look = tasks_on();
    if (two && !calm_on && (!rest || over || look || n % 10 == 0)) {
        { PROF("stats"); stats_tick(over || look || on_bar(L"gpu")); }
        tasks_tick();
        overlay_tick();
        if (!rest || n % 10 == 0) windows_changed();
    }
    game_fit();
    HWND f = GetForegroundWindow();
    wchar_t loc[LOCALE_NAME_MAX_LENGTH]{};
    HKL kb = GetKeyboardLayout(GetWindowThreadProcessId(f, nullptr));
    if (f && kb && LCIDToLocaleName(MAKELCID(LOWORD(kb), SORT_DEFAULT), loc, LOCALE_NAME_MAX_LENGTH, 0) && lang_now != loc) {
        bool first = lang_now.empty();
        lang_now = loc;
        if (!first) island_say(3);
    }
    if (timer_.on && !timer_.paused && timer_.now() <= 0) {
        timer_.on = false;
        if (!tone(TONE_TIMER)) MessageBeep(MB_ICONASTERISK);
        halo(HALO_TIMER);
        if (!focus_over()) island_say(2);
        panels_touch();
    }
    if (rest && n % 10) return;
#ifdef BARQ_PROF
    const unsigned every = 20; // for tests
#else
    const unsigned every = 180;
#endif
    if (n % every == 0 && std::none_of(surfaces.begin(), surfaces.end(), [](auto* s) { return s->panel && s->shown; })) SetTimer(host, T_TRIM, 500, nullptr); // what live use has gathered
    if (n % 120 == 6 && (cfg.b("bat.on", true) || on_bar(L"bat"))) bats_read();
    wstring now = time_text();
    bool minute = now != last;
    last = now;
    taskbar_keep(), tray_keep(), shell_settle();
    calm_tick();
    if (minute && !play.on) sky_tick(false);
    cards_tick(minute);
    { PROF("shell_tick"); shell_tick(); }
    if (panel_is(L"home")) panels_touch();
    if (n % 3 == 0 && panel_is(L"quick") && cfg.b("quick.apps", true)) vols_read();
    if (n % 1800 == 0) weather_load();
    if (!weather.ok && n % 60 == 30) weather_load(); // there was no internet yet
}
static void quit() {
    ready = false;
    play_quit(), notes_save(), usage_quit();
    if (cfg.dirty) cfg.save();
    files_end(), more_end(), night_end(), live_end(), wintools_end(), glass_end(), keys_stop(), tray_stop();
    for (auto* s : surfaces) if (s->h) unreserve(s->h), ShowWindow(s->h, SW_HIDE);
    taskbar_hide(false), icons_desktop(true);
#ifdef BARQ_PROF
    string o;
    for (auto& [k, v] : Prof::all) o += k + "  x" + std::to_string(v.first) + "  " + std::to_string(v.second) + " ms\n";
    write_file(data_dir() + L"\\prof.txt", o);
#endif
    PostQuitMessage(0);
}

static bool build_anew = false; // the screens themselves changed
static LRESULT CALLBACK host_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == shell_msg && shell_msg) {
        int c = (int)(w & 0x7fff);
        if (w == HSHELL_FLASH) for (auto& x : wins) if (x.h == (HWND)l && x.h != fg) x.flash = true, shell_update(true);
        if (c == HSHELL_WINDOWACTIVATED || c == HSHELL_WINDOWCREATED || c == HSHELL_WINDOWDESTROYED || c == HSHELL_REDRAW || c == HSHELL_GETMINRECT || c == 16) SetTimer(h, T_WINS, c == HSHELL_REDRAW ? 250 : 40, nullptr);
        return 0;
    }
    if (m == taskbar_msg && taskbar_msg) { SetTimer(h, T_EXPLORER, 1500, nullptr); return 0; }
    switch (m) {
    case WM_UICALL: {
        std::unique_ptr<std::function<void()>> f((std::function<void()>*)l);
        (*f)();
        return 0;
    }
    case WM_TIMER:
        if (w != T_TICK) KillTimer(h, w);
        if (w == T_TICK) tick();
        else if (w == T_WINS) windows_changed();
        else if (w == T_WALL) wall_load(), touch_all(), glass_refresh();
        else if (w == T_ALL) touch_all();
        else if (w == T_BUILD) shell_build(build_anew), build_anew = false, live_sync();
        else if (w == T_SAVE) cfg.save(), live_sync();
        else if (w == T_TRIM) trim();
        else if (w == T_CALM) { // a window was opened: most of the memory was only for that moment
            LASTINPUTINFO li{sizeof li};
            GetLastInputInfo(&li);
            if (GetTickCount() - li.dwTime < 800) SetTimer(h, T_CALM, 1000, nullptr); // not under somebody's hands
            else trim();
        }
        else if (w == T_EXPLORER) taskbar_again();
        else if (w == T_CARDS) cards_build();
        else if (w == T_GLASS) glass_apply();
        else if (w == T_BATS) bats_read();
        return 0;
    case WM_SIGNIN: early_line(); return 0;
    case WM_HOOKKEY: if (w >= 3) tabs_key((int)w); else if (w == 2) tasks_open(); else panel_toggle_key(w ? L"clip" : L"start"); return 0;
    case WM_HOTKEY:
        if (w == 1 && !try_mode) cfg.set("bar.replace", !cfg.b("bar.replace", true));
        if (w == 2) cfg.set("overlay.on", !cfg.b("overlay.on", false));
        if (w == 3 || w == 4) lens_open((int)w - 3);
        if (w >= 140 && w < 150) wintools_key((int)w);
        if (w >= 120 && w < 130) own_key((int)w - 120);
        if (w == 100) shot_open();
        if (w == 210 || w == 211) fun_key((int)w - 210);
        if ((w >= 220 && w < 230) || (w >= 240 && w < 270) || (w >= 340 && w < 360) || (w >= 400 && w < 480)) more_key((int)w);
        if (w == 5) { if (layouts.empty()) settings_open(L"wins"); else layout_apply(0); }
        return 0;
#ifdef BARQ_PROF
    case WM_APP + 78: // for tests: says things that otherwise need the right moment
        if (more_test(w, l)) return 0;
        if (w == 0) pray_say((int)l & 255, (int)l >> 8 & 255, (int)l >> 16, false);
        if (w == 14) { extern int test_sec; test_sec = (int)l, touch_all(); }
        if (w == 15) again_sample();
        if (w == 18) { extern void test_wintools(int); test_wintools((int)l); }
        if (w == 17) { extern void test_news(); test_news(); }
        if (w == 110) { extern int test_day; test_day = (int)l, touch_all(); }
        if (w >= 200 && w < 230) { extern void test_filetools(int), test_disks(int), test_peek(int); w < 210 ? test_filetools((int)w - 200) : w < 220 ? test_disks((int)w - 210) : test_peek((int)w - 220); }
        if (w == 230) { extern void test_dockdirs(); test_dockdirs(); }
        if (w == 112) { extern ULONGLONG test_touch; test_touch = GetTickCount64(); }
        if (w == 111) { extern void remind_test(const wstring&); remind_test(wide(read_file(data_dir() + L"\\type.txt"))); }
        if (w == 16) { extern int test_strip; test_strip = (int)l, SetTimer(h, T_BUILD, 50, nullptr); }
        if (w == 1) bats = {{L"Headphones", (int)l, 0xE7F6, false}, {L"Mouse", 71, 0xE962, false}}, shell_update();
        if (w == 2) media_pause();
        if (w == 3) banner_show(L"!", L"Asr 3:23", L"in 10 min", 4000, true);
        if (w == 5) {
            wstring o;
            for (auto& a : vols) o += a.name + fmt(L" %.2f %d\n", a.vol, a.mute);
            write_file(data_dir() + L"\\vols.txt", utf8(o));
        }
        if (w == 6) for (size_t i = 0; i < vols.size(); ++i) if (lower(vols[i].path).find(L"powershell") != wstring::npos) vol_set(i, l / 100.f), vol_mute(i, l < 50);
        extern HWND test_front;
        extern bool test_hold;
        if (w == 12) test_hold = l != 0;
        if (w == 13) {
            string o;
            for (auto& t : tunes) o += (t.key == media.key ? "* " : "  ") + utf8(t.key + L" | " + t.title) + (t.playing ? " | plays" : " | waits") + utf8(fmt(L" | %.0f s long, told %d, quick %d, here for %d ms\n", t.dur, t.told, t.quick, (int)(GetTickCount64() - t.since)));
            write_file(data_dir() + L"\\tunes.txt", o);
        }
        if (w == 11) test_front = (HWND)l;
        if (w == 7) layout_keep(L"Test");
        if (w == 8) layout_apply(0);
        if (w == 9) play.sec += l;
        if (w == 10) write_file(data_dir() + L"\\play.txt", utf8(fmt(L"on %d name %s sec %.0f | path of the front %s, small %d, game %d", play.on, play.name.c_str(), play.sec, window_path(test_front).c_str(), IsIconic(test_front), is_game(lower(window_path(test_front))))));
        if (w == 4) play.force = l != 0;
        return 0;
#endif
    case WM_DEVICECHANGE: if (cfg.b("bat.on", true)) SetTimer(h, T_BATS, 4000, nullptr); break;
    case WM_CLIPBOARDUPDATE: clip_changed(); return 0;
    case WM_SETTINGCHANGE:
        if (w == SPI_SETDESKWALLPAPER || (l && !wcscmp((PCWSTR)l, L"ImmersiveColorSet"))) SetTimer(h, T_WALL, 700, nullptr);
        return 0;
    case WM_DISPLAYCHANGE: build_anew = true, more_screens(), SetTimer(h, T_WALL, 500, nullptr), SetTimer(h, T_BUILD, 900, nullptr), SetTimer(h, T_CARDS, 1000, nullptr); return 0;
    case WM_WTSSESSION_CHANGE:
        if (w == WTS_SESSION_LOCK) locked = true, calm_end();
        if (w == WTS_SESSION_UNLOCK) locked = false, touch_all();
        return 0;
    case WM_POWERBROADCAST:
        if (w == PBT_APMRESUMEAUTOMATIC) weather_load(), touch_all();
        return TRUE;
    case WM_COPYDATA: {
        auto* c = (COPYDATASTRUCT*)l;
        if (c->dwData != 0xBA59 || c->cbData < 2 || c->cbData > 1200) return 0;
        wstring s((PCWSTR)c->lpData, c->cbData / 2);
        ui([s] {
            if (s == L"+text" || s == L"+color") lens_open(s == L"+color");
            else if (s == L"+shot") shot_open();
            else if (s == L"+windows") layout_apply(0);
            else if (s == L"+tasks") tasks_open();
            else if (s == L"+remind") remind_open(L"");
            else if (s == L"+adhkar") adhkar_open();
            else if (s.rfind(L"-pet:", 0) == 0) { // somebody was put away with the menu
                auto v = cfg.list("pet.list", L"cat");
                std::erase(v, s.substr(5)), cfg.setlist("pet.list", v);
            }
            else if (s.rfind(L"-film:", 0) == 0) { // it can not be read
                for (HMONITOR q : screens_all()) if (cfg.s(live_key(q).c_str()) == L"vid:" + s.substr(6)) cfg.set(live_key(q).c_str(), wstring());
                note_say({L"", 0xE8B2, T(L"This film can not be played", L"هالفيديو ما بيشتغل"), T(L"Try an MP4 with H.264", L"جرّب MP4 عادي (H.264)"), {0, 0, 0, 0}, true}, 6000);
            }
            else if (s[0] == L'+' && barq_go(s.substr(1))) return;
            else if (s[0] == L'+') panel_toggle_key(s.c_str() + 1);
            else settings_open(s.c_str());
        });
        return TRUE;
    }
    case WM_ENDSESSION: if (w) quit(); return 0;
    case WM_CLOSE: quit(); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

// ---------------------------------------------------------------- pictures for the README
static void demo_data() {
    demo = true;
    stats.cpu = .23f, stats.ram = .46f, stats.ram_used = 11.0e9, stats.ram_total = 25.6e9, stats.down = 3.4e6, stats.up = 212e3;
    for (int i = 0; i < 36; ++i) stats.hist[i] = .3f + .22f * sinf(i * .55f) + .1f * sinf(i * 1.7f);
    stats.disks = {{L'C', 182e9, 512e9}, {L'D', 640e9, 1000e9}};
    weather = {true, true, 19, 18, 1, T(L"Amman", L"عمّان")};
    const wchar_t *de[] = {L"Thu", L"Fri", L"Sat", L"Sun", L"Mon", L"Tue"}, *da[] = {L"الخميس", L"الجمعة", L"السبت", L"الأحد", L"الاثنين", L"الثلاثاء"};
    int code[] = {1, 0, 0, 2, 61, 3};
    for (int i = 0; i < 6; ++i) weather.days.push_back({T(de[i], da[i]), code[i], 20.f - i % 3, 9.f + i % 2});
    media.any = media.playing = true, media.title = T(L"Golden Hour", L"ساعة الغروب"), media.artist = T(L"The Quiet Hills", L"فرقة التلال"), media.dur = 214, media.pos = 83, media.at = GetTickCount64(), media.tint = rgb(0xe0885a);
    vector<uint32_t> px(160 * 160);
    for (int y = 0; y < 160; ++y)
        for (int x = 0; x < 160; ++x) {
            float d = sqrtf((x - 80.f) * (x - 80) + (y - 66.f) * (y - 66));
            Col c = d < 34 ? rgb(0xfff0c2) : mix(rgb(0xff9d5c), rgb(0x6a2f8f), std::clamp(y / 160.f + d / 500, 0.f, 1.f));
            if (y > 108 + 10 * sinf(x * .05f)) c = rgb(0x2c1a4d);
            px[y * 160 + x] = 0xff000000 | (unsigned)(c.r * 255) << 16 | (unsigned)(c.g * 255) << 8 | (unsigned)(c.b * 255);
        }
    media.art = make_bitmap(px.data(), 160, 160);
    media.key = media.app = L"music", tunes = {media, media, media}, tunes[1].key = L"video", tunes[2].key = L"radio";
    vols = {{T(L"Music", L"الموسيقى"), L"c:\\music.exe", .8f, false, true}, {T(L"Voice chat", L"المكالمة"), L"c:\\voice.exe", 1.f, false, true}, {T(L"Game", L"اللعبة"), L"c:\\game.exe", .35f, false, true}};
    sound = {.62f, false, T(L"Speakers", L"السماعات"), L"a", {{L"a", T(L"Speakers", L"السماعات")}, {L"b", T(L"Headphones", L"سماعة الرأس")}}};
    radios = {1, 1, L"Home", false, true};
    lang_now = ar ? L"ar-JO" : L"en-US";
    todos = {{T(L"Send the design", L"أبعت التصميم"), false}, {T(L"Water the plants", L"أسقي الزرع"), true}, {T(L"Book the dentist", L"أحجز موعد الأسنان"), false}};
    clips = {{T(L"Meet at the north gate at 6", L"نلتقي عند البوابة الشمالية الساعة 6"), true}, {L"https://github.com"}, {T(L"Shopping: bread, olives, mint", L"المشتريات: خبز، زيتون، نعنع")}};
    wchar_t win[MAX_PATH];
    GetWindowsDirectoryW(win, MAX_PATH);
    wstring s = win;
    struct { const wchar_t *n, *a, *f; } ap[] = {{L"File Explorer", L"الملفات", L"\\explorer.exe"}, {L"Notepad", L"المفكرة", L"\\System32\\notepad.exe"}, {L"Character Map", L"خريطة الأحرف", L"\\System32\\charmap.exe"}, {L"Task Manager", L"مدير المهام", L"\\System32\\taskmgr.exe"},
        {L"Command Prompt", L"موجه الأوامر", L"\\System32\\cmd.exe"}, {L"Registry Editor", L"محرر السجل", L"\\regedit.exe"}, {L"Magnifier", L"المكبر", L"\\System32\\magnify.exe"}, {L"Resource Monitor", L"مراقب الموارد", L"\\System32\\perfmon.exe"}};
    pins.clear();
    for (auto& a : ap) pins.push_back({T(a.n, a.a), s + a.f, L"", lower(s + a.f), L""});
    all_apps = pins;
    for (int i = 0; i < 3; ++i) for (auto& p : pins) all_apps.push_back(p);
    wins = {{(HWND)1, L"Documents", pins[0].key, pins[0].target, nullptr, false, false}, {(HWND)2, L"notes.txt", pins[1].key, pins[1].target, nullptr, false, false}, {(HWND)3, L"", pins[4].key, pins[4].target, nullptr, false, true}};
    fg = (HWND)1;
}
static int shots(const wstring& dir) {
    demo_data();
    wall_load();
    SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
    auto done = [&](const wchar_t* name, vector<Surface*> v) {
        for (auto* p : surfaces) if (std::find(v.begin(), v.end(), p) == v.end()) v.push_back(p); // panels made on the way
        save_shot(dir + L"\\" + name, v, 1920, 1080);
        while (!surfaces.empty()) delete surfaces.back();
    };
    auto base = [&](const wchar_t* isl) { return vector<Surface*>{demo_surface(L"bar", 0, 0), demo_surface(isl, 730, 0), demo_surface(L"dock", 860, 0)}; };
    auto open = [&](const wchar_t* w, int x, bool low) { panel_open(w, low ? RECT{x - 10, 1010, x + 10, 1080} : RECT{x - 10, 0, x + 10, 40}, nullptr); for (auto* s : surfaces) if (s->panel) s->panel = false; };
    { auto v = base(L"11"); v.insert(v.begin(), {demo_card(L"clock", 60, 120, 1.25f), demo_card(L"weather", 60, 350, 1.25f), demo_card(L"system", 60, 605, 1.25f), demo_card(L"date", 1640, 120, 1.15f), demo_card(L"todo", 1515, 360, 1.15f)}); done(L"desktop.png", v); }
    { auto v = base(L"11"); v.insert(v.begin(), {demo_card(L"pray", 80, 130, 1.35f), demo_card(L"zikr", 80, 420, 1.35f), demo_card(L"soon", 730, 130, 1.35f), demo_card(L"note", 760, 420, 1.35f), demo_card(L"date", 1380, 130, 1.35f)}); done(L"cards.png", v); }
    { // the islands alone, larger than they are
        demo_isle = true;
        uses_now = 2, isle_copied(L"https://www.example.com/a");
        save_shot(dir + L"\\island.png", {demo_surface(L"10", 20, 30, 2), demo_surface(L"4", 1020, 30, 2), demo_surface(L"11", 20, 170, 2), demo_surface(L"12", 1020, 170, 2)}, 1960, 640);
        while (!surfaces.empty()) delete surfaces.back();
        demo_isle = false, uses_now = 0;
    }
    { auto v = base(L"10"); v.push_back(demo_settings(L"pray", 460, 130)), done(L"pray.png", v); }
    { auto v = base(L"10"); cfg.v["pet.on"] = L"1", cfg.v["pet.list"] = L"cat,robot"; v.push_back(demo_settings(L"pets", 460, 130)), done(L"pets.png", v); }
    { auto v = base(L"10"); v.push_back(demo_settings(L"shots", 460, 130)), done(L"tools.png", v); }
    { auto v = base(L"10"); open(L"start", 960, true), open(L"quick", 1760, false), open(L"home", 260, false), done(L"panels.png", v); }
    { auto v = base(L"10"); v.push_back(demo_tasks(470, 130)), done(L"tasks.png", v); }
    { auto v = base(L"10"); v.push_back(demo_remind(300, 200)), v.push_back(demo_adhkar(1250, 340)), done(L"day.png", v); }
    { auto v = base(L"10"); open(L"clip", 1500, false), v.push_back(demo_settings(L"bar", 460, 130)), done(L"settings.png", v); }
    { auto v = base(L"10"); v.push_back(demo_settings(L"look", 460, 130)), done(L"look.png", v); }
    { auto v = base(L"10"); v.push_back(demo_settings(L"wall", 460, 130)), done(L"wall.png", v); }
    { auto v = base(L"10"); v.push_back(demo_settings(L"light", 460, 130)), done(L"quieter.png", v); }
    done(L"calm.png", {demo_calm()});
    for (const wchar_t* st : {L"black", L"light", L"neon"}) {
        cfg.v["look.style"] = st, cfg.v["bar.shape"] = !wcscmp(st, L"neon") ? L"pills" : !wcscmp(st, L"light") ? L"full" : L"islands";
        theme_update();
        auto v = base(L"10");
        open(L"home", 260, false), open(L"quick", 1760, false), done((wstring(st) + L".png").c_str(), v);
    }
    return 0;
}

// ---------------------------------------------------------------- checks, also run by GitHub for every change
bool selftest_panels();
bool selftest_pray();
bool selftest_dates();
bool selftest_handy();
bool selftest_read();
bool selftest_tunes();
bool selftest_clips();
bool selftest_again();
bool selftest_tasks();
bool selftest_room();
bool selftest_scenes();
bool selftest_pets();
bool selftest_live();
bool selftest_shelf();
bool selftest_news();
bool selftest_wintools();
bool selftest_daily();
bool selftest_modes();
bool selftest_usage();
bool selftest_mic();
bool selftest_update();
bool selftest_remind();
bool selftest_day();
bool selftest_night();
bool selftest_units();
bool selftest_film();
bool selftest_files();
bool selftest_shot();
bool selftest_talk();
bool selftest_snow();
bool selftest_ink();
bool selftest_gif();
bool selftest_photo();
bool selftest_qr();
bool selftest_filetools();
bool selftest_pictures();
bool selftest_disks();
bool selftest_downloads();
bool selftest_dockdirs();
bool selftest_peekfile();
bool selftest_themes();
bool selftest_lock();
bool selftest_uses();
bool selftest_conns();
bool selftest_ping();
bool selftest_games();
bool selftest_helper();
bool selftest_outs();
bool selftest_plain();
bool selftest_arrange();
bool selftest_across();
bool selftest_spaces();
bool selftest_check();
bool selftest_newcomers();
bool selftest_heavy();
bool selftest_keys();
bool selftest_wheel();
bool selftest_orders();
bool selftest_waves();
bool selftest_song();
bool selftest_tones();
bool selftest_clocks();
bool selftest_occasion();
bool selftest_cities();
bool selftest_timers();
bool selftest_voice();
bool selftest_week();
bool selftest_early();
bool selftest_isle();
bool selftest_lan();
bool selftest_remote();
bool selftest_send();
bool selftest_rules();
bool selftest_past();
bool selftest_deeds();
bool selftest_season();
bool selftest_minis();
bool selftest_badges();
bool selftest_morning();
bool selftest_grow();
bool tweak_apply(const Tweak& t, bool on);
static int selftest() {
    int bad = 0;
    auto check = [&](bool ok, const char* what) { if (!ok) ++bad; string s = string(ok ? "ok    " : "FAILED ") + what + "\n"; DWORD n; WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), s.data(), (DWORD)s.size(), &n, nullptr); };
    wchar_t t[MAX_PATH];
    GetTempPathW(MAX_PATH, t);
    wstring d = wstring(t) + L"barq-selftest-" + std::to_wstring(GetCurrentProcessId());
    set_data_dir(d + L"\\data");
    check(selftest_panels(), "sums and search");
    check(selftest_pray(), "prayer times");
    check(selftest_dates(), "the Hijri date and dates typed by hand");
    check(selftest_handy(), "colours, places of windows, games");
    check(selftest_read(), "text in a picture");
    check(selftest_tunes(), "which of several songs is shown");
    check(selftest_clips(), "reels do not move the island, songs do");
    check(selftest_shelf(), "files on the shelf");
    check(selftest_news(), "what a notification says");
    check(selftest_wintools(), "zones for windows");
    check(selftest_daily(), "habits, and the pages of the Quran");
    check(selftest_again(), "what was open the last time");
    check(selftest_tasks(), "the task manager reads what runs");
    check(selftest_room(), "the dock stands at the edge of the screen");
    check(selftest_modes(), "a mode changes things and brings them back");
    check(selftest_usage(), "screen time counts only while somebody is there");
    check(selftest_mic(), "the microphone stays muted until it is asked to speak");
    check(selftest_update(), "a new release is taken only with the right checksum");
    check(selftest_remind(), "reminders in plain words");
    check(selftest_day(), "iftar, suhoor and the adhkar");
    check(selftest_night(), "the night light, without touching a screen");
    check(selftest_filetools(), "many new names and a tidy folder, and all of it back");
    check(selftest_disks(), "what takes the room, bad news of a disk only once");
    check(selftest_downloads(), "what is downloaded and what has arrived");
    check(selftest_dockdirs(), "folders in the dock");
    check(selftest_peekfile(), "text in the preview of files");
    check(selftest_themes(), "a theme from a stranger can only change the look");
    check(selftest_lock(), "the PIN is kept as a slow hash, wrong tries wait");
    check(selftest_uses(), "who uses the camera and the microphone");
    check(selftest_conns(), "open connections of each program");
    check(selftest_ping(), "what a ping says");
    check(selftest_games(), "installed games from the files of the launchers");
    check(selftest_helper(), "what may be closed for a game");
    check(selftest_outs(), "which headphones take the sound");
    check(selftest_arrange(), "what is dragged lands where it was dropped, once");
    check(selftest_plain(), "plain text, and the clipboard as it was");
    check(selftest_across(), "the mouse crosses at the same real height, to the pixel");
    check(selftest_spaces(), "virtual desktops from what Explorer writes down");
    check(selftest_check(), "who signed a file, where it came from, and no promises");
    check(selftest_newcomers(), "a program that adds itself to the start is told about once");
    check(selftest_heavy(), "a program that keeps eating the PC, and one that only works hard for a moment");
    check(selftest_keys(), "shortcuts that take no typing away");
    check(selftest_wheel(), "the wheel stays on the screen, every direction is a place");
    check(selftest_orders(), "commands in plain words, and sentences that are none");
    check(selftest_waves(), "sound waves live while there is sound, and rest without it");
    check(selftest_song(), "colours of a song can be read in every style");
    check(selftest_tones(), "soft sounds begin and end without a click");
    check(selftest_clocks(), "the time in Arabic words, large clocks");
    check(selftest_occasion(), "occasions, those of every year and old entries");
    check(selftest_cities(), "the time in every city, found in both languages");
    check(selftest_timers(), "timers and stopwatch over a restart");
    check(selftest_voice(), "a tone written as a voice note and read back");
    check(selftest_isle(), "buttons of the island, and what was copied");
    check(selftest_early(), "the task that starts Barq at the sign-in");
    check(selftest_lan(), "encryption against the published examples");
    check(selftest_remote(), "the phone remote: pairing, signatures, strange requests");
    check(selftest_send(), "files to another PC: pairing, encryption, names");
    check(selftest_rules(), "rules");
    check(selftest_past(), "the time machine for windows");
    check(selftest_week(), "the report of the week from made-up files");
    check(selftest_morning(), "when the good-morning card comes");
    check(selftest_deeds(), "what was done is counted once, and nothing of it gets lost");
    gfx_init();
    check(selftest_scenes(), "moving wallpapers paint inside their boxes");
    check(selftest_pets(), "characters in every pose, pictures without their background");
    check(selftest_minis(), "rules of the small games, whole rounds and 800 daily boards");
    check(selftest_badges(), "badges count from their first day");
    check(selftest_season(), "the seasons over nine years, and that they stay in their place");
    check(selftest_grow(), "levels of the growing character, its hat and scarf in every pose");
    check(selftest_live(), "GIF pictures move");
    check(selftest_pictures(), "smaller pictures beside the old ones");
    check(selftest_units(), "units");
    check(selftest_film(), "colours of a film, a picture for each part of the day");
    check(selftest_files(), "questions to the file index");
    check(selftest_shot(), "drawing on a screenshot, nothing shines through what was blurred");
    check(selftest_talk(), "characters speak rarely, and at the right moment");
    check(selftest_snow(), "snow and rain leave nothing behind");
    check(selftest_ink(), "drawing on the screen");
    check(selftest_gif(), "a GIF holds what was seen, and only what has changed");
    check(selftest_photo(), "photos fill the card, the right way up");
    check(selftest_qr(), "QR codes read back, and are the same as those of others");
    extern bool selftest_made(), selftest_dance(), selftest_groups();
    check(selftest_made(), "wallpapers of layers: files strictly read, everything inside its box");
    check(selftest_dance(), "the beat of made-up songs, and that dancers stay in their window");
    extern bool selftest_stop(), selftest_oled(), selftest_twist(), selftest_strokes(), selftest_halo(), selftest_side(), selftest_money(), selftest_twins();
    extern bool selftest_fit();
    check(selftest_fit(), "games without a frame: pushed down by the bar is told from put there by hand");
    extern bool selftest_pip(), selftest_nest(), selftest_line(), selftest_lately(), selftest_fresh();
    extern bool selftest_limit(), selftest_story(), selftest_boots(), selftest_match(), selftest_tall(), selftest_tapes(), selftest_pins13(), selftest_open_with();
    check(selftest_limit(), "time limits: five minutes before, at the end, each quarter of an hour, a new day");
    extern bool selftest_toss();
    check(selftest_toss(), "a program onto a screen: in the middle, not larger than the room, whose window it is");
    check(selftest_story(), "the month and the year: days and sums together, the longest day, games and habits");
    check(selftest_boots(), "slow starts: when it is calm, whose cost is whose, thirty of them");
    check(selftest_match(), "football: the answer of the site, rubbish, one team once");
    check(selftest_tall(), "long screenshots: laid together to the dot, with a header, a footer and a gap");
    check(selftest_tapes(), "recordings: encrypted, without the click on stop, rubbish");
    check(selftest_pins13(), "pins for each screen, and titles of windows without the program");
    check(selftest_open_with(), "files for a program in the dock: what is quoted how");
    extern bool selftest_twelve();
    check(selftest_twelve(), "songs: the window of who plays it");
    check(selftest_pip(), "small live windows: any shape stays on its screen");
    check(selftest_nest(), "programs at their home: broken lists, smaller screens");
    check(selftest_line(), "copying one after another: what is told, and what is the same");
    check(selftest_lately(), "the last files of a program: only those on this PC, never a program");
    check(selftest_fresh(), "updates of programs: the table of winget, strange lines, other languages");
    check(selftest_stop(), "end task: only that program and what it started of itself, never Windows");
    check(selftest_oled(), "care for OLED screens: every place in turn, never a jump");
    check(selftest_twist(), "text in the wrong language: both ways, and which part of a line");
    check(selftest_strokes(), "strokes with the mouse: each direction, a click stays a click");
    check(selftest_halo(), "glow around the screen: no jumps, no seams");
    check(selftest_side(), "a screen as a board: every size, nothing over another part");
    check(selftest_money(), "currencies: what people type, both languages, bad answers");
    check(selftest_twins(), "files that are there twice: found, compared, one always stays");
    check(selftest_groups(), "groups of windows: tabs, places, the way out");
    extern bool selftest_lookup();
    check(selftest_lookup(), "the search of the settings: both languages, small mistakes, the best first");
    extern bool selftest_often();
    check(selftest_often(), "Start by the hour: habits, fading, broken files");
    extern bool selftest_mine();
    check(selftest_mine(), "cards of one's own: files strictly read, targets, permissions");
    extern bool selftest_board();
    check(selftest_board(), "whiteboard: kept, broken files, eraser, points that say nothing");
    extern bool selftest_seek();
    check(selftest_seek(), "text inside screenshots: kept, broken files, found in both languages");
    extern bool selftest_speak();
    check(selftest_speak(), "voice commands: all that can be said is understood, what is dangerous asks");
    extern bool selftest_hum();
    check(selftest_hum(), "sounds to focus by: loudness, pitch, no loop, soft ends, manners");
    extern bool selftest_leave();
    check(selftest_leave(), "removing programs: what belongs to them, what never, keys that come back");
    extern bool selftest_online();
    check(selftest_online(), "the first time online: what counts as internet, updates, learning, not too many notes");
    extern bool selftest_arc();
    check(selftest_arc(), "backup: no secrets, no paths, nothing runs unasked, and back to before");
    extern bool selftest_readqr();
    check(selftest_readqr(), "reading QR codes: turned, blurred, scratched, rubbish");
    extern bool selftest_floats();
    check(selftest_floats(), "floating pictures stay on their screen, broken files");
    extern bool selftest_plays();
    check(selftest_plays(), "game sessions, old lines, and the word after a long time");
    cfg.v = {{"a", L"مرحبا"}, {"b", L"1"}, {"c", L"0.25"}}, cfg.save(), cfg.v.clear(), cfg.load();
    check(cfg.s("a") == L"مرحبا" && cfg.b("b", false) && cfg.f("c", 0) == .25f, "settings survive");
    check(split(L"a,,b", L',').size() == 2 && split(L"", L',').empty(), "lists");
    // a switch must bring back exactly what was there: a value of its own, and no value at all
    #define TESTKEY L"Software\\BarqSelfTest"
    DWORD five = 5;
    RegSetKeyValueW(HKEY_CURRENT_USER, TESTKEY, L"had", REG_DWORD, &five, 4);
    Tweak tw{"selftest", L"", L"", L"", L"", false, {{TESTKEY, L"had", 0}, {TESTKEY, L"hadnt", 1}}};
    check(tweak_apply(tw, true) && reg_dw(HKEY_CURRENT_USER, TESTKEY, L"had", 99) == 0 && reg_dw(HKEY_CURRENT_USER, TESTKEY, L"hadnt", 99) == 1, "a switch changes Windows");
    check(tweak_apply(tw, false) && reg_dw(HKEY_CURRENT_USER, TESTKEY, L"had", 99) == 5 && reg_dw(HKEY_CURRENT_USER, TESTKEY, L"hadnt", 99) == 99, "and brings the old values back");
    RegDeleteTreeW(HKEY_CURRENT_USER, TESTKEY);
    DeleteFileW((d + L"\\data\\tweaks-before.txt").c_str());
    // cleaning must stay inside its folder
    wstring j = d + L"\\junk", o = d + L"\\outside";
    SHCreateDirectoryExW(nullptr, (j + L"\\sub").c_str(), nullptr), SHCreateDirectoryExW(nullptr, o.c_str(), nullptr);
    write_file(j + L"\\old.tmp", string(1000, 'x')), write_file(j + L"\\sub\\two.tmp", string(500, 'x')), write_file(o + L"\\keep.txt", "keep");
    wstring link = L"cmd.exe /d /c mklink /J \"" + j + L"\\link\" \"" + o + L"\" >nul";
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(nullptr, link.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) WaitForSingleObject(pi.hProcess, 5000), CloseHandle(pi.hProcess), CloseHandle(pi.hThread);
    int n = 0;
    check(PathFileExistsW((j + L"\\link\\keep.txt").c_str()), "the link for the next check is there");
    check(junk_sweep(j, 1, true, n) == 0 && n == 0, "young files stay");
    check(junk_sweep(j, 0, false, n) == 1500 && n == 2 && PathFileExistsW((j + L"\\old.tmp").c_str()), "looking deletes nothing");
    n = 0;
    check(junk_sweep(j, 0, true, n) == 1500 && !PathFileExistsW((j + L"\\sub").c_str()), "cleaning cleans");
    check(PathFileExistsW((o + L"\\keep.txt").c_str()), "links are not followed");
    for (auto& f : {j + L"\\link", j}) RemoveDirectoryW(f.c_str());
    DeleteFileW((o + L"\\keep.txt").c_str()), RemoveDirectoryW(o.c_str());
    DeleteFileW((d + L"\\data\\barq.ini").c_str()), RemoveDirectoryW((d + L"\\data").c_str()), RemoveDirectoryW(d.c_str());
    return bad;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    int argc = 0;
    PWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    vector<wstring> a(argv + 1, argv + argc);
    LocalFree(argv);
    auto has = [&](const wchar_t* f) { return std::find(a.begin(), a.end(), f) != a.end(); };
    auto arg = [&](const wchar_t* f, int n = 1) { auto i = std::find(a.begin(), a.end(), f); return i != a.end() && a.end() - i > n ? *(i + n) : wstring(); };
    if (auto d = arg(L"--data"); !d.empty()) set_data_dir(d);
    if (has(L"--guard")) return guard_main((DWORD)_wtoi(arg(L"--guard").c_str()));
    if (has(L"--pdf")) return pdf_main(arg(L"--pdf"), std::clamp(_wtoi(arg(L"--pdf", 2).c_str()), 100, 4000));
    if (has(L"--seek")) return seek_main();
    if (has(L"--hear")) return hear_main(_wtoi(arg(L"--hear").c_str()));
#ifdef BARQ_PROF
    extern int hear_test(const wstring&, const wstring&, int, int);
    if (has(L"--heartest")) return hear_test(arg(L"--heartest"), arg(L"--heartest", 2), _wtoi(arg(L"--heartest", 3).c_str()), _wtoi(arg(L"--heartest", 4).c_str()));
#endif
#ifdef BARQ_PROF
    extern int early_probe(const wstring&, const wstring&), pretend_explorer(int);
    if (has(L"--probe")) return early_probe(arg(L"--probe"), arg(L"--probe", 2));
    if (has(L"--pretend")) return pretend_explorer(_wtoi(arg(L"--pretend").c_str()));
#endif
    if (has(L"--tweak")) return tweak_main(arg(L"--tweak"), arg(L"--tweak", 2) == L"on");
    if (has(L"--startup")) return startup_main(_wtoi(arg(L"--startup", 1).c_str()), _wtoi(arg(L"--startup", 2).c_str()), _wtoi(arg(L"--startup", 3).c_str()), arg(L"--startup", 4));

    HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    (void)co;
    if (has(L"--selftest")) return selftest();
    if (!has(L"--shots")) cfg.load(), shelf_load();
    if (auto l = arg(L"--lang"); !l.empty()) cfg.v["general.lang"] = l;
    language();
    if (has(L"--restore")) { restore_everything(); return 0; }
    if (has(L"--install") || lower(exe_path()).find(L"setup", exe_path().find_last_of(L'\\')) != wstring::npos) return install(has(L"--quiet"));
    if (has(L"--uninstall")) return uninstall();
    if (has(L"--live")) return live_main((DWORD)_wtoi(arg(L"--live").c_str()));
    if (has(L"--shots")) { gfx_init(); return shots(arg(L"--shots")); }
#ifdef BARQ_PROF
    if (has(L"--sheet")) { // for tests: every wallpaper on a wide and an upright screen, every character in every pose
        gfx_init(), demo = true;
        wstring d = arg(L"--sheet") + L"\\";
        for (auto& k : scene_kinds) for (int up = 0; up < 2; ++up) {
            int w = up ? 1080 : 1920, h = up ? 1920 : 1080;
            auto px = pic_pixels(w, h, [&](Pic& p) { scene_still(p, k.id, w, h); });
            save_shot(d + k.id + (up ? L"-up.png" : L".png"), {}, w, h, &px);
        }
        for (int c : {0, 2, 3, 45, 65, 75, 95}) { auto px = pic_pixels(960, 540, [&](Pic& p) { scene_still(p, fmt(L"weather:%d", c), 960, 540); }); save_shot(d + fmt(L"w%d.png", c), {}, 960, 540, &px); }
        const int H = 12 + 188 * (int)pet_kinds.size();
        auto px = pic_pixels(1500, H, [&](Pic& p) {
            p.rect({0, 0, 1500, (float)H}, rgb(0x4a5a78));
            for (int y = 0; y < (int)pet_kinds.size(); ++y) for (int x = 0; x < 8; ++x) {
                Pose o;
                o.st = x < 7 ? x : PET_SIT, o.happy = x == 7, o.t = 1.3f, o.phase = 1.1f;
                p.push(20 + x * 186.f, 6 + y * 188.f, 1.5f, 1.5f), p.line(0, 114, 118, 114, 1, rgb(0xffffff, .3f)), pet_draw(p, pet_kinds[y].id, o), p.pop();
            }
        });
        save_shot(d + L"pets.png", {}, 1500, H, &px);
        return 0;
    }
#endif

    if (bool task = has(L"--early"); (task || has(L"--signin")) && !early_enter(task)) return 0;
    if (!has(L"--quit") && arc_start(arg(L"--after"))) cfg.load(), shelf_load(), language(); // a backup was restored
    if (HWND other = FindWindowW(L"BarqHost", nullptr)) { // already running
        if (has(L"--quit")) { PostMessageW(other, WM_CLOSE, 0, 0); return 0; }
        wstring p = has(L"--settings") ? arg(L"--settings") : L"look";
        if (p.empty()) p = L"look";
        if (auto o = arg(L"--open"); !o.empty()) p = L"+" + o; // start, quick, home, clip, tray, text, color, shot, windows, tasks, usage, mic, mode:work, back: for shortcuts of your own
        COPYDATASTRUCT c{0xBA59, (DWORD)p.size() * 2, p.data()};
        DWORD pid;
        GetWindowThreadProcessId(other, &pid), AllowSetForegroundWindow(pid);
        SendMessageTimeoutW(other, WM_COPYDATA, 0, (LPARAM)&c, SMTO_ABORTIFHUNG, 2000, nullptr);
        return 0;
    }
    if (has(L"--quit")) return 0;
    try_mode = has(L"--try");
    restore_everything(); // left over from a crash

    // menus in the colours of the bar
    if (HMODULE ux = LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {
        using F = int(WINAPI*)(int);
        if (auto f = (F)GetProcAddress(ux, MAKEINTRESOURCEA(135))) f(cfg.s("look.style", L"glass") == L"light" ? 3 : 2);
    }
    WNDCLASSW c{};
    c.lpfnWndProc = host_proc, c.hInstance = inst, c.lpszClassName = L"BarqHost";
    RegisterClassW(&c);
    host = CreateWindowExW(WS_EX_TOOLWINDOW, L"BarqHost", L"Barq", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, inst, nullptr);
    gfx_init();
    wall_load();
    sys_init();
    apps_init();
    shell_msg = RegisterWindowMessageW(L"SHELLHOOK"), taskbar_msg = RegisterWindowMessageW(L"TaskbarCreated");
    ready = true;
    if (!cfg.v.count("cards")) { // the first start: a clock and the weather on the desktop
        RECT r;
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &r, 0);
        cfg.v["cards"] = fmt(L"clock:%d:%d:1.00;weather:%d:%d:1.00", r.right - 380, r.top + 70, r.right - 380, r.top + 260), cfg.dirty = true;
        if (pray_home()) cfg.v["cards"] += fmt(L";pray:%d:%d:1.00", r.right - 380, r.top + 470);
        SetTimer(host, T_SAVE, 1000, nullptr);
    }
    if (!explorer_there() && may_replace()) explorer_await(explorer_came);
    if (cfg.b("bar.replace", true)) replace(true);
    sky_tick(true);
    shell_build();
    cards_build();
    overlay_build();
    early_ready();
    RegisterShellHookWindow(host);
    AddClipboardFormatListener(host);
    WTSRegisterSessionNotification(host, NOTIFY_FOR_THIS_SESSION);
    RegisterHotKey(host, 1, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'B');
    RegisterHotKey(host, 2, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'O');
    tool_keys(), shot_keys(), fun_keys();
    if (!try_mode) keys_start();
    mic_init(), own_keys();
    media_init(), radios_get(), weather_load(), again_init();
    glass_refresh(), live_sync(), news_sync(), wintools_sync(), files_sync(), more_init();
    SetCoalescableTimer(host, T_TICK, 1000, nullptr, 150);
    SetTimer(host, T_TRIM, 6000, nullptr);
    self_start_renew(), early_sync();
    if (has(L"--settings")) settings_open(arg(L"--settings").c_str());

    MSG m;
    size_t had = 0;
    for (;;) {
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            if (m.message == WM_QUIT) {
                while (!surfaces.empty()) delete surfaces.back();
                return 0;
            }
            TranslateMessage(&m), DispatchMessageW(&m);
        }
        if (frame()) DwmFlush(); // one picture per refresh of the screen, while something moves
        else {
            if (surfaces.size() < had) SetTimer(host, T_TRIM, 1500, nullptr); // something was closed
            else if (surfaces.size() > had && had) SetTimer(host, T_CALM, 2500, nullptr);
            had = surfaces.size();
            WaitMessage();
        }
    }
}
