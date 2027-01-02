// The parts of Windows that are only reachable through WinRT: what is playing, Wi-Fi and
// Bluetooth switches, reading text from a picture, and a JSON reader for the weather.
#include "core.h"
#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Devices.Radios.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Globalization.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Media.Ocr.h>
#include <winrt/Windows.Networking.Connectivity.h>
#include <winrt/Windows.Storage.Streams.h>

namespace wf = winrt::Windows::Foundation;
namespace mc = winrt::Windows::Media::Control;
namespace rd = winrt::Windows::Devices::Radios;
namespace js = winrt::Windows::Data::Json;

Media media;
Radios radios;
Weather weather;

// ---------------------------------------------------------------- what is playing
// Several programs can play at once. Windows keeps a session for each; "tunes" is all of them and "media"
// is the one that the bar, the island and the panels show: the one the user went to, or else the one Windows
// thinks is current.
using Session = mc::GlobalSystemMediaTransportControlsSession;
using State = mc::GlobalSystemMediaTransportControlsSessionPlaybackStatus;
// While a program opens or closes, Windows may answer with nothing at all. Asking that nothing
// for more would end Barq, and no catch would stop it. So it becomes an ordinary error here.
template <class T> static T need(T x) {
    if (!x) throw winrt::hresult_error(E_POINTER);
    return x;
}
// Windows changes what a session says on a thread of its own and guards it with nothing: whoever asks from
// another thread at that moment gets an empty answer or broken memory. Inside its own events it stands still.
// So the state is asked for only there, and kept here. Titles come from somewhere else and can be asked for any time.
struct Src {
    Session s{nullptr};
    winrt::event_token a, b, c;
    std::atomic<bool> fresh{true}; // title and picture are read again only when they changed
    Media m; // key and app stay the same, the rest belongs to media_read
    std::mutex lock; // for the lines below
    bool playing = false;
    double pos = 0, dur = 0;
    winrt::Windows::Foundation::DateTime when{};
    ~Src() { try { if (s) s.MediaPropertiesChanged(a), s.PlaybackInfoChanged(b), s.TimelinePropertiesChanged(c); } catch (...) {} }
    void state() {
        bool on = need(s.GetPlaybackInfo()).PlaybackStatus() == State::Playing;
        std::lock_guard l(lock);
        playing = on;
    }
    void place() {
        auto t = need(s.GetTimelineProperties());
        double p = t.Position().count() / 1e7, d = (t.EndTime() - t.StartTime()).count() / 1e7;
        auto w = t.LastUpdatedTime();
        std::lock_guard l(lock);
        pos = p, dur = d, when = w;
    }
};
vector<Media> tunes;
Media tune_said;
static wstring picked; // by hand
static mc::GlobalSystemMediaTransportControlsSessionManager mgr{nullptr};
static std::mutex src_lock;
static vector<std::shared_ptr<Src>> srcs;
static wstring src_now; // the program that Windows thinks is current
static std::atomic<bool> pending, again;
static std::atomic<int> lists;
static int list_is = 0;

static void media_read();
static void media_soon() {
    if (pending.exchange(true)) { again = true; return; }
    bg([] {
        do {
            again = false;
            try { media_read(); } catch (...) {}
        } while (again);
        pending = false;
        if (again) media_soon(); // something changed just before the line above
    });
}
static size_t tune_choose(const vector<Media>& v, wstring& pick, const wstring& started, const wstring& now) {
    auto find = [&](auto f) { return (size_t)(std::find_if(v.begin(), v.end(), f) - v.begin()); };
    if (!pick.empty()) {
        size_t i = find([&](auto& t) { return t.key == pick; });
        if (i < v.size() && (v[i].playing || started.empty() || started == pick)) return i;
        pick.clear(); // it is gone, or it stands still and something else has begun
    }
    size_t i = find([&](auto& t) { return t.app == now && t.playing; });
    if (i == v.size()) i = find([&](auto& t) { return t.app == now; });
    if (i == v.size()) i = find([&](auto& t) { return t.playing; });
    return i == v.size() ? 0 : i;
}
// Reels and other clips come from the browser like songs do, a new one every few seconds. The island tells
// about a song at once, but about what plays in a browser only when it is long and has stayed for a moment.
static bool from_web(const wstring& app) {
    static const wchar_t* w[] = {L"chrom", L"msedge", L"firefox", L"308046b0af4a39cb", L"brave", L"opera", L"vivaldi", L"thebrowsercompany", L"librewolf", L"waterfox", L"yandex", L"duckduckgo", L"instagram", L"facebook", L"tiktok"};
    wstring a = lower(app);
    return std::any_of(std::begin(w), std::end(w), [&](auto* x) { return a.find(x) != wstring::npos; });
}
bool song_like(const Media& m, ULONGLONG now) { return m.any && m.playing && (!from_web(m.app) || (!m.quick && m.dur >= 100 && now - m.since > 4000)); }
struct Herald {
    struct Last { ULONGLONG at = 0; bool quick = false; };
    std::map<wstring, Last> last; // when each program came with its latest title
    bool begun = false;
    ULONGLONG quiet = 0;
    // The key of what is worth telling. "look": in how many ms to ask again
    wstring news(vector<Media>& v, const vector<Media>& was, ULONGLONG now, bool clips, int& look) {
        wstring o;
        for (auto& t : v) {
            auto p = std::find_if(was.begin(), was.end(), [&](auto& x) { return x.key == t.key; });
            if (p != was.end() && p->title == t.title && p->artist == t.artist) t.told = p->told, t.quick = p->quick, t.since = p->since;
            else {
                auto& l = last[t.app];
                if (now - l.at > 1000) l.quick = l.at && now - l.at < 45000; // sooner it is the same one: title, name and picture come one after the other
                t.told = !begun, t.quick = l.quick, t.since = l.at = now;
            }
            if (!t.playing || t.told) continue; // often the title comes first and the sound later
            if (clips || !from_web(t.app)) { t.told = true, o = t.key; continue; }
            if (int left = 4000 - (int)(now - t.since); left > 0) { look = look ? std::min(look, left + 50) : left + 50; continue; }
            t.told = true;
            if (!t.quick && t.dur >= 100) o = t.key;
        }
        begun = true;
        return o;
    }
    // Between two clips there is nothing for an instant. What was shown stays that long, so nothing jumps
    bool wait(const Media& shown, const Media& next, ULONGLONG now, int& look) {
        if (!shown.any || !shown.playing || next.playing || !from_web(shown.app)) { quiet = 0; return false; }
        if (!quiet) quiet = now;
        int left = 1500 - (int)(now - quiet);
        if (left <= 0) { quiet = 0; return false; }
        look = look ? std::min(look, left + 50) : left + 50;
        return true;
    }
};
static void media_show() { shell_update(), island_touch(), panels_touch(), cards_tick(false); }
static void media_list() { // a program came or went. Called where Windows tells about it, see above
    int n = ++lists;
    vector<std::shared_ptr<Src>> v;
    std::map<wstring, int> same;
    wstring now;
    try { if (auto c = mgr.GetCurrentSession()) now = c.SourceAppUserModelId(); } catch (...) {}
    try {
        for (auto&& s : need(mgr.GetSessions())) try {
            auto q = std::make_shared<Src>();
            q->s = need(s), q->m.app = s.SourceAppUserModelId();
            int k = same[q->m.app]++;
            q->m.key = k ? q->m.app + fmt(L"#%d", k) : q->m.app;
            std::weak_ptr<Src> w = q;
            q->a = s.MediaPropertiesChanged([w](auto&&, auto&&) { if (auto q = w.lock()) q->fresh = true; media_soon(); });
            q->b = s.PlaybackInfoChanged([w](auto&&, auto&&) { if (auto q = w.lock()) try { q->state(); } catch (...) {} media_soon(); });
            q->c = s.TimelinePropertiesChanged([w](auto&&, auto&&) { if (auto q = w.lock()) try { q->place(); } catch (...) {} media_soon(); });
            v.push_back(q);
            q->state(), q->place();
        } catch (...) {}
    } catch (...) {}
    std::lock_guard l(src_lock);
    if (n > list_is) list_is = n, srcs.swap(v), src_now = now; // two can come at once: the newer list stays
}
static void media_read() {
    vector<std::shared_ptr<Src>> v;
    wstring now;
    { std::lock_guard l(src_lock); v = srcs, now = src_now; }
    struct Got { Media m; string pic; bool fresh; };
    vector<Got> got;
    for (auto& q : v) {
        Got g;
        g.fresh = q->fresh.exchange(false);
        try {
            if (g.fresh) {
                auto p = need(need(q->s.TryGetMediaPropertiesAsync()).get());
                q->m.title = p.Title(), q->m.artist = p.Artist();
                if (auto th_ = p.Thumbnail()) {
                    auto st = need(need(th_.OpenReadAsync()).get());
                    uint32_t n = (uint32_t)std::min<uint64_t>(st.Size(), 8 << 20);
                    winrt::Windows::Storage::Streams::Buffer b(n);
                    auto in = need(need(st.ReadAsync(b, n, winrt::Windows::Storage::Streams::InputStreamOptions::None)).get());
                    g.pic.assign((char*)in.data(), in.Length());
                }
            }
            g.m = q->m;
            g.m.any = !g.m.title.empty();
            std::lock_guard l(q->lock);
            g.m.playing = q->playing, g.m.pos = q->pos, g.m.dur = q->dur;
            if (g.m.playing && g.m.dur > 0) g.m.pos += std::clamp((winrt::clock::now() - q->when).count() / 1e7, 0., g.m.dur);
        } catch (...) { // it closed in the meantime, or did not answer: then the next change reads all of it
            if (g.fresh) q->fresh = true;
            continue;
        }
        g.m.at = GetTickCount64();
        if (g.m.any) got.push_back(std::move(g));
    }
    ui([got, now]() mutable {
        vector<Media> was = std::move(tunes);
        static Herald herald;
        ULONGLONG at = GetTickCount64();
        int look = 0;
        wstring started;
        tunes.clear();
        for (auto& g : got) {
            auto o = std::find_if(was.begin(), was.end(), [&](auto& t) { return t.key == g.m.key; });
            bool had = o != was.end();
            g.m.pic = had && !g.fresh ? o->pic : std::hash<string>{}(g.pic);
            if (had && o->art && o->pic == g.m.pic) g.m.art = o->art, g.m.tint = o->tint;
            else if (!g.pic.empty()) g.m.art = decode_image(g.pic, 160, &g.m.tint);
            if (g.m.playing && !(had && o->playing)) started = g.m.key;
            tunes.push_back(std::move(g.m));
        }
        wstring news = herald.news(tunes, was, at, cfg.b("island.clips", false), look);
        Media m;
        if (!tunes.empty()) m = tunes[tune_choose(tunes, picked, started, now)];
        if (herald.wait(media, m, at, look)) m = media;
        if (look) SetTimer(host, 94, look, [](HWND h, UINT, UINT_PTR i, DWORD) { KillTimer(h, i), media_soon(); });
        bool other = m.title != media.title || m.artist != media.artist, flip = m.playing != media.playing || tunes.size() != was.size();
        if (news.empty() && other && m.playing && !from_web(m.app)) news = m.key;
        media = m;
        for (auto& t : tunes) if (t.key == news) tune_said = t, island_say(1);
        if (other || flip) shell_update();
        island_touch(), panels_touch(), cards_tick(false);
    });
}
void media_init() {
    bg([] {
        try {
            mgr = need(need(mc::GlobalSystemMediaTransportControlsSessionManager::RequestAsync()).get());
            mgr.CurrentSessionChanged([](auto&&, auto&&) {
                wstring now;
                try { if (auto c = mgr.GetCurrentSession()) now = c.SourceAppUserModelId(); } catch (...) {}
                { std::lock_guard l(src_lock); src_now = now; }
                media_soon();
            });
            mgr.SessionsChanged([](auto&&, auto&&) { media_list(), media_soon(); });
            media_list();
            media_soon();
        } catch (...) { mgr = nullptr; }
    });
}
void media_again() { if (!mgr) media_init(); } // right after the sign-in Windows may not have been ready
static Session media_session() { // the program behind what is shown
    std::lock_guard l(src_lock);
    for (auto& q : srcs) if (q->m.key == media.key) return q->s;
    return nullptr;
}
static void media_keep() { for (auto& t : tunes) if (t.key == media.key) t = media; }
void media_cmd(int c) {
    if (c == 0) media.pos = media.now(), media.at = GetTickCount64(), media.playing = !media.playing, media_keep(), touch_all();
    auto s = media_session();
    if (s) bg([=] {
        try {
            if (c < 0) need(s.TrySkipPreviousAsync()).get();
            else if (c > 0) need(s.TrySkipNextAsync()).get();
            else need(s.TryTogglePlayPauseAsync()).get();
        } catch (...) {}
    });
}
void media_pause() {
    if (media.playing) media.pos = media.now(), media.at = GetTickCount64(), media.playing = false, media_keep(), touch_all();
    vector<std::shared_ptr<Src>> v;
    { std::lock_guard l(src_lock); v = srcs; }
    bg([v] {
        for (auto& q : v) try { // one that does not answer must not keep the others playing
            bool on;
            { std::lock_guard l(q->lock); on = q->playing; }
            if (on) need(q->s.TryPauseAsync()).get();
        } catch (...) {}
    });
}
void media_seek(double sec) {
    media.pos = sec, media.at = GetTickCount64(), media_keep();
    if (auto s = media_session()) bg([=] { try { need(s.TryChangePlaybackPositionAsync((int64_t)(sec * 1e7))).get(); } catch (...) {} });
}
void media_pick(const wstring& key) {
    for (auto& t : tunes) if (t.key == key) { picked = key, media = Media(t); break; }
    media_show();
}
void media_step(int by) {
    int n = (int)tunes.size(), at = 0;
    for (int i = 0; i < n; ++i) if (tunes[i].key == media.key) at = i;
    if (n > 1) media_pick(wstring(tunes[(at + by + n) % n].key));
}
bool selftest_tunes() {
    auto t = [](const wchar_t* k, bool on) { Media m; m.key = m.app = k, m.playing = on; return m; };
    vector<Media> v = {t(L"a", true), t(L"b", false), t(L"c", true)};
    wstring p;
    bool ok = tune_choose(v, p, L"", L"c") == 2 && tune_choose(v, p, L"", L"") == 0; // what Windows says, or what plays
    p = L"b", ok &= tune_choose(v, p, L"", L"c") == 1 && p == L"b";     // chosen by hand it stays, even when it stands still
    ok &= tune_choose(v, p, L"c", L"c") == 2 && p.empty();             // until something else begins
    p = L"a", ok &= tune_choose(v, p, L"c", L"c") == 0 && p == L"a";    // but one that plays is not pushed away
    p = L"gone", ok &= tune_choose(v, p, L"", L"c") == 2 && p.empty();
    return ok;
}
bool selftest_clips() { // somebody flicks through reels, then hears a song in the browser, then in a player
    Herald h;
    vector<Media> was;
    Media shown;
    ULONGLONG now = 1000000;
    int said = 0, jumps = 0;
    auto step = [&](const wchar_t* app, wstring title, double dur, int ms, bool clips = false, const wchar_t* who = L"Somebody") { // what Windows says for so many ms, asked ten times a second
        for (int i = 0; i < ms; i += 100, now += 100) {
            vector<Media> v;
            Media idle, m;
            idle.any = true, idle.app = idle.key = L"Spotify", idle.title = L"Paused"; // it waits all the time
            v.push_back(idle);
            if (app) m.any = m.playing = true, m.app = m.key = app, m.title = title, m.artist = who, m.dur = dur, v.push_back(m);
            int look = 0;
            said += !h.news(v, was, now, clips, look).empty();
            Media next = v.back();
            if (h.wait(shown, next, now, look)) next = shown;
            jumps += shown.playing && !next.playing;
            shown = next, was = v;
        }
    };
    step(nullptr, L"", 0, 5000);
    for (int i = 0; i < 40; ++i) step(L"Chrome._crx_x", fmt(L"Reel %d", i), i % 7 != 3 ? 6. + i : 170., i % 5 ? 1500 + 100 * i : 9000), step(nullptr, L"", 0, i % 3 ? 300 : 0);
    bool ok = said == 0 && jumps == 0;
    step(nullptr, L"", 0, 60000), ok &= jumps == 1; // now it is really over
    step(L"Chrome", L"youtube.com", 0, 200, false, L""), step(L"Chrome", L"A long song", 0, 300, false, L""), step(L"Chrome", L"A long song", 240, 3900), ok &= said == 0;
    step(L"Chrome", L"A long song", 240, 30000), ok &= said == 1;
    said = 0;
    for (int i = 0; i < 5; ++i) step(L"player.exe", fmt(L"Song %d", i), 200, 300), ok &= said == i + 1; // at once, however fast
    said = 0;
    for (int i = 0; i < 5; ++i) step(L"Chrome", fmt(L"Clip %d", i), 9, 2000, true); // if they want to see them all
    return ok && said == 5;
}

// ---------------------------------------------------------------- text in a picture, read by Windows itself
namespace oc = winrt::Windows::Media::Ocr;
static bool arabic(wchar_t c) { return (c >= 0x600 && c <= 0x6ff) || (c >= 0xfb50 && c <= 0xfefc); }
static int count_arabic(const wstring& s) { return (int)std::count_if(s.begin(), s.end(), arabic); }
static int count_latin(const wstring& s) { return (int)std::count_if(s.begin(), s.end(), [](wchar_t c) { return c < 128 && iswalpha(c); }); }
wstring read_languages() {
    static wstring o;
    if (demo) return T(L"English, Arabic", L"العربية، الإنجليزية");
    if (o.empty()) try {
        for (auto&& l : oc::OcrEngine::AvailableRecognizerLanguages()) {
            wchar_t n[80]{};
            GetLocaleInfoEx(l.LanguageTag().c_str(), LOCALE_SNATIVELANGUAGENAME, n, 80);
            if (n[0] && o.find(n) == wstring::npos) o += (o.empty() ? L"" : ar ? L"، " : L", ") + wstring(n);
        }
    } catch (...) {}
    return o;
}
static wstring read_with(const winrt::Windows::Globalization::Language& l, const winrt::Windows::Graphics::Imaging::SoftwareBitmap& pic) {
    auto en = oc::OcrEngine::TryCreateFromLanguage(l);
    if (!en) return {};
    wstring o;
    for (auto&& line : need(need(need(en.RecognizeAsync(pic)).get()).Lines())) {
        struct W { wstring t; float x; };
        vector<W> w;
        wstring all;
        for (auto&& x : line.Words()) w.push_back({wstring(x.Text()), x.BoundingRect().X}), all += x.Text();
        if (count_arabic(all) > count_latin(all)) { // from right to left, but English words and numbers inside stay in their order
            std::stable_sort(w.begin(), w.end(), [](auto& a, auto& b) { return a.x > b.x; });
            for (size_t a = 0; a < w.size();) {
                size_t b = a;
                while (b < w.size() && !count_arabic(w[b].t)) ++b;
                if (b > a + 1) std::reverse(w.begin() + a, w.begin() + b);
                a = b + 1;
            }
        }
        wstring t;
        for (auto& x : w) t += (t.empty() ? L"" : L" ") + x.t;
        o += (o.empty() ? L"" : L"\r\n") + t;
    }
    return o;
}
static wstring read_now(const vector<uint32_t>& px, int w, int h, bool note = true) {
        try {
            namespace im = winrt::Windows::Graphics::Imaging;
            winrt::Windows::Storage::Streams::Buffer b((uint32_t)(px.size() * 4));
            memcpy(b.data(), px.data(), px.size() * 4), b.Length((uint32_t)(px.size() * 4));
            auto pic = im::SoftwareBitmap::CreateCopyFromBuffer(b, im::BitmapPixelFormat::Bgra8, w, h, im::BitmapAlphaMode::Premultiplied);
            wstring plain, arab;
            for (auto&& l : oc::OcrEngine::AvailableRecognizerLanguages()) {
                bool a = wstring(l.LanguageTag()).rfind(L"ar", 0) == 0;
                if (!a && !plain.empty()) continue;
                (a ? arab : plain) = read_with(l, pic);
            }
#ifdef BARQ_PROF
            if (note) write_file(data_dir() + L"\\read.txt", utf8(L"arabic reader: " + arab + L"\n\nother reader: " + plain + L"\n"));
#endif
            return count_arabic(arab) * 2 > count_latin(arab) || plain.empty() ? arab : plain; // each reader sees its own letters everywhere
        } catch (...) {}
        return {};
}
wstring read_pixels(const vector<uint32_t>& px, int w, int h) { return read_now(px, w, h, false); } // not on the UI thread; written down nowhere
int read_largest() { try { return (int)oc::OcrEngine::MaxImageDimension(); } catch (...) { return 2600; } }
void read_text(vector<uint32_t> px, int w, int h, std::function<void(wstring)> done) {
    bg([=] {
        wstring t = read_now(px, w, h);
        ui([=] { done(t); });
    });
}
bool selftest_read() { // draws words and reads them again, in the languages this Windows can read
    bool ok = true;
    std::thread([&] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        for (int lang = 0; lang < 2; ++lang) {
            bool can = false;
            try { for (auto&& l : oc::OcrEngine::AvailableRecognizerLanguages()) can |= wstring(l.LanguageTag()).rfind(lang ? L"ar" : L"en", 0) == 0; } catch (...) {}
            if (!can) continue;
            const int w = 900, h = 160;
            BITMAPINFO bi{{sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB}};
            uint32_t* bits = nullptr;
            HDC dc = CreateCompatibleDC(nullptr);
            HBITMAP b = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void**)&bits, nullptr, 0);
            HGDIOBJ old = SelectObject(dc, b), font = CreateFontW(-44, 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI"), was = SelectObject(dc, font);
            RECT r{0, 0, w, h};
            FillRect(dc, &r, (HBRUSH)GetStockObject(WHITE_BRUSH)), SetBkMode(dc, TRANSPARENT);
            r = {30, 40, w - 30, h};
            DrawTextW(dc, lang ? L"السلام عليكم ورحمة الله" : L"Bring the blue book tomorrow", -1, &r, lang ? DT_RTLREADING | DT_RIGHT : DT_LEFT);
            GdiFlush();
            vector<uint32_t> px(bits, bits + w * h);
            for (auto& x : px) x |= 0xff000000;
            wstring t = read_now(px, w, h);
            SelectObject(dc, was), SelectObject(dc, old), DeleteObject(font), DeleteObject(b), DeleteDC(dc);
            size_t a = t.find(lang ? L"السلام" : L"blue"), z = t.find(lang ? L"الله" : L"tomorrow");
            ok &= a != wstring::npos && z != wstring::npos && a < z; // and the words in the order they are read
        }
    }).join();
    return ok;
}

// ---------------------------------------------------------------- Wi-Fi and Bluetooth
void radios_get() {
    bg([] {
        Radios r;
        try {
            for (auto&& x : need(need(rd::Radio::GetRadiosAsync()).get())) {
                int on = x.State() == rd::RadioState::On;
                if (x.Kind() == rd::RadioKind::WiFi) r.wifi = std::max(r.wifi, on);
                if (x.Kind() == rd::RadioKind::Bluetooth) r.bt = std::max(r.bt, on);
            }
        } catch (...) {}
        try { // the name of the network, without asking for the location
            if (auto p = winrt::Windows::Networking::Connectivity::NetworkInformation::GetInternetConnectionProfile()) r.net = p.ProfileName(), r.wired = !p.IsWlanConnectionProfile(), r.online = true;
        } catch (...) {}
        ui([r] { radios = r, shell_update(), panels_touch(); });
    });
}
void radio_set(bool bluetooth, bool on) {
    (bluetooth ? radios.bt : radios.wifi) = on;
    bg([=] {
        try {
            need(rd::Radio::RequestAccessAsync()).get();
            for (auto&& x : need(need(rd::Radio::GetRadiosAsync()).get()))
                if (x.Kind() == (bluetooth ? rd::RadioKind::Bluetooth : rd::RadioKind::WiFi)) need(x.SetStateAsync(on ? rd::RadioState::On : rd::RadioState::Off)).get();
        } catch (...) {}
        Sleep(600);
        radios_get();
    });
}

// ---------------------------------------------------------------- weather: open-meteo.com, free, no account
void weather_load() {
    if (demo) return;
    wstring city = town(), unit = cfg.s("weather.unit", L"c");
    float lat = cfg.f("weather.lat", 31.955f), lon = cfg.f("weather.lon", 35.945f);
    bg([=] {
        Weather w;
        w.city = city;
        string s = http_get(fmt(L"https://api.open-meteo.com/v1/forecast?latitude=%.2f&longitude=%.2f&current=temperature_2m,apparent_temperature,weather_code,is_day"
                                L"&daily=weather_code,temperature_2m_max,temperature_2m_min&hourly=temperature_2m,weather_code,precipitation_probability,is_day&forecast_hours=16&forecast_days=6&timezone=auto%s", lat, lon, unit == L"f" ? L"&temperature_unit=fahrenheit" : L""));
        try {
            auto o = js::JsonObject::Parse(wide(s));
            auto c = o.GetNamedObject(L"current"), d = o.GetNamedObject(L"daily");
            w.t = (float)c.GetNamedNumber(L"temperature_2m"), w.feels = (float)c.GetNamedNumber(L"apparent_temperature");
            w.code = (int)c.GetNamedNumber(L"weather_code"), w.day = c.GetNamedNumber(L"is_day") > 0;
            auto t = d.GetNamedArray(L"time"), k = d.GetNamedArray(L"weather_code"), hi = d.GetNamedArray(L"temperature_2m_max"), lo = d.GetNamedArray(L"temperature_2m_min");
            for (uint32_t i = 0; i < t.Size(); ++i) {
                SYSTEMTIME st{};
                int y, m, a;
                if (swscanf_s(t.GetStringAt(i).c_str(), L"%d-%d-%d", &y, &m, &a) != 3) continue;
                st.wYear = (WORD)y, st.wMonth = (WORD)m, st.wDay = (WORD)a;
                wchar_t b[40];
                GetDateFormatEx(ar ? L"ar-JO" : L"en-GB", 0, &st, ar ? L"dddd" : L"ddd", b, 40, nullptr);
                w.days.push_back({b, (int)k.GetNumberAt(i), (float)hi.GetNumberAt(i), (float)lo.GetNumberAt(i)});
            }
            w.ok = true;
            try {
                auto e = o.GetNamedObject(L"hourly");
                auto at = e.GetNamedArray(L"time"), deg = e.GetNamedArray(L"temperature_2m"), sky = e.GetNamedArray(L"weather_code"), rain = e.GetNamedArray(L"precipitation_probability"), sun = e.GetNamedArray(L"is_day");
                auto num = [](js::JsonArray const& v, uint32_t i) { return i < v.Size() && v.GetAt(i).ValueType() == js::JsonValueType::Number ? v.GetNumberAt(i) : 0; };
                for (uint32_t i = 0; i < at.Size() && i < 24; ++i) if (wstring q{at.GetStringAt(i)}; q.size() >= 13) w.hours.push_back({_wtoi(q.substr(11, 2).c_str()), (float)num(deg, i), (int)num(sky, i), (int)num(rain, i), num(sun, i) > 0});
            } catch (...) {}
        } catch (...) { return; } // offline: what we know stays
        ui([w] { weather = w, shell_update(), panels_touch(), cards_tick(true); });
    });
}
void city_find(const wstring& q, std::function<void(vector<City>)> done) {
    bg([=] {
        vector<City> v;
        try {
            auto o = js::JsonObject::Parse(wide(http_get(L"https://geocoding-api.open-meteo.com/v1/search?count=5&language=" + wstring(ar ? L"ar" : L"en") + L"&name=" + url_encode(q))));
            for (auto&& x : o.GetNamedArray(L"results")) {
                auto c = x.GetObject();
                v.push_back({wstring(c.GetNamedString(L"name")) + L", " + wstring(c.GetNamedString(L"country", L"")), (float)c.GetNamedNumber(L"latitude"), (float)c.GetNamedNumber(L"longitude")});
            }
        } catch (...) {}
        ui([=] { done(v); });
    });
}
const wchar_t* weather_emoji(int c, bool day) {
    if (c == 0) return day ? L"\u2600\ufe0f" : L"\U0001F319";
    if (c <= 2) return day ? L"\u26C5" : L"\u2601\ufe0f";
    if (c == 3) return L"\u2601\ufe0f";
    if (c <= 48) return L"\U0001F32B\ufe0f";
    if (c <= 57) return L"\U0001F326\ufe0f";
    if (c <= 67 || (c >= 80 && c <= 82)) return L"\U0001F327\ufe0f";
    if (c <= 77 || c == 85 || c == 86) return L"\u2744\ufe0f";
    return L"\u26C8\ufe0f";
}
wstring weather_text(int c) {
    if (c == 0) return T(L"Clear", L"صافي");
    if (c <= 2) return T(L"Partly cloudy", L"غائم جزئياً");
    if (c == 3) return T(L"Cloudy", L"غائم");
    if (c <= 48) return T(L"Fog", L"ضباب");
    if (c <= 57) return T(L"Drizzle", L"رذاذ");
    if (c <= 67 || (c >= 80 && c <= 82)) return T(L"Rain", L"مطر");
    if (c <= 77 || c == 85 || c == 86) return T(L"Snow", L"ثلج");
    return T(L"Thunderstorm", L"عاصفة رعدية");
}
