// The one place that more.cpp talks to about what came with 0.13: a time limit for programs, the month and the year, slow
// starts, football, long screenshots, recordings of clicks, and the weather that the wallpaper shows.
#include "core.h"

enum { HK_TALL = 460, HK_TAPE = 461 };
bool tall_key_free = true, tape_key_free = true;
static void keys_sync() {
    UnregisterHotKey(host, HK_TALL), UnregisterHotKey(host, HK_TAPE), tall_key_free = tape_key_free = true;
    if (!keys_ours()) return;
    if (Combo c = combo_read(cfg.s("tall.key")); c.vk && cfg.b("tall.on", true)) tall_key_free = RegisterHotKey(host, HK_TALL, c.mods | MOD_NOREPEAT, c.vk) != 0;
    if (Combo c = combo_read(cfg.s("tape.key")); c.vk && cfg.b("tape.on", true)) tape_key_free = RegisterHotKey(host, HK_TAPE, c.mods | MOD_NOREPEAT, c.vk) != 0;
}
static void sky_say() { // the process of the wallpapers knows nothing but the settings
    if (!weather.ok || !cfg.b("live.on", true)) return;
    bool wanted = false;
    for (HMONITOR m : screens_all()) wanted |= live_of(m) == L"weather";
    if (wstring now = fmt(L"%d:%d", weather.code, weather.day); wanted && cfg.s("live.sky") != now) cfg.keep("live.sky", now);
}
void thirteen_init() { if (!demo) keys_sync(), match_changed("match.start"); }
void thirteen_tick(bool locked) {
    static unsigned n = 0;
    limit_tick(locked), boots_tick(locked), match_tick(locked);
    if (!locked) isle_tick();
    if (++n % 5 == 1) sky_say();
    if (!locked) story_tick();
}
void thirteen_changed(const string& k) {
    auto is = [&](const char* p) { return k.empty() || k.rfind(p, 0) == 0; };
    if (is("tall.") || is("tape.")) keys_sync();
    if (is("match.")) match_changed(k);
    if (is("live.at.")) sky_say();
}
void thirteen_key(int n) { if (n == HK_TALL) tall_open(); if (n == HK_TAPE) tapes_record(); }
void thirteen_end() { limit_end(), tall_end(), tapes_end(), match_end(), toss_end(); UnregisterHotKey(host, HK_TALL), UnregisterHotKey(host, HK_TAPE); }
bool thirteen_go(const wstring& w) {
    if (w == L"month") story_open();
    else if (w == L"slow") boots_open();
    else if (w == L"matches") match_open();
    else if (w == L"long") { if (!only_said(L"long")) tall_open(); }
    else if (w == L"tapes") tapes_open();
    else if (w == L"record") { if (!only_said(L"record")) tapes_record(); }
    else if (w.rfind(L"tape:", 0) == 0) tapes_play(w.substr(5));
    else return false;
    return true;
}
void tall_rows(Surface& u, Rows& s) {
    s.head(T(L"Long screenshot", L"لقطة شاشة طويلة"));
    key_row(u, s, T(L"A page longer than the screen, as one picture", L"صفحة أطول من الشاشة، بصورة وحدة"), T(L"Choose the part, and Barq turns the wheel and lays it together. It does not work in every program.", L"اختار الجزء، وبرق بينزل لحاله وبيلزقهم سوا. ممكن ما تزبط بكل البرامج."), "tall.on", "tall.key", L"", tall_key_free);
    if (cfg.b("tall.on", true)) u.button(id("tallgo"), {s.x, s.y + 4, 220, 38}, 0xE722, T(L"Take one", L"خذ وحدة"), [] { tall_open(); }), s.y += 54;
    s.head(T(L"Record once, do it again", L"سجّل وعيد"));
    key_row(u, s, T(L"Clicks and typing, done again by Barq", L"كبساتك وكتابتك، وبرق بيعيدهم"), T(L"Kept encrypted on this PC. The shortcut begins a recording and ends it. Never in games.", L"محفوظة مشفّرة على جهازك. والاختصار بيبلّش التسجيل وبيوقفه. وما بيشتغل بالألعاب أبداً."), "tape.on", "tape.key", L"", tape_key_free);
    if (cfg.b("tape.on", true)) u.button(id("tapego"), {s.x, s.y + 4, 220, 38}, 0xE7C8, T(L"My recordings", L"تسجيلاتي"), tapes_open), s.y += 54;
}
#ifndef BARQ_PROF
bool thirteen_test(int, int) { return false; }
#else
bool thirteen_test(int n, int l) { // 480 to 499
    extern void test_limit(int), test_story(int), test_boots(int), test_match(int), test_tall(int), test_tapes(int), test_toss(int), test_isle(int);
    if (n == 480) test_limit(l);
    else if (n == 481) test_story(l);
    else if (n == 482) test_boots(l);
    else if (n == 483) test_match(l);
    else if (n == 484) test_tall(l);
    else if (n == 485) test_tapes(l);
    else if (n == 486) test_toss(l);
    else if (n == 487) test_isle(l);
    else return false;
    return true;
}
#endif
