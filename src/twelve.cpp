// What came with 0.12: Barq's own windows in the dock, a menu of its own behind the right button on Start, from a song
// to the program that plays it, and words said to a window.
#include "core.h"

// ================================================================ Barq's own windows
bool own_window(HWND h) { // one that somebody goes to, not a bar or a card
    if (!IsWindowVisible(h)) return false;
    wchar_t c[32]{};
    GetClassNameW(h, c, 32);
    return !wcscmp(c, L"BarqBoard") || (!wcscmp(c, L"BarqSurface") && GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_APPWINDOW);
}
vector<HWND> own_windows() {
    vector<HWND> v;
    if (!demo) EnumThreadWindows(GetCurrentThreadId(), [](HWND h, LPARAM l) -> BOOL { if (own_window(h)) ((vector<HWND>*)l)->push_back(h); return TRUE; }, (LPARAM)&v);
    std::sort(v.begin(), v.end()); // not in the order of who is in front
    return v;
}
static bool own_look() { // true: others than before, or another one is in front
    static vector<HWND> was;
    static HWND front = nullptr;
    auto v = own_windows();
    HWND f = GetForegroundWindow();
    if (std::find(v.begin(), v.end(), f) == v.end()) f = nullptr;
    if (v == was && f == front) return false;
    return was = v, front = f, true;
}

// ================================================================ the right button on Start
void start_menu(POINT p) { // what Windows has behind Win+X, where the mouse is: Windows opens its own on the main screen
    wchar_t w[MAX_PATH]{};
    GetWindowsDirectoryW(w, MAX_PATH);
    const wstring sys = wstring(w) + L"\\System32\\";
    int c = popup(host, p, {{1, T(L"Barq settings", L"إعدادات برق")}, {2, T(L"Windows settings", L"إعدادات ويندوز")}, {3, T(L"Installed apps", L"البرامج المثبتة")}, {0, L""},
        {4, T(L"Task Manager", L"مدير المهام")}, {5, T(L"File Explorer", L"الملفات")}, {6, T(L"Terminal", L"Terminal")}, {7, T(L"Terminal as administrator", L"Terminal كمسؤول")}, {8, T(L"Run...", L"تشغيل (Run)...")}, {0, L""},
        {9, T(L"Device Manager", L"إدارة الأجهزة")}, {10, T(L"Disk Management", L"إدارة الأقراص")}, {11, T(L"Network connections", L"اتصالات الشبكة")}, {12, T(L"Event Viewer", L"عارض الأحداث")}, {13, T(L"System", L"معلومات الجهاز")}, {0, L""},
        {14, T(L"Sleep, restart, shut down...", L"سكون، إعادة تشغيل، إطفاء...")}});
    if (c > 1 && c < 14 && only_said(fmt(L"start menu %d", c))) return;
    static const wchar_t* ms[] = {L"ms-settings:", L"ms-settings:appsfeatures"};
    if (c == 1) settings_open();
    if (c == 2 || c == 3) run(ms[c - 2]);
    if (c == 4) tasks_open();
    if (c == 5) run(L"explorer.exe");
    if (c == 6 || c == 7) run(SearchPathW(nullptr, L"wt.exe", nullptr, MAX_PATH, w, nullptr) ? L"wt.exe" : L"powershell.exe", L"", c == 7 ? L"runas" : nullptr);
    if (c == 8) run(L"explorer.exe", L"shell:::{2559a1f3-21d7-11d4-bdaf-00c04f60b9f0}");
    if (c == 9) run(sys + L"devmgmt.msc");
    if (c == 10) run(sys + L"diskmgmt.msc");
    if (c == 11) run(L"ms-settings:network");
    if (c == 12) run(sys + L"eventvwr.msc");
    if (c == 13) run(L"ms-settings:about");
    if (c != 14) return;
    c = popup(host, p, {{1, T(L"Sleep", L"سكون")}, {5, T(L"Lock", L"قفل")}, {4, T(L"Sign out", L"تسجيل الخروج")}, {0, L""}, {2, T(L"Restart", L"إعادة التشغيل")}, {3, T(L"Shut down", L"إطفاء")}});
    if (c) power(c == 5 ? 0 : c);
}

// ================================================================ to the program that makes the sound
static wstring bare(const wstring& path) { wstring e = lower(path.substr(path.find_last_of(L'\\') + 1)); return e.ends_with(L".exe") ? e.substr(0, e.size() - 4) : e; }
bool song_from(const wstring& app, const Win& w) { // does this window belong to who signs the song? "Spotify.exe", "Chrome", "Name_hash!App"
    wstring a = lower(app);
    if (a.empty()) return false;
    if (a == w.key || a == lower(w.path)) return true;
    if (a.find(L'!') != wstring::npos) { if (w.key.find(L'!') != wstring::npos) return a.substr(0, a.find(L'!')) == w.key.substr(0, w.key.find(L'!')); }
    else if (a == L"308046b0af4a39cb" || a == L"6f193ccc56814779") return bare(w.path) == L"firefox"; // it signs with the folder it lives in
    const wstring e = bare(w.path);
    if (e.size() < 3) return false;
    if (a == e || a == e + L".exe" || (a == L"msedge" && e == L"msedge")) return true;
    for (size_t at = a.find(e); at != wstring::npos; at = a.find(e, at + 1)) // as a word of the id, "com.squirrel.discord.discord"
        if ((!at || !iswalnum(a[at - 1])) && (at + e.size() == a.size() || !iswalnum(a[at + e.size()]))) return true;
    return a.size() > 4 && a.find(L'!') != wstring::npos && a.substr(0, a.find(L'_')).ends_with(e);
}
static HWND song_window(const wstring& app, const wstring& title, const wstring& path) {
    HWND best = nullptr;
    int most = 0;
    wstring t = lower(trim(title));
    for (auto& w : wins) {
        if (!(path.empty() ? song_from(app, w) : lower(w.path) == lower(path) || w.key == lower(path))) continue;
        int n = 1 + (!w.min ? 1 : 0) + (w.h == fg ? 1 : 0);
        if (t.size() > 2 && lower(w.title).find(t) != wstring::npos) n += 10; // of several windows of a browser the one with the song
        if (n > most) most = n, best = w.h;
    }
    return best;
}
bool song_go() { // false: nobody knows where it comes from
    if (!media.any) return false;
    HWND h = song_window(media.app, media.title, L"");
    if (!h) if (int n = vol_of(media.app); n >= 0) h = song_window(L"", media.title, vols[n].path);
    if (h) { if (!only_said(fmt(L"song %lld", (long long)h))) activate(h); return true; }
    if (media.app.find(L'!') != wstring::npos) { if (!only_said(L"song " + media.app)) run(L"shell:AppsFolder\\" + media.app); return true; } // it plays without a window: this opens it
    note_say({L"", 0xE8D6, T(L"Its window is not open", L"نافذته مش مفتوحة"), T(L"The program plays in the background", L"البرنامج شغّال بالخلفية"), {0, 0, 0, 0}, true}, 2600);
    return false;
}
void sound_go(const wstring& path) { if (HWND h = song_window(L"", L"", path)) if (!only_said(fmt(L"sound %lld", (long long)h))) activate(h); }

// ================================================================ for all of Barq
void twelve_windows() { if (own_look()) shell_update(true); }
#ifndef BARQ_PROF
bool twelve_test(int, int) { return false; }
#else
bool twelve_test(int n, int l) { // 460 to 479
    extern void test_side_edit(int);
    if (n == 460) fg = (HWND)(LONG_PTR)l, shell_update(true); // as if this one were in front
    else if (n == 461) activate((HWND)(LONG_PTR)l);
    else if (n == 462) song_go();
    else if (n == 463) { POINT p{(short)LOWORD(l), (short)HIWORD(l)}; start_menu(p); }
    else if (n == 464) test_side_edit(l);
    else if (n == 465) { media = {}, media.any = media.playing = true, media.title = L"Golden Hour", media.artist = L"The Quiet Hills", media.app = l ? L"win.exe" : L"nobody.exe", media.key = L"x", media.dur = 214, media.at = GetTickCount64() - 20000, media.since = media.at, media.told = true, shell_update(); }
    else return false;
    return true;
}
#endif
bool selftest_twelve() {
    Win a{}, b{}, c{}, d{};
    a.path = L"C:\\Program Files\\Google\\Chrome\\Application\\chrome.exe", a.key = lower(a.path);
    b.path = L"C:\\Users\\x\\AppData\\Roaming\\Spotify\\Spotify.exe", b.key = lower(b.path);
    c.path = c.key = L"spotifyab.spotifymusic_zpdnekdrzrea0!spotify";
    d.path = L"C:\\Program Files\\Mozilla Firefox\\firefox.exe", d.key = lower(d.path);
    return song_from(L"Chrome", a) && !song_from(L"Chrome", b) && song_from(L"Spotify.exe", b) && song_from(L"SpotifyAB.SpotifyMusic_zpdnekdrzrea0!Spotify", c) && !song_from(L"SpotifyAB.SpotifyMusic_zpdnekdrzrea0!Spotify", a) &&
           song_from(L"308046B0AF4A39CB", d) && !song_from(L"308046B0AF4A39CB", a) && !song_from(L"", a) && !song_from(L"MSEdge", a) && song_from(L"com.squirrel.chrome.chrome", a) && !song_from(L"chromecast.exe", a);
}
