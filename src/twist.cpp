// "اثممخ" was meant to be "hello": what was typed with the keyboard in the wrong language is taken out, pressed once
// more key by key in the other language, and put back. The clipboard is afterwards what it was before.
#include "core.h"

static constexpr UINT_PTR T_TWIST = 421;
static constexpr int HK_TWIST = 420;
bool plain_hold();                         // plain.cpp: remembers the clipboard. False: it holds what could not come back
void plain_unhold();                       // and brings it back
bool plain_swap(const wstring& t);         // this text takes the place of what is selected, then the clipboard comes back
static bool key_free_ = true;
static ULONGLONG deaf = 0;                 // until then the clipboard holds only something on its way
bool twist_busy() { return GetTickCount64() < deaf; }

// ================================================================ from one keyboard to the other
namespace { struct Keys { HKL l = nullptr; vector<wstring> v; }; } // what every key writes, first alone, then with Shift
static const wchar_t* const us[] = {L"`1234567890-=qwertyuiop[]\\asdfghjkl;'zxcvbnm,./", L"~!@#$%^&*()_+QWERTYUIOP{}|ASDFGHJKL:\"ZXCVBNM<>?"};
static const wchar_t* const arab[] = {L"ذ1234567890-=ضصثقفغعهخحجد\\شسيبلاتنمكطئءؤر\1ىةوزظ", L"\u0651!@#$%^&*)(_+\u064E\u064B\u064F\u064C\2إ‘÷×؛<>|\u0650\u064D][\3أـ،/:\"~\u0652}{\4آ’,.؟"};
static Keys built_in(bool arabic) {
    Keys k;
    for (int s = 0; s < 2; ++s) for (const wchar_t* p = (arabic ? arab : us)[s]; *p; ++p) k.v.push_back(*p == 1 ? L"لا" : *p == 2 ? L"لإ" : *p == 3 ? L"لأ" : *p == 4 ? L"لآ" : wstring(1, *p));
    return k;
}
static Keys of_layout(HKL l) {
    Keys k;
    k.l = l;
    static const UINT vks[] = {VK_OEM_3, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', VK_OEM_MINUS, VK_OEM_PLUS, 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', VK_OEM_4, VK_OEM_6, VK_OEM_5,
                               'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', VK_OEM_1, VK_OEM_7, 'Z', 'X', 'C', 'V', 'B', 'N', 'M', VK_OEM_COMMA, VK_OEM_PERIOD, VK_OEM_2};
    static const UINT codes[] = {0x29, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 43, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53};
    static_assert(std::size(vks) == std::size(codes));
    for (int s = 0; s < 2; ++s) for (UINT c : codes) { // by the place of the key: that is what the fingers know
        BYTE st[256]{};
        if (s) st[VK_SHIFT] = st[VK_LSHIFT] = 0x80;
        wchar_t b[8]{};
        UINT vk = MapVirtualKeyExW(c, MAPVK_VSC_TO_VK, l);
        int n = vk ? ToUnicodeEx(vk, c, st, b, 8, 4, l) : 0;
        k.v.push_back(n > 0 && b[0] >= 32 ? wstring(b, n) : L"");
    }
    return k;
}
static bool is_arabic(wchar_t c) { return (c >= 0x621 && c <= 0x64a) || (c >= 0x671 && c <= 0x6d3); }
static bool is_latin(wchar_t c) { return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= 0xc0 && c < 0x250 && c != 0xd7 && c != 0xf7); }
static int script(wchar_t c) { return is_latin(c) ? 1 : is_arabic(c) ? 2 : c > 0x250 && iswalpha(c) && !(c >= 0x600 && c < 0x700) ? 3 : 0; }
static int script_of(const Keys& k) { int n[4]{}; for (auto& s : k.v) if (!s.empty()) ++n[script(s[0])]; return n[1] > 20 ? 1 : n[2] > 15 ? 2 : n[3] > 15 ? 3 : 0; }

// The key left of B writes two letters at once, the same two as the keys G and H one after the other.
static bool g_and_h(const wstring& said) { // what is there already of this word
    size_t n = said.size();
    if (!n) return false;
    wchar_t a = said[n - 1], b = n > 1 ? said[n - 2] : 0;
    return a == L'i' || (a == L'u' && (b == L'o' || b == L'a')); // night, though, laugh
}
static wstring turn(const wstring& s, const Keys& from, const Keys& to) {
    wstring t = s, o, word;
    if (script_of(from) == 1) { // Caps Lock is no Shift
        int up = 0, low = 0;
        for (wchar_t c : s) if (is_latin(c)) iswupper(c) ? ++up : ++low;
        if (up > 1 && !low) for (auto& c : t) c = (wchar_t)towlower(c);
    }
    for (size_t i = 0; i < t.size();) {
        int at = -1;
        size_t len = 0;
        for (size_t k = 0; k < from.v.size(); ++k)
            if (auto& w = from.v[k]; w.size() > len && !w.empty() && t.compare(i, w.size(), w) == 0) at = (int)k, len = w.size();
        wstring x;
        if (at >= 0 && len == 2 && t.compare(i, 2, L"لا") == 0 && script_of(to) == 1 && g_and_h(word)) x = L"gh";
        else if (at >= 0 && at < (int)to.v.size() && !to.v[at].empty()) x = to.v[at];
        else x = t.substr(i, len = std::max<size_t>(len, 1));
        o += x, i += len;
        if (x == L" " || x == L"\n") word.clear(); else word += x;
    }
    return o;
}
// Which part of a line was typed wrongly: its end, as far as it is written in one alphabet.
static size_t tail_of(const wstring& s) {
    size_t i = s.size();
    int which = 0;
    while (i > 0 && !which) which = script(s[--i]);
    if (!which) return s.size();
    size_t first = i;
    for (; i > 0; --i) { int k = script(s[i - 1]); if (k && k != which) break; if (k) first = i - 1; }
    while (first > 0 && !iswspace(s[first - 1]) && !script(s[first - 1])) --first; // ";dt" is "كيف": the sign belongs to it
    return first;
}
static vector<Keys> keyboards() {
    HKL l[16];
    vector<Keys> v;
    for (int i = 0, n = GetKeyboardLayoutList(16, l); i < n; ++i) if (auto k = of_layout(l[i]); script_of(k)) v.push_back(k);
    return v;
}
static bool twist(const wstring& s, const vector<Keys>& have, wstring& o, HKL& now) {
    int n[4]{};
    for (wchar_t c : s) ++n[script(c)];
    int from = n[1] >= n[2] && n[1] >= n[3] ? 1 : n[2] >= n[3] ? 2 : 3;
    if (!n[from]) return false;
    const Keys *a = nullptr, *b = nullptr;
    for (auto& k : have) if (int w = script_of(k); w == from) { if (!a) a = &k; } else if (!b) b = &k;
    static const Keys en = built_in(false), arb = built_in(true);
    if (!a) a = from == 1 ? &en : from == 2 ? &arb : nullptr;
    if (!b) b = from == 1 ? &arb : &en;
    if (!a) return false;
    o = turn(s, *a, *b), now = b->l;
    return o != s;
}

bool twist_guess(const wstring& s, wstring& o) {
    static vector<Keys> have;
    static ULONGLONG at = 0;
    if (!at || GetTickCount64() - at > 20000) at = GetTickCount64(), have = keyboards(); // one may have been added
    HKL l = nullptr;
    return s.size() < 60 && twist(s, have, o, l) && !trim(o).empty();
}

// ================================================================ taking it out and putting it back
namespace { enum { FREE, FINGERS, PICKED, LINE }; }
static int stage = FREE, waited = 0;
static DWORD number_ = 0;                  // of the clipboard
static HWND there = nullptr;
static void say(const wchar_t* t, const wstring& sub) { note_say({L"", 0xE8C1, t, sub, {0, 0, 0, 0}, true}, 2600); }
static wstring clip_text() {
    wstring t;
    if (!OpenClipboard(host)) return t;
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) if (auto* p = (const wchar_t*)GlobalLock(h)) t.assign(p, wcsnlen(p, std::min<size_t>(GlobalSize(h) / 2, 20000))), GlobalUnlock(h);
    CloseClipboard();
    return t;
}
#ifdef BARQ_PROF
static HWND test_box() { return (HWND)_wtoi64(cfg.s("plain.to").c_str()); } // for tests: only this one window, and no keys
static void copy_() { SendMessageW(test_box(), WM_COPY, 0, 0); }
static void to_start() { DWORD a, b; SendMessageW(test_box(), EM_GETSEL, (WPARAM)&a, (LPARAM)&b); SendMessageW(test_box(), EM_SETSEL, b, 0); }
static void to_end() { SendMessageW(test_box(), EM_SETSEL, (WPARAM)-1, 0); }
static bool fingers() { return false; }
#else
static void copy_() { send_keys({VK_CONTROL, 'C'}); }
static void to_start() { send_keys({VK_SHIFT, VK_HOME}); }
static void to_end() { send_keys({VK_END}); }
static bool fingers() { for (int k : {VK_CONTROL, VK_MENU, VK_SHIFT, VK_LWIN, VK_RWIN}) if (GetAsyncKeyState(k) & 0x8000) return true; return false; }
#endif
static void stop_it() { KillTimer(host, T_TWIST), stage = FREE, deaf = GetTickCount64() + 400; }
static void none() { stop_it(), plain_unhold(), say(T(L"Nothing to turn round", L"ما في إشي أقلبه"), T(L"Write something, or select it, and press again", L"اكتب إشي، أو ظلّله، واكبس كمان مرة")); }
static void put(const wstring& t, HKL l) {
    stop_it();
    if (!plain_swap(t)) return plain_unhold();
    deaf = GetTickCount64() + 3000;
    if (l && there && cfg.b("twist.keyboard", true)) PostMessageW(there, WM_INPUTLANGCHANGEREQUEST, 0, (LPARAM)l); // go on in that language
}
static bool in_class(HWND h, const wchar_t* k) { wchar_t c[64]{}; GetClassNameW(h, c, 64); return !wcscmp(c, k); }
static bool on_files(HWND h) { // among files the same keys choose and copy files
    if (!in_class(h, L"CabinetWClass") && !in_class(h, L"Progman") && !in_class(h, L"WorkerW")) return false;
    GUITHREADINFO g{sizeof g};
    wchar_t c[64]{};
    return !GetGUIThreadInfo(GetWindowThreadProcessId(h, nullptr), &g) || !g.hwndFocus || !GetClassNameW(g.hwndFocus, c, 64) || (!StrStrIW(c, L"edit") && !StrStrIW(c, L"InputSite"));
}
static void look(HWND, UINT, UINT_PTR, DWORD) {
    ++waited, deaf = GetTickCount64() + 1000;
#ifndef BARQ_PROF
    if (stage != FINGERS && GetForegroundWindow() != there) return stop_it(), plain_unhold(); // another window came in between
#endif
    if (stage == FINGERS) {
        if (fingers()) { if (waited > 130) stop_it(); return; }
        if (!plain_hold()) return stop_it(), say(T(L"Turn round", L"تصليح اللغة"), T(L"The clipboard holds something that could not come back, so it was left alone", L"بالحافظة إشي ما بيرجع بعدها، فتركناه زي ما هو"));
        stage = PICKED, waited = 0, number_ = GetClipboardSequenceNumber(), copy_();
        return;
    }
    bool came = GetClipboardSequenceNumber() != number_;
    if (!came && waited < 24) return; // a little over a third of a second
    if (came && waited < 2) return;
    wstring t = came ? clip_text() : L"", o;
    HKL l = nullptr;
    if (stage == PICKED && in_class(there, L"XLMAIN") && !trim(t).empty()) { // a cell of a table, not a line
        t = trim(t);
        if (t.find_first_of(L"\t\n") != wstring::npos || !twist(t, keyboards(), o, l)) return none();
        return t[0] == L'=' ? none() : put(o, l);
    }
    bool whole_line = t.size() > 1 && t.back() == L'\n' && std::count(t.begin(), t.end(), L'\n') == 1; // some editors copy the line when nothing is selected
    if (stage == PICKED && (trim(t).empty() || whole_line)) {
        stage = LINE, waited = 0, to_start(), number_ = GetClipboardSequenceNumber(), copy_();
        return;
    }
    if (trim(t).empty()) return to_end(), none();
    size_t from = stage == LINE ? tail_of(t) : 0;
    if (!twist(t.substr(from), keyboards(), o, l)) { if (stage == LINE) to_end(); return none(); }
    put(t.substr(0, from) + o, l);
}
static bool terminal(HWND h) { // Ctrl+C ends a program there
    wchar_t c[64]{};
    GetClassNameW(h, c, 64);
    for (const wchar_t* k : {L"ConsoleWindowClass", L"CASCADIA_HOSTING_WINDOW_CLASS", L"mintty", L"PuTTY", L"VirtualConsoleClass", L"org.wezfurlong.wezterm", L"Alacritty", L"kitty"}) if (!wcscmp(c, k)) return true;
    return false;
}
static bool in_edit(Edit& e) { // a field of Barq itself, like the search of Start
    if (e.mask) return false;
    size_t a = std::min(e.a, e.c), b = std::max(e.a, e.c);
    if (a == b) a = tail_of(e.t.substr(0, b));
    wstring o;
    HKL l = nullptr;
    if (!twist(e.t.substr(a, b - a), keyboards(), o, l)) return false;
    e.undo.push_back(e.t);
    e.t = e.t.substr(0, a) + o + e.t.substr(b), e.c = e.a = a + o.size();
    if (l && cfg.b("twist.keyboard", true)) ActivateKeyboardLayout(l, 0);
    if (e.changed) e.changed();
    return true;
}
void twist_key() {
    if (stage != FREE) return;
    HWND f = GetForegroundWindow();
#ifdef BARQ_PROF
    for (auto* s : surfaces) if (s->focus && s->shown && test_box() == s->h) f = s->h;
#endif
    for (auto* s : surfaces) if (s->h && s->h == f) { if (s->focus && in_edit(*s->focus)) s->touch(); return; }
    there = f, stage = FINGERS, waited = 0;
    if (on_files(f)) return stage = FREE, say(T(L"Nothing to turn round", L"ما في إشي أقلبه"), T(L"No text is being written here", L"ما في كتابة هون"));
    if (terminal(f)) return stage = FREE, say(T(L"Not in this window", L"مش بهالنافذة"), T(L"The keys for copying stop programs here", L"أزرار النسخ هون بتوقّف البرامج"));
    SetTimer(host, T_TWIST, 15, look);
}
void twist_sync() {
    if (demo) return;
    UnregisterHotKey(host, HK_TWIST), key_free_ = true;
    if (Combo c = combo_read(cfg.s("twist.key", L"CA:75")); c.vk && cfg.b("twist.on", true) && keys_ours()) key_free_ = RegisterHotKey(host, HK_TWIST, c.mods | MOD_NOREPEAT, c.vk) != 0;
}
void twist_end() { if (stage != FREE) stop_it(), plain_unhold(); }
void twist_rows(Surface& u, Rows& s) {
    s.head(T(L"Typed in the wrong language", L"كتبت باللغة الغلط"));
    s.sw(T(L"Turn it round with one shortcut", L"اقلبها باختصار واحد"), T(L"\u200E\"اثممخ\" becomes \"hello\", and the other way. The end of the line, or what you selected.", L"\"اثممخ\" بتصير \u200Ehello\u200E، وبالعكس. آخر السطر، أو اللي ظلّلته."), "twist.on", true);
    if (!cfg.b("twist.on", true)) return;
    Combo c = combo_read(cfg.s("twist.key", L"CA:75"));
    Rc r = s.row(T(L"Its shortcut", L"اختصارها"), !key_free_ ? T(L"Another program has it: choose others", L"في برنامج ثاني ماخذه: اختار غيره") : L"", 58, 330);
    if (c.vk) { float cw = combo_caps(u, 0, 0, c, 13, 1, false); combo_caps(u, r.r() - 138 - cw, r.cy(), c, 13); }
    u.button(id("twk"), {r.r() - 126, r.cy() - 18, 114, 36}, 0, T(L"Change", L"تغيير"), [c] { act_ask(ASK_KEYS, T(L"Turn the language round", L"تصليح اللغة"), c, {}, [](const Combo& n, const App&) { cfg.set("twist.key", combo_write(n)); }); });
    s.sw(T(L"Then go on in that language", L"وبعدها كمّل بهاللغة"), T(L"The keyboard changes as well", L"الكيبورد بيتغير كمان"), "twist.keyboard", true);
}

bool selftest_twist() {
    Keys en = built_in(false), arb = built_in(true);
    bool ok = en.v.size() == arb.v.size() && en.v.size() == 94 && script_of(en) == 1 && script_of(arb) == 2;
    auto e2a = [&](const wchar_t* a, const wchar_t* b) { return turn(a, en, arb) == b; };
    auto a2e = [&](const wchar_t* a, const wchar_t* b) { return turn(a, arb, en) == b; };
    ok &= a2e(L"اثممخ", L"hello") && e2a(L"hello", L"اثممخ") && e2a(L"lvpfh", L"مرحبا") && e2a(L"LVPFH", L"مرحبا") && e2a(L";dt phg;", L"كيف حالك");
    ok &= a2e(L"لاشقض", L"barq") && a2e(L"ىهلاف", L"night") && a2e(L"فاخعلا", L"though") && a2e(L"شلاخعف", L"about") && a2e(L"لاثسف 5", L"best 5") && e2a(L"Hpl]", L"أحمد");
    wstring o;
    HKL l = nullptr;
    ok &= twist(L"اثممخ", {}, o, l) && o == L"hello" && !twist(L"123 !", {}, o, l) && !twist(L"", {}, o, l);
    auto part = [](const wchar_t* s) { return wstring(s).substr(tail_of(s)); };
    ok &= part(L"مرحبا lvpfh") == L"lvpfh" && part(L"hello اثممخ صخقمي") == L"اثممخ صخقمي" && part(L"ok. ;dt") == L"ok. ;dt" && part(L"تمام. ;dt pb;") == L";dt pb;" && part(L"12 34").empty() && part(L"تمام lvpfh ") == L"lvpfh ";
    return ok;
}
#ifdef BARQ_PROF
void test_twist(int) { twist_key(); }
#endif
