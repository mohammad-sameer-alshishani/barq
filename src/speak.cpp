// Voice commands: a few short English sentences, understood on this PC. The microphone is open only while the keys are held or after
// a click on the microphone in the island, for eight seconds at most, and the island is red for exactly that long. It listens in a
// process of its own (hear.cpp). What could cost somebody their work is never done by voice alone.
#include "core.h"

static const int MOST = 8000;
static const float CERTAIN = .9f, MAYBE = .5f; // done at once; asked about
namespace {
struct Talk {
    std::atomic<HANDLE> in{nullptr};  // closed: that was all
    std::atomic<bool> stop{false};
    bool held = false, open = false, lost = false; // open: the microphone is. lost: nobody wants the answer any more
    float loud = 0, sure = 0;
    int bad = 0;                      // 1 no microphone, 2 not allowed, 3 no recogniser
    wstring text;
    ULONGLONG at = 0;                 // since when it is open
    vector<std::pair<wstring, App>> apps;
};
}
static std::shared_ptr<Talk> talk;
static bool key_ok = true;
static Combo speak_key() { return combo_read(cfg.s("speak.key")); }
static bool on() { return cfg.b("speak.on", false); }
static bool english() {
    static const bool y = [] { for (auto& l : hear_languages()) if (l.rfind(L"en", 0) == 0) return true; return false; }();
    return y;
}

// ================================================================ what can be said
wstring speak_name(const wstring& name) { // the name of a program as it is said; empty: nobody can
    wstring s, o;
    for (wchar_t c : lower(name)) {
        if (c == L'(' || c == L'[') break;
        if (c == L'&') s += L" and ";
        else if (c == L'+') s += L" plus ";
        else if ((c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9')) { if (!s.empty() && s.back() != L' ' && !!iswdigit(s.back()) != !!iswdigit(c)) s += L' '; s += c; }
        else if (c == L'\'' || c == 0x2019 || c == 0xAE || c == 0x2122) continue;
        else if (c < 128 || c == 0xA0 || c == 0x2013) s += L' ';
        else return L"";
    }
    int n = 0;
    for (auto& w : split(s, L' ')) {
        if (w.empty()) continue;
        wstring x = w;
        if (iswdigit(w[0])) { if (w.size() > 3 || _wtoi(w.c_str()) > 100) continue; x = hear_number(_wtoi(w.c_str())); } // years and versions
        o += (o.empty() ? L"" : L" ") + x, ++n;
    }
    return n > 6 || o.size() < 2 ? L"" : o;
}
static vector<std::pair<wstring, App>> names_of(const vector<App>& v) {
    std::map<wstring, App> m;
    auto put = [&](const wstring& n, const App& a) { if (!n.empty() && m.size() < 300) m.emplace(n, a); };
    vector<std::pair<wstring, const App*>> later;
    for (auto& a : v) {
        const wstring t = lower(a.target);
        wstring n = speak_name(a.name);
        if (n.empty()) { // an Arabic Windows gives its own programs Arabic names
            static const std::pair<const wchar_t*, const wchar_t*> known[] = {{L"windowsnotepad", L"notepad"}, {L"windowscalculator", L"calculator"}, {L"windows.photos", L"photos"}, {L"windowscamera", L"camera"}, {L"windowsalarms", L"clock"}, {L"microsoft.paint", L"paint"}, {L"screensketch", L"snipping tool"}, {L"windowsterminal", L"terminal"}, {L"windowsstore", L"store"}, {L"immersivecontrolpanel", L"settings"}, {L"explorer", L"file explorer"}, {L"stickynotes", L"sticky notes"}, {L"bingweather", L"weather"}, {L"soundrecorder", L"sound recorder"}, {L"outlook", L"outlook"}, {L"zunemusic", L"media player"}, {L"msteams", L"teams"}, {L"taskmgr", L"task manager"}, {L"msedge", L"edge"}};
            for (auto& [k, w] : known) if (n.empty() && t.find(k) != wstring::npos) n = w;
            if (size_t p = t.find_last_of(L"\\"); n.empty() && p != wstring::npos && t.ends_with(L".exe")) n = speak_name(t.substr(p + 1, t.size() - p - 5));
        }
        bool no = n.empty();
        for (auto* w : {L"uninstall", L"readme", L"read me", L"documentation", L"release notes", L"website"}) no |= n.find(w) != wstring::npos;
        if (no) continue;
        put(n, a);
        for (auto* w : {L"google ", L"microsoft ", L"mozilla ", L"adobe "}) if (n.rfind(w, 0) == 0) later.push_back({n.substr(wcslen(w)), &a}); // nobody says "open Google Chrome"
    }
    for (auto& [n, a] : later) put(n, *a);
    return {m.begin(), m.end()};
}
static vector<wstring> grammar(const vector<std::pair<wstring, App>>& apps) {
    vector<wstring> v;
    order_words(v);
    for (auto& a : apps) v.push_back(L"S open " + a.first);
    return v;
}
wstring speak_digits(const wstring& s) { // "set the volume to forty five" -> "... 45"
    static const std::map<wstring, int> all = [] { std::map<wstring, int> m; for (int i = 0; i <= 100; ++i) m[hear_number(i)] = i; return m; }();
    auto w = split(s, L' ');
    wstring o;
    for (size_t i = 0; i < w.size(); ++i) {
        wstring x = w[i];
        if (i + 1 < w.size()) if (auto p = all.find(w[i] + L" " + w[i + 1]); p != all.end()) x = std::to_wstring(p->second), ++i;
        if (x == w[i]) if (auto p = all.find(x); p != all.end()) x = std::to_wstring(p->second);
        o += (o.empty() ? L"" : L" ") + x;
    }
    return o;
}

// ================================================================ what is done
static void tell(wchar_t ic, const wstring& t, const wstring& sub) { note_say({L"", ic, t, sub, {0, 0, 0, 0}, true}, 4500, true); }
static wstring quoted(const wstring& s) { return L"\u201C\u200E" + s + L"\u200E\u201D"; }
static void done(const std::shared_ptr<Talk>& t) {
    if (talk != t) return;
    talk = nullptr, KillTimer(host, 340), speak_look();
    if (t->lost) return;
    if (t->bad == 1) return tell(0xE720, T(L"No microphone", L"ما في مايك"), T(L"Windows knows of none right now", L"ويندوز مش شايف ولا واحد هسا"));
    if (t->bad == 2) return note_ask({L"", 0xE720, T(L"Windows does not allow the microphone", L"ويندوز مانع المايك"), T(L"For programs of the desktop", L"عن برامج سطح المكتب")}, 12000, {{T(L"Settings", L"الإعدادات"), [] { note_drop(), run(L"ms-settings:privacy-microphone"); }, true}, {T(L"Later", L"بعدين"), [] { note_drop(); }}}, nullptr);
    if (t->bad) return tell(0xE720, T(L"Windows could not listen", L"ويندوز ما قدر يسمع"), T(L"Its speech recognition did not start", L"التعرّف على الكلام تبعه ما اشتغل"));
    if (t->text.empty() || t->sure < MAYBE) return tell(0xE9CE, T(L"I did not get that", L"ما فهمت عليك"), t->held && GetTickCount64() - t->at < 900 ? wstring(T(L"Keep the keys down while you speak", L"ضل كابس عالأزرار وإنت بتحكي")) : wstring(T(L"In English, like: ", L"بالإنجليزي، مثلاً: ")) + quoted(L"volume thirty"));
    wstring name, sub, q = speak_digits(t->text);
    wchar_t ic = 0xE720;
    bool ask = false, sure = false;
    std::function<void()> go;
    if (t->text.rfind(L"open ", 0) == 0) {
        for (auto& a : t->apps) if (a.first == t->text.substr(5)) name = fmt(T(L"Open %s", L"افتح %s"), a.second.name.c_str()), ic = 0xE8A7, go = [a = a.second] { if (!only_said(L"open " + a.target)) launch(a); };
    } else if (order_typed(q, name, sub, ic, sure, true)) ask = !order_harmless(q), go = [q] { order_go(q); };
    if (!go) return tell(0xE9CE, T(L"I did not get that", L"ما فهمت عليك"), quoted(t->text));
    if (!ask && t->sure >= CERTAIN) return tell(ic, name, quoted(t->text)), go();
    if (sub.empty() || sure || t->sure < CERTAIN) sub = wstring(T(L"I heard ", L"سمعت ")) + quoted(t->text);
    note_ask({L"", ic, name + T(L"?", L"؟"), sub}, 10000, {{T(L"Yes", L"آه"), [go] { note_drop(), go(); }, true}, {T(L"No", L"لأ"), [] { note_drop(); }}}, nullptr);
}

// ================================================================ the process that listens
static void listen(const std::shared_ptr<Talk>& t, const string& words) { // from bg()
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE r = nullptr, w = nullptr, cr = nullptr, cw = nullptr;
    if (!CreatePipe(&r, &w, &sa, 0) || !CreatePipe(&cr, &cw, &sa, 1 << 16)) { t->bad = 3; return; }
    SetHandleInformation(r, HANDLE_FLAG_INHERIT, 0), SetHandleInformation(cw, HANDLE_FLAG_INHERIT, 0);
    SIZE_T n = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &n);
    vector<BYTE> mem(n);
    HANDLE two[2]{w, cr}; // only these go along
    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof si, si.StartupInfo.dwFlags = STARTF_USESTDHANDLES, si.StartupInfo.hStdOutput = w, si.StartupInfo.hStdInput = cr;
    si.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)mem.data();
    InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &n), UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, two, sizeof two, nullptr, nullptr);
    PROCESS_INFORMATION pi{};
    wstring c = L"\"" + exe_path() + L"\" --hear " + std::to_wstring(MOST);
#ifdef BARQ_PROF
    c += L" --data \"" + data_dir() + L"\"";
#endif
    bool ok = CreateProcessW(nullptr, c.data(), nullptr, nullptr, TRUE, EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr, &si.StartupInfo, &pi);
    CloseHandle(w), CloseHandle(cr), DeleteProcThreadAttributeList(si.lpAttributeList);
    if (!ok) { CloseHandle(r), CloseHandle(cw), t->bad = 3; return; }
    HANDLE kill = nullptr; // it ends by itself; should it hang, it does not stay
    DuplicateHandle(GetCurrentProcess(), pi.hProcess, GetCurrentProcess(), &kill, 0, FALSE, DUPLICATE_SAME_ACCESS);
    bg([kill] { if (WaitForSingleObject(kill, MOST + 7000) == WAIT_TIMEOUT) TerminateProcess(kill, 1); CloseHandle(kill); });
    DWORD k;
    for (size_t i = 0; i < words.size(); i += k) if (!WriteFile(cw, words.data() + i, (DWORD)(words.size() - i), &k, nullptr) || !k) break;
    t->in = cw;
    if (t->stop) if (HANDLE h = t->in.exchange(nullptr)) CloseHandle(h);
    string all;
    char b[512];
    while (ReadFile(r, b, sizeof b, &k, nullptr) && k) {
        all.append(b, k);
        for (size_t e; (e = all.find('\n')) != string::npos; all.erase(0, e + 1)) ui([t, l = all.substr(0, e)] {
            if (l == "L") t->open = true, t->at = GetTickCount64(), speak_look();
            else if (l == "Q") t->open = false, speak_look();
            else if (l.rfind("V ", 0) == 0) t->loud = (float)atof(l.c_str() + 2);
            else if (l.rfind("E ", 0) == 0) t->bad = std::max(1, atoi(l.c_str() + 2));
            else if (l.rfind("R ", 0) == 0) if (size_t p = l.find(' ', 2); p != string::npos) t->sure = (float)atof(l.c_str() + 2), t->text = trim(wide(l.substr(p + 1)));
            if (!t->text.empty() && !t->open) done(t); // no need to wait until everything is put away
        });
        if (all.size() > 4096) break;
    }
    CloseHandle(r);
    if (HANDLE h = t->in.exchange(nullptr)) CloseHandle(h);
    WaitForSingleObject(pi.hProcess, 3000);
    PWSTR tmp = nullptr; // what it kept for itself while it ran
    SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &tmp);
    wstring d = wstring(tmp ? tmp : L"") + fmt(L"\\Temp\\barq-hear-%u", pi.dwProcessId) + L'\0';
    CoTaskMemFree(tmp);
    SHFILEOPSTRUCTW o{nullptr, FO_DELETE, d.c_str(), nullptr, FOF_NO_UI};
    if (PathFileExistsW(d.c_str())) SHFileOperationW(&o);
    CloseHandle(pi.hThread), CloseHandle(pi.hProcess);
}
bool speak_on() { return talk && talk->open; }
void speak_stop(bool lost) {
    if (!talk) return;
    talk->lost |= lost, talk->stop = true;
    if (HANDLE h = talk->in.exchange(nullptr)) CloseHandle(h);
}
static void start_(bool held) {
    if (talk || demo) return;
    apps_scan();
    auto t = std::make_shared<Talk>();
    t->held = held, t->apps = names_of(all_apps), t->at = GetTickCount64(), talk = t;
    string words;
    for (auto& l : grammar(t->apps)) words += utf8(l) + "\n";
    bg([t, words = words + "\n"] { listen(t, words); ui([t] { done(t); }); });
    SetTimer(host, 340, 60, [](HWND, UINT, UINT_PTR, DWORD) {
        if (!talk) { KillTimer(host, 340); return; }
        if (talk->held && !talk->stop) if (auto c = speak_key(); GetAsyncKeyState(c.vk) >= 0) speak_stop(false); // let go
        if (talk->open) speak_look();
    });
    speak_look();
}
void speak_start(bool held) { // from the keys, or a click on the microphone; nothing else calls it
    if (talk) return held ? void() : speak_stop(false);
    if (!on()) return tell(0xE720, T(L"Voice commands are switched off", L"أوامر الصوت مطفية"), T(L"Settings, Start, keys and weather", L"بالإعدادات، ستارت والأزرار والطقس"));
    if (voice_on()) return;
    if (!english()) return tell(0xE720, T(L"Windows has no speech recognition here", L"ويندوز ما عنده تعرّف على الكلام هون"), T(L"It would need English of the USA", L"بدها إنجليزي أمريكي"));
    if (mic_muted()) return tell(0xF781, T(L"Your microphone is muted", L"المايك مكتوم"), T(L"Unmute it first, then speak", L"افتحه أول، وبعدها احكي"));
    start_(held);
}

// ================================================================ the red sign
static float beat() { return .5f + .5f * std::min(1.f, sqrtf(talk ? talk->loud : 0) * 1.4f); }
float speak_mark(Surface* s, float right, float cy, float a) { // in the island, with that of the voice notes
    float w0 = voice_mark(s, right, cy, a);
    bool red = speak_on();
    if (!red && (!on() || !cfg.b("speak.isl", true) || w0)) return w0;
    const wchar_t* t = T(L"Listening", L"عم بسمع");
    float w = red ? (s ? s->tw(t, 12.5f, 650) : 62) + 36 : 26;
    if (!s) return w0 + (red ? 104 : 30);
    if (red) w = 100;
    Rc r{right - w0 - w, cy - (red ? 11 : 13), w, red ? 22.f : 26.f};
    uint64_t k = id("speakmark");
    if (red) {
        s->fill(r, 11, fade(mix(rgb(0xe5484d), rgb(0xff7378), s->hov(k)), a));
        for (int i = 0; i < 3; ++i) { float h = 5 + 10 * beat() * (i == 1 ? 1.f : .65f); s->fill({r.x + 10 + i * 5.f, r.cy() - h / 2, 3, h}, 1.5f, rgb(0xffffff, a)); }
        s->text(t, {r.x + 28, r.y, r.w - 34, r.h - 1}, 12.5f, rgb(0xffffff, a), CENTER, 650);
    } else s->fill(r, 13, fade(th.fill2, a * s->hov(k))), s->glyph(0xE720, r, 13, fade(talk ? th.accent : mix(th.dim, th.text, s->hov(k)), a));
    s->hit(k, r, [](const Ev&) { speak_start(false); }, CLICK, red ? wstring(T(L"Barq is listening. Click to end it.", L"برق عم بسمعك. اكبس ليوقف.")) : wstring(T(L"Click and say a command in English", L"اكبس واحكي أمر بالإنجليزي")));
    return w0 + (red ? 104 : 30);
}
namespace {
struct Sign : Surface { // where no island is to be seen
    Sign() { rtl = ar; }
    void closed() override { dead = true; }
    void paint() override {
        Rc r{8, 8, W() - 16, H() - 16};
        shadow(r, r.h / 2, 8, .2f), fill(r, r.h / 2, rgb(0xe5484d));
        for (int i = 0; i < 3; ++i) { float h = 7 + 13 * beat() * (i == 1 ? 1.f : .65f); fill({r.x + 14 + i * 6.f, r.cy() - h / 2, 3.5f, h}, 2, rgb(0xffffff)); }
        text(T(L"Listening", L"عم بسمع"), {r.x + 38, r.y, r.w - 50, r.h - 1}, 13.5f, rgb(0xffffff), LEFT, 650);
        hit(id("ss"), r, [](const Ev&) { speak_stop(false); }, CLICK, T(L"Click to end it", L"اكبس ليوقف"));
    }
};
}
static Sign* sign = nullptr;
void speak_look() {
    bool want = speak_on() && !island_seen();
    if (sign && !want) sign->hide(true), sign = nullptr;
    if (want && !sign) {
        POINT p;
        GetCursorPos(&p);
        HMONITOR m = MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(m, &mi);
        sign = new Sign, sign->create(true), sign->mon = m, sign->s = dpi_of(m);
        int w = (int)(150 * sign->s), h = (int)(50 * sign->s);
        sign->place((mi.rcMonitor.left + mi.rcMonitor.right - w) / 2, mi.rcMonitor.top + (int)(4 * sign->s), w, h), sign->show(true);
    }
    if (sign) sign->touch();
    island_touch_all();
}

// ================================================================ the rest
void speak_sync() {
    static bool got = false;
    if (got) UnregisterHotKey(host, 340), got = false;
    key_ok = true;
    if (demo || !on()) { speak_stop(true); return; }
    if (Combo c = speak_key(); c.vk) got = key_ok = RegisterHotKey(host, 340, c.mods | MOD_NOREPEAT, c.vk) != 0;
    if (cfg.b("speak.on", false)) apps_scan();
}
void speak_tick(bool locked) { if (talk && (locked || mic_muted())) speak_stop(true); }
void speak_rows(Surface& u, Rows& s) {
    s.head(T(L"Voice commands (an experiment)", L"أوامر بالصوت (تجربة)"));
    s.sw(T(L"Say a command", L"احكي الأمر حكي"), T(L"In English. Heard only while you hold the keys or after a click, at most 8 s", L"بالإنجليزي. بيسمع بس وإنت كابس الأزرار أو بعد كبسة، 8 ثواني بالكثير"), "speak.on", false);
    if (!on()) return;
    static const auto langs = hear_languages();
    wstring l;
    bool arabic = false;
    for (auto& n : langs) {
        wchar_t b[128]{};
        GetLocaleInfoEx(n.c_str(), ar ? LOCALE_SLOCALIZEDDISPLAYNAME : LOCALE_SENGLISHDISPLAYNAME, b, 128);
        l += (l.empty() ? L"" : T(L", ", L"، ")) + wstring(b), arabic |= n.rfind(L"ar", 0) == 0;
    }
    if (l.empty()) l = T(L"none", L"ولا وحدة");
    s.row(wstring(T(L"Windows understands without internet: ", L"ويندوز بيفهم بدون نت: ")) + l, arabic ? L"" : T(L"Windows has no Arabic speech recognition on this PC that works offline", L"ما في بويندوز على هالجهاز تعرّف على الكلام العربي بيشتغل بدون نت"), 58, 20, 0xE774);
    Combo c = speak_key();
    Rc r = s.row(T(L"Hold these keys and speak", L"اكبس هالأزرار وضل كابس واحكي"), !key_ok ? T(L"Another program has them: choose others", L"برنامج ثاني ماخذهم، اختار غيرهم") : c.vk ? L"" : T(L"None chosen yet", L"لسا ما اخترت"), 58, 330);
    if (c.vk) { float cw = combo_caps(u, 0, 0, c, 13, 1, false); combo_caps(u, r.r() - 176 - cw, r.cy(), c, 13), u.iconbtn(id("spkx"), {r.r() - 166, r.cy() - 16, 32, 32}, 0xE711, [] { cfg.set("speak.key", wstring()); }, T(L"No keys", L"بدون أزرار"), 11); }
    u.button(id("spkey"), {r.r() - 126, r.cy() - 18, 114, 36}, 0, c.vk ? T(L"Change", L"تغيير") : T(L"Choose", L"اختار"), [c] {
        act_ask(ASK_KEYS, T(L"Keys for voice commands", L"أزرار أوامر الصوت"), c, {}, [](const Combo& n, const App&) { cfg.set("speak.key", combo_write(n)); });
    });
    s.sw(T(L"A microphone in the island", L"مايك بالجزيرة"), T(L"One click, then speak", L"كبسة وحدة واحكي"), "speak.isl", true);
    s.row(T(L"What it knows", L"شو بيعرف"), L"\u200Evolume thirty \u00B7 mute \u00B7 brightness sixty \u00B7 timer ten minutes \u00B7 next song \u00B7 dark mode \u00B7 open chrome\u200E", 58, 20, 0xE8BD);
    s.row(T(L"To the window in front", L"للنافذة اللي قدامك"), L"\u200Eclose window \u00B7 minimize \u00B7 maximize \u00B7 move to the other screen \u00B7 show desktop\u200E", 58, 20, 0xE737);
    s.row(T(L"Ask, and more", L"اسأل، وكمان"), L"\u200Enext prayer \u00B7 how is the weather \u00B7 what time is it \u00B7 new task \u00B7 open settings \u00B7 let it snow \u00B7 show the board \u00B7 go to the song\u200E", 58, 20, 0xE897);
    u.text(T(L"Shutting down, restarting, signing out and sleep are never done by voice alone: Barq asks first. The island is red as long as it listens, and nothing you say is saved or sent.", L"الإطفاء وإعادة التشغيل وتسجيل الخروج والسكون ما بيصيروا بالصوت لحاله: برق بيسألك أول. والجزيرة بتضل حمرا طول ما هو بسمع، واللي بتحكيه ما بينحفظ ولا بينبعت."), {s.x + 4, s.y, s.w - 8, 40}, 12.5f, th.dim, LEFT, 400, TF_WRAP | TF_TOP), s.y += 46;
}

bool selftest_speak() {
    bool ok = speak_name(L"Google Chrome") == L"google chrome" && speak_name(L"7-Zip File Manager") == L"seven zip file manager" && speak_name(L"Visual Studio 2022") == L"visual studio" && speak_name(L"Notepad++") == L"notepad plus plus" && speak_name(L"R&D (x64)") == L"r and d" && speak_name(L"واتساب").empty() && speak_name(L"").empty() && speak_name(L"a b c d e f g").empty();
    ok &= speak_digits(L"set the volume to forty five") == L"set the volume to 45" && speak_digits(L"volume one hundred") == L"volume 100" && speak_digits(L"timer one minute") == L"timer 1 minute" && speak_digits(L"volume zero") == L"volume 0" && speak_digits(L"next song") == L"next song";
    auto apps = names_of({{L"Google Chrome", L"c:\\c.exe", L"", L"c", L""}, {L"Chrome", L"c:\\other.exe", L"", L"o", L""}, {L"Uninstall Thing", L"c:\\u.exe", L"", L"u", L""}, {L"Microsoft Word", L"c:\\w.exe", L"", L"w", L""}});
    ok &= apps.size() == 4; // chrome keeps its own name
    for (auto& a : apps) if (a.first == L"chrome") ok &= a.second.key == L"o"; else if (a.first == L"word") ok &= a.second.key == L"w";
    apps = names_of({{L"المفكرة", L"Microsoft.WindowsNotepad_8wekyb3d8bbwe!App", L"", L"n", L""}, {L"لعبة", L"c:\\x\\Hollow Knight.exe", L"", L"h", L""}, {L"واتساب", L"5319275A.WhatsAppDesktop_cv!App", L"", L"q", L""}});
    ok &= apps.size() == 2 && apps[0].first == L"hollow knight" && apps[1].first == L"notepad";
    // everything that can be said is understood afterwards, for every number
    vector<wstring> v = grammar({});
    ok &= v.size() > 100;
    int asks = 0;
    for (auto& l : v) {
        size_t c = l.find(L'|');
        for (int n : {1, 7, 30, 45, 100}) {
            wstring q = l[0] == L'S' ? l.substr(2) : trim(trim(l.substr(2, c - 2)) + L" " + hear_number(n) + L" " + l.substr(c + 1)), name, sub;
            for (wchar_t x : q) ok &= x == L' ' || (x >= L'a' && x <= L'z');
            wchar_t ic;
            bool sure = false, r = order_typed(speak_digits(q), name, sub, ic, sure, true);
#ifdef BARQ_PROF
            if (!r) printf("   not understood: %s\n", utf8(q).c_str());
#endif
            ok &= r;
            bool danger = q.find(L"shut") != wstring::npos || q.find(L"power off") != wstring::npos || q.find(L"restart") != wstring::npos || q.find(L"reboot") != wstring::npos || q.find(L"sleep") != wstring::npos || q.find(L"log o") != wstring::npos || q.find(L"sign o") != wstring::npos;
            if (q.find(L"cancel") != wstring::npos || q.find(L"stop the") != wstring::npos || q.find(L"not shut") != wstring::npos || q.find(L"dont ") != wstring::npos) danger = false;
            if (danger) ok &= !order_harmless(speak_digits(q)), ++asks;
            if (l[0] == L'S') break;
        }
    }
    return ok && asks > 10;
}
#ifdef BARQ_PROF
void test_speak(int n) { // 0 as by a click, 1 the keys, 2 let go, 3 the state as a file
    if (n == 0) speak_start(false);
    if (n == 1) start_(false);
    if (n == 2) speak_stop(false);
    if (n == 4) { string o; for (auto& l : grammar(names_of(all_apps))) o += utf8(l) + "\n"; write_file(data_dir() + L"\\grammar.txt", o); }
    if (n == 3) write_file(data_dir() + L"\\speak.txt", utf8(fmt(L"talk %d open %d key %d apps %d english %d", talk != nullptr, speak_on(), key_ok, (int)names_of(all_apps).size(), english())));
}
#endif
