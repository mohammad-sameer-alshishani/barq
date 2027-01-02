// Barq before everything else. Windows takes its time before it begins with the programs of its start list, and Barq
// stood in that line like all others. A task in the Task Scheduler of Windows, for this user only and without an
// administrator, starts it at the moment of signing in. The entry in the list stays: it is what the Task Manager
// shows and switches, it starts Barq should the task not do so, and when Windows gets to it Barq knows that the
// other programs come now.
#include "core.h"
#include <sddl.h>
#include <taskschd.h>
#include <atomic>
#include <mutex>

enum { ST_ASK, ST_NONE, ST_GOOD, ST_REFUSED };
static std::atomic<int> state{ST_ASK};
static bool by_task = false, by_list = false;
static ULONGLONG since = 0, line = 0; // when Barq was started by the task, when Windows got to its list

namespace {
struct Bs { BSTR b; Bs(const wstring& s) : b(SysAllocString(s.c_str())) {} ~Bs() { SysFreeString(b); } operator BSTR() const { return b; } };
}
static wstring user_sid() {
    HANDLE t;
    BYTE b[256];
    DWORD n = sizeof b;
    PWSTR s = nullptr;
    wstring o;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t)) return o;
    if (GetTokenInformation(t, TokenUser, b, n, &n) && ConvertSidToStringSidW(((TOKEN_USER*)b)->User.Sid, &s)) o = s, LocalFree(s);
    CloseHandle(t);
    return o;
}
static wstring task_name() { // all users of a PC share one list of tasks
#ifdef BARQ_PROF
    return L"Barq test " + std::to_wstring(GetCurrentProcessId()); // for tests: never the real one
#else
    wchar_t u[257]{};
    DWORD n = 257;
    return GetUserNameW(u, &n) ? wstring(L"Barq (") + u + L")" : L"Barq";
#endif
}
static wstring in_xml(const wstring& s) {
    wstring o;
    for (wchar_t c : s) if (c == L'&') o += L"&amp;"; else if (c == L'<') o += L"&lt;"; else if (c == L'>') o += L"&gt;"; else if (c == L'"') o += L"&quot;"; else o += c;
    return o;
}
// Priority 4 is the ordinary one; what Windows gives tasks by itself would make Barq wait for the disk behind everybody.
static wstring task_xml(const wstring& exe, const wstring& sid, const wchar_t* args) {
    return L"<?xml version=\"1.0\" encoding=\"UTF-16\"?>\n<Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">"
        L"<RegistrationInfo><Author>Barq</Author><Description>Starts Barq as soon as you sign in. Switch it off in Barq: Settings, Startup.</Description></RegistrationInfo>"
        L"<Triggers><LogonTrigger><Enabled>true</Enabled><UserId>" + sid + L"</UserId></LogonTrigger></Triggers>"
        L"<Principals><Principal id=\"Author\"><UserId>" + sid + L"</UserId><LogonType>InteractiveToken</LogonType><RunLevel>LeastPrivilege</RunLevel></Principal></Principals>"
        L"<Settings><MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy><DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries><StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>"
        L"<AllowHardTerminate>false</AllowHardTerminate><ExecutionTimeLimit>PT0S</ExecutionTimeLimit><Priority>4</Priority><Enabled>true</Enabled></Settings>"
        L"<Actions Context=\"Author\"><Exec><Command>" + in_xml(exe) + L"</Command><Arguments>" + in_xml(args) + L"</Arguments></Exec></Actions></Task>";
}
static ComPtr<ITaskFolder> tasks_root() {
    ComPtr<ITaskService> s;
    ComPtr<ITaskFolder> f;
    VARIANT v{};
    if (SUCCEEDED(CoCreateInstance(__uuidof(TaskScheduler), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&s))) && SUCCEEDED(s->Connect(v, v, v, v))) s->GetFolder(Bs(L"\\"), &f);
    return f;
}
static bool task_make(const wstring& name, const wstring& exe, const wchar_t* args) {
    auto f = tasks_root();
    ComPtr<IRegisteredTask> t;
    VARIANT v{};
    return f && SUCCEEDED(f->RegisterTask(Bs(name), Bs(task_xml(exe, user_sid(), args)), TASK_CREATE_OR_UPDATE, v, v, TASK_LOGON_INTERACTIVE_TOKEN, v, &t));
}
static void task_drop(const wstring& name) { if (auto f = tasks_root()) f->DeleteTask(Bs(name), 0); }
static bool task_there(const wstring& name, wstring& exe, bool& on) { // what it starts
    auto f = tasks_root();
    ComPtr<IRegisteredTask> t;
    ComPtr<ITaskDefinition> d;
    ComPtr<IActionCollection> c;
    ComPtr<IAction> a;
    ComPtr<IExecAction> x;
    VARIANT_BOOL e = VARIANT_FALSE;
    BSTR p = nullptr;
    if (!f || FAILED(f->GetTask(Bs(name), &t))) return false;
    t->get_Enabled(&e), on = e != VARIANT_FALSE, exe.clear();
    if (SUCCEEDED(t->get_Definition(&d)) && SUCCEEDED(d->get_Actions(&c)) && SUCCEEDED(c->get_Item(1, &a)) && SUCCEEDED(a.As(&x)) && SUCCEEDED(x->get_Path(&p)) && p) exe = p, SysFreeString(p);
    return true;
}

// ================================================================ it follows the switches
static std::mutex one_at_a_time;
void early_sync() { // Barq starts with Windows or no longer does, or this is another copy of it
#ifdef BARQ_PROF
    if (!cfg.b("test.early", false)) return;
    const bool start = true;
#else
    if (demo || try_mode) return;
    const bool start = self_start() && self_start_ours();
    if (!start && !self_start_gone()) { state = ST_NONE; return; } // another copy of Barq starts with Windows, or the Task Manager says no for now
#endif
    bg([want = start && cfg.b("start.early", true), exe = exe_path(), name = task_name()] {
        std::lock_guard l(one_at_a_time);
        wstring has;
        bool on = false, there = task_there(name, has, on);
        if (!want) { if (there) task_drop(name); state = ST_NONE; }
        else if (there && on && lower(has) == lower(exe)) state = ST_GOOD;
        else state = task_make(name, exe, L"--early") ? ST_GOOD : ST_REFUSED;
        ui([] { settings_touch(); });
    });
}
void early_drop() { task_drop(task_name()); } // Barq leaves, or an older one that knows nothing of this comes back
bool early_enter(bool task) { // Windows starts us at the sign-in: the task, or the list. false: we are not needed
    HANDLE m = CreateMutexW(nullptr, FALSE, L"Local\\BarqSignIn"); // stays ours as long as we run
    bool second = m && GetLastError() == ERROR_ALREADY_EXISTS;
#ifndef BARQ_PROF
    if (task && !self_start()) { // somebody switched Barq off where Windows keeps its list: that counts
        if (self_start_gone()) early_drop();
        return false;
    }
#endif
    HWND other = FindWindowW(L"BarqHost", nullptr);
    for (int i = 0; second && !other && i < 30; ++i) Sleep(100), other = FindWindowW(L"BarqHost", nullptr);
    if (other) { if (!task) PostMessageW(other, WM_SIGNIN, 0, 0); return false; }
    if (second) return false;
    by_task = task, by_list = !task, since = GetTickCount64();
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); // now everything wants the processor at once, and what we draw is what one waits for
    return true;
}
void early_line() { if (!line) line = GetTickCount64(); }
bool early_line_waits() { return by_task && !line && GetTickCount64() - since < 240000; } // the other programs have not even been started
void early_ready() { // the bar can be seen
    if (!by_task && !by_list) return;
    SetTimer(host, 505, 15000, [](HWND h, UINT, UINT_PTR i, DWORD) { KillTimer(h, i), SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_NORMAL); });
    FILETIME f;
    GetSystemTimeAsFileTime(&f);
    long long from = signed_in(), sec = from ? (((long long)f.dwHighDateTime << 32 | f.dwLowDateTime) - from + 5000000) / 10000000 : -1;
    if (sec < 0 || sec > 3600) return;
    wstring o = (by_task ? L"t" : L"l") + std::to_wstring(std::max(1ll, sec));
    int n = 1;
    for (auto& s : split(cfg.s("start.took"), L';')) if (!trim(s).empty() && ++n <= 8) o += L";" + trim(s);
    cfg.keep("start.took", o);
}
static wstring took_words(const wstring& l) { // "t3;l65" -> the last time, and with the others
    wstring o;
    for (auto& s : split(l, L';')) if (s.size() > 1) {
        int n = _wtoi(s.c_str() + 1);
        if (o.empty()) o = fmt(ar ? n == 1 ? L"آخر مرة كان جاهز بعد ثانية من دخولك" : n == 2 ? L"آخر مرة كان جاهز بعد ثانيتين من دخولك" : n < 11 ? L"آخر مرة كان جاهز بعد %d ثواني من دخولك" : L"آخر مرة كان جاهز بعد %d ثانية من دخولك"
                                  : n == 1 ? L"Last time it was there 1 second after you signed in" : L"Last time it was there %d seconds after you signed in", n);
        else if (l[0] == L't' && s[0] == L'l') { o += fmt(T(L", in the line %d", L"، ومع الطابور %d"), n); break; }
    }
    return o;
}
void early_rows(Surface& u, Rows& s) {
    s.head(T(L"Barq first", L"برق أول إشي"));
    Rc r = s.row(T(L"Start Barq with Windows", L"شغّل برق مع الويندوز"), T(L"The same switch as in the Task Manager of Windows", L"نفس المفتاح اللي بمدير المهام تبع ويندوز"), 58, 80, 0xE945);
    u.toggle(id("selfs"), {r.r() - 62, r.cy() - 12, 44, 24}, demo || self_start(), [](bool v) { set_self_start(v); });
    if (!demo && !self_start()) return;
    wstring t = took_words(demo ? L"t3;l65" : cfg.s("start.took"));
    s.sw(T(L"Before all other programs", L"قبل كل البرامج"), state == ST_REFUSED ? T(L"Windows does not allow it on this PC, so Barq starts with the others", L"ويندوز مش سامح فيها على هالجهاز، فبرق بيفتح مع الباقي")
        : T(L"The moment you sign in, not when Windows gets to its list. Through its Task Scheduler.", L"لحظة ما تدخل، مش لما يوصل ويندوز لقائمته. عن طريق جدولة المهام تبعته."), "start.early", true);
    if (!t.empty()) u.text(t, {s.x + 4, s.y - 2, s.w - 8, 22}, 12.5f, th.dim), s.y += 28;
}

bool selftest_early() {
    wstring x = task_xml(L"C:\\Users\\A & B\\Barq.exe", L"S-1-5-21-1", L"--early");
    bool ok = x.find(L"<Command>C:\\Users\\A &amp; B\\Barq.exe</Command>") != wstring::npos && x.find(L"HighestAvailable") == wstring::npos && user_sid().rfind(L"S-1-5-", 0) == 0;
    bool was = ar;
    ar = false, ok &= took_words(L"t3;t2;l65;l131") == L"Last time it was there 3 seconds after you signed in, in the line 65" && took_words(L"l65") == L"Last time it was there 65 seconds after you signed in" && took_words(L"").empty();
    ar = true, ok &= took_words(L"t2").find(L"ثانيتين") != wstring::npos;
    ar = was;
    return ok;
}
#ifdef BARQ_PROF
// For tests: 1 the real scheduler makes the task, starts it, and early.txt says how the started one fares; 2 its child lives on.
int early_probe(const wstring& how, const wstring& file) {
    auto say = [&](const string& s) { write_file(file, read_file(file) + s + "\n"); };
    if (how == L"make") {
        wstring name = task_name(), has;
        bool on = false;
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        bool made = task_make(name, exe_path(), (L"--probe look \"" + file + L"\"").c_str());
        bool there = task_there(name, has, on);
        say(utf8(fmt(L"made %d there %d on %d same %d", made, there, on, lower(has) == lower(exe_path()))));
        if (auto f = tasks_root()) {
            ComPtr<IRegisteredTask> t;
            ComPtr<IRunningTask> r;
            VARIANT v{};
            if (SUCCEEDED(f->GetTask(Bs(name), &t))) say(SUCCEEDED(t->Run(v, &r)) ? "started" : "not started");
        }
        Sleep(6000), task_drop(name), say(task_there(name, has, on) ? "STILL THERE" : "gone");
        return 0;
    }
    if (how == L"look") {
        BOOL in = FALSE;
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION j{};
        IsProcessInJob(GetCurrentProcess(), nullptr, &in);
        BOOL q = QueryInformationJobObject(nullptr, JobObjectExtendedLimitInformation, &j, sizeof j, nullptr);
        DWORD mem = 0;
        MEMORY_PRIORITY_INFORMATION mp{};
        GetProcessInformation(GetCurrentProcess(), ProcessMemoryPriority, &mp, sizeof mp), mem = mp.MemoryPriority;
        say(utf8(fmt(L"started by the task: job %d asked %d flags %x priority %x memory %d", in, q, j.BasicLimitInformation.LimitFlags, GetPriorityClass(GetCurrentProcess()), mem)));
        run(exe_path(), L"--probe child \"" + file + L"\"");
        Sleep(1000);
        return 0;
    }
    Sleep(3500), say("the child lives on");
    return 0;
}
int pretend_explorer(int ms) { // for tests: windows named like those of Explorer, on a desktop where there is none. pretend.txt: what was seen
    for (const wchar_t* n : {L"Shell_TrayWnd", L"Progman", L"SHELLDLL_DefView"}) {
        WNDCLASSW c{};
        c.lpfnWndProc = DefWindowProcW, c.hInstance = GetModuleHandleW(nullptr), c.lpszClassName = n;
        RegisterClassW(&c);
    }
    Sleep(ms);
    HWND bar = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"Shell_TrayWnd", L"", WS_POPUP | WS_VISIBLE, 0, 1032, 1920, 48, nullptr, nullptr, nullptr, nullptr), desk = nullptr;
    wstring log = fmt(L"bar %d", IsWindowVisible(bar));
    Sleep(400); // busy
    ULONGLONG from = GetTickCount64(), hid = 0, back = 0;
    for (bool told = false; GetTickCount64() - from < 9000;) {
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
        ULONGLONG n = GetTickCount64() - from;
        if (!hid && !IsWindowVisible(bar)) hid = n + 1, log += fmt(L"\nhidden after %d ms", (int)n);
        if (back && back != 1 && !IsWindowVisible(bar)) log += fmt(L"\nand hidden again after %d ms", (int)(n - back)), back = 1;
        if (n > 900 && !desk) desk = CreateWindowExW(0, L"Progman", L"", WS_POPUP | WS_VISIBLE, 0, 0, 1920, 1080, nullptr, nullptr, nullptr, nullptr), CreateWindowExW(0, L"SHELLDLL_DefView", L"", WS_CHILD | WS_VISIBLE, 0, 0, 1920, 1080, desk, nullptr, nullptr, nullptr);
        if (n > 1200 && !told) told = true, SendNotifyMessageW(HWND_BROADCAST, RegisterWindowMessageW(L"TaskbarCreated"), 0, 0);
        if (n > 2500 && !back) back = n, ShowWindow(bar, SW_SHOWNA), log += L"\nshown once more";
        Sleep(5);
    }
    write_file(data_dir() + L"\\pretend.txt", utf8(log + fmt(L"\nat the end it is %s\n", IsWindowVisible(bar) ? L"THERE" : L"hidden")));
    return 0;
}
#endif
