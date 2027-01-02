// Cleaning, quieter Windows, startup programs, and installing Barq itself.
#include "core.h"
#include <shobjidl.h>

// ================================================================ cleaning
// Only folders that programs fill anew by themselves. Links are never followed, files in use
// stay, and nothing goes before somebody has pressed the button twice.
vector<Junk> junk;
bool junk_busy = false;
double junk_freed = 0;

double junk_sweep(const wstring& dir, int days, bool remove, int& files) {
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileExW((dir + L"\\*").c_str(), FindExInfoBasic, &f, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (h == INVALID_HANDLE_VALUE) return 0;
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    ULONGLONG limit = ((ULONGLONG)now.dwHighDateTime << 32 | now.dwLowDateTime) - days * 864000000000ull;
    double sum = 0;
    do {
        if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L"..")) continue;
        wstring p = dir + L"\\" + f.cFileName;
        if (f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue; // points somewhere else
        if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            sum += junk_sweep(p, days, remove, files);
            if (remove) RemoveDirectoryW(p.c_str()); // works only if it is empty
            continue;
        }
        ULONGLONG t = (ULONGLONG)f.ftLastWriteTime.dwHighDateTime << 32 | f.ftLastWriteTime.dwLowDateTime;
        if (days && t > limit) continue;
        if (remove && !DeleteFileW(p.c_str())) continue;
        sum += (double)((ULONGLONG)f.nFileSizeHigh << 32 | f.nFileSizeLow), ++files;
    } while (FindNextFileW(h, &f));
    FindClose(h);
    return sum;
}
static wstring env(const wchar_t* n) {
    wchar_t b[MAX_PATH]{};
    GetEnvironmentVariableW(n, b, MAX_PATH);
    return b;
}
static void add_glob(vector<wstring>& v, const wstring& base, const wchar_t* tail) { // base\*\tail
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW((base + L"\\*").c_str(), &f);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        wstring p = base + L"\\" + f.cFileName + L"\\" + tail;
        if (f.cFileName[0] != L'.' && PathIsDirectoryW(p.c_str())) v.push_back(p);
    } while (FindNextFileW(h, &f));
    FindClose(h);
}
static vector<Junk> junk_list() {
    wstring local = env(L"LOCALAPPDATA"), win = env(L"WINDIR"), home = env(L"USERPROFILE");
    wchar_t t[MAX_PATH]{}, lt[MAX_PATH]{};
    GetTempPathW(MAX_PATH, t), GetLongPathNameW(t, lt, MAX_PATH);
    wstring temp = lt;
    while (!temp.empty() && temp.back() == L'\\') temp.pop_back();
    vector<Junk> v;
    if (temp.size() > 8) v.push_back({T(L"Temporary files", L"ملفات مؤقتة"), T(L"Older than a day", L"أقدم من يوم"), {temp}, -1, 0, true, false, 1});
    v.push_back({T(L"Temporary files of Windows", L"ملفات الويندوز المؤقتة"), T(L"What needs an administrator is left alone", L"اللي بده صلاحيات مسؤول بضل مكانه"), {win + L"\\Temp"}, -1, 0, true, false, 1});
    Junk b{T(L"Browser caches", L"كاش المتصفحات"), T(L"Chrome, Edge, Brave, Firefox. Passwords, history and sign-ins stay", L"كروم وإيدج وبريف وفايرفوكس. كلمات السر والسجل وتسجيل الدخول ما بينلمسوا")};
    for (const wchar_t* u : {L"\\Google\\Chrome\\User Data", L"\\Microsoft\\Edge\\User Data", L"\\BraveSoftware\\Brave-Browser\\User Data"})
        for (const wchar_t* k : {L"Cache\\Cache_Data", L"Code Cache", L"GPUCache"}) add_glob(b.dirs, local + u, k);
    add_glob(b.dirs, local + L"\\Mozilla\\Firefox\\Profiles", L"cache2");
    v.push_back(b);
    v.push_back({T(L"Graphics caches", L"كاش كرت الشاشة"), T(L"Games build them again at the next start", L"الألعاب بتعيد بناءه بأول تشغيل"), {local + L"\\D3DSCache", local + L"\\NVIDIA\\DXCache", local + L"\\NVIDIA\\GLCache", local + L"\\AMD\\DxCache"}});
    v.push_back({T(L"Crash reports", L"تقارير الأعطال"), T(L"Memory dumps and error reports", L"ملفات الأعطال وتقارير الأخطاء"), {local + L"\\CrashDumps", local + L"\\Microsoft\\Windows\\WER\\ReportArchive", local + L"\\Microsoft\\Windows\\WER\\ReportQueue"}});
    v.push_back({T(L"Developer caches", L"كاش أدوات البرمجة"), T(L"npm, pip, NuGet, Yarn: downloaded again when needed", L"npm و pip و NuGet و Yarn: بينزلوا من جديد وقت الحاجة"), {local + L"\\npm-cache\\_cacache", local + L"\\pip\\Cache", local + L"\\NuGet\\v3-cache", local + L"\\Yarn\\Cache"}, -1, 0, false});
    v.push_back({T(L"Recycle Bin", L"سلة المحذوفات"), T(L"Gone for good", L"حذف نهائي"), {}, -1, 0, false, true});
    return v;
}
void junk_scan() {
    if (junk_busy) return;
    if (junk.empty()) junk = junk_list();
    junk_busy = true;
    bg([v = junk]() mutable {
        for (size_t i = 0; i < v.size(); ++i) {
            double n = 0;
            int c = 0;
            if (v[i].bin) {
                SHQUERYRBINFO q{sizeof q};
                if (SUCCEEDED(SHQueryRecycleBinW(nullptr, &q))) n = (double)q.i64Size, c = (int)q.i64NumItems;
            } else for (auto& d : v[i].dirs) n += junk_sweep(d, v[i].days, false, c);
            ui([=] { if (i < junk.size()) junk[i].bytes = n, junk[i].files = c, settings_touch(); });
        }
        ui([] { junk_busy = false, settings_touch(); });
    });
}
void junk_clean() {
    if (junk_busy) return;
    junk_busy = true;
    bg([v = junk] {
        double n = 0;
        int c = 0;
        for (auto& j : v) {
            if (!j.on) continue;
            if (j.bin) { if (SUCCEEDED(SHEmptyRecycleBinW(nullptr, nullptr, SHERB_NOCONFIRMATION | SHERB_NOPROGRESSUI | SHERB_NOSOUND))) n += j.bytes; }
            else for (auto& d : j.dirs) n += junk_sweep(d, j.days, true, c);
        }
        ui([n] { junk_freed = n, junk_busy = false, junk_scan(), settings_touch(); });
    });
}

// ================================================================ a quieter Windows
#define CDM L"Software\\Microsoft\\Windows\\CurrentVersion\\ContentDeliveryManager"
#define ADV L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced"
#define POL L"HKLM\\SOFTWARE\\Policies\\Microsoft\\"
const vector<Tweak> tweaks = {
    {"ads", L"No suggested apps", L"Start stops showing and installing apps nobody asked for", L"بدون تطبيقات مقترحة", L"قائمة ابدأ بتبطل تعرض أو تنزّل برامج ما طلبتها", false, {{CDM, L"SubscribedContent-338388Enabled", 0}, {CDM, L"SystemPaneSuggestionsEnabled", 0}, {CDM, L"SilentInstalledAppsEnabled", 0}, {CDM, L"SoftLandingEnabled", 0}}},
    {"iris", L"No recommendations in Start", L"Tips, shortcuts and new apps", L"بدون توصيات بقائمة ابدأ", L"نصائح واختصارات وتطبيقات جديدة", false, {{ADV, L"Start_IrisRecommendations", 0}}},
    {"lock", L"No ads on the lock screen", L"Facts and tips over the picture", L"بدون إعلانات على شاشة القفل", L"المعلومات والنصائح فوق الصورة", false, {{CDM, L"RotatingLockScreenOverlayEnabled", 0}, {CDM, L"SubscribedContent-338387Enabled", 0}}},
    {"sets", L"No ads in Settings", L"Suggested content in the settings app", L"بدون إعلانات بالإعدادات", L"المحتوى المقترح داخل إعدادات الويندوز", false, {{CDM, L"SubscribedContent-338393Enabled", 0}, {CDM, L"SubscribedContent-353694Enabled", 0}, {CDM, L"SubscribedContent-353696Enabled", 0}}},
    {"sync", L"No ads in File Explorer", L"OneDrive and other offers", L"بدون إعلانات بمستكشف الملفات", L"عروض OneDrive وغيرها", false, {{ADV, L"ShowSyncProviderNotifications", 0}}},
    {"adid", L"No advertising ID", L"Apps can't follow you with it", L"إيقاف معرّف الإعلانات", L"البرامج ما بتقدر تتتبعك فيه", false, {{L"Software\\Microsoft\\Windows\\CurrentVersion\\AdvertisingInfo", L"Enabled", 0}}},
    {"tail", L"No tailored experiences", L"Diagnostic data isn't used for offers", L"بدون تجارب مخصصة", L"بيانات التشخيص ما بتنستخدم للعروض", false, {{L"Software\\Microsoft\\Windows\\CurrentVersion\\Privacy", L"TailoredExperiencesWithDiagnosticDataEnabled", 0}}},
    {"track", L"Don't count which apps I open", L"Also empties 'most used' in Windows' Start", L"لا تسجّل البرامج اللي بفتحها", L"وبتفضى قائمة الأكثر استخداماً بالويندوز", false, {{ADV, L"Start_TrackProgs", 0}}},
    {"scoobe", L"No 'finish setting up your PC'", L"The full-screen reminder after updates", L"بدون شاشة \"أكمل إعداد جهازك\"", L"التذكير اللي بيطلع بعد التحديثات", false, {{L"Software\\Microsoft\\Windows\\CurrentVersion\\UserProfileEngagement", L"ScoobeSystemSettingEnabled", 0}}},
    {"siuf", L"No feedback questions", L"'How likely are you to recommend Windows'", L"بدون أسئلة تقييم", L"\"قديش بتنصح بالويندوز؟\"", false, {{L"Software\\Microsoft\\Siuf\\Rules", L"NumberOfSIUFInPeriod", 0}}},
    {"dvr", L"No recording in the background", L"Xbox Game Bar stops recording games on its own", L"بدون تسجيل بالخلفية", L"Xbox Game Bar بتبطل تسجّل الألعاب لحالها", false, {{L"System\\GameConfigStore", L"GameDVR_Enabled", 0}, {L"Software\\Microsoft\\Windows\\CurrentVersion\\GameDVR", L"AppCaptureEnabled", 0}}},
    {"ext", L"Show file extensions", L"photo.jpg.exe can't hide any more", L"إظهار امتدادات الملفات", L"ملف مثل photo.jpg.exe ما بيقدر يتخبى", false, {{ADV, L"HideFileExt", 0}}},
    {"menu", L"Full right-click menu", L"Without 'Show more options'. Sign out once to see it", L"قائمة كليك يمين كاملة", L"بدون \"إظهار المزيد\". سجّل خروج مرة عشان تبيّن", false, {{L"Software\\Classes\\CLSID\\{86ca1aa0-34aa-4e8b-a509-50c905bae2a2}\\InprocServer32", L"@", 1}}},
    {"copilot", L"No Copilot", L"Switched off by policy", L"إيقاف Copilot", L"بينطفي بسياسة النظام", true, {{POL L"Windows\\WindowsCopilot", L"TurnOffWindowsCopilot", 1}}},
    {"recall", L"No Recall", L"Windows never keeps pictures of your screen", L"إيقاف Recall", L"الويندوز ما بيحفظ صور لشاشتك", true, {{POL L"Windows\\WindowsAI", L"DisableAIDataAnalysis", 1}, {POL L"Windows\\WindowsAI", L"AllowRecallEnablement", 0}}},
    {"tele", L"Least diagnostic data", L"Only what Windows Pro can't do without", L"أقل بيانات تشخيص", L"بس اللي ويندوز Pro ما بيشتغل بدونه", true, {{POL L"Windows\\DataCollection", L"AllowTelemetry", 1}}},
    {"news", L"No Windows widgets", L"News and weather board, and its processes", L"إيقاف Widgets الويندوز", L"لوحة الأخبار والطقس وعملياتها", true, {{POL L"Dsh", L"AllowNewsAndInterests", 0}}},
};
static HKEY root_of(const wchar_t*& path) {
    if (wcsncmp(path, L"HKLM\\", 5)) return HKEY_CURRENT_USER;
    path += 5;
    return HKEY_LOCAL_MACHINE;
}
static bool val_on(const Tweak::Val& v) {
    const wchar_t* p = v.path;
    HKEY r = root_of(p);
    if (!wcscmp(v.name, L"@")) {
        HKEY k;
        bool there = !RegOpenKeyExW(r, p, 0, KEY_READ, &k);
        if (there) RegCloseKey(k);
        return there;
    }
    return reg_dw(r, p, v.name, 0xDEAD) == (DWORD)v.on;
}
bool tweak_on(const Tweak& t) {
    for (auto& v : t.vals) if (v.path && !val_on(v)) return false;
    return true;
}
// "path|name|value" as it was before the first change; the value is - if there was none.
static wstring before_file() { return data_dir() + L"\\tweaks-before.txt"; }
static std::map<wstring, wstring> before_load() {
    std::map<wstring, wstring> m;
    for (auto& l : split(wide(read_file(before_file())), L'\n')) {
        size_t a = l.rfind(L'|');
        if (a != wstring::npos) m[l.substr(0, a)] = trim(l.substr(a + 1));
    }
    return m;
}
bool tweak_apply(const Tweak& t, bool on) {
    auto was = before_load();
    for (auto& v : t.vals) {
        if (!v.path) continue;
        const wchar_t* p = v.path;
        HKEY r = root_of(p);
        if (!wcscmp(v.name, L"@")) {
            if (on) RegSetKeyValueW(r, p, nullptr, REG_SZ, L"", 2);
            else RegDeleteTreeW(r, wstring(p).substr(0, wstring(p).rfind(L'\\')).c_str());
            continue;
        }
        wstring k = wstring(v.path) + L"|" + v.name;
        DWORD now = reg_dw(r, p, v.name, 0xDEAD), want = v.on;
        if (on) {
            if (!was.count(k)) was[k] = now == 0xDEAD ? L"-" : std::to_wstring(now);
            RegSetKeyValueW(r, p, v.name, REG_DWORD, &want, 4);
        } else {
            wstring o = was.count(k) ? was[k] : L"-";
            DWORD d = (DWORD)wcstoul(o.c_str(), nullptr, 10);
            if (o == L"-" || d == want) RegDeleteKeyValueW(r, p, v.name);
            else RegSetKeyValueW(r, p, v.name, REG_DWORD, &d, 4);
            was.erase(k);
        }
    }
    string o;
    for (auto& [k, v] : was) o += utf8(k) + "|" + utf8(v) + "\n";
    write_file(before_file(), o);
    return tweak_on(t) == on;
}
int tweak_main(const wstring& key, bool on) {
    for (auto& t : tweaks) if (wide(t.key) == key) return tweak_apply(t, on) ? 0 : 1;
    return 2;
}
static bool as_admin(const wstring& args) { // Windows asks; "No" changes nothing
    SHELLEXECUTEINFOW e{sizeof e};
    wstring exe = exe_path(), a = args + L" --data \"" + data_dir() + L"\"";
    e.fMask = SEE_MASK_NOCLOSEPROCESS, e.lpVerb = L"runas", e.lpFile = exe.c_str(), e.lpParameters = a.c_str();
    if (!ShellExecuteExW(&e) || !e.hProcess) return false;
    WaitForSingleObject(e.hProcess, 20000);
    DWORD code = 1;
    GetExitCodeProcess(e.hProcess, &code), CloseHandle(e.hProcess);
    return code == 0;
}
void tweak_set(const Tweak& t, bool on) {
    wstring k = wide(t.key);
    if (!t.admin) { tweak_main(k, on); bg([] { SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, 0, SMTO_ABORTIFHUNG, 300, nullptr); }); return; }
    bg([=] { as_admin(L"--tweak " + k + (on ? L" on" : L" off")), ui([] { settings_touch(); }); });
}

// ================================================================ what starts with Windows
#define RUN_ L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
#define RUN32 L"Software\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Run"
#define APPR L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\"
#ifdef BARQ_PROF
wstring startup_test, startup_test_dir;    // for tests: a key and a folder of their own, never the real ones
static wstring place(const wchar_t* p) { return startup_test.empty() ? wstring(p) : startup_test + L"\\" + (wcsstr(p, L"CurrentVersion") + 15); }
#else
static const wchar_t* place(const wchar_t* p) { return p; }
#endif
static wstring appr(const Startup& s) { return place(s.folder ? APPR L"StartupFolder" : s.wow ? APPR L"Run32" : APPR L"Run"); }
vector<Startup> startup_list() {
    vector<Startup> v;
    auto state = [](Startup& s) {
        BYTE b[12]{};
        DWORD n = sizeof b;
        s.on = RegGetValueW(s.root, appr(s).c_str(), s.name.c_str(), RRF_RT_REG_BINARY, nullptr, b, &n) || !(b[0] & 1);
    };
    for (int i = 0; i < 3; ++i) {
        HKEY root = i ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER, k;
#ifdef BARQ_PROF
        if (i && !startup_test.empty()) break;
#endif
        if (RegOpenKeyExW(root, wstring(place(i == 2 ? RUN32 : RUN_)).c_str(), 0, KEY_READ, &k)) continue;
        for (DWORD n = 0;; ++n) {
            wchar_t name[256], val[2048];
            DWORD a = 256, b = sizeof val - 2, t;
            LONG e = RegEnumValueW(k, n, name, &a, nullptr, &t, (BYTE*)val, &b);
            if (e == ERROR_NO_MORE_ITEMS) break;
            if (e || (t != REG_SZ && t != REG_EXPAND_SZ) || !name[0]) continue;
            val[b / 2] = 0;
            Startup s{name, val, root, false, i == 2};
            state(s), v.push_back(s);
        }
        RegCloseKey(k);
    }
    for (int i = 0; i < 2; ++i) {
        wchar_t d[MAX_PATH];
        if (FAILED(SHGetFolderPathW(nullptr, i ? CSIDL_COMMON_STARTUP : CSIDL_STARTUP, nullptr, 0, d))) continue;
#ifdef BARQ_PROF
        if (!startup_test.empty()) { if (i) break; wcscpy_s(d, startup_test_dir.c_str()); }
#endif
        WIN32_FIND_DATAW f;
        HANDLE h = FindFirstFileW((wstring(d) + L"\\*.*").c_str(), &f);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (f.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_HIDDEN)) continue;
            Startup s{f.cFileName, wstring(d) + L"\\" + f.cFileName, i ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER, true, false};
            state(s), v.push_back(s);
        } while (FindNextFileW(h, &f));
        FindClose(h);
    }
    return v;
}
// The same mark Task Manager makes. The entry itself is never deleted.
static bool startup_mark(const Startup& s, bool on) {
    BYTE b[12]{(BYTE)(on ? 2 : 3)};
    if (!on) { FILETIME f; GetSystemTimeAsFileTime(&f), memcpy(b + 4, &f, 8); }
    return !RegSetKeyValueW(s.root, appr(s).c_str(), s.name.c_str(), REG_BINARY, b, sizeof b);
}
bool startup_set(const Startup& s, bool on) {
    if (s.root == HKEY_CURRENT_USER) return startup_mark(s, on);
    bg([=] { as_admin(fmt(L"--startup %d %d %d \"%s\"", s.folder, s.wow, on, s.name.c_str())), ui([] { settings_touch(); }); });
    return true;
}
int startup_main(int folder, int wow, int on, const wstring& name) {
    for (auto& s : startup_list()) if (s.root == HKEY_LOCAL_MACHINE && s.folder == !!folder && s.wow == !!wow && s.name == name) return startup_mark(s, on) ? 0 : 1;
    return 2;
}
static const Startup self_{L"Barq", L"", HKEY_CURRENT_USER, false, false, true};
bool self_start_gone() { return reg_str(HKEY_CURRENT_USER, RUN_, L"Barq").empty(); }
bool self_start_ours() { return lower(reg_str(HKEY_CURRENT_USER, RUN_, L"Barq")).rfind(L"\"" + lower(exe_path()) + L"\"", 0) == 0; }
bool self_start() { // the entry is there, and the Task Manager has not switched it off
    BYTE b[12]{};
    DWORD n = sizeof b;
    return !self_start_gone() && (RegGetValueW(HKEY_CURRENT_USER, APPR L"Run", L"Barq", RRF_RT_REG_BINARY, nullptr, b, &n) || !(b[0] & 1));
}
void set_self_start(bool on) {
#ifndef BARQ_PROF // a test leaves the real list alone
    wstring c = L"\"" + exe_path() + L"\" --signin";
    if (on) { RegSetKeyValueW(HKEY_CURRENT_USER, RUN_, L"Barq", REG_SZ, c.c_str(), (DWORD)(c.size() + 1) * 2); if (!self_start()) startup_mark(self_, true); }
    else RegDeleteKeyValueW(HKEY_CURRENT_USER, RUN_, L"Barq");
    early_sync();
#endif
}
void self_start_renew() { // an entry from before 0.15 would open the settings when Barq is there already
    if (!demo && !try_mode && self_start_ours() && reg_str(HKEY_CURRENT_USER, RUN_, L"Barq").find(L"--signin") == wstring::npos) {
#ifndef BARQ_PROF
        wstring c = L"\"" + exe_path() + L"\" --signin";
        RegSetKeyValueW(HKEY_CURRENT_USER, RUN_, L"Barq", REG_SZ, c.c_str(), (DWORD)(c.size() + 1) * 2);
#endif
    }
}

// ================================================================ Barq itself
static wstring home_dir() { return env(L"LOCALAPPDATA") + L"\\Programs\\Barq"; }
static wstring link_file() {
    wchar_t d[MAX_PATH]{};
    SHGetFolderPathW(nullptr, CSIDL_PROGRAMS, nullptr, 0, d);
    return wstring(d) + L"\\Barq.lnk";
}
#define UNINST L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Barq"
bool installed_copy() { return lower(exe_path()) == lower(home_dir() + L"\\Barq.exe"); }
static void quit_running() {
    if (HWND h = FindWindowW(L"BarqHost", nullptr)) {
        DWORD pid;
        GetWindowThreadProcessId(h, &pid);
        HANDLE p = OpenProcess(SYNCHRONIZE, FALSE, pid);
        PostMessageW(h, WM_CLOSE, 0, 0);
        if (p) WaitForSingleObject(p, 8000), CloseHandle(p);
        Sleep(700); // the guard goes a moment later
    }
}
int install(bool quiet) {
    wstring to = home_dir() + L"\\Barq.exe";
    if (!installed_copy()) {
        quit_running();
        SHCreateDirectoryExW(nullptr, home_dir().c_str(), nullptr);
        if (!swap_in(exe_path(), to, home_dir() + L"\\Barq-before.exe")) {
            if (PathFileExistsW(to.c_str())) ShellExecuteW(nullptr, nullptr, to.c_str(), nullptr, nullptr, SW_SHOWNORMAL); // nobody is left without a bar
            if (!quiet) MessageBoxW(nullptr, T(L"Barq could not be copied to its folder.", L"ما قدرت أنسخ برق لمجلده."), L"Barq", MB_ICONERROR);
            return 1;
        }
    }
    ComPtr<IShellLinkW> l;
    ComPtr<IPersistFile> f;
    if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&l))) && SUCCEEDED(l.As(&f))) l->SetPath(to.c_str()), l->SetDescription(L"Barq"), f->Save(link_file().c_str(), TRUE);
    auto put = [](const wchar_t* n, const wstring& v) { RegSetKeyValueW(HKEY_CURRENT_USER, UNINST, n, REG_SZ, v.c_str(), (DWORD)(v.size() + 1) * 2); };
    put(L"DisplayName", L"Barq"), put(L"DisplayVersion", BARQ_VERSION), put(L"DisplayIcon", to), put(L"Publisher", L"Barq contributors");
    put(L"UninstallString", L"\"" + to + L"\" --uninstall"), put(L"InstallLocation", home_dir());
    DWORD one = 1;
    RegSetKeyValueW(HKEY_CURRENT_USER, UNINST, L"NoModify", REG_DWORD, &one, 4), RegSetKeyValueW(HKEY_CURRENT_USER, UNINST, L"NoRepair", REG_DWORD, &one, 4);
    ShellExecuteW(nullptr, nullptr, to.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return 0;
}
int uninstall() {
    if (MessageBoxW(nullptr, T(L"Remove Barq from this PC? The Windows taskbar comes back. Your settings are kept.", L"بدك تزيل برق عن الجهاز؟ شريط الويندوز بيرجع، وإعداداتك بتضل محفوظة."), L"Barq", MB_YESNO | MB_ICONQUESTION) != IDYES) return 1;
    quit_running();
    restore_everything();
    RegDeleteKeyValueW(HKEY_CURRENT_USER, RUN_, L"Barq"), early_drop();
    DeleteFileW(link_file().c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, UNINST);
    if (installed_copy()) { // a program can't delete itself while it runs
        wstring c = L"cmd.exe /d /c ping -n 3 127.0.0.1 >nul & del /q \"" + home_dir() + L"\\Barq.exe\" \"" + home_dir() + L"\\Barq-before.exe\" & rmdir \"" + home_dir() + L"\"";
        STARTUPINFOW si{sizeof si};
        PROCESS_INFORMATION pi{};
        if (CreateProcessW(nullptr, c.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, L"C:\\", &si, &pi)) CloseHandle(pi.hProcess), CloseHandle(pi.hThread);
    }
    return 0;
}
