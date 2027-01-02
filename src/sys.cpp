// What the PC says about itself: load, sound, screens, time, clipboard. Sound tells us when it
// changes; nothing here asks more often than once in two seconds.
#include "core.h"
#include <ws2ipdef.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <audiopolicy.h>
#include <functiondiscoverykeys_devpkey.h>
#include <physicalmonitorenumerationapi.h>
#include <highlevelmonitorconfigurationapi.h>
#include <lowlevelmonitorconfigurationapi.h>
#include <powrprof.h>
#include <mutex>

Stats stats;
Sound sound;
Timer_ timer_;
vector<Todo> todos;
vector<Clip> clips;
wstring lang_now;

// ---------------------------------------------------------------- load
static void nvidia(bool on) { // the driver's own library, only while something shows it: it holds 20 MB
    static int unused = 0;
    using Init = int (*)();
    using Get = int (*)(unsigned, void**);
    using Util = int (*)(void*, unsigned*);
    using Temp = int (*)(void*, int, unsigned*);
    using Mem = int (*)(void*, unsigned long long*);
    static HMODULE lib = nullptr;
    static void* dev = nullptr;
    static bool missing = false;
    if (!on) {
        if (!lib || ++unused < 3) return;
        if (auto end = (Init)GetProcAddress(lib, "nvmlShutdown"); end && dev) end();
        FreeLibrary(lib), lib = nullptr, dev = nullptr;
        return;
    }
    unused = 0;
    if (missing) return;
    if (!lib) {
        if (missing = !(lib = LoadLibraryExW(L"nvml.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)); missing) return;
        auto init = (Init)GetProcAddress(lib, "nvmlInit_v2");
        auto get = (Get)GetProcAddress(lib, "nvmlDeviceGetHandleByIndex_v2");
        if (init && get && init() == 0) get(0, &dev);
    }
    if (!dev) return;
    unsigned u[2]{}, t = 0;
    unsigned long long m[3]{};
    if (auto f = (Util)GetProcAddress(lib, "nvmlDeviceGetUtilizationRates"); f && f(dev, u) == 0) stats.gpu = u[0] / 100.f;
    if (auto f = (Temp)GetProcAddress(lib, "nvmlDeviceGetTemperature"); f && f(dev, 0, &t) == 0) stats.gpu_temp = (float)t;
    if (auto f = (Mem)GetProcAddress(lib, "nvmlDeviceGetMemoryInfo"); f && f(dev, m) == 0 && m[0]) stats.vram = (float)((double)m[2] / m[0]);
}
void stats_tick(bool gpu) {
    static ULONGLONG idle0, busy0, when, disks_at;
    static double down0, up0;
    FILETIME i, k, u;
    auto n = [](FILETIME f) { return (ULONGLONG)f.dwHighDateTime << 32 | f.dwLowDateTime; };
    ULONGLONG now = GetTickCount64();
    if (GetSystemTimes(&i, &k, &u)) {
        ULONGLONG id_ = n(i), all = n(k) + n(u);
        if (busy0 && all > busy0) stats.cpu = std::clamp(1 - (float)(id_ - idle0) / (all - busy0), 0.f, 1.f);
        idle0 = id_, busy0 = all;
        std::copy(stats.hist + 1, stats.hist + 36, stats.hist);
        stats.hist[35] = stats.cpu;
    }
    MEMORYSTATUSEX m{sizeof m};
    GlobalMemoryStatusEx(&m);
    stats.ram_total = (double)m.ullTotalPhys, stats.ram_used = (double)(m.ullTotalPhys - m.ullAvailPhys);
    stats.ram = (float)(stats.ram_used / stats.ram_total);
    MIB_IF_TABLE2* t = nullptr;
    if (GetIfTable2(&t) == NO_ERROR) {
        double d = 0, up = 0;
        for (ULONG a = 0; a < t->NumEntries; ++a) {
            auto& r = t->Table[a];
            if (r.OperStatus == IfOperStatusUp && r.InterfaceAndOperStatusFlags.HardwareInterface && !r.InterfaceAndOperStatusFlags.FilterInterface) d += r.InOctets, up += r.OutOctets;
        }
        FreeMibTable(t);
        if (when && now > when) stats.down = std::max(0., (d - down0) * 1000 / (now - when)), stats.up = std::max(0., (up - up0) * 1000 / (now - when));
        down0 = d, up0 = up, when = now;
    }
    if (!disks_at || now - disks_at > 30000) {
        disks_at = now;
        stats.disks.clear();
        DWORD bits = GetLogicalDrives();
        for (wchar_t c = L'A'; c <= L'Z'; ++c) {
            wchar_t root[] = {c, L':', L'\\', 0};
            ULARGE_INTEGER f, a;
            if ((bits >> (c - L'A') & 1) && GetDriveTypeW(root) == DRIVE_FIXED && GetDiskFreeSpaceExW(root, &f, &a, nullptr) && a.QuadPart > (1ull << 30)) stats.disks.push_back({c, (double)f.QuadPart, (double)a.QuadPart});
        }
    }
    nvidia(gpu);
}

// ---------------------------------------------------------------- sound
static ComPtr<IMMDeviceEnumerator> mm;
static ComPtr<IAudioEndpointVolume> vol;
static void sound_open();

struct SoundEvents : IAudioEndpointVolumeCallback, IMMNotificationClient {
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID i, void** o) override {
        if (i == __uuidof(IAudioEndpointVolumeCallback) || i == __uuidof(IUnknown)) *o = (IAudioEndpointVolumeCallback*)this;
        else if (i == __uuidof(IMMNotificationClient)) *o = (IMMNotificationClient*)this;
        else return *o = nullptr, E_NOINTERFACE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnNotify(PAUDIO_VOLUME_NOTIFICATION_DATA d) override {
        float v = d->fMasterVolume;
        bool m = d->bMuted;
        ui([=] {
            bool said = std::abs(v - sound.vol) > .001f || m != sound.mute;
            sound.vol = v, sound.mute = m;
            if (said) island_say(0), shell_update(), panels_touch();
        });
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow f, ERole r, LPCWSTR) override {
        if (f == eRender && r == eMultimedia) ui([] { sound_open(), shell_update(), panels_touch(); });
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR d, DWORD st) override {
        if (d) ui([d = wstring(d), st] { sound_open(), outs_event(d, st == DEVICE_STATE_ACTIVE), panels_touch(); });
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }
} static sound_events;

static wstring dev_name(IMMDevice* d) {
    ComPtr<IPropertyStore> p;
    PROPVARIANT v;
    PropVariantInit(&v);
    wstring o;
    if (SUCCEEDED(d->OpenPropertyStore(STGM_READ, &p)) && SUCCEEDED(p->GetValue(PKEY_Device_FriendlyName, &v)) && v.vt == VT_LPWSTR) o = v.pwszVal;
    PropVariantClear(&v);
    return o;
}
static void sound_open() {
    if (vol) vol->UnregisterControlChangeNotify(&sound_events), vol.Reset();
    ComPtr<IMMDevice> d;
    ComPtr<IMMDeviceCollection> all;
    sound.outs.clear(), sound.name.clear();
    if (!mm) return;
    if (SUCCEEDED(mm->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &all))) {
        UINT n = 0;
        all->GetCount(&n);
        for (UINT i = 0; i < n; ++i) {
            ComPtr<IMMDevice> x;
            PWSTR w = nullptr;
            if (SUCCEEDED(all->Item(i, &x)) && SUCCEEDED(x->GetId(&w))) sound.outs.push_back({w, dev_name(x.Get())});
            CoTaskMemFree(w);
        }
    }
    if (FAILED(mm->GetDefaultAudioEndpoint(eRender, eMultimedia, &d))) return;
    PWSTR w = nullptr;
    if (SUCCEEDED(d->GetId(&w))) sound.dev = w;
    CoTaskMemFree(w);
    sound.name = dev_name(d.Get());
    if (SUCCEEDED(d->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, (void**)vol.GetAddressOf()))) {
        BOOL m = FALSE;
        vol->GetMasterVolumeLevelScalar(&sound.vol), vol->GetMute(&m);
        sound.mute = m;
        vol->RegisterControlChangeNotify(&sound_events);
    }
}
void set_volume(float v) {
    if (!vol) return;
    sound.vol = v;
    vol->SetMasterVolumeLevelScalar(v, nullptr);
    if (sound.mute && v > 0) vol->SetMute(FALSE, nullptr);
}
void set_mute(bool m) { if (vol) vol->SetMute(m, nullptr); }

// ---------------------------------------------------------------- the volume of each program
vector<AppVol> vols;
bool vols_wanted = false;
static vector<vector<ComPtr<ISimpleAudioVolume>>> vol_sets; // one program can have several sounds
void vols_drop() { if (!vols_wanted && !panel_is(L"quick")) vols.clear(), vol_sets.clear(); }
void vols_read() { // only while quick settings are open
    if (demo) return;
    bg([] {
        vector<AppVol> v;
        vector<vector<ComPtr<ISimpleAudioVolume>>> of;
        ComPtr<IMMDeviceEnumerator> en;
        ComPtr<IMMDeviceCollection> all;
        UINT n = 0;
        if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&en))) && SUCCEEDED(en->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &all))) all->GetCount(&n);
        for (UINT i = 0; i < n; ++i) {
            ComPtr<IMMDevice> d;
            ComPtr<IAudioSessionManager2> m;
            ComPtr<IAudioSessionEnumerator> e;
            int k = 0;
            if (FAILED(all->Item(i, &d)) || FAILED(d->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, (void**)m.GetAddressOf())) || FAILED(m->GetSessionEnumerator(&e))) continue;
            e->GetCount(&k);
            for (int j = 0; j < k; ++j) {
                ComPtr<IAudioSessionControl> c;
                ComPtr<IAudioSessionControl2> c2;
                ComPtr<ISimpleAudioVolume> s;
                AudioSessionState st;
                DWORD pid = 0;
                if (FAILED(e->GetSession(j, &c)) || FAILED(c.As(&c2)) || FAILED(c.As(&s)) || FAILED(c->GetState(&st)) || st == AudioSessionStateExpired) continue;
                if (c2->IsSystemSoundsSession() == S_OK || FAILED(c2->GetProcessId(&pid)) || !pid) continue;
                wchar_t p[MAX_PATH * 2]{};
                DWORD len = _countof(p);
                if (HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) QueryFullProcessImageNameW(h, 0, p, &len), CloseHandle(h);
                if (!p[0]) continue;
                auto at = std::find_if(v.begin(), v.end(), [&](auto& x) { return x.path == p; });
                if (at == v.end()) {
                    AppVol a;
                    BOOL q = FALSE;
                    a.path = p, s->GetMasterVolume(&a.vol), s->GetMute(&q), a.mute = q;
                    v.push_back(a), of.push_back({}), at = v.end() - 1;
                }
                of[at - v.begin()].push_back(s), at->on |= st == AudioSessionStateActive;
            }
        }
        ui([v, of]() mutable {
            if (!vols_wanted && !panel_is(L"quick")) return;
            for (auto& a : v) a.name = app_name(Win{nullptr, L"", lower(a.path), a.path});
            for (size_t i = v.size(); i-- > 0 && v.size() > 6;) if (!v[i].on) v.erase(v.begin() + i), of.erase(of.begin() + i); // the silent ones go first
            if (v.size() > 6) v.resize(6), of.resize(6);
            vols = std::move(v), vol_sets = std::move(of), panels_touch(), island_touch();
        });
    });
}
void vol_set(size_t i, float x) {
    if (i >= vols.size()) return;
    vols[i].vol = x;
    for (auto& s : vol_sets[i]) s->SetMasterVolume(x, nullptr);
    if (vols[i].mute && x > 0) vol_mute(i, false);
}
void vol_mute(size_t i, bool m) {
    if (i >= vols.size()) return;
    vols[i].mute = m;
    for (auto& s : vol_sets[i]) s->SetMute(m, nullptr);
}
int vol_of(const wstring& app) { // players sign with an id ("SpotifyAB.SpotifyMusic_...!Spotify", "Chrome"), the sound belongs to a file
    static std::map<wstring, wstring> names;
    auto [n, isnew] = names.try_emplace(app);
    wstring a = lower(app);
    if (isnew) n->second = lower(app_name(Win{nullptr, L"", a, app}));
    for (size_t i = 0; i < vols.size(); ++i) {
        wstring e = lower(vols[i].path);
        e = e.substr(e.find_last_of(L'\\') + 1), e = e.substr(0, e.find_last_of(L'.'));
        if ((e.size() > 2 && a.find(e) != wstring::npos) || (!n->second.empty() && lower(vols[i].name) == n->second)) return (int)i;
    }
    return -1;
}

// Windows has no official call to choose the output. This one is what its own settings use.
struct __declspec(uuid("f8679f50-850a-41cf-9c72-430f290290c8")) IPolicyConfig : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE a() = 0; virtual HRESULT STDMETHODCALLTYPE b() = 0; virtual HRESULT STDMETHODCALLTYPE c() = 0;
    virtual HRESULT STDMETHODCALLTYPE d() = 0; virtual HRESULT STDMETHODCALLTYPE e() = 0; virtual HRESULT STDMETHODCALLTYPE f() = 0;
    virtual HRESULT STDMETHODCALLTYPE g() = 0; virtual HRESULT STDMETHODCALLTYPE h() = 0; virtual HRESULT STDMETHODCALLTYPE i() = 0;
    virtual HRESULT STDMETHODCALLTYPE j() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(PCWSTR, ERole) = 0;
};
void set_output(const wstring& dev) {
    static const CLSID cls = {0x870af99c, 0x171d, 0x4f9e, {0xaf, 0x0d, 0xe6, 0x3d, 0xf4, 0x0c, 0x2b, 0xc9}};
    ComPtr<IPolicyConfig> p;
    if (FAILED(CoCreateInstance(cls, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&p)))) return;
    p->SetDefaultEndpoint(dev.c_str(), eConsole), p->SetDefaultEndpoint(dev.c_str(), eMultimedia), p->SetDefaultEndpoint(dev.c_str(), eCommunications);
}

// ---------------------------------------------------------------- brightness (DDC/CI, for desktop screens)
template <class F> static void each_screen(F f) {
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR m, HDC, LPRECT, LPARAM l) -> BOOL {
        DWORD n = 0;
        if (GetNumberOfPhysicalMonitorsFromHMONITOR(m, &n) && n) {
            vector<PHYSICAL_MONITOR> p(n);
            if (GetPhysicalMonitorsFromHMONITOR(m, n, p.data())) {
                for (auto& x : p) (*(F*)l)(x.hPhysicalMonitor);
                DestroyPhysicalMonitors(n, p.data());
            }
        }
        return TRUE;
    }, (LPARAM)&f);
}
static std::mutex ddc;
void brightness_get(std::function<void(float)> done) {
    bg([done] {
        std::lock_guard l(ddc);
        float v = -1;
        each_screen([&](HANDLE h) {
            DWORD lo, cur, hi;
            if (v < 0 && GetMonitorBrightness(h, &lo, &cur, &hi) && hi > lo) v = (float)(cur - lo) / (hi - lo);
        });
        ui([=] { done(v); });
    });
}
void brightness_set(float v) {
    static std::atomic<float> want;
    static std::atomic<bool> busy;
    want = v;
    if (busy.exchange(true)) return; // screens are slow: only the last wish counts
    bg([] {
        std::lock_guard l(ddc);
        float did = -1;
        while (did != want) {
            did = want;
            each_screen([&](HANDLE h) {
                DWORD lo, cur, hi;
                if (GetMonitorBrightness(h, &lo, &cur, &hi)) SetMonitorBrightness(h, lo + (DWORD)std::lround(did * (hi - lo)));
            });
        }
        busy = false;
    });
}

// ---------------------------------------------------------------- light and dark, power
static const wchar_t* themes = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";
bool dark_mode() { return reg_dw(HKEY_CURRENT_USER, themes, L"AppsUseLightTheme", 1) == 0; }
void set_dark_mode(bool on) {
    DWORD v = !on;
    RegSetKeyValueW(HKEY_CURRENT_USER, themes, L"AppsUseLightTheme", REG_DWORD, &v, 4);
    RegSetKeyValueW(HKEY_CURRENT_USER, themes, L"SystemUsesLightTheme", REG_DWORD, &v, 4);
    bg([] { SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"ImmersiveColorSet", SMTO_ABORTIFHUNG, 500, nullptr); });
}
void power(int what) {
    if (only_said(fmt(L"power %d", what))) return; // a test must never end the work of somebody
    if (what == 0) { LockWorkStation(); return; }
    if (what == 1) { bg([] { SetSuspendState(FALSE, FALSE, FALSE); }); return; }
    HANDLE t;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &t)) {
        TOKEN_PRIVILEGES p{1};
        LookupPrivilegeValueW(nullptr, SE_SHUTDOWN_NAME, &p.Privileges[0].Luid);
        p.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
        AdjustTokenPrivileges(t, FALSE, &p, 0, nullptr, nullptr);
        CloseHandle(t);
    }
    UINT f = what == 2 ? EWX_REBOOT | EWX_RESTARTAPPS : what == 3 ? EWX_SHUTDOWN | EWX_POWEROFF | EWX_HYBRID_SHUTDOWN : EWX_LOGOFF;
    ExitWindowsEx(f, SHTDN_REASON_FLAG_PLANNED);
}

// ---------------------------------------------------------------- time
static const wchar_t* loc() { return ar ? L"ar-JO" : L"en-GB"; }
static wstring time_of(const SYSTEMTIME* t, bool sec) {
    wchar_t b[64];
    wstring f = cfg.s("general.clock", L"auto");
    DWORD fl = sec ? 0 : TIME_NOSECONDS;
    if (f == L"24") GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, 0, t, sec ? L"HH:mm:ss" : L"HH:mm", b, 64);
    else if (f == L"12") GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, 0, t, sec ? L"h:mm:ss" : L"h:mm", b, 64);
    else GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, fl | TIME_NOTIMEMARKER, t, nullptr, b, 64);
    return trim(b);
}
wstring time_text(bool sec) { return demo ? sec ? L"9:41:07" : L"9:41" : time_of(nullptr, sec); }
wstring clock_text(int m) {
    m = (m % 1440 + 1440) % 1440;
    if (demo) return fmt(L"%d:%02d", m / 60 > 12 ? m / 60 - 12 : m / 60, m % 60);
    SYSTEMTIME t{2027, 1, 0, 1, (WORD)(m / 60), (WORD)(m % 60)};
    return time_of(&t, false);
}
wstring date_text(const wchar_t* f) {
    wchar_t b[128];
    SYSTEMTIME d{2027, 1, 0, 14, 9, 41};
    GetDateFormatEx(loc(), 0, demo ? &d : nullptr, f, b, 128, nullptr);
    return b;
}
wstring mmss(double s) {
    int n = (int)std::ceil(s - .001);
    return n >= 3600 ? fmt(L"%d:%02d:%02d", n / 3600, n / 60 % 60, n % 60) : fmt(L"%d:%02d", n / 60, n % 60);
}
void timer_start(double sec, bool focus) {
    timer_ = {sec > 0, false, focus, sec, sec, GetTickCount64()};
    shell_update(), panels_touch();
}

// ---------------------------------------------------------------- to-dos
static void todos_load() {
    todos.clear();
    for (auto& l : split(wide(read_file(data_dir() + L"\\todo.txt")), L'\n')) {
        wstring t = trim(l);
        if (t.size() > 2) todos.push_back({t.substr(2), t[0] == L'x'});
    }
}
void todos_save() {
    if (demo) return;
    string o;
    for (auto& t : todos) o += (t.done ? "x " : "- ") + utf8(t.t) + "\n";
    write_file(data_dir() + L"\\todo.txt", o);
}

// ---------------------------------------------------------------- clipboard: in memory only, never on disk
bool twist_busy();
void clip_changed() {
    if (twist_busy() || line_busy()) return;
    line_copied();
    if (!cfg.b("clip.on", true) || !OpenClipboard(host)) return;
    // Password managers mark what nobody should remember.
    static UINT no1 = RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing"), no2 = RegisterClipboardFormatW(L"Clipboard Viewer Ignore"),
                may = RegisterClipboardFormatW(L"CanIncludeInClipboardHistory");
    bool secret = IsClipboardFormatAvailable(no1) || IsClipboardFormatAvailable(no2);
    if (HANDLE h = GetClipboardData(may)) {
        if (auto* p = (DWORD*)GlobalLock(h)) secret |= *p == 0, GlobalUnlock(h);
    }
    wstring t;
    if (!secret) {
        if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
            if (auto* p = (const wchar_t*)GlobalLock(h)) t.assign(p, wcsnlen(p, std::min<size_t>(GlobalSize(h) / 2, 20000))), GlobalUnlock(h);
        }
    }
    bool picture = !secret && trim(t).empty() && GetClipboardOwner() != host && !IsClipboardFormatAvailable(CF_HDROP) && float_clip_there();
    CloseClipboard();
    if (picture && !line_on()) isle_copied_picture();
    if (trim(t).empty()) return;
    bool more = !line_on() && isle_copied(t);
    bool pin_ = false;
    for (size_t i = 0; i < clips.size(); ++i)
        if (clips[i].t == t) { pin_ = clips[i].pinned; clips.erase(clips.begin() + i); break; }
    clips.insert(clips.begin(), {t, pin_, GetTickCount64()});
    size_t max_ = (size_t)cfg.f("clip.max", 25);
    for (size_t i = clips.size(); i-- > 0 && clips.size() > max_;)
        if (!clips[i].pinned) clips.erase(clips.begin() + i);
    if ((more || cfg.b("island.copy", true)) && !line_on()) island_say(4);
    panels_touch();
}
void clip_use(const wstring& t, bool paste) {
    if (!OpenClipboard(host)) return;
    EmptyClipboard();
    if (HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, (t.size() + 1) * 2)) {
        memcpy(GlobalLock(g), t.c_str(), (t.size() + 1) * 2);
        GlobalUnlock(g);
        SetClipboardData(CF_UNICODETEXT, g);
    }
    CloseClipboard();
    if (paste && fg) {
        activate(fg);
        SetTimer(host, 77, 120, [](HWND h, UINT, UINT_PTR i, DWORD) { KillTimer(h, i); send_keys({VK_CONTROL, 'V'}); });
    }
}

// ---------------------------------------------------------------- is a game or film in front?
enum { FIT_NO, FIT_MOVE, FIT_STRETCH };
// A game without a frame often asks for the corner of the screen in the coordinates that Windows counts from the end of the
// bar. It then stands as far down as the bar is high: its lower edge is cut off, and it does not look like full screen. Others
// ask how much room is free when they start, and take only that. bare: no frame of any kind. game: one that is known as such,
// with others only the first and quite certain case counts.
static int unfit(const RECT& r, const RECT& mon, const RECT& work, bool bare, bool game) {
    if (!bare) return FIT_NO;
    auto near_ = [](long a, long b) { return std::abs(a - b) <= 2; };
    long dx = r.left - mon.left, dy = r.top - mon.top, wx = work.left - mon.left, wy = work.top - mon.top, w = r.right - r.left, h = r.bottom - r.top;
    bool full = near_(w, mon.right - mon.left) && near_(h, mon.bottom - mon.top), off = std::abs(dx) > 2 || std::abs(dy) > 2;
    if (full && off && near_(dx, wx) && near_(dy, wy)) return FIT_MOVE;
    if (!game) return FIT_NO;
    if (full && off) return FIT_MOVE;
    bool less = !near_(work.right - work.left, mon.right - mon.left) || !near_(work.bottom - work.top, mon.bottom - mon.top);
    if (less && near_(w, work.right - work.left) && near_(h, work.bottom - work.top) && ((near_(dx, wx) && near_(dy, wy)) || !off)) return FIT_STRETCH;
    return FIT_NO;
}
static bool bare_(HWND f) {
    if (!(GetWindowLongW(f, GWL_STYLE) & (WS_CAPTION | WS_THICKFRAME))) return true; // WS_CAPTION is WS_BORDER and WS_DLGFRAME
    RECT r{}, c{}; // some keep the style and draw over the frame
    return GetWindowRect(f, &r) && GetClientRect(f, &c) && !IsZoomed(f) && c.right == r.right - r.left && c.bottom == r.bottom - r.top;
}
static bool known_game(HWND f) { // asked many times a second: the answer is kept
    static HWND of = nullptr;
    static ULONGLONG at = 0;
    static bool yes = false;
    if (ULONGLONG now = GetTickCount64(); f != of || now - at > 20000) of = f, at = now, yes = is_game(lower(window_path(f)));
    return yes;
}
static int unfit(HWND f, const RECT& r, const MONITORINFO& mi) {
    bool plain = !(GetWindowLongW(f, GWL_STYLE) & (WS_CAPTION | WS_THICKFRAME));
    if (int k = unfit(r, mi.rcMonitor, mi.rcWork, plain, false)) return k;
    int k = cfg.b("bar.games", true) ? unfit(r, mi.rcMonitor, mi.rcWork, plain || bare_(f), true) : FIT_NO;
    return k && known_game(f) ? k : FIT_NO; // who it is, is asked last
}
static HWND front_window() {
#ifdef BARQ_PROF
    if (test_front) return test_front;
#endif
    return GetForegroundWindow();
}
bool full_screen(HMONITOR m) {
    HWND f = front_window();
    if (!f || MonitorFromWindow(f, MONITOR_DEFAULTTONEAREST) != m || !IsWindowVisible(f)) return false;
    wchar_t c[64]{};
    GetClassNameW(f, c, 64);
    if (!wcscmp(c, L"Progman") || !wcscmp(c, L"WorkerW") || !wcsncmp(c, L"Barq", 4) || !wcscmp(c, L"Shell_TrayWnd") || !wcscmp(c, L"XamlExplorerHostIslandWindow") || !wcscmp(c, L"Windows.UI.Core.CoreWindow") || !wcscmp(c, L"ForegroundStaging")) return false;
    RECT r;
    MONITORINFO mi{sizeof mi};
    GetWindowRect(f, &r), GetMonitorInfoW(m, &mi);
    if (IsZoomed(f) && (GetWindowLongW(f, GWL_STYLE) & WS_CAPTION) == WS_CAPTION) return false;
    if (unfit(f, r, mi)) return true;
    return r.left <= mi.rcMonitor.left && r.top <= mi.rcMonitor.top && r.right >= mi.rcMonitor.right && r.bottom >= mi.rcMonitor.bottom;
}
// What a game did with its window, for the day something still looks wrong: the last lines stay in one small file on this PC.
static void fit_note(HWND f, const RECT& r, const MONITORINFO& mi, const wchar_t* what) {
    static vector<wstring> said;
    static wstring last;
    static ULONGLONG at = 0;
    wstring path = lower(window_path(f)), l = path.substr(path.find_last_of(L'\\') + 1) + fmt(L" %ld,%ld %ldx%ld style %lx screen %ld,%ld %ldx%ld free %ld,%ld %ldx%ld %s", r.left, r.top, r.right - r.left, r.bottom - r.top, GetWindowLongW(f, GWL_STYLE), mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, mi.rcWork.left, mi.rcWork.top, mi.rcWork.right - mi.rcWork.left, mi.rcWork.bottom - mi.rcWork.top, what);
    if (demo || l == last) return;
    last = l;
    if (said.size() >= 60) said.erase(said.begin());
    SYSTEMTIME t;
    GetLocalTime(&t), said.push_back(fmt(L"%02d-%02d %02d:%02d:%02d ", t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond) + l);
    if (ULONGLONG now = GetTickCount64(); now - at > 2000 || !at) at = now; // one that changes all the time is not written each time
    else return;
    wstring o;
    for (auto& s : said) o += s + L"\n";
    write_file(data_dir() + L"\\fit.txt", utf8(o));
}
void game_fit() { // once a second, and when another window comes to the front
    static HWND last = nullptr;
    static int tries = 0, all = 0;
    static ULONGLONG since = 0;
    static bool was = false;
    HWND f = front_window();
    HMONITOR m = f ? MonitorFromWindow(f, MONITOR_DEFAULTTONEAREST) : nullptr;
    bool full = m && full_screen(m);
    if (f != last) last = f, tries = all = 0, was = full, shell_full_screen();
    else if (full != was) was = full, shell_full_screen(); // the game itself changed from a window to the whole screen
    if (!f || demo || !cfg.b("bar.games", true) || IsHungAppWindow(f)) return;
    RECT r;
    MONITORINFO mi{sizeof mi};
    if (!GetWindowRect(f, &r) || !GetMonitorInfoW(m, &mi)) return;
    int k = full ? unfit(f, r, mi) : FIT_NO;
    if (!k) { if (!IsIconic(f) && known_game(f)) fit_note(f, r, mi, full ? L"fills it" : L"as it wants"); return; }
    ULONGLONG now = GetTickCount64();
    if (now - since > 12000) tries = 0; // while it starts it may put itself back a few times
    if (tries >= 4 || all >= 24) return fit_note(f, r, mi, L"left alone"); // it wants to be there: no tug of war
    ++tries, ++all, since = now;
    fit_note(f, r, mi, k == FIT_MOVE ? L"to the corner" : L"made larger");
    SetWindowPos(f, nullptr, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, (k == FIT_MOVE ? SWP_NOSIZE : 0) | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_ASYNCWINDOWPOS);
}
bool selftest_fit() {
    const RECT mon{0, 0, 1920, 1080}, work{0, 43, 1920, 1080}, left{-1440, 119, 0, 1019}, lwork{-1440, 162, 0, 1019};
    auto is = [&](RECT r, const RECT& m, const RECT& w, bool bare, bool game, int k) { return unfit(r, m, w, bare, game) == k; };
    bool ok = true;
    for (bool g : {false, true}) {
        ok &= is({0, 43, 1920, 1123}, mon, work, true, g, FIT_MOVE) && is({-1440, 162, 0, 1062}, left, lwork, true, g, FIT_MOVE); // on the main screen and at its side
        ok &= is({0, 0, 1920, 1080}, mon, work, true, g, FIT_NO) && is({300, 200, 1580, 920}, mon, work, true, g, FIT_NO);      // right already, or a small window
        ok &= is({0, 43, 1920, 1123}, mon, work, false, g, FIT_NO) && is({0, 43, 1920, 1080}, mon, work, false, g, FIT_NO);     // with a frame
        ok &= is({0, 0, 1920, 1080}, mon, mon, true, g, FIT_NO);                                                                // nothing is reserved
    }
    ok &= is({0, 90, 1920, 1170}, mon, work, true, false, FIT_NO) && is({0, 43, 1920, 1080}, mon, work, true, false, FIT_NO);   // a program that is no game may stand there
    ok &= is({0, 21, 1920, 1101}, mon, work, true, true, FIT_MOVE) && is({0, -43, 1920, 1037}, mon, work, true, true, FIT_MOVE); // of full size, but not in the corner
    ok &= is({0, 43, 1920, 1080}, mon, work, true, true, FIT_STRETCH) && is({0, 0, 1920, 1037}, mon, work, true, true, FIT_STRETCH) && is({-1440, 162, 0, 1019}, left, lwork, true, true, FIT_STRETCH); // it took only the free room
    ok &= is({0, 20, 1920, 1057}, mon, work, true, true, FIT_NO) && is({0, 0, 1600, 900}, mon, work, true, true, FIT_NO);
    return ok;
}

void sys_init() {
    CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&mm));
    if (mm) mm->RegisterEndpointNotificationCallback(&sound_events);
    sound_open();
    todos_load(), layouts_load();
    stats_tick(false);
}
