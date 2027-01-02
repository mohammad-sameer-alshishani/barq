// Open windows, pinned programs, installed programs and their icons.
#include "core.h"
#include <appmodel.h>
#include <mutex>
#include <propkey.h>
#include <propvarutil.h>
#include <shobjidl.h>
#include <thread>

vector<Win> wins;
vector<App> all_apps, pins;
unsigned apps_gen = 1;
HWND fg = nullptr;

static bool is_path(const wstring& t) { return t.size() > 2 && t[1] == L':'; }
static wstring stem(const wstring& p) {
    size_t a = p.find_last_of(L'\\') + 1, b = p.find_last_of(L'.');
    return p.substr(a, b != wstring::npos && b > a ? b - a : wstring::npos);
}

// What makes two things the same program. Some install every version into a folder of its own
// (Discord\app-1.0.9\Discord.exe) and are started by Discord\Update.exe --processStart Discord.exe.
wstring app_key(const wstring& path, const wstring& args) {
    wstring p = lower(path), a = lower(args);
    if (size_t v = p.find(L"\\app-"); v != wstring::npos && v + 5 < p.size() && iswdigit(p[v + 5]))
        if (size_t e = p.find(L'\\', v + 1); e != wstring::npos) return p.substr(0, v) + p.substr(e);
    if (p.ends_with(L"\\update.exe"))
        if (size_t v = a.find(L"--processstart"); v != wstring::npos) {
            wstring x = trim(a.substr(v + 14));
            std::erase(x, L'"');
            return p.substr(0, p.size() - 10) + x.substr(0, x.find(L' '));
        }
    return p;
}

// ---------------------------------------------------------------- windows
static wstring window_id(HWND h) { // the AppUserModelID, if the window has one
    ComPtr<IPropertyStore> p;
    PROPVARIANT v;
    PropVariantInit(&v);
    wstring o;
    if (SUCCEEDED(SHGetPropertyStoreForWindow(h, IID_PPV_ARGS(&p))) && SUCCEEDED(p->GetValue(PKEY_AppUserModel_ID, &v)) && v.vt == VT_LPWSTR) o = v.pwszVal;
    PropVariantClear(&v);
    return o;
}
wstring window_name_id(HWND h) { return window_id(h); }
static wstring window_exe(HWND h, wstring& store) { // store: the id of a program from a package
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    wchar_t b[MAX_PATH * 2]{}, id_[256]{};
    DWORD n = _countof(b);
    UINT32 k = _countof(id_);
    if (HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
        QueryFullProcessImageNameW(p, 0, b, &n);
        if (!GetApplicationUserModelId(p, &k, id_)) store = id_;
        CloseHandle(p);
    }
    return b;
}
wstring window_path(HWND h) { wstring s; return h ? window_exe(h, s) : s; }
static bool wanted(HWND h) {
    if (!IsWindowVisible(h)) return false;
    LONG ex = GetWindowLongW(h, GWL_EXSTYLE);
    if (ex & WS_EX_TOOLWINDOW) return false;
    if (!(ex & WS_EX_APPWINDOW) && (GetWindow(h, GW_OWNER) || (ex & WS_EX_NOACTIVATE))) return false;
    DWORD hidden = 0;
    DwmGetWindowAttribute(h, DWMWA_CLOAKED, &hidden, sizeof hidden);
    if (hidden || !GetWindowTextLengthW(h)) return false;
    DWORD pid;
    GetWindowThreadProcessId(h, &pid);
    return pid != GetCurrentProcessId();
}
bool wins_refresh() {
    if (demo) return false;
    vector<HWND> now;
    EnumWindows([](HWND h, LPARAM l) -> BOOL { if (wanted(h)) ((vector<HWND>*)l)->push_back(h); return TRUE; }, (LPARAM)&now);
    vector<Win> next;
    bool changed = false;
    for (auto& w : wins) { // those we know keep their place
        if (std::find(now.begin(), now.end(), w.h) == now.end()) { changed = true; continue; }
        wchar_t t[256]{};
        GetWindowTextW(w.h, t, 256);
        Win n = w;
        n.title = t, n.min = IsIconic(w.h);
        if (!n.min) n.mon = MonitorFromWindow(w.h, MONITOR_DEFAULTTONEAREST);
        if (n.h == GetForegroundWindow()) n.flash = false;
        changed |= n.title != w.title || n.min != w.min || n.mon != w.mon || n.flash != w.flash;
        next.push_back(n);
    }
    for (HWND h : now) {
        if (std::any_of(next.begin(), next.end(), [&](auto& w) { return w.h == h; })) continue;
        wchar_t t[256]{};
        GetWindowTextW(h, t, 256);
        wstring store;
        Win w{h, t, L"", window_exe(h, store), MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), (bool)IsIconic(h), false};
        wstring who = window_id(h), p = lower(w.path);
        if (who.empty()) who = store;
        // Store apps and installed web apps go by their id, everything else by its file.
        bool by_id = !who.empty() && (p.ends_with(L"applicationframehost.exe") || p.find(L"\\windowsapps\\") != wstring::npos || who.find(L"_crx_") != wstring::npos || p.empty());
        w.key = by_id ? lower(who) : app_key(p);
        if (by_id) w.path = who;
        if (w.key.empty()) continue;
        next.push_back(w), changed = true;
    }
    wins = std::move(next);
    HWND f = GetForegroundWindow();
    DWORD pid = 0;
    GetWindowThreadProcessId(f, &pid);
    if (pid != GetCurrentProcessId()) {
        HWND top = GetAncestor(f, GA_ROOTOWNER), was = fg;
        fg = nullptr;
        for (auto& w : wins) if (w.h == f || w.h == top) fg = w.h;
        changed |= was != fg;
    }
    if (fg && IsIconic(fg)) fg = nullptr, changed = true; // put away, and Windows brought nothing else to the front
    return changed;
}
// A window that was maximised when it was put away loses that when it is told twice to come back. So it is told once what it was,
// and only looked after until it stands there: SwitchToThisWindow would tell it a second time.
static struct { HWND h = nullptr, before = nullptr; bool big = false; int n = 0; } back;
static void CALLBACK back_look(HWND t, UINT, UINT_PTR id_, DWORD) {
    bool there = back.h && IsWindow(back.h);
    if (there && IsIconic(back.h) && ++back.n < 12) return; // it is slow
    KillTimer(t, id_);
    if (!there) return;
    HWND h = back.h, f = GetForegroundWindow();
    back.h = nullptr;
    if (IsIconic(h)) return SwitchToThisWindow(h, TRUE);
    if (back.big && !IsZoomed(h)) ShowWindowAsync(h, SW_SHOWMAXIMIZED);
    if (f != h && (!f || f == back.before)) SwitchToThisWindow(h, TRUE); // unless somebody went elsewhere meanwhile
}
void activate(HWND h) {
    const bool away = IsIconic(h);
    if (away) {
        WINDOWPLACEMENT p{sizeof p};
        back = {h, GetForegroundWindow(), GetWindowPlacement(h, &p) && p.flags & WPF_RESTORETOMAXIMIZED, 0};
        ShowWindowAsync(h, back.big ? SW_SHOWMAXIMIZED : SW_RESTORE), SetTimer(host, 460, 90, back_look);
    }
    // Windows only lets the program that got the last input change the window in front.
    INPUT none{};
    none.type = INPUT_MOUSE;
    SendInput(1, &none, sizeof none);
    SetForegroundWindow(h);
    if (!away && GetForegroundWindow() != h) SwitchToThisWindow(h, TRUE);
}
wstring app_name(const Win& w) {
    static std::unordered_map<wstring, wstring> names;
    auto& n = names[w.key];
    if (w.key.ends_with(L"\\explorer.exe")) return T(L"File Explorer", L"الملفات");
    if (!n.empty()) return n;
    if (is_path(w.path)) {
        DWORD z, len = GetFileVersionInfoSizeW(w.path.c_str(), &z);
        vector<BYTE> b(len);
        struct { WORD l, c; }* tr;
        UINT k;
        wchar_t* s;
        if (len && GetFileVersionInfoW(w.path.c_str(), 0, len, b.data()) && VerQueryValueW(b.data(), L"\\VarFileInfo\\Translation", (void**)&tr, &k) && k >= 4 &&
            VerQueryValueW(b.data(), fmt(L"\\StringFileInfo\\%04x%04x\\FileDescription", tr->l, tr->c).c_str(), (void**)&s, &k) && k > 1) n = trim(s);
        if (n.empty()) n = stem(w.path);
    } else {
        ComPtr<IShellItem> it;
        PWSTR s = nullptr;
        if (SUCCEEDED(SHCreateItemFromParsingName((L"shell:AppsFolder\\" + w.path).c_str(), nullptr, IID_PPV_ARGS(&it))) && SUCCEEDED(it->GetDisplayName(SIGDN_NORMALDISPLAY, &s))) n = s;
        CoTaskMemFree(s);
        if (n.empty()) n = w.title;
    }
    return n;
}

// ---------------------------------------------------------------- pinned programs
void pins_load() {
    pins.clear();
    if (cfg.v.count("dock.pins")) {
        for (auto& p : split(cfg.s("dock.pins"), L'|')) {
            auto f = split(p, L'>');
            if (f.size() < 2) continue;
            App a{f[0], f[1], L"", L"", lower(f[0])};
            for (size_t i = 2; i < f.size(); ++i) (f[i][0] == L'#' ? a.key : a.args) = f[i][0] == L'#' ? f[i].substr(1) : f[i];
            if (a.key.empty()) a.key = app_key(a.target, a.args);
            pins.push_back(a);
        }
        for (auto& w : cfg.list("dock.where", L"", L'|')) // kept apart, so that an older Barq still reads the list itself
            if (size_t at = w.find(L'>'); at != wstring::npos) for (auto& p : pins) if (p.key == w.substr(0, at)) p.on = w.substr(at + 1);
        return;
    }
    // The first start: what was pinned to the taskbar comes along, in the same order.
    wchar_t win[MAX_PATH];
    GetWindowsDirectoryW(win, MAX_PATH);
    auto add = [&](const wstring& n, const wstring& t, const wstring& a, const wstring& key) {
        if (pins.size() < 32 && !n.empty() && !pinned(key)) pins.push_back({n, t, a, key, lower(n)});
    };
    auto add_link = [&](const wstring& file) {
        if (file.find(L"\\Tombstones\\") != wstring::npos) return; // taken off the taskbar long ago
        ComPtr<IShellLinkW> l;
        ComPtr<IPersistFile> pf;
        ComPtr<IPropertyStore> ps;
        wchar_t t[MAX_PATH]{}, a[1024]{};
        if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&l))) || FAILED(l.As(&pf)) || FAILED(pf->Load(file.c_str(), STGM_READ))) return;
        l->GetPath(t, MAX_PATH, nullptr, 0), l->GetArguments(a, 1024);
        PROPVARIANT v;
        PropVariantInit(&v);
        wstring app;
        if (SUCCEEDED(l.As(&ps)) && SUCCEEDED(ps->GetValue(PKEY_AppUserModel_ID, &v)) && v.vt == VT_LPWSTR) app = v.pwszVal;
        PropVariantClear(&v);
        if (app.find(L"_crx_") != wstring::npos) { // a web app: only its id tells it from the browser
            ComPtr<IShellItem> there;
            bool ok = SUCCEEDED(SHCreateItemFromParsingName((L"shell:AppsFolder\\" + app).c_str(), nullptr, IID_PPV_ARGS(&there)));
            add(stem(file), ok ? app : file, L"", lower(app));
        } else if (!t[0] && lower(file).ends_with(L"\\file explorer.lnk")) add(T(L"File Explorer", L"الملفات"), wstring(win) + L"\\explorer.exe", L"", lower(wstring(win) + L"\\explorer.exe"));
        else if (PathFileExistsW(t) && !PathIsDirectoryW(t)) add(stem(file), t, a, app_key(t, a));
    };
    // The taskbar keeps its list as shell items one after the other: a byte, a length, the item.
    #define TASKBAND L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Taskband"
    DWORD n = 0;
    vector<BYTE> list;
    if (!RegGetValueW(HKEY_CURRENT_USER, TASKBAND, L"Favorites", RRF_RT_REG_BINARY, nullptr, nullptr, &n) && n < (1 << 20)) {
        list.resize(n);
        if (RegGetValueW(HKEY_CURRENT_USER, TASKBAND, L"Favorites", RRF_RT_REG_BINARY, nullptr, list.data(), &n)) n = 0;
        list.resize(n);
    }
    for (size_t at = 0; at + 7 < list.size() && list[at] != 0xff;) {
        DWORD len;
        memcpy(&len, &list[at + 1], 4);
        at += 5;
        if (len < 4 || len > list.size() - at) break;
        vector<BYTE> one(list.begin() + at, list.begin() + at + len);
        at += len;
        size_t q = 0; // the item has to end inside its own bytes
        for (USHORT cb = 0; q + 2 <= one.size(); q += cb) {
            memcpy(&cb, &one[q], 2);
            if (!cb || cb < 2) { q = cb ? one.size() : q; break; }
        }
        if (q + 2 > one.size()) continue;
        ComPtr<IShellItem> it;
        PWSTR file = nullptr, name = nullptr, id_ = nullptr;
        if (FAILED(SHCreateItemFromIDList((PCIDLIST_ABSOLUTE)one.data(), IID_PPV_ARGS(&it)))) continue;
        if (SUCCEEDED(it->GetDisplayName(SIGDN_FILESYSPATH, &file)) && file) add_link(file);
        else if (SUCCEEDED(it->GetDisplayName(SIGDN_NORMALDISPLAY, &name)) && SUCCEEDED(it->GetDisplayName(SIGDN_PARENTRELATIVEPARSING, &id_)) && wcschr(id_, L'!')) add(name, id_, L"", lower(id_));
        CoTaskMemFree(file), CoTaskMemFree(name), CoTaskMemFree(id_);
    }
    if (pins.empty()) { // an unknown format: at least the links in the folder
        add(T(L"File Explorer", L"الملفات"), wstring(win) + L"\\explorer.exe", L"", lower(wstring(win) + L"\\explorer.exe"));
        wchar_t dir[MAX_PATH];
        SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, dir);
        wstring at = wstring(dir) + L"\\Microsoft\\Internet Explorer\\Quick Launch\\User Pinned\\TaskBar\\";
        WIN32_FIND_DATAW f;
        HANDLE h = FindFirstFileW((at + L"*.lnk").c_str(), &f);
        if (h != INVALID_HANDLE_VALUE) {
            do add_link(at + f.cFileName); while (FindNextFileW(h, &f));
            FindClose(h);
        }
    }
}
void pins_save() {
    vector<wstring> v, where;
    for (auto& p : pins) {
        if (!p.on.empty()) where.push_back(p.key + L">" + p.on);
        wstring n = p.name;
        for (auto& c : n) if (c == L'>' || c == L'|') c = L' ';
        v.push_back(n + L">" + p.target + (p.args.empty() ? L"" : L">" + p.args) + L">#" + p.key);
    }
    cfg.setlist("dock.pins", v, L'|');
    if (v.empty()) cfg.set("dock.pins", wstring(L"|"));
    if (wstring o = [&] { wstring s; for (auto& w : where) s += (s.empty() ? L"" : L"|") + w; return s; }(); o != cfg.s("dock.where")) cfg.keep("dock.where", o);
}
bool pinned(const wstring& key) {
    return std::any_of(pins.begin(), pins.end(), [&](auto& p) { return p.key == key; });
}
void pin(const App& a, bool on) {
    std::erase_if(pins, [&](auto& p) { return p.key == a.key; });
    if (on) pins.push_back(a);
    pins_save();
}
static bool has_screen(const wstring& on, const wstring& m) { auto v = split(on, L','); return std::find(v.begin(), v.end(), m) != v.end(); }
bool pin_on(const wstring& on, const wstring& me, bool main, const vector<wstring>& there) { // where none of its screens is connected, the main one shows it
    if (on.empty() || has_screen(on, me)) return true;
    return main && std::none_of(there.begin(), there.end(), [&](auto& t) { return has_screen(on, t); });
}
bool pin_here(const App& a, HMONITOR m) {
    if (a.on.empty()) return true;
    vector<wstring> v;
    auto all = screens_all();
    for (HMONITOR x : all) v.push_back(mon_name(x));
    return pin_on(a.on, mon_name(m), all.empty() || all[0] == m, v);
}
void pin_only(const App& a, HMONITOR m) {
    for (auto& p : pins) if (p.key == a.key) p.on = m ? mon_name(m) : L"";
    pins_save();
}
void pin_off(const App& a, HMONITOR m) {
    auto i = std::find_if(pins.begin(), pins.end(), [&](auto& p) { return p.key == a.key; });
    if (i == pins.end()) return;
    wstring left;
    if (!i->on.empty() || cfg.b("dock.each", false)) for (HMONITOR x : screens_all()) if (x != m && pin_here(*i, x)) left += (left.empty() ? L"" : L",") + mon_name(x);
    if (left.empty()) pins.erase(i);
    else i->on = left;
    pins_save();
}
void launch(const App& a, bool admin, HMONITOR on) {
    const wchar_t* v = admin ? L"runas" : nullptr;
    if (is_path(a.target)) run(a.target, a.args, v, on);
    else if (a.target.find(L':') != wstring::npos && a.target.rfind(L"shell:", 0) != 0) run(a.target, L"", nullptr, on); // ms-settings:, https:
    else run(L"shell:AppsFolder\\" + a.target, L"", v, on);
}

// ---------------------------------------------------------------- installed programs
void apps_scan() {
    static bool busy = false;
    static ULONGLONG when = 0;
    if (busy || demo || (!all_apps.empty() && GetTickCount64() - when < 120000)) return; // now and then again: something may have been installed
    busy = true, when = GetTickCount64();
    bg([] {
        vector<App> v;
        ComPtr<IShellItem> dir;
        ComPtr<IEnumShellItems> en;
        if (SUCCEEDED(SHGetKnownFolderItem(FOLDERID_AppsFolder, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&dir))) && SUCCEEDED(dir->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&en)))) {
            ComPtr<IShellItem> it;
            while (en->Next(1, it.ReleaseAndGetAddressOf(), nullptr) == S_OK) {
                PWSTR n = nullptr, p = nullptr, t = nullptr, g = nullptr;
                ComPtr<IShellItem2> i2;
                it->GetDisplayName(SIGDN_NORMALDISPLAY, &n), it->GetDisplayName(SIGDN_PARENTRELATIVEPARSING, &p);
                if (SUCCEEDED(it.As(&i2))) i2->GetString(PKEY_Link_TargetParsingPath, &t), i2->GetString(PKEY_Link_Arguments, &g);
                if (n && p) {
                    App a;
                    a.name = n;
                    wstring tp = t ? t : L"";
                    bool exe = lower(tp).ends_with(L".exe") && is_path(tp);
                    a.target = p;                     // opens everything, arguments included
                    a.key = exe && !wcsstr(p, L"_crx_") ? app_key(tp, g ? g : L"") : lower(p), a.low = lower(a.name);
                    bool skip = a.low.find(L"uninstall") != wstring::npos || (t && (lower(tp).ends_with(L".url") || lower(tp).ends_with(L".chm") || lower(tp).ends_with(L".txt")));
                    if (!skip) v.push_back(a);
                }
                CoTaskMemFree(n), CoTaskMemFree(p), CoTaskMemFree(t), CoTaskMemFree(g);
            }
        }
        std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return CompareStringEx(LOCALE_NAME_USER_DEFAULT, NORM_IGNORECASE, a.name.c_str(), -1, b.name.c_str(), -1, nullptr, nullptr, 0) == CSTR_LESS_THAN; });
        ui([v] {
            busy = false;
            if (v.empty() || std::equal(v.begin(), v.end(), all_apps.begin(), all_apps.end(), [](auto& a, auto& b) { return a.name == b.name && a.target == b.target; })) return;
            all_apps = v, ++apps_gen, panels_touch(), arrange_front();
        });
    });
}

// ---------------------------------------------------------------- icons
struct IconSlot { ComPtr<ID2D1Bitmap> b; bool asked = false; ULONGLONG used = 0; };
static std::unordered_map<wstring, IconSlot> icon_cache;
static std::mutex icon_lock;
static vector<wstring> icon_queue;
static bool icon_thread = false;

static bool icon_pixels(const wstring& target, int n, vector<uint32_t>& px) {
    ComPtr<IShellItemImageFactory> f;
    wstring name = is_path(target) || target.rfind(L"::", 0) == 0 ? target : L"shell:AppsFolder\\" + target;
    HBITMAP b = nullptr;
    if (FAILED(SHCreateItemFromParsingName(name.c_str(), nullptr, IID_PPV_ARGS(&f))) || FAILED(f->GetImage({n, n}, SIIGBF_ICONONLY, &b)) || !b) return false;
    BITMAPINFO bi{{sizeof(BITMAPINFOHEADER), n, -n, 1, 32, BI_RGB}};
    px.assign((size_t)n * n, 0);
    HDC dc = GetDC(nullptr);
    BITMAP bm;
    GetObjectW(b, sizeof bm, &bm);
    bool ok = bm.bmWidth == n && bm.bmHeight == n && GetDIBits(dc, b, 0, n, px.data(), &bi, DIB_RGB_COLORS) == n;
    ReleaseDC(nullptr, dc), DeleteObject(b);
    bool straight = false;
    for (uint32_t p : px) {
        uint32_t a = p >> 24;
        if (((p >> 16) & 255) > a || ((p >> 8) & 255) > a || (p & 255) > a) { straight = true; break; }
    }
    if (straight)
        for (auto& p : px) {
            uint32_t a = p >> 24;
            p = a << 24 | ((p >> 16) & 255) * a / 255 << 16 | ((p >> 8) & 255) * a / 255 << 8 | (p & 255) * a / 255;
        }
    return ok;
}
ID2D1Bitmap* icon(const wstring& target) {
    auto& s = icon_cache[target];
    s.used = GetTickCount64();
    if (s.b || s.asked) return s.b.Get();
    s.asked = true;
    if (demo) {
        vector<uint32_t> px;
        if (icon_pixels(target, 96, px)) s.b = make_bitmap(px.data(), 96, 96);
        return s.b.Get();
    }
    std::lock_guard l(icon_lock);
    icon_queue.push_back(target);
    if (icon_thread) return nullptr;
    icon_thread = true;
    std::thread([] {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        for (;;) {
            wstring t;
            {
                std::lock_guard l(icon_lock);
                if (icon_queue.empty()) { icon_thread = false; break; }
                t = icon_queue.front(), icon_queue.erase(icon_queue.begin());
            }
            vector<uint32_t> px;
            if (icon_pixels(t, 64, px)) ui([t, px] { icon_cache[t].b = make_bitmap(px.data(), 64, 64), touch_all(); });
        }
        CoUninitialize();
    }).detach();
    return nullptr;
}
void icons_again() { std::erase_if(icon_cache, [](auto& e) { return !e.second.b; }); touch_all(); }
void icons_trim() { // icons only Start needed are let go when it closes
    ULONGLONG now = GetTickCount64();
    std::erase_if(icon_cache, [&](auto& e) {
        for (auto& p : pins) if (p.target == e.first) return false;
        for (auto& w : wins) if (w.path == e.first) return false;
        return now - e.second.used > 1000 && (e.second.b || !e.second.asked);
    });
}
void apps_init() { pins_load(), wins_refresh(); }
