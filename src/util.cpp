// Settings file, strings, files, https, threads.
#include "core.h"
#include <cstdarg>
#include <thread>
#include <winhttp.h>

bool ar = false, demo = false, try_mode = false;
HWND host = nullptr;
Config cfg;

wstring wide(const string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}
string utf8(const wstring& s) {
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    string o(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), o.data(), n, nullptr, nullptr);
    return o;
}
wstring lower(wstring s) {
    if (!s.empty()) CharLowerBuffW(s.data(), (DWORD)s.size());
    return s;
}
wstring trim(const wstring& s) {
    size_t a = s.find_first_not_of(L" \t\r\n"), b = s.find_last_not_of(L" \t\r\n");
    return a == wstring::npos ? L"" : s.substr(a, b - a + 1);
}
vector<wstring> split(const wstring& s, wchar_t sep) {
    vector<wstring> out;
    size_t a = 0;
    while (a <= s.size()) {
        size_t b = s.find(sep, a);
        if (b == wstring::npos) b = s.size();
        if (b > a) out.push_back(s.substr(a, b - a));
        a = b + 1;
    }
    return out;
}
wstring fmt(const wchar_t* f, ...) {
    wchar_t buf[2048];
    va_list l;
    va_start(l, f);
    _vsnwprintf_s(buf, _TRUNCATE, f, l);
    va_end(l);
    return buf;
}
uint64_t idw(const char* s, const wstring& w) {
    uint64_t h = 14695981039346656037ull;
    for (wchar_t c : w) h = (h ^ c) * 1099511628211ull;
    return id(s, h);
}
wstring size_text(double b) {
    const wchar_t* u[] = {L"B", L"KB", L"MB", L"GB", L"TB"};
    int i = 0;
    while (b >= 1000 && i < 4) b /= 1024, ++i;
    return fmt(b >= 100 || i < 2 ? L"%.0f %s" : L"%.1f %s", b, u[i]);
}

// ---------------------------------------------------------------- files
static wstring g_dir;
void set_data_dir(const wstring& d) { g_dir = d; }
wstring exe_path() {
    wchar_t p[MAX_PATH * 2];
    GetModuleFileNameW(nullptr, p, _countof(p));
    return p;
}
wstring data_dir() {
    if (g_dir.empty()) {
        wstring here = exe_path();
        here = here.substr(0, here.find_last_of(L'\\'));
        if (PathFileExistsW((here + L"\\portable.flag").c_str())) {
            g_dir = here + L"\\data";
        } else {
            PWSTR p = nullptr;
            SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &p);
            g_dir = wstring(p ? p : L".") + L"\\Barq";
            CoTaskMemFree(p);
        }
    }
    SHCreateDirectoryExW(nullptr, g_dir.c_str(), nullptr);
    return g_dir;
}
string read_file(const wstring& path) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return {};
    LARGE_INTEGER n{};
    GetFileSizeEx(f, &n);
    string s;
    if (n.QuadPart > 0 && n.QuadPart < (64 << 20)) {
        s.resize((size_t)n.QuadPart);
        DWORD got = 0;
        if (!ReadFile(f, s.data(), (DWORD)s.size(), &got, nullptr)) got = 0;
        s.resize(got);
    }
    CloseHandle(f);
    return s;
}
bool write_file(const wstring& path, const string& data) {
    wstring tmp = path + L".new";
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD n = 0;
    bool ok = WriteFile(f, data.data(), (DWORD)data.size(), &n, nullptr) && n == data.size();
    CloseHandle(f);
    return ok && MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}

// ---------------------------------------------------------------- settings
wstring Config::s(const char* k, const wchar_t* def) const {
    auto i = v.find(k);
    return i == v.end() ? wstring(def) : i->second;
}
static thread_local bool all_on = false;
void config_all_on(bool on) { all_on = on; } // for this thread every switch seems to be on: so the settings show all they have
bool Config::b(const char* k, bool def) const {
    if (all_on) return true;
    auto i = v.find(k);
    return i == v.end() ? def : i->second == L"1";
}
float Config::f(const char* k, float def) const {
    auto i = v.find(k);
    if (i == v.end()) return def;
    double x = _wtof(i->second.c_str());
    return std::isfinite(x) && std::abs(x) < 1e9 ? (float)x : def; // somebody may have written "nan" there
}
vector<wstring> Config::list(const char* k, const wchar_t* def, wchar_t sep) const { return split(s(k, def), sep); }
void Config::set(const char* k, const wstring& value) {
    string key = k;
    auto i = v.find(key);
    if (i != v.end() && i->second == value) return;
    v[key] = value;
    dirty = true;
    config_changed(key);
}
void Config::keep(const char* k, const wstring& value) { v[k] = value, dirty = true, config_soon(); }
void Config::set(const char* k, float value) { set(k, fmt(L"%.4g", value)); }
void Config::setlist(const char* k, const vector<wstring>& items, wchar_t sep) {
    wstring o;
    for (auto& i : items) {
        if (!o.empty()) o += sep;
        o += i;
    }
    set(k, o);
}
void Config::erase(const char* prefix) {
    string p = prefix;
    std::erase_if(v, [&](auto& e) { return e.first.rfind(p, 0) == 0; });
    dirty = true;
    config_changed(p);
}
void Config::load() {
    v.clear();
    string all = read_file(data_dir() + L"\\barq.ini");
    size_t a = 0;
    while (a < all.size()) {
        size_t b = all.find('\n', a);
        if (b == string::npos) b = all.size();
        string l = all.substr(a, b - a);
        while (!l.empty() && l.back() == '\r') l.pop_back();
        size_t e = l.find('=');
        if (e != string::npos && l[0] != '#') v[l.substr(0, e)] = wide(l.substr(e + 1));
        a = b + 1;
    }
}
void Config::save() {
    dirty = false;
    if (demo) return;
    string o = "# Barq settings. Delete a line to get its default back.\r\n";
    for (auto& [k, val] : v) o += k + "=" + utf8(val) + "\r\n";
    write_file(data_dir() + L"\\barq.ini", o);
}

// ---------------------------------------------------------------- threads
void bg(std::function<void()> f) {
    std::thread([f = std::move(f)] {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        f();
        if (SUCCEEDED(hr)) CoUninitialize();
    }).detach();
}
void ui(std::function<void()> f) {
    auto* p = new std::function<void()>(std::move(f));
    if (!host || !PostMessageW(host, WM_UICALL, 0, (LPARAM)p)) delete p;
}

// ---------------------------------------------------------------- https
struct Net {
    HINTERNET h;
    Net(HINTERNET x) : h(x) {}
    ~Net() { if (h) WinHttpCloseHandle(h); }
};
string http_get(const wstring& url, bool zip) {
    URL_COMPONENTS u{sizeof u};
    wchar_t hostn[256], path[2048];
    u.lpszHostName = hostn, u.dwHostNameLength = 256, u.lpszUrlPath = path, u.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &u) || u.nScheme != INTERNET_SCHEME_HTTPS) return {};
    Net s(WinHttpOpen(L"Barq", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0));
    if (!s.h) return {};
    WinHttpSetTimeouts(s.h, 5000, 5000, 8000, 8000);
    if (DWORD all = WINHTTP_DECOMPRESSION_FLAG_ALL; zip) WinHttpSetOption(s.h, WINHTTP_OPTION_DECOMPRESSION, &all, sizeof all);
    Net c(WinHttpConnect(s.h, hostn, u.nPort, 0));
    if (!c.h) return {};
    Net r(WinHttpOpenRequest(c.h, L"GET", path, nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE));
    if (!r.h || !WinHttpSendRequest(r.h, nullptr, 0, nullptr, 0, 0, 0) || !WinHttpReceiveResponse(r.h, nullptr)) return {};
    DWORD code = 0, n = sizeof code;
    WinHttpQueryHeaders(r.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &n, nullptr);
    if (code != 200) return {};
    string out;
    char buf[8192];
    while (WinHttpReadData(r.h, buf, sizeof buf, &n) && n && out.size() < (4 << 20)) out.append(buf, n);
    return out;
}
wstring url_encode(const wstring& s) {
    wstring o;
    for (unsigned char c : utf8(s))
        if (isalnum(c) || strchr("-_.~", c)) o += (wchar_t)c;
        else o += fmt(L"%%%02X", c);
    return o;
}

// ---------------------------------------------------------------- Windows
wstring reg_str(HKEY root, const wchar_t* key, const wchar_t* name) {
    wchar_t b[2048];
    DWORD n = sizeof b;
    return RegGetValueW(root, key, name, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ, nullptr, b, &n) ? L"" : b;
}
DWORD reg_dw(HKEY root, const wchar_t* key, const wchar_t* name, DWORD def) {
    DWORD v = 0, n = sizeof v;
    return RegGetValueW(root, key, name, RRF_RT_REG_DWORD, nullptr, &v, &n) ? def : v;
}
void run(const wstring& file, const wstring& args, const wchar_t* verb, HMONITOR on) {
    wstring v = verb ? verb : L"";
    bg([=] {
        HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        SHELLEXECUTEINFOW e{sizeof e, on ? SEE_MASK_HMONITOR : 0ul};
        e.lpVerb = v.empty() ? nullptr : v.c_str(), e.lpFile = file.c_str(), e.lpParameters = args.empty() ? nullptr : args.c_str(), e.nShow = SW_SHOWNORMAL, e.hMonitor = on;
        if (on) ShellExecuteExW(&e);
        else ShellExecuteW(nullptr, e.lpVerb, e.lpFile, e.lpParameters, nullptr, SW_SHOWNORMAL);
        if (SUCCEEDED(hr)) CoUninitialize();
    });
}
void send_keys(std::initializer_list<WORD> keys) {
    vector<INPUT> in;
    for (WORD k : keys) in.push_back({.type = INPUT_KEYBOARD, .ki = {.wVk = k}});
    for (auto k = std::rbegin(keys); k != std::rend(keys); ++k)
        in.push_back({.type = INPUT_KEYBOARD, .ki = {.wVk = *k, .dwFlags = KEYEVENTF_KEYUP}});
    SendInput((UINT)in.size(), in.data(), sizeof(INPUT));
}
