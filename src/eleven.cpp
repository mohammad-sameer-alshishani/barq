// The one place that more.cpp talks to about what came with 0.11: windows as small live pictures, programs at their home,
// copying one after another, the last files of a program, updates of programs.
#include "core.h"

bool key_row(Surface& u, Rows& s, const wchar_t* t, const wchar_t* sub, const char* on, const char* k, const wchar_t* def, bool got) { // a switch, and a shortcut that can be changed or taken away
    Combo c = combo_read(cfg.s(k, def));
    s.sw(t, sub, on, true);
    if (!cfg.b(on, true)) return false;
    Rc r = s.row(T(L"Its shortcut", L"اختصارها"), !got ? T(L"Another program has it: choose others", L"في برنامج ثاني ماخذه: اختار غيره") : c.vk ? L"" : T(L"None", L"بدون"), 58, 330);
    if (c.vk) { float cw = combo_caps(u, 0, 0, c, 13, 1, false); combo_caps(u, r.r() - 176 - cw, r.cy(), c, 13), u.iconbtn(id(k, 1), {r.r() - 166, r.cy() - 16, 32, 32}, 0xE711, [k] { cfg.set(k, wstring(L"-")); }, T(L"No keys", L"بدون أزرار"), 10); }
    u.button(id(k, 2), {r.r() - 126, r.cy() - 18, 114, 36}, 0, c.vk ? T(L"Change", L"تغيير") : T(L"Choose", L"اختار"), [c, k, n = wstring(t)] { act_ask(ASK_KEYS, n, c, {}, [k](const Combo& n, const App&) { cfg.set(k, combo_write(n)); }); });
    return true;
}
void eleven_init() { if (!demo) pip_sync(), line_sync(); }
void eleven_tick(bool locked) { if (!locked) pip_tick(); line_tick(); }
void eleven_changed(const string& k) {
    auto is = [&](const char* p) { return k.empty() || k.rfind(p, 0) == 0; };
    if (is("pip.key") || is("pip.on")) pip_sync();
    if (is("line.")) line_sync();
    if (is("nest.")) nest_changed();
}
void eleven_windows() { nest_windows(), pip_windows(); }
void eleven_key(int n) { if (n == 440) pip_key(); if (n == 441 || n == 442) line_key(n); }
void eleven_end() { pip_end(), nest_end(), line_end(), fresh_end(); }
bool eleven_go(const wstring& w) {
    if (w == L"pip") pip_key();
    else if (w == L"nest") nest_key();
    else if (w == L"line") line_flip();
    else if (w == L"updates") fresh_open();
    else return false;
    return true;
}
#ifndef BARQ_PROF
bool eleven_test(int, int) { return false; }
#else
bool eleven_test(int n, int l) { // 440 to 459
    extern void test_pip(int), test_nest(int), test_line(int), test_lately(int), test_fresh(int);
    if (n == 440) test_pip(l);
    else if (n == 441) test_nest(l);
    else if (n == 442) test_line(l);
    else if (n == 443) test_lately(l);
    else if (n == 444) test_fresh(l);
    else return false;
    return true;
}
#endif
