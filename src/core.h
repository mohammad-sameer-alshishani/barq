// Barq - shared types. One process, one UI thread, no browser engine, no GPU context.
#pragma once
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0A00
#include <winsock2.h>
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <dwmapi.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

using Microsoft::WRL::ComPtr;
using std::string;
using std::vector;
using std::wstring;

#define BARQ_VERSION L"0.15.0"

// ---------------------------------------------------------------- language
extern bool ar; // the interface is Arabic
inline const wchar_t* T(const wchar_t* en, const wchar_t* arabic) { return ar ? arabic : en; }

// ---------------------------------------------------------------- settings
// A flat "key=value" file. Everything the user can change is one key in it.
struct Config {
    std::map<string, wstring> v;
    bool dirty = false;
    wstring s(const char* k, const wchar_t* def = L"") const;
    bool b(const char* k, bool def) const;
    float f(const char* k, float def) const;
    vector<wstring> list(const char* k, const wchar_t* def = L"", wchar_t sep = L',') const;
    void set(const char* k, const wstring& value); // applies at once, saves shortly after
    void set(const char* k, bool value) { set(k, wstring(value ? L"1" : L"0")); }
    void set(const char* k, float value);
    void setlist(const char* k, const vector<wstring>& items, wchar_t sep = L',');
    void keep(const char* k, const wstring& value); // only remembered: nothing is painted or built anew
    void erase(const char* prefix);
    void load();
    void save();
};
extern Config cfg;
void config_changed(const string& key); // main.cpp
void config_soon();                     // saves shortly after

// ---------------------------------------------------------------- helpers
wstring wide(const string& s);
string utf8(const wstring& s);
wstring lower(wstring s);
wstring trim(const wstring& s);
vector<wstring> split(const wstring& s, wchar_t sep);
wstring fmt(const wchar_t* f, ...);
wstring data_dir();                       // where settings live
void set_data_dir(const wstring& d);
string read_file(const wstring& path);
bool write_file(const wstring& path, const string& data); // atomic
string http_get(const wstring& url, bool zip = false); // https only; call it from bg(); zip: may come packed
wstring url_encode(const wstring& s);
wstring exe_path();
wstring size_text(double bytes);
wstring reg_str(HKEY root, const wchar_t* key, const wchar_t* name);
DWORD reg_dw(HKEY root, const wchar_t* key, const wchar_t* name, DWORD def);
void run(const wstring& file, const wstring& args = L"", const wchar_t* verb = nullptr, HMONITOR on = nullptr); // on: the screen it is asked to open on
void send_keys(std::initializer_list<WORD> keys); // pressed together

void bg(std::function<void()> f);         // on a thread of its own
void ui(std::function<void()> f);         // back on the UI thread
extern HWND host;                         // hidden window of the UI thread
extern bool demo;                         // painting sample pictures, touch nothing
extern bool try_mode;                     // beside the Windows taskbar, nothing is hidden

enum { WM_UICALL = WM_APP + 1, WM_HOOKKEY, WM_COMMANDLINE, WM_APPBAR };

constexpr uint64_t id(const char* s, uint64_t n = 0) {
    uint64_t h = 1469598103934665603ull;
    for (; *s; ++s) h = (h ^ (uint8_t)*s) * 1099511628211ull;
    return (h ^ (n + 0x9e3779b97f4a7c15ull)) * 1099511628211ull;
}
uint64_t idw(const char* s, const wstring& w);

// ---------------------------------------------------------------- drawing
struct Col { float r, g, b, a; };
inline Col rgb(unsigned hex, float a = 1) {
    return {((hex >> 16) & 255) / 255.f, ((hex >> 8) & 255) / 255.f, (hex & 255) / 255.f, a};
}
inline Col fade(Col c, float a) { c.a *= a; return c; }
inline Col mix(Col a, Col b, float t) {
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
}
struct Rc {
    float x = 0, y = 0, w = 0, h = 0;
    float r() const { return x + w; }
    float b() const { return y + h; }
    float cx() const { return x + w / 2; }
    float cy() const { return y + h / 2; }
    Rc in(float d) const { return {x + d, y + d, w - 2 * d, h - 2 * d}; }
    Rc in(float dx, float dy) const { return {x + dx, y + dy, w - 2 * dx, h - 2 * dy}; }
    bool has(float px, float py) const { return px >= x && py >= y && px < r() && py < b(); }
};
struct Theme {
    bool light = false, neon = false, blur = true;
    Col accent = rgb(0x7c8cff), on_accent = rgb(0x101014);
    Col text, dim, line, fill, fill2, tint;
    float radius = 1; // multiplies every corner
};
extern Theme th;
void theme_update();

enum { LEFT, CENTER, RIGHT };
enum { TF_WRAP = 1, TF_TOP = 2 };
enum { CLICK = 1, RCLICK = 2, MCLICK = 4, DOWN = 8, DRAG = 16, UP = 32, WHEEL = 64 };

struct Ev {
    int kind = 0;
    float fx = 0, fy = 0; // 0..1 inside the thing
    float x = 0, y = 0;   // inside the surface
    int wheel = 0;
    POINT screen{};
    RECT rect{};          // the thing, in screen pixels
};
using Fn = std::function<void(const Ev&)>;
struct Hit { uint64_t id; Rc r; Fn fn; int want; wstring tip; };

struct Edit {
    wstring t;
    size_t c = 0, a = 0; // the caret, and where the selection began
    std::function<void()> changed, enter;
    void put(const wstring& s) { t = s; c = a = s.size(); }
    bool multi = false; // several lines, see Surface::area
    bool right = false; // one line that begins on the right
    bool mask = false;  // a PIN: only dots are seen, and it can not be copied
    bool word = false;  // picked by a double click: until the button is up the mouse changes nothing
    float size = 14, shift = 0;
    Rc at;
    vector<wstring> undo;
};

struct Spring { float x = 0, v = 0; };

// Drawing by hand: the moving wallpapers and the little characters.
struct P2 { float x = 0, y = 0; };
struct Pic {
    ID2D1RenderTarget* t;
    ComPtr<ID2D1SolidColorBrush> b;        // brushes belong to the thing that is painted on
    ID2D1SolidColorBrush* ink(Col c);
    D2D1_MATRIX_3X2_F start;
    vector<D2D1_MATRIX_3X2_F> stack;
    explicit Pic(ID2D1RenderTarget* t_);
    ~Pic();
    void push(float x, float y, float sx = 1, float sy = 1, float deg = 0); // moved, turned and scaled until pop()
    void pop();
    void rect(Rc r, Col c, float rad = 0);
    void ell(float x, float y, float rx, float ry, Col c, float deg = 0);
    void sky(Rc r, Col top, Col bottom);
    void glow(float x, float y, float r, Col c);
    void line(float x1, float y1, float x2, float y2, float w, Col c);
    void shape(const vector<P2>& p, Col c, bool round = true); // closed and filled
    void curve(const vector<P2>& p, float w, Col c, bool round = true);
    void img(ID2D1Bitmap* b, Rc r, float a = 1);
};
vector<uint32_t> pic_pixels(int w, int h, const std::function<void(Pic&)>& f);
void pic_on(HDC dc, int w, int h, const std::function<void(Pic&)>& f); // onto a 32 bit picture, over what is there

// A window that paints itself into a small bitmap and hands that to Windows. It is painted
// only when something changed; while nothing moves the program sleeps.
struct Surface {
    HWND h = nullptr;
    HMONITOR mon = nullptr;
    int px = 0, py = 0, pw = 0, ph = 0;
    float s = 1;
    float alpha = 1, offy = 0;
    bool dirty = true, moving = false, shown = false, dead = false;
    bool rtl = false, focusable = false, through = false, panel = false;
    bool closing = false;
    bool quiet = false; // takes the keyboard only when it is clicked
    bool stays = false, lays_itself = false; // is there all day: see oled.cpp; it moves what is in it by itself
    Spring open;
    float mx = -1e6f, my = -1e6f;
    uint64_t hot = 0, held = 0;
    vector<Hit> hits;
    Edit* focus = nullptr;

    virtual ~Surface();
    virtual void paint() = 0;
    virtual void before() {}                // it is about to be painted and may still get another size
    virtual void painted() {}               // the picture is there: raw() may be drawn into before it is shown
    unsigned* raw();                        // its pixels, pw in a row; nullptr: there are none yet
    virtual bool key(WPARAM) { return false; }
    virtual void wheel(int) {}
    virtual void left() {}
    virtual void closed() {}
    virtual LRESULT message(UINT, WPARAM, LPARAM, bool&) { return 0; }

    void create(bool topmost, const wchar_t* title = L"Barq");
    void place(int x, int y, int w, int h_); // screen pixels
    void show(bool animated = false);
    void hide(bool animated = false);
    void touch() { dirty = true; }
    void render();
    void push(const RECT* part = nullptr);  // part: only this has changed since the last time
    bool step(float dt); // true while it wants more frames
    void event(int kind, int wheel_ = 0);

    float W() const { return pw / s; }
    float H() const { return ph / s; }
    float to(uint64_t key, float target, float speed = 20, float damp = 1); // springs there
    void set_to(uint64_t key, float value) { springs[key] = {value, 0}; }
    float springs_at(uint64_t key) { return springs[key].x; }
    float glide(uint64_t key, float x) { // a number that got one digit longer is not worth an animation, a new widget is
        if (auto i = springs.find(key); i != springs.end() && std::abs(i->second.x - x) < 14 && std::abs(i->second.v) < 1) set_to(key, x);
        return to(key, x, 24);
    }
    bool over(uint64_t i) const { return hot == i; }
    float hov(uint64_t i) { return to(i ^ 0x5bd1e995, hot == i ? 1.f : 0.f, 26); }

    void fill(Rc r, float rad, Col c);
    void stroke(Rc r, float rad, Col c, float w = 1);
    void glass(Rc r, float rad, float solid = 0);
    void shadow(Rc r, float rad, float size, float a);
    void text(const wstring& t, Rc r, float size, Col c, int align = LEFT, int weight = 400, int flags = 0);
    float tw(const wstring& t, float size, int weight = 400);
    void glyph(wchar_t g, Rc r, float size, Col c);
    void emoji(const wchar_t* e, Rc r, float size);
    void img(ID2D1Bitmap* b, Rc r, float rad = 0, float a = 1);
    void ring(float cx, float cy, float rad, float w, float v, Col c, Col back);
    void line(float x1, float y1, float x2, float y2, Col c, float w = 1);
    void spark(Rc r, const float* v, int n, Col c);
    void clip(Rc r);
    void unclip();
    void trim_hits(size_t from, Rc area); // what is scrolled away can not be clicked

    void hit(uint64_t i, Rc r, Fn fn, int want = CLICK, const wstring& tip = L"");
    void toggle(uint64_t i, Rc r, bool on, std::function<void(bool)> fn);
    void slider(uint64_t i, Rc r, float v, std::function<void(float)> fn, wchar_t icon = 0);
    void button(uint64_t i, Rc r, wchar_t icon, const wstring& label, std::function<void()> fn, bool primary = false);
    void iconbtn(uint64_t i, Rc r, wchar_t icon, std::function<void()> fn, const wstring& tip = L"", float size = 14);
    void segs(uint64_t i, Rc r, const vector<wstring>& labels, int cur, std::function<void(int)> fn);
    void field(uint64_t i, Rc r, Edit& e, const wstring& hint, wchar_t icon = 0);
    void dots(float x, float cy, int n, int at); // which one of several, from top to bottom
    void pic(Rc r, float units, const std::function<void(Pic&)>& f); // drawn by hand; so many units are as wide as the place
    void area(uint64_t i, Rc r, Edit& e, const wstring& hint, float size, Col c); // several lines

private:
    void edit_put(Edit& e, const wstring& s);
    void edit_key(Edit& e, WPARAM w);
    void edit_mouse(Edit& e, const Ev& ev);
    void edit_copy(Edit& e, bool cut);
    void edit_paste(Edit& e);
    Rc m(Rc r) const { if (rtl) r.x = W() - r.x - r.w; return r; }
    std::unordered_map<uint64_t, Spring> springs;
    HDC mem = nullptr;
    HBITMAP bmp = nullptr;
    int bw = 0, bh = 0;
    ULONGLONG last = 0;
    float dt = 0;
    bool wants = false, tracking = false;
    friend void save_shot(const wstring&, vector<Surface*>, int, int, const vector<uint32_t>*);
    friend bool frame();
    static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
};
struct Window : Surface { // one that can be moved, like that of any program
    LRESULT message(UINT m, WPARAM w, LPARAM l, bool& done) override;
    void start(int w, int h_, const wchar_t* title); // in the middle of the screen with the mouse, not shown yet
    void drag() { held = 0, ReleaseCapture(), SendMessageW(h, WM_NCLBUTTONDOWN, HTCAPTION, 0); }
};
extern vector<Surface*> surfaces;
void gfx_init();
bool frame();             // paints what needs it; true while something moves
void touch_all();
ComPtr<ID2D1Bitmap> make_bitmap(const void* bgra, int w, int h);
ComPtr<ID2D1Bitmap> decode_image(const string& bytes, int max_size, Col* mean = nullptr);
extern ComPtr<IWICImagingFactory> wic;
extern ComPtr<ID2D1Factory> d2;
void save_shot(const wstring& file, vector<Surface*> list, int w, int h, const vector<uint32_t>* back = nullptr);
void tip_show(const wstring& t, RECT near_, bool above);
void tip_hide();
float dpi_of(HMONITOR m);

// ---------------------------------------------------------------- wallpaper
struct Wall {
    HMONITOR mon = nullptr;
    int w = 0, h = 0;
    vector<uint32_t> px;       // small and blurred
    ComPtr<ID2D1Bitmap> bmp;
};
Wall* wall_of(HMONITOR m);
vector<uint32_t> demo_wall(int w, int h);
void wall_load();              // reads the pictures and the accent colour again
extern Col wall_accent;

// ---------------------------------------------------------------- what the system says
struct Disk { wchar_t letter; double free_, total; };
struct Stats {
    float cpu = 0, ram = 0, gpu = -1, gpu_temp = -1, vram = -1;
    double ram_used = 0, ram_total = 0, down = 0, up = 0;
    float hist[36]{};
    vector<Disk> disks;
};
struct Day { wstring name; int code; float hi, lo; };
struct Hour { int hour; float t; int code, rain; bool day; };
struct Weather { bool ok = false, day = true; float t = 0, feels = 0; int code = 0; wstring city; vector<Day> days; vector<Hour> hours; };
struct Media {
    bool any = false, playing = false;
    wstring title, artist, app, key; // key: which one of several
    size_t pic = 0;
    bool told = false; // the island has said that it plays, or decided not to
    bool quick = false; // the title before it was left after a moment: somebody is flicking through clips
    ULONGLONG since = 0; // when this title came
    double pos = 0, dur = 0;
    ULONGLONG at = 0;
    ComPtr<ID2D1Bitmap> art;
    Col tint = rgb(0x888888);
    double now() const { double p = pos + (playing ? (GetTickCount64() - at) / 1000.0 : 0); return dur > 0 && p > dur ? dur : p; }
};
struct Sound { float vol = 0; bool mute = false; wstring name, dev; vector<std::pair<wstring, wstring>> outs; };
struct Radios { int wifi = -1, bt = -1; wstring net; bool wired = false, online = false; };
struct Timer_ { bool on = false, paused = false, focus = false; double total = 0, left = 0; ULONGLONG at = 0;
    double now() const { double l = left - (on && !paused ? (GetTickCount64() - at) / 1000.0 : 0); return l < 0 ? 0 : l; } };
struct Todo { wstring t; bool done; };
struct Clip { wstring t; bool pinned = false; ULONGLONG at = 0; };

extern Stats stats;
extern Weather weather;
extern Media media;
extern Sound sound;
extern Radios radios;
extern Timer_ timer_;
extern vector<Todo> todos;
extern vector<Clip> clips;
extern wstring lang_now; // keyboard language of the window in use

void sys_init();
void stats_tick(bool gpu);
void set_volume(float v);
void set_mute(bool m);
void set_output(const wstring& dev);
void brightness_get(std::function<void(float)> done); // -1: no screen answers
void brightness_set(float v);
void media_init();
void media_again();
void media_cmd(int c);                     // -1 back, 0 play or pause, 1 next
void media_seek(double sec);
void radios_get();
void radio_set(bool bluetooth, bool on);
void weather_load();
struct City { wstring name; float lat, lon; };
void city_find(const wstring& q, std::function<void(vector<City>)> done);
const wchar_t* weather_emoji(int code, bool day);
wstring weather_text(int code);
bool dark_mode();
void set_dark_mode(bool on);
void power(int what);                      // 0 lock 1 sleep 2 restart 3 off 4 sign out
wstring time_text(bool seconds = false);
wstring date_text(const wchar_t* f);
wstring clock_text(int minutes);           // after midnight, written like the clock
wstring mmss(double sec);
void todos_save();
void clip_changed();
void clip_use(const wstring& t, bool paste);
void timer_start(double sec, bool focus);
bool full_screen(HMONITOR m);
void game_fit();                           // a game without a frame that the bar pushed down goes to the corner of the screen
#ifdef BARQ_PROF
extern HWND test_front;
#endif
extern vector<Media> tunes;                // everything that plays or waits; media is the one shown
extern Media tune_said;                    // what the island tells about
void media_pick(const wstring& key);
void media_step(int by);
void island_touch();
struct AppVol { wstring name, path; float vol = 1; bool mute = false, on = false; };
extern bool vols_wanted;                   // the island is open and wants to know them too
int vol_of(const wstring& app);            // -1: this program makes no sound
extern vector<AppVol> vols;                // programs that make a sound, while quick settings are open
void vols_read();
void vols_drop();
void vol_set(size_t i, float v);
void vol_mute(size_t i, bool m);
void media_pause();                        // everything that plays
void read_text(vector<uint32_t> px, int w, int h, std::function<void(wstring)> done);
wstring read_languages();

// ---------------------------------------------------------------- programs
struct Win { HWND h; wstring title, key, path; HMONITOR mon; bool min, flash; };
struct App { wstring name, target, args, key, low, on; }; // on: of a pinned one, the names of the screens whose docks show it; nothing: all of them
extern vector<Win> wins;
extern vector<App> all_apps, pins;
extern unsigned apps_gen;                  // another number: the list of programs has changed
extern HWND fg;                            // the window in use, never one of ours
void apps_init();
bool wins_refresh();                       // true if something changed
void apps_scan();                          // fills all_apps in the background
void pins_load();
void pins_save();
wstring app_key(const wstring& path, const wstring& args = L"");
bool pinned(const wstring& key);
void pin(const App& a, bool on);
bool pin_here(const App& a, HMONITOR m);   // the dock of this screen shows it
void pin_off(const App& a, HMONITOR m);    // from this dock, or from all of them where they are all the same
void pin_only(const App& a, HMONITOR m);   // in this one alone; no screen: in all of them
void launch(const App& a, bool admin = false, HMONITOR on = nullptr);
void activate(HWND h);
wstring window_path(HWND h);
ID2D1Bitmap* icon(const wstring& target);  // null until it is there
void icons_trim();
void text_trim(ULONGLONG age);              // gfx.cpp: ready lines of text nobody painted for so long
void plates_drop();                         // gfx.cpp: the ready glass, when the wallpaper is another one
wstring app_name(const Win& w);

// ---------------------------------------------------------------- the taskbar of Windows
struct TrayIcon { HWND h; UINT uid, msg, ver; GUID guid; bool has_guid, hidden; wstring tip; ComPtr<ID2D1Bitmap> bmp; HICON hi; };
extern vector<TrayIcon> tray;
void tray_start();
void tray_stop();
void tray_click(const TrayIcon& t, bool right);
void taskbar_hide(bool hide);
void taskbar_keep();                       // Explorer likes to bring it back
bool explorer_there();                     // it has its taskbar
bool explorer_waits();                     // Barq is earlier than Explorer
void explorer_await(std::function<void(int)> then); // 1: its taskbar answers, 2: the desktop is there as well
void shell_room();                         // asks once more for the room at the edge of the screens
void icons_again();                        // those that could not be had
void restore_everything(DWORD by = 0);                 // also run by the guard when we are gone
int guard_main(DWORD pid);
void icons_desktop(bool show);
void mark_restore();
struct Room { int top, bottom, floor; bool settled; };
Room room_at(int edge, int given, int size, int strip);
bool reserve(HWND h, HMONITOR m, UINT edge, int size, int* floor); // false: the taskbar of Windows still keeps its strip, ask again
void taskbar_nudge(bool hard);
void unreserve(HWND h);
void shell_settle();                       // once a second
void keys_start();                         // or stops, as the settings say
void keys_stop();

// ---------------------------------------------------------------- prayer, days, the sky (pray.cpp)
struct Method { const wchar_t *id, *en, *arb; double fajr, isha; int isha_min, maghrib_min; };
extern const vector<Method> pray_methods;
const Method& pray_method();
void pray_calc(int y, int m, int d, double lat, double lon, double zone, const Method& k, bool hanafi, bool ramadan, int out[6]);
struct PrayNow {
    int m[6];        // Fajr, sunrise, Dhuhr, Asr, Maghrib, Isha: minutes after midnight
    int next, left;  // the next one, and in how many seconds
    float part;      // how much of the way there is gone
    int stage = 0;   // 1: the call to prayer, 2: waiting for the iqamah, 3: the prayer begins, 0: nothing of these
    int cur = -1;    // whose
    int togo = 0;    // seconds until the iqamah, or until the call is over where there is none
    float done = 0;
};
PrayNow pray_now();
int iqama_min(int n, bool friday);         // minutes after the call, 0: none
int iqama_at(const PrayNow& p, int n);     // minutes after midnight, -1: none
wstring pray_words(const PrayNow& p, bool seconds = false); // "iqamah in 12 min"
bool pray_watch(PrayNow& p);               // the island counts down
enum { SAY_SOON, SAY_ADHAN, SAY_TOGO, SAY_NEAR, SAY_IQAMA };
bool pray_home();
bool pray_ready();
void pray_reset();
void pray_tick();
void pray_say(int n, int what, int minutes, bool really);
const wchar_t* pray_name(int n, bool today = true);
wstring left_text(int sec);
wstring span_text(int sec);
wstring town();
struct Hijri { int y, m, d; };
Hijri hijri_of(const SYSTEMTIME& t);
const wchar_t* hijri_month(int m);
wstring hijri_text(bool year);
bool hijri_on();
SYSTEMTIME today();
SYSTEMTIME day_plus(SYSTEMTIME t, int days);
struct Soon { wstring name; const wchar_t* emo; SYSTEMTIME day; int days; wstring key; unsigned col = 0; int span = 354; }; // key: which one, "@9" for Ramadan; span: how many days the ring on its card stands for
vector<Soon> soon_list();
wstring days_text(int n);
bool date_read(const wstring& s, SYSTEMTIME& o);
wstring zikr_text(wstring& head);
void zikr_next();
struct Beads { const wchar_t* word; int n, of, step, today; };
Beads beads();
void beads_count(int by);
void sun_times(int m[6]);
bool day_light();
Col sky_colour();
void sky_tick(bool now);

// ---------------------------------------------------------------- small helpers (handy.cpp)
void lens_open(int mode);                  // 0 text, 1 colour
void lens_soon(int mode);
struct Place { wstring key, mon, title; int show; RECT r; };
struct Layout { wstring name; vector<Place> v; };
extern vector<Layout> layouts;
void layouts_load();
void layout_keep(wstring name);
void layout_apply(size_t i);
void layout_drop(size_t i);
void layout_menu(POINT p);
Place place_of(const Win& w);
bool place_put(const Win& w, const Place& p); // false: that screen is not there
bool is_game(const wstring& path);         // lower case
struct Battery { wstring name; int pct; wchar_t icon; bool plugged; };
extern vector<Battery> bats;
void bats_read();
struct Play { bool on = false, force = false; wstring name, path; HWND h = nullptr; double sec = 0; };
extern Play play;
void play_tick();
void play_quit();
struct Played { wstring name; int today, week; wstring exe; };
vector<Played> played_list();

// ---------------------------------------------------------------- what was open the last time (again.cpp)
void again_init();
void again_tick();
int again_left();                          // how many of them are not open now
vector<App> again_apps();
void again_open();
void again_open(const vector<App>& v);
void again_drop();
void again_sample();                       // shows what the question looks like

// ---------------------------------------------------------------- the task manager (tasks.cpp)
void tasks_open();                         // or that of Windows, as the settings say
bool tasks_on();
void tasks_tick();

// ---------------------------------------------------------------- moving wallpapers and characters
// They live in a process of their own (Barq.exe --live), which is only there while one of them is wanted.
struct Scene { // a still picture, and the bits on it that move
    struct Bit { Rc box, was; bool dirty = true; int n = 0; float keep = 0; }; // keep: so much of its lower end looks as before
    float W, H, k;                         // k: 1 on a screen 1080 pixels high
    vector<Bit> bits;                      // from back to front
    Scene(float w, float h) : W(w), H(h), k(std::min(h / 1080, w / 900)) {} // an upright screen is high, but narrow
    virtual ~Scene() {}
    virtual void back(Pic& p) = 0;
    virtual void draw(Pic& p, Bit& b) = 0;
    virtual bool cuts() const { return false; } // it can also put itself together from ready parts:
    virtual void put(uint32_t*, RECT, Bit&) {}  // onto the dots of this part of the screen
    virtual void step(float dt, P2 mouse) = 0; // marks what has to be painted again
    bool live = false;                     // on a screen, not a little picture of it
    bool stale = false;                    // the still picture has to be painted anew as well
    bool deep = false;                     // the mouse moves the view: it is painted a little larger than the screen
    virtual P2 near_(const Bit&) const { return {}; } // how much more than the back this one moves then
    virtual Col lamp() const { return {0, 0, 0, 0}; } // a light that goes with the mouse
};
struct SceneKind { const wchar_t *id, *en, *arb; };
extern const vector<SceneKind> scene_kinds;
std::unique_ptr<Scene> scene_make(const wstring& kind, int w, int h);
void scene_still(Pic& p, const wstring& kind, int w, int h); // one moment of it
struct Gif { // or any other picture, which then is one single frame
    HANDLE f = INVALID_HANDLE_VALUE;       // opened so that the file can still be moved or deleted
    ComPtr<IWICBitmapDecoder> d;
    UINT n = 0, w = 0, h = 0, at = 0;
    vector<uint32_t> px, before;
    int undo = 0;
    RECT last{};
    Gif() {}
    Gif(const Gif&) = delete;
    ~Gif() { shut(); }
    void shut();
    bool open(const wstring& file);
    int next();                            // paints the next frame onto px, returns how long it stays in ms
};
struct Film { // read without its sound, at the size of the screen
    struct In;
    std::unique_ptr<In> in;
    UINT w = 0, h = 0;
    vector<uint32_t> px;
    Film();
    ~Film();
    bool open(const wstring& file);
    int next(int w, int h, int least);     // the picture of this moment onto px; returns when to come again, in ms, 0: it can not be read
};
bool film_still(const wstring& file, int w, int h, vector<uint32_t>& out);
wstring live_file(const wstring& kind);    // of "gif:..." and "vid:...", otherwise nothing
float loud_now();
void hours_tick();                         // a picture for each part of the day
struct PetKind { const wchar_t *id, *en, *arb; };
extern const vector<PetKind> pet_kinds;
enum { PET_IDLE, PET_WALK, PET_RUN, PET_SIT, PET_SLEEP, PET_HELD, PET_FALL };
struct Pose { int st = PET_IDLE; float phase = 0, t = 0, squash = 0; bool blink = false, happy = false; };
void pet_draw(Pic& p, const wstring& kind, const Pose& o); // 120 units wide and high, looks to the right
void pets_build();
UINT pets_tick();                          // moves them, returns in how many ms it wants to be asked again; 0: there are none
void pets_slow(const vector<std::pair<HWND, RECT>>& open, bool rest); // once a second
void cut_out(vector<uint32_t>& px, int w, int h);
wstring pet_file(const wstring& kind);     // of an own picture, "own:x.gif"
extern bool pets_now;                      // somebody has been touched: ask at once
wstring mon_name(HMONITOR m);
string live_key(HMONITOR m);
wstring live_of(HMONITOR m);               // "zombies", "gif:C:\\x.gif" or nothing
void live_sync();                          // starts, tells or ends that process, as the settings say
void live_tick(bool rest);
void live_say(const wstring& s);           // from there to Barq
void live_end();
int live_main(DWORD parent);
vector<HMONITOR> screens_all();            // the main one first
bool picture_read(const wstring& file, int w, int h, vector<uint32_t>& out); // fills that size
wstring wall_now(HMONITOR m);
void wall_set(HMONITOR m, const wstring& file); // the wallpaper of Windows; no screen: all of them
void wall_back(HMONITOR m);                // the one from before
bool wall_had(HMONITOR m);

// ---------------------------------------------------------------- the pieces
struct Note { wstring emo; wchar_t icon = 0; wstring title, sub; Col col{0, 0, 0, 0}; bool now = false; std::function<void()> act; wstring pic; }; // now: also while Barq keeps quiet; act: a click on it; pic: the icon of this program
void note_say(const Note& n, int ms, bool all = false); // the island tells it
void banner_show(const wchar_t* emo, const wstring& title, const wstring& sub, int ms, bool always); // over a game
void notes_save();
void shell_build(bool anew = true);        // bars, docks, islands for all screens; anew: also those that are right already
void shell_tick();
void shell_update(bool layout = false);
void shell_full_screen();
void island_say(int what);                 // 0 volume 1 track 2 timer 3 language 4 copied
void panel_open(const wchar_t* which, RECT anchor, HMONITOR m);
void panel_toggle_key(const wchar_t* which);
void panels_close();
void panels_touch();
bool panel_is(const wchar_t* which);
void menu_shell(POINT p, const wstring& item, int zone);
void settings_open(const wchar_t* page = L"");
void settings_touch();
void settings_walls();                     // the wallpapers have changed: new little pictures
void cards_build();
void cards_tick(bool minute);
void calm_tick();
void calm_start();
void calm_end();
extern bool calm_on;
void glass_apply();                        // glass behind other programs
void glass_refresh();
void glass_end();
void overlay_build();
void overlay_tick();
// ---------------------------------------------------------------- the notifications of Windows
struct News { wstring title, text; };
extern int news_state;                     // 0 off, 1 runs, 2 Windows does not allow it, 3 being asked
void news_sync();
void news_again();
void news_tick();
bool news_wants(const wstring& id);
// ---------------------------------------------------------------- the shelf in the island
extern vector<wstring> shelf;
extern HMONITOR shelf_over;
void shelf_load();
void shelf_open_for(Surface* s);           // files can be dropped onto it
void shelf_close_for(Surface* s);
void shelf_pull(HWND from, vector<wstring> v); // to be called when the button goes down on them
void shelf_remove(const vector<wstring>& v);
wstring shelf_name(const wstring& f);
int popup(HWND owner, POINT p, const vector<std::pair<int, wstring>>& items, int checked = -1); // id 0: line

// ---------------------------------------------------------------- tools
struct Junk { wstring name, sub; vector<wstring> dirs; double bytes = -1; int files = 0; bool on = true; bool bin = false; int days = 0; };
extern vector<Junk> junk;
extern bool junk_busy;
extern double junk_freed;
void junk_scan();
void junk_clean();
double junk_sweep(const wstring& dir, int days, bool remove, int& files); // one folder
struct Tweak { const char* key; const wchar_t *en, *en2, *arb, *arb2; bool admin; struct Val { const wchar_t *path, *name; int on; } vals[4]; };
extern const vector<Tweak> tweaks;
bool tweak_on(const Tweak& t);
void tweak_set(const Tweak& t, bool on);
int tweak_main(const wstring& key, bool on);
struct Startup { wstring name, cmd; HKEY root; bool folder, wow, on; };
vector<Startup> startup_list();
bool startup_set(const Startup& s, bool on);
bool self_start();
void set_self_start(bool on);
bool self_start_gone();                    // there is no entry at all
bool self_start_ours();                    // and it starts this copy
void self_start_renew();
constexpr UINT WM_SIGNIN = 0x8000 + 79;    // Windows has got to its list of programs (early.cpp)
void early_sync();                         // the task that starts Barq at the sign-in, as the switches say
void early_drop();
bool early_enter(bool task);
void early_line();
bool early_line_waits();
void early_ready();
long long signed_in();                     // boots.cpp: when this session began
bool installed_copy();
int install(bool quiet);
int uninstall();

// ---------------------------------------------------------------- what can be added and removed
#ifdef BARQ_PROF // where the time goes: set CL=/DBARQ_PROF before building, then read prof.txt after quitting
struct Prof {
    static inline std::map<string, std::pair<int, double>> all;
    string n;
    LARGE_INTEGER a;
    Prof(string n_) : n(n_) { QueryPerformanceCounter(&a); }
    ~Prof() { LARGE_INTEGER b, f; QueryPerformanceCounter(&b), QueryPerformanceFrequency(&f); auto& p = all[n]; ++p.first, p.second += (b.QuadPart - a.QuadPart) * 1000. / f.QuadPart; }
};
#define PROF(n) Prof prof_(n)
#else
#define PROF(n) (void)0
#endif
struct Kind { const wchar_t *id, *en, *arb; wchar_t icon; };
extern const vector<Kind> bar_kinds, card_kinds;
extern const wchar_t *bar_left, *bar_right; // the defaults
void tray_keep();
vector<HWND> glass_windows();
Surface* demo_surface(const wchar_t* which, int x, int y, float scale = 1); // for the sample pictures
Surface* demo_card(const wchar_t* kind, int x, int y, float zoom);
Surface* demo_calm();
Surface* demo_settings(const wchar_t* page, int x, int y);
Surface* demo_tasks(int x, int y);

// ---------------------------------------------------------------- tools for windows (wintools.cpp)
bool win_on_top(HWND h);
void win_top(HWND h);                      // always in front, or no longer
int win_pale(HWND h);                      // how solid it is, in percent
void win_pale_set(HWND h, int pct);
vector<HWND> pale_windows();
vector<HWND> top_windows();
struct ZoneSet { const wchar_t *id, *v; };
const vector<ZoneSet>& zone_sets(bool tall);
wstring zones_now(bool tall);
wstring zones_split(const wstring& s, float px, float py, bool across);
extern const char* const corner_keys[4];   // top left, top right, bottom left, bottom right
void tabs_key(int what);
void dim_sync();
void hide_all();
void wintools_key(int n);
void wintools_sync();
void wintools_windows();
void wintools_end();

// ---------------------------------------------------------------- modes, screen time, the microphone, new releases
struct Seen { App app; vector<Place> at; };  // a program and the places of its windows (again.cpp)
vector<Seen> seen_now();                     // everything that is open, games as well
string seen_text(const vector<Seen>& v);
vector<Seen> seen_read(const string& s);
void seen_open(const vector<Seen>& from, const vector<App>& v, bool place); // v: which of them
inline bool hushed() { return cfg.b("mode.hush", false) || (timer_.on && timer_.focus && cfg.b("focus.quiet", true)); } // only what somebody just asked for is told (Note::now)

struct Mode { wstring id, name; wchar_t icon; };
vector<Mode> modes_list();
extern const wchar_t mode_icons[12];
const char* mode_key(const wstring& id, const char* what); // "mode.work.wall", stays valid
const vector<Seen>& mode_apps(const wstring& id);
void mode_apps_set(const wstring& id, const vector<Seen>& v);
wstring mode_add();                          // one of your own, returns its id
void mode_drop(const wstring& id);
void mode_start(const wstring& id);          // nothing: back to how it was
void mode_toggle(const wstring& id);
wstring mode_sub(const wstring& id);         // what it does, in a few words
void mode_row(Surface* s, Rc r);             // one button for each of them
bool barq_go(const wstring& what);           // "mode:work", "back", "usage", "mic", "modes": from Start and the command line
void own_keys();                             // takes or gives back the shortcuts of all these
void own_key(int n);

void usage_front();                          // another window may be in front
void usage_tick(bool locked);                // once a second
void usage_quit();
void usage_open();
void usage_delete();

void mic_init();                             // or stops, as the settings say
bool mic_any();                              // there is a microphone
bool mic_muted();                            // and nobody hears it
void mic_toggle();
void mic_mark(Surface* s, Rc r, float a);    // the red sign

void update_tick();
void update_look(bool asked);                // asks now
void update_go();                            // fetches, checks and changes to it: only after a click
struct Update { enum { NONE, LOOKS, NEW, LOADS, BAD, SAME } st = NONE; wstring version, why; };
extern Update update_;
wstring update_before();                     // the version from before that can come back, or nothing
void update_undo();
bool swap_in(const wstring& from, const wstring& to, const wstring& before); // the new file takes its place, the old one is kept

// ---------------------------------------------------------------- small things for the day (daily.cpp)
void focus_start();
bool focus_over();
int focus_round();                         // which one it is, 0: none runs
void off_in(int minutes, int what = 0);    // what: as power(), 0: the one of the settings
void off_cancel();
int off_left();                            // seconds
wstring off_words();
vector<wstring> habit_names();
void habit_add(wstring n);
void habit_drop(size_t i);
void quran_read();
bool daily_size(const wstring& kind, SIZE& z);
bool daily_click(const wstring& kind);
bool daily_card(Surface& u, const wstring& kind, Rc r);
void daily_tick();

// ---------------------------------------------------------------- reminders, Ramadan, adhkar, night light (remind.cpp, day.cpp, night.cpp)
struct NoteAct { wstring t; std::function<void()> f; bool main = false; };
void note_ask(const Note& n, int ms, vector<NoteAct> acts, std::function<void()> body, bool all = true); // the island tells it, with buttons
void note_drop();                          // away with what it says
bool note_busy();                          // it says something now
bool remind_typed(const wstring& q, wstring& name, wstring& sub); // "remind me ...": what Start shows for it
void remind_start(const wstring& q);
void remind_open(const wstring& typed);
void remind_open_day(int y, int m, int d);
int remind_day(int y, int m, int d);       // how many there are on that day
void remind_tick(bool busy);
enum { FAST_IFTAR = 1, FAST_SUHOOR, FAST_IMSAK };
struct Fast { int what = 0, at = 0, left = 0; float part = 0; }; // until when: minutes after midnight, seconds that are left
Fast fast_now();
bool fast_watch(Fast& f);                  // the island counts down
wstring fast_words(const Fast& f);
void fast_row(Surface& u, Rc c);
bool iftar_now();
void adhkar_open();
void adhkar_close();
void adhkar_later();
bool day_go(const wstring& what);          // "barq:reminders" and so on, from Start
void day_tick(bool locked);                // once a second, all of them
void night_tick();
void night_try();                          // for five seconds
void night_end();
bool night_changed();                      // the colours of a screen are not its own now
void night_restore();
Surface* demo_remind(int x, int y);
Surface* demo_adhkar(int x, int y);

// ---------------------------------------------------------------- screenshots to draw on, file search and units in Start
// (shot.cpp, files.cpp, units.cpp)
void shot_open();
void shot_soon();                          // after the panel it was started from is gone
void shot_keys();                          // takes the shortcut, or gives it back
extern bool shot_key_free;                 // false: another program has that shortcut
wstring shot_dir();
void shot_dir_ask(HWND h);
struct FileHit { wstring path, name, dir; };
void files_find(const wstring& q, std::function<void(vector<FileHit>)> done); // from the index of Windows; says nothing if there is none
void files_stop();
bool file_fits(const wstring& name, const wstring& q);
struct UnitHit { wstring out, in; };
vector<UnitHit> units_find(const wstring& q);

// ---------------------------------------------------------------- characters that talk, snow and rain, drawing on the screen, GIF recording, photo card, QR
// (fun.cpp, pals.cpp, snow.cpp, ink.cpp, gif.cpp, photo.cpp, qr.cpp)
void fun_tick();                           // once a second
void fun_keys();                           // takes the shortcuts, or gives them back
void fun_key(int n);                       // 0: draw on the screen, 1: record a GIF
extern bool fun_key_free[2];
void fun_soon(int n);                      // the same, after the panel it was started from is gone
bool fun_go(const wstring& what);          // "draw", "gif", "qr:https://...", from Start and the command line
void fun_config(const string& key);
void ink_open();                           // or away again
void gif_open();                           // or stop
void pets_say(int what, int n);            // in the process of the characters
wstring snow_kind();                       // what falls now: "snow:2", "rain:1" or nothing
void snow_build();
void snow_slow(bool rest);                 // once a second
ULONGLONG snow_run(ULONGLONG now);         // returns when it wants to go on
void snow_end();
bool photo_size(const wstring& kind, SIZE& z);
bool photo_click(const wstring& kind);
bool photo_card(Surface& u, const wstring& kind, Rc r); // "photo", and "photo:side" on the board
void photo_ask(HWND h, bool folder);
void photo_again();
void photo_gone(int which = 0);            // 0 the card, 1 the board
void photo_tick();
void qr_open(const wstring& text);
bool is_link(const wstring& s);
bool qr_typed(const wstring& typed, wstring& what, bool& link); // "qr ..." or a link
// from shot.cpp
void mark_draw(Pic& p, int kind, const vector<P2>& at, Col c, float w); // 0 arrow, 1 box, 2 pen
RECT mark_box(int kind, const vector<P2>& at, float w);
void shot_pick(const wstring& hint, std::function<void(RECT)> done); // only which part of the screen
string png_bytes(const vector<uint32_t>& px, int w, int h);
bool picture_copy(const vector<uint32_t>& px, int w, int h, const string& png);
wstring shot_name(const wchar_t* ext);     // of a new file in that folder

// ---------------------------------------------------------------- files: preview, folders in the dock, pictures, names, Downloads, disks
// (peekfile.cpp, dockdirs.cpp, filetools.cpp, disks.cpp, downloads.cpp, pdf.cpp; their windows share filewin.h)
void files_drag(HWND from, const vector<wstring>& v, std::function<void()> after); // shelf.cpp: takes them along with the mouse
bool files_go(const wstring& what);        // "pictures", "rename", "tidy", "disk", "health": from Start and the settings
void files_sync();                         // starts or stops what watches, as the settings say
void files_tick();                         // once a second
void files_end();
wstring downloads_dir();                   // that of Windows, or the one chosen in the settings
void downloads_ask(HWND h);
bool peekfile_key(DWORD vk, bool down);    // on the thread of the keyboard hook; true: the key is ours
void peekfile_show(const wstring& file);
bool dockdir_is(const App& a);             // this pin is a folder
void dockdir_open(const App& a, RECT anchor, HMONITOR m);
void dockdir_pin(const wstring& dir);
void dockdir_ask(HWND h);
void dockdir_take(Surface* dock);          // folders can be dropped onto it
void dockdir_leave(Surface* dock);
bool open_with(const App& a, const vector<wstring>& files, bool really); // false: this one takes no files
void pictures_open();
void rename_open();
void tidy_open();
void disks_open(int tab);                  // 0 what takes the room, 1 health
void disks_tick();
wstring down_line();                       // "film.zip 45 MB · 3 MB/s" for the resting island, or nothing
int pdf_main(const wstring& file, int side); // a process of its own reads the PDF, and is gone afterwards
bool pdf_page(const wstring& file, int side, string& png, int& pages);

// ---------------------------------------------------------------- themes, locks, who listens, connections, ping, games, headphones, plain text
// (more.cpp calls them all; themes, lock, uses, conns, ping, games, helper, outs, plain .cpp)
// The search of the settings (lookup.cpp). While the pages are gone through for it nothing is painted, and "row_heard" is told.
enum { LK_ROW, LK_BUTTON, LK_HEAD, LK_EXTRA, LK_PAGE };
struct Lookup {
    int kind = LK_ROW, nth = 0;            // nth: there may be several of the same name on one page
    wstring page, title, sub, extra, other, sub2, where, where2; // "other" and the twos: in the other language
    wchar_t icon = 0;
    bool off = false;                      // not there now, because what it belongs to is switched off
    wstring near_; int near_nth = 0;       // what is there in its place
    wstring n1, n2, more, little;          // ready to be compared
};
extern bool gathering;
extern std::function<void(int, const wstring&, const wstring&, Rc)> row_heard;
void lookup_ready(Lookup& e);
vector<int> lookup(const vector<Lookup>& l, const wstring& text); // the best first
struct Rows { // what a settings page lends to parts of it that live in other files
    float x = 0, w = 0, y = 0;
    virtual void head(const wchar_t* t) = 0;
    virtual Rc row(const wstring& t, const wstring& sub, float h = 58, float right = 210, wchar_t ic = 0) = 0;
    virtual void sw(const wchar_t* t, const wchar_t* sub, const char* k, bool def) = 0;
    virtual void num(const wchar_t* t, const wchar_t* sub, const char* k, float lo, float hi, float def, const wchar_t* f, float step = 1, float show = 1) = 0;
    virtual void pick(const wchar_t* t, const wchar_t* sub, const char* k, const wchar_t* def, vector<std::pair<const wchar_t*, const wchar_t*>> o, float wide = 0) = 0;
    virtual void drop_row(uint64_t k, const wstring& t, const wstring& sub, wchar_t ic, std::function<void()> f) = 0;
    virtual void chips(vector<std::pair<wstring, std::function<void()>>> v, uint64_t seed) = 0;
};
void more_init();
void more_tick(bool locked);               // once a second
void more_changed(const string& key);      // a setting
void more_windows();                       // windows came, went or changed places
void more_key(int n);
void more_end();
wstring who_name(const wstring& who);      // of a file, or of a package ("Name_hash")
wstring who_icon(const wstring& who);
bool more_go(const wstring& what);         // "barq:games" and so on
bool more_test(WPARAM w, LPARAM l);        // for tests

void early_rows(Surface& u, Rows& s);       // early.cpp
void themes_rows(Surface& u, Rows& s);
void themes_drop();                        // the settings are closed

// ---------------------------------------------------------------- what can be done from the island (isle.cpp)
struct Near { bool on = false, paused = false, watch = false, focus = false; wstring name, t; float full = 0; int more = 0; };
extern bool demo_isle;                     // a sample picture of just these
Near timers_first();                       // the timer that ends first, or the stopwatch
void timers_do(int what);                  // with that one: 0 pause or go on, 1 a minute more, 2 stop
void timers_more(double sec);              // one more, without a name
struct IsleCopy { wchar_t icon = 0; wstring t; Col col{0, 0, 0, 0}; vector<NoteAct> acts; };
extern IsleCopy isle_copy;                 // what was copied and what can be done with it; without acts there is nothing to say
bool isle_copied(const wstring& t);
void isle_copied_picture();
int isle_copy_ms();
float isle_copy_w(Surface& u);
void isle_copy_paint(Surface& u, Rc r, float a);
void isle_drop();                          // away with these buttons
void isle_picture(vector<uint32_t> px, int w, int h, const wstring& title, const wstring& sub, const wstring& file);
wstring isle_way(const wstring& s);
extern bool isle_shows;                    // what is being done can be seen on its button, no note is needed
bool isle_away();                          // it makes itself small for a moment
float isle_row_h();                        // 0: no row
float isle_row_w();
void isle_row(Surface& u, Rc r, float a, HMONITOR m);
float isle_strip_h();                      // 0: no timer runs
void isle_strip(Surface& u, Rc r, float a);
enum { PG_TIMER = 1, PG_SOUND };
void isle_open(int page, HMONITOR m);
int isle_page(HMONITOR m);                 // 0: none is open there
P2 isle_page_size();
void isle_page_paint(Surface& u, Rc r, float a);
void isle_sound(HMONITOR m);               // the other sound device, or asks which one
float isle_level(Surface* s, float right, float cy, float a); // the line that moves with the voice, returns how wide it is
void isle_tick();
struct Second { int kind = 0; wstring t, tip; float full = 0; bool paused = false; }; // 1 timer 2 match 3 download
Second isle_second(bool music);            // what stands in the small island
float isle_second_w(Surface& u, const Second& s, bool open);
bool isle_is_second(uint64_t k);           // the mouse is on it
void isle_second_paint(Surface& u, Rc r, float a, const Second& s, bool open);
void isle_rows(Surface& u, Rows& s);
bool island_hot(HMONITOR m);               // shell.cpp: the mouse is on it
bool island_seen_on(HMONITOR m);
bool islands_level(bool draw);             // the resting ones, with the voice
bool waves_voice(float level, float dt);   // waves.cpp; true: there is something new to paint. 0, 0: forget it
wstring match_short();                     // "2 - 1"
wstring down_short();                      // "3 MB/s"
bool calc_typed(const wstring& s, double& v); // a sum, not a mere number
vector<uint32_t> clip_pixels(int& w, int& h); // the picture in the clipboard
bool shot_fits(int w, int h);
void shot_edit(vector<uint32_t> px, int w, int h); // draw on a picture that is there already
void text_from(vector<uint32_t> px, int w, int h); // copies the text in it
struct WinFrame : Window {                 // a window with a name and a sign at its top
    wchar_t sign = 0;
    wstring name;
    float scroll = 0, most = 0;
    WinFrame(wchar_t g, const wchar_t* n) : sign(g), name(n) { focusable = true, rtl = ar; }
    void wheel(int d) override { scroll = std::clamp(scroll - d * 70.f, 0.f, most); }
    bool key(WPARAM k) override { return k == VK_ESCAPE ? hide(true), true : false; }
    Rc frame_();                           // paints it; what is left for the content
    void bar_(Rc list, float at);          // where we are
};

void lock_rows(Surface& u, Rows& s);
void lock_init();
void lock_windows();
void lock_tick(bool locked);
void lock_all();                           // everything that was opened with the PIN is locked again
void lock_end();
bool lock_hides(HWND h);                   // no picture of this one

void uses_sync();
void uses_tick();
void uses_open();
void uses_rows(Surface& u, Rows& s);
extern int uses_now;                       // 1 the camera, 2 the microphone, 3 both
wstring uses_words();                      // who
float uses_mark(Surface* s, float right, float cy, float a); // the sign in the island, returns how wide it is

void conns_tick();                         // only while its page in the task manager is seen
void conns_paint(Surface& u, Rc r, float& scroll, float& most, const wstring& find);

void ping_open();
void ping_tick();
void ping_end();
void ping_rows(Surface& u, Rows& s);
wstring ping_text();                       // "23 ms", or nothing
wstring ping_tip();
bool ping_bad();

struct GameHit { wstring name, id, from; App app; };
vector<GameHit> games_find(const wstring& q, const std::function<int(const wstring&)>& score); // for Start
bool game_go(const wstring& what);         // "game:steam-730"
void games_look();
void games_open();
void games_rows(Surface& u, Rows& s);

void help_tick();
void help_open();
void help_end();
void help_rows(Surface& u, Rows& s);

void outs_event(const wstring& dev, bool here); // a sound output came or went
void outs_rows(Surface& u, Rows& s);
void outs_go();

void plain_key();                          // the clipboard without colours and sizes
void plain_text(const wstring& t);         // this text into the window in front; the clipboard stays as it is
void plain_sync();
void plain_rows(Surface& u, Rows& s);
void plain_end();
extern bool plain_key_free;

// ---------------------------------------------------------------- arranging by hand (arrange.cpp)
struct Carry {                             // what hangs on the mouse
    int kind = 0;                          // 1 a widget of the bar, 2 a program, 3 a card, 4 a program or file that can only go to a screen
    bool in = false, fresh = false;        // over a place for it; it comes from the window of new things
    wstring id, name;
    App app;
    wchar_t ic = 0;
    Surface* from = nullptr;               // has the mouse until it is let go
    bool move = false;                     // dropped over a screen its open window goes there, instead of a new one
    wstring pic = L"";                     // another picture than that of the program
};
bool toss_on();                            // toss.cpp: a program let go over a screen opens there
HMONITOR toss_over(const Carry& c, POINT p, POINT from);
void toss_show(const Carry& c, HMONITOR m);
void toss(const Carry& c, HMONITOR m);
bool toss_waits(const wstring& key);
void toss_end();
wstring screen_say(HMONITOR m);            // nest.cpp: "left screen"
extern Carry carry;
extern bool arranging;
extern int arrange_tab;                    // 0 bar, 1 dock, 2 cards
void arrange_open(int tab = 0);
void arrange_front();
void arrange_step();                       // before a change, for one step back
void arrange_badge(Surface& s, uint64_t k, float x, float y, std::function<void()> away);
void carry_begin(Carry c, POINT p);
bool carry_msg(Surface* s, UINT m, LPARAM l);
POINT mouse_of(const Surface& s);          // on the whole screen
void carry_lost(Surface* s);
int bar_spot(POINT p, wstring& before);    // -1 not on a bar, 0 left, 1 right; before which widget, or at the end
bool dock_spot(POINT p, wstring& before, HMONITOR* m = nullptr);
bool dock_under(Surface* dock, POINT p, App& a, vector<HWND>& win, RECT& at); // what of it lies there; files are held over it
void dock_held(Surface* dock, const POINT* p); // nothing: they are gone again
void shell_arrange();                      // bars and docks are painted again
void card_add(const wstring& kind, const POINT* at = nullptr);
void cards_arrange();

// ---------------------------------------------------------------- mouse across screens, virtual desktops, checking a file, watch over startup, heavy programs
// (across.cpp, spaces.cpp, check.cpp, newcomers.cpp, heavy.cpp; called by more.cpp)
void more_screens();                       // from main.cpp, when they change
void across_sync(bool again);              // starts or stops, as the settings say
void across_tick(bool locked);
void across_changed();
void across_screens();                     // screens came or went
void across_open();
void across_end();
void across_rows(Surface& u, Rows& s);

void spaces_sync();
void spaces_end();
int spaces_count();                        // 0: not wanted
int spaces_at();                           // which one is seen, from 0
wstring spaces_tip();
void spaces_go(int i);
void spaces_wheel(int d);
void spaces_menu(POINT p);
void spaces_paint(Surface& u, Rc r);

void check_open(const wstring& file);      // empty: asks for one
void check_rows(Surface& u, Rows& s);

void newcomers_sync();
void newcomers_tick(bool locked);
void newcomers_end();
void newcomers_rows(Rows& s);

void heavy_tick(bool locked);
void heavy_rows(Surface& u, Rows& s);

// ---------------------------------------------------------------- shortcuts of their own, the quick wheel, commands in Start, sound waves, colours from the song, soft sounds
// (keys, wheel, orders, waves, tones .cpp; more.cpp calls them)
struct Combo { UINT mods = 0, vk = 0; bool operator==(const Combo&) const = default; }; // MOD_CONTROL and so on
Combo combo_read(const wstring& s);        // "CA:75"
wstring combo_write(const Combo& c);
wstring combo_text(const Combo& c);        // "Ctrl+Alt+K"
float combo_caps(Surface& u, float x, float cy, const Combo& c, float size, float a = 1, bool paint = true); // as keys, returns how wide
enum { COMBO_OK, COMBO_NONE, COMBO_TYPING, COMBO_EDIT, COMBO_BARQ, COMBO_WINDOWS };
int combo_bad(const Combo& c);             // why it can not be taken
bool combo_free(const Combo& c);           // nobody else has it
const wchar_t* combo_why(int bad);
bool keys_ours();                          // shortcuts are taken only by the one Barq that is not a trial beside it
wstring apps_write(const vector<App>& v);  // programs, folders, links and actions as one setting
vector<App> apps_read(const wstring& s);
vector<Kind> barq_pages();                 // panels.cpp: what Start finds with "barq:"
vector<App> acts_all();                    // everything Barq can do, and the modes
wstring act_name(const App& a);            // in the language of now
void act_icon(Surface& u, const App& a, Rc r, Col c, float al = 1);
void act_go(const App& a);
enum { ASK_KEYS = 1, ASK_WHAT = 2 };
void act_ask(int what, const wstring& title, const Combo& c, const App& a, std::function<void(const Combo&, const App&)> done);
bool only_said(const wstring& what);       // in test builds: written down instead of done
void corner_go(const wstring& what);       // wintools.cpp
void ways_init();
void ways_tick();                          // once a second
void ways_changed(const string& key);
void ways_key(int n);                      // 240 to 269
void ways_end();
void keys_rows(Surface& u, Rows& s);

void wheel_open(bool held);                // held: letting go of the shortcut chooses
void wheel_keys();
void wheel_esc();
bool wheel_key_free();
void wheel_rows(Surface& u, Rows& s);
vector<App> wheel_items();

vector<wstring> words_of(const wstring& s); // remind.cpp: small letters, and what people write in different ways the same
double word_number(const wstring& w);      // -1: it is none
bool words_when(const wstring& s, long long now, const int m[6], long long& at); // "in an hour", "الساعة 11"; nothing else may be in it
long long clock_now();
bool order_typed(const wstring& q, wstring& name, wstring& sub, wchar_t& ic, bool& sure, bool any = false); // sure: it wants a second Enter; any: also with commands in Start switched off
void order_go(const wstring& q);

bool song_like(const Media& m, ULONGLONG now); // rt.cpp: a song, not a clip somebody flicks through
float waves_room();                        // how wide they are in the resting island, 0: there are none
void waves_paint(Surface& u, float x, float cy, float h, Col c, int n = 5, int kind = 0); // says where they are; they are drawn over the finished picture
void waves_over(Surface& u, bool again, int kind = -1);   // again: only the bars, over what was there without them
void waves_gone(Surface* u);
void waves_rows(Surface& u, Rows& s);
void waves_end();
extern bool waves_hold;                    // the PC is locked
bool islands_wave(bool draw);              // shell.cpp: an island shows a song now; draw: its bars again
void song_theme();                         // in theme_update: the accent of the cover, while there is one
void song_tick();
void song_rows(Surface& u, Rows& s);

enum { TONE_WHEEL, TONE_PANEL, TONE_NOTE, TONE_REMIND, TONE_TIMER, TONES }; // the later one goes first
bool tone(int which);                      // false: it is switched off
void tones_rows(Surface& u, Rows& s);
void tones_end();

// ---------------------------------------------------------------- large clocks, occasions, timers and stopwatch, cities, voice notes, the week
// (also.cpp calls them all; clocks, occasion, timers, cities, voice, week .cpp)
void also_init();
void also_tick(bool locked);               // once a second
void also_end();
void also_changed(const string& key);
bool also_go(const wstring& what);         // "barq:clock" and so on
bool also_test(int n, int l);              // for tests
bool also_size(const wstring& kind, SIZE& z);
bool also_card(Surface& u, const wstring& kind, Rc r);
bool also_click(const wstring& kind);
bool also_glass(const wstring& kind);      // this card paints what is behind it itself
bool also_second(const wstring& kind);     // and this one wants to be painted once a second
int also_home_h();                         // how high its lines in the home panel are
void also_home(Surface& u, float x, float y, float w);
void also_day_rows(Surface& u, Rows& s);
void also_card_rows(Surface& u, Rows& s);

struct Type { const wchar_t* fam; float size; int weight; Col c; int align = CENTER; bool rtl = false; Col low{}; float soft = 0; }; // low: the colour at its lower end; soft: a little dark around it
void type_at(Pic& p, const wstring& s, float x, float base, const Type& y);
void type_mid(Pic& p, const wstring& s, float x, float middle, const Type& y);
void type_in(Pic& p, const wstring& s, Rc r, Type y);
float type_w(const wstring& s, const Type& y);
bool font_there(const wchar_t* fam);
bool clock_size(const wstring& kind, SIZE& z);
bool clock_card(Surface& u, const wstring& kind, Rc r);
bool clock_own_glass(const wstring& kind);
bool clock_second(const wstring& kind);
void clock_rows(Surface& u, Rows& s);
void words_ar(int minutes, wstring& hour, wstring& rest); // the time in Arabic words

struct Occ { // an occasion of one's own
    wstring name;
    SYSTEMTIME day{};
    int emo = 0;
    unsigned col = 0;                      // 0: the accent
    bool yearly = false;
    int from = 0;                          // when it was written down, 20261231
    wstring key() const;
    const wchar_t* sign() const;
};
bool occ_read(const wstring& entry, Occ& o); // of the list "soon.list"
wstring occ_write(const Occ& o);
Occ occ_new(const wstring& name, const SYSTEMTIME& d);
int occ_next(const Occ& o, const SYSTEMTIME& now, SYSTEMTIME& d);
vector<Soon> occ_soon(const SYSTEMTIME& now);
bool occ_size(const wstring& kind, SIZE& z);
bool occ_card(Surface& u, const wstring& kind, Rc r);
bool occ_click(const wstring& kind);
void occ_rows(Surface& u, Rows& s);
void occ_more_rows(Surface& u, Rows& s);
void occ_tick();

wstring norm(const wstring& s);            // Arabic letters people mix up count as the same (panels.cpp)
void focus_state(int& part, int& round);   // work and rest in turns, to be kept over a restart (daily.cpp)
void focus_resume(int part, int round);
void timers_init();
void timers_tick();
void timers_end();
bool timers_any();
bool timers_near(wstring& t, float& full); // the one that ends first, for the island
int timers_home_h();
void timers_home(Surface& u, float x, float y, float w);
void clock_open(int tab);                  // timers, stopwatch, cities
void clock_touch();
void cities_paint(Surface& u, Rc r, Edit& q, float& scroll, float& most);
bool cities_size(const wstring& kind, SIZE& z);
bool cities_card(Surface& u, const wstring& kind, Rc r);

void voice_start();                        // or stop; only ever from a click
void voice_stop();
bool voice_on();                           // the microphone is open
void voice_tick(bool locked);
void voice_end();
void voice_open();
void voice_touch();
float voice_mark(Surface* s, float right, float cy, float a); // the red sign in the island, returns how wide it is
void voice_rows(Surface& u, Rows& s);
bool island_seen();                        // on any screen (shell.cpp)
void island_touch_all();

void week_open();
void week_tick();
void week_changed();
void week_end();
void week_rows(Surface& u, Rows& s);
string usage_text();                       // usage.txt with what is not in it yet: "2026-12-31|path|name|sec"
bool good_moment();                        // for a word nobody waits for: somebody is there, and nothing fills the screen

// ---------------------------------------------------------------- phone as a remote, files to another PC, rules, time machine for windows
// (near.cpp calls them all; lan, remote, remotepage, send, rules, past .cpp)
void near_init();
void near_tick(bool locked);               // once a second
void near_changed(const string& key);
void near_net();                           // the network is another one
void near_end();
bool near_go(const wstring& what);         // "barq:remote" and so on
void near_test(int n, LPARAM l);           // for tests
float near_mark(Surface* s, float right, float cy, float a); // the signs in the island, returns how wide they are

void qr_paint(Surface& u, Rc c, const string& t); // qr.cpp
int order_power(const wstring& q);         // orders.cpp: this command ends the work on the PC, as power(); -1: it does not

void remote_open();
void remote_net();
void remote_changed(const string& key);
void remote_tick(bool locked);
void remote_end();
float remote_mark(Surface* s, float right, float cy, float a);
void remote_rows(Surface& u, Rows& s);

void send_open(const vector<wstring>& files = {});
void send_net();
void send_changed(const string& key);
void send_tick(bool locked);
void send_end();
float send_mark(Surface* s, float right, float cy, float a);
void send_rows(Surface& u, Rows& s);

void rules_open();
void rules_changed(const string& key);
void rules_tick(bool locked);
void rules_device(const wstring& name);    // headphones or something like them are here now
void rules_net();
void rules_rows(Surface& u, Rows& s);

void past_open();
void past_tick(bool locked);
void past_changed(const string& key);
void past_rows(Surface& u, Rows& s);

// ---------------------------------------------------------------- a character that grows, wallpaper that sees the mouse, good morning, seasons, small games, badges
// (joy.cpp calls them; deeds, grow, morning, season, minis, badges .cpp)
void joy_init();
void joy_tick(bool locked);                // once a second
void joy_changed(const string& key);
void joy_end();
bool joy_go(const wstring& what);          // "barq:grow" and so on
bool joy_test(int n, int l);               // for tests

void deed(const wstring& what, int n = 1); // something was really done, or taken back; only kept while growing or badges are on
void joy_deed();                           // the counters have changed
const std::map<wstring, std::map<wstring, int>>& deeds();
int day_stamp(const SYSTEMTIME& t);        // 20261231
int deed_points(const std::map<wstring, int>& day);
int deeds_points(int from);                // since that day
int deeds_today(const wchar_t* what);
int deeds_sum(const wchar_t* what, int from, int* days = nullptr, int* most = nullptr); // days: on how many; most: on one of them
int deeds_kinds(const wchar_t* begin, int from);

int grow_level(int points);
float grow_scale(int level);
int grow_of(const wstring& kind);          // the level of this character, -1: it does not grow
void grow_draw(Pic& p, const wstring& kind, const Pose& o, int level, bool wear, float cheer = -1);
void face_eye(Pic& p, float x, float y);   // who paints an eye says where
void grow_look(bool say);
void grow_changed(const string& key);
void grow_touch();
void grow_tick();
void grow_open();
void grow_rows(Surface& u, Rows& s);

vector<std::pair<int, wstring>> remind_list(int y, int m, int d); // remind.cpp: minutes and texts of that day
double focus_of(int back);                 // week.cpp: seconds of focus so many days ago
void morning_init();
void morning_tick(bool locked);
void morning_open(bool by_hand);
void morning_rows(Surface& u, Rows& s);
void season_sync();
void season_tick(bool locked);
void season_theme();                       // in theme_update: the warm colour of Ramadan
void season_dock();                        // the dock has been painted
void season_try(int kind);
void season_end();
void season_rows(Surface& u, Rows& s);
void minis_open(const wstring& which);     // "", "snake"...
void minis_end();
int habit_run();                           // daily.cpp: the longest one that goes on now, in days
bool habit_all();                          // all of today, and three or more
void badges_look();
void badges_open();
void badges_changed(const string& key);
void badges_rows(Surface& u, Rows& s);

// ---------------------------------------------------------------- text inside screenshots, Start by the hour, cards of one's own, whiteboard, voice commands
// (five.cpp calls them all; hear, speak, seek, often, mine, board .cpp)
vector<wstring> hear_languages();          // offline ones, "en-US"
wstring hear_number(int n);                // 0 to 100, as it is said
int hear_main(int ms);                     // the process that listens

void speak_start(bool held);               // held: until the keys are let go; otherwise a click, and a second one ends it
void speak_stop(bool lost);
bool speak_on();                           // the microphone is open
void speak_look();
void speak_sync();
void speak_tick(bool locked);
float speak_mark(Surface* s, float right, float cy, float a); // in the island, with the sign of the voice notes
void speak_rows(Surface& u, Rows& s);
void order_words(vector<wstring>& v);      // orders.cpp: what can be said, for hear.cpp
bool order_harmless(const wstring& q);     // it costs nobody their work

wstring read_pixels(const vector<uint32_t>& px, int w, int h); // rt.cpp: the text in a picture; not on the UI thread
int read_largest();                        // the longest side the reader takes
struct SeekHit { wstring path, near_; };
vector<App> often_now(size_t most);         // what is usually opened at this hour
void often_never(const wstring& key);
void often_tick(bool locked);
void often_end();
void often_rows(Surface& u, Rows& s);
int seek_main();                           // the process that reads pictures
void seek_sync();
void seek_tick(bool locked);
void seek_end();
void seek_window();
void seek_open(const wstring& path);
vector<SeekHit> seek_for(const wstring& q, size_t most); // for Start; empty while it is off
void seek_rows(Surface& u, Rows& s);

bool mine_size(const wstring& kind, SIZE& z);
bool mine_card(Surface& u, const wstring& kind, Rc r);
bool mine_click(const wstring& kind);
bool mine_glass(const wstring& kind);
bool mine_second(const wstring& kind);
vector<Kind> mine_kinds();                 // the cards of one's own, valid until the next call
void mine_open(int n);                     // the window where they are made; 0: any
void mine_end();
void mine_rows(Surface& u, Rows& s);

void board_open();
void board_end();

void five_init();
void five_tick(bool locked);               // once a second
void five_changed(const string& key);
void five_key(int n);                      // 340 to 359
void five_end();
bool five_go(const wstring& what);         // "barq:board" and so on
bool five_test(int n, int l);              // for tests

// ---------------------------------------------------------------- sounds to focus by, removing programs, who goes online for the first time
// (trio.cpp calls them all; hum, leave, online .cpp)
void trio_init();
void trio_tick(bool locked);               // once a second
void trio_changed(const string& key);
void trio_end();
bool trio_go(const wstring& what);         // "barq:sounds" and so on
bool trio_test(int n, int l);              // for tests

bool hum_on();
void hum_play();                           // only ever from a click, or with the focus turns where that is wanted
void hum_stop();
void hum_open();
void hum_tick();
void hum_minute();
void hum_changed(const string& key);
void hum_end();
float hum_mark(Surface* s, float right, float cy, float a); // the sign in the island, returns how wide it is
void hum_rows(Surface& u, Rows& s);

void leave_open();                         // "barq:programs"; not "uninstall", that is the switch which takes Barq itself away
void leave_rows(Surface& u, Rows& s);

void online_sync();                        // begins or ends, as the settings say
void online_tick(bool locked);
void online_open();
void online_rows(Surface& u, Rows& s);

// ---------------------------------------------------------------- floating pictures, reading QR codes, backup of the settings, game sessions
// (desk.cpp calls them all; floats, qrread, archive, plays .cpp)
void desk_init();
void desk_tick(bool locked);               // once a second
void desk_changed(const string& key);
void desk_end();
bool desk_go(const wstring& what);         // "barq:float" and so on
bool desk_test(int n, int l);              // for tests, 360 to 379

constexpr int PLAY_DAYS = 28;
struct PlaySum { wstring name, exe; int all = 0, weeks = 0, n = 0, longest = 0; wstring last, clock; int day[PLAY_DAYS]{}; }; // seconds; day: the last one is today; clock: "21:40" or nothing
string plays_put(const string& old, const wstring& day, const wstring& exe, const wstring& name, int sec, const wstring& clock);
vector<PlaySum> plays_all();
wstring plays_key(const wstring& name);    // the same for "Rocket League" and "Rocket League (R)"
wstring plays_words(const PlaySum& p);
void plays_bars(Surface& u, Rc r, const vector<PlaySum>& v, const wstring& only, bool tips);
void plays_open(const wstring& exe = L"");
void plays_changed();
void plays_tick();
void plays_rows(Surface& u, Rows& s);

void floats_init();
void floats_tick();
void floats_changed();
void floats_end();
void floats_menu();                        // which there are, a new one, all of them away
bool float_can(const wstring& file);       // a picture, by its name
void float_file(const wstring& file);
void float_clip();                         // the picture in the clipboard
bool float_clip_there();
void float_pixels(vector<uint32_t> px, int w, int h, const RECT* at); // at: where it was on the screen
void float_rows(Surface& u, Rows& s);
void shot_pick_pixels(const wstring& hint, std::function<void(vector<uint32_t>, int, int)> done); // shot.cpp: that part of the frozen picture

void readqr_soon();                        // after the panel it was started from is gone; a part of the screen, or a click for all of it
void readqr_show(vector<uint32_t> px, int w, int h);
struct QrText { wstring text; int ver = 0, level = 0, fixed = 0, part = 0, parts = 1; }; // fixed: how many bytes had to be put right
vector<QrText> qr_find(const vector<uint32_t>& px, int w, int h); // all codes in a picture; slow, not on the UI thread
// from qr.cpp, for the reader: the parts of the standard both share
int qr_bytes(int v);
vector<int> qr_marks(int v);
bool qr_flips(int mask, int x, int y);
void qr_fixed(int v, vector<uint8_t>& dark, vector<uint8_t>& fixed);
int qr_format_bits(int mask, int level);
bool qr_squares(const string& t, int level, int mask, vector<uint8_t>& m, int& n); // makes one; level: 0 L, 1 M, 2 Q, 3 H
void qr_blocks(int v, int level, int& extra, int& blocks);

bool arc_start(const wstring& after);      // main.cpp, before the settings are read: what was allowed to be restored takes its place now
void arc_tick();
void arc_open(const wstring& file = L"");
void arc_rows(Surface& u, Rows& s);

// ---------------------------------------------------------------- workshop for moving wallpapers, characters dance to the song, groups of windows as tabs
// (craft.cpp calls them; made, workshop, dance, groups .cpp)
void craft_init();
void craft_tick(bool locked);              // once a second
void craft_changed(const string& key);
void craft_windows();                      // windows came, went or changed places
void craft_key(int n);                     // 400 to 419
void craft_end();
bool craft_go(const wstring& what);        // "barq:workshop", "barq:groups"
bool craft_test(int n, int l);             // for tests

// ---------------------------------------------------------------- end task, OLED screens, wrong keyboard language, strokes with the mouse, glow, a screen as a board, currencies, files twice
// (ten.cpp calls them; stop, oled, twist, strokes, halo, side, money, twins .cpp)
void ten_init();
void ten_tick(bool locked);                // once a second
void ten_changed(const string& key);
void ten_windows();                        // windows came, went or changed places
void ten_key(int n);                       // 420 to 439
void ten_end();
bool ten_go(const wstring& what);
bool ten_test(int n, int l);               // for tests

bool stop_can(const wstring& path);        // it may be ended from the dock
void stop_windows(const vector<HWND>& v, const wstring& name); // at once, without asking the program

bool oled_on(HMONITOR m);
P2 oled_shift(HMONITOR m);                 // in dots of the screen
P2 oled_wander(HMONITOR m, float w, float h); // so far to each side
float oled_faint(HMONITOR m);              // 1: as always
bool oled_black(HMONITOR m);
void oled_tick(bool locked);
void oled_changed();
void oled_rows(Surface& u, Rows& s);
void screens_row(Surface& u, Rows& s, const wstring& t, const wstring& sub, const char* key, bool all); // which screens; all: nothing chosen means all of them

void twist_sync();
void twist_key();                          // what was typed in the wrong language, once more in the right one
void twist_end();
void twist_rows(Surface& u, Rows& s);

void strokes_sync(bool first);
void strokes_tick(bool locked);
void strokes_end();
bool strokes_go(const wstring& what);      // "wmax", "wclose" and so on: to the window under the stroke, or the one in front
void strokes_rows(Surface& u, Rows& s);

enum { HALO_TIMER, HALO_PRAY, HALO_REMIND, HALO_SOON, HALOS };
void halo(int which, bool sure = false);   // sure: also where it is switched off, to look at it
void halo_end();
void halo_rows(Surface& u, Rows& s);

void side_sync();
void side_tick(bool locked);
void side_windows();
void side_flip();
void side_end();
void side_rows(Surface& u, Rows& s);

struct MoneyHit { wstring out, in, sub; bool ask = false; }; // ask: it is switched off, and could be switched on
bool money_typed(const wstring& q, MoneyHit& o); // q as norm() makes it
void money_tick(bool locked);
void money_changed();
void money_rows(Surface& u, Rows& s);

void twins_open();
void twins_end();

// ---------------------------------------------------------------- small live windows, programs at their home, copying one after another, last files, updates of programs
// (eleven.cpp calls them; pip, nest, line, lately, fresh .cpp)
void eleven_init();
void eleven_tick(bool locked);             // once a second
void eleven_changed(const string& key);
void eleven_windows();                     // windows came, went or changed places
void eleven_key(int n);                    // 440 to 459
void eleven_end();
bool eleven_go(const wstring& what);
bool eleven_test(int n, int l);            // for tests
bool key_row(Surface& u, Rows& s, const wchar_t* t, const wchar_t* sub, const char* on, const char* k, const wchar_t* def, bool got);
bool win_higher(HWND h);                   // strokes.cpp: of an administrator, or nobody can tell
wstring window_name_id(HWND h);            // apps.cpp: the id a program has given its window, or nothing
bool lock_key(const wstring& key);         // lock.cpp: this program is locked now

// ---------------------------------------------------------------- Barq's own windows in the dock, a menu on Start, from the song to its program, words to a window
// (twelve.cpp)
vector<HWND> own_windows();                // Barq's own ones that somebody goes to
bool own_window(HWND h);
void window_over(HWND h);                  // orders.cpp: to the next screen
void panel_todo();                         // the home panel, ready to write a task
void start_menu(POINT p);
bool song_go();                            // to the window that plays the song
void sound_go(const wstring& path);        // to the window of this program
void twelve_windows();
bool twelve_test(int n, int l);            // 460 to 479
bool waves_board();                        // the board shows a song that is heard
bool sides_wave(bool draw);                // side.cpp, like islands_wave
bool twist_guess(const wstring& s, wstring& o); // what the same keys write in the other language
void side_arrange(bool on);

bool pip_has(HWND h);
void pip_flip(HWND h);                     // as a small picture above all others, or no longer
void pip_key();
void pip_tick();
void pip_windows();                        // windows changed places: is a browser covered that has a small picture?
void pip_sync();
void pip_end();
void pip_rows(Surface& u, Rows& s);

void nest_windows();
bool nest_has(const wstring& key);
void nest_set(HWND h);                     // where this window stands is the home of its program
void nest_drop(const wstring& key);
void nest_key();
void nest_changed();
void nest_end();
void nest_rows(Surface& u, Rows& s);

struct ClipBox { vector<std::pair<UINT, string>> v; }; // all of the clipboard that can be put back
bool clip_box(ClipBox& o, bool& secret);   // plain.cpp
bool clip_put(const ClipBox& b);
bool line_on();
bool line_busy();
int line_left();
wstring line_next();
void line_flip();
void line_stop();
void line_again();
void line_copied();
void line_key(int n);
void line_tick();
void line_sync();
void line_end();
void line_rows(Surface& u, Rows& s);

vector<wstring> lately(const App& a, const vector<HWND>& open, size_t most); // the files it had open last
void lately_open(const App& a, const wstring& file);
void lately_ready();

void fresh_open();
void fresh_end();

struct HourLight { Col top, low, tint; float light, sun; int m[6]; }; // light: 0 night to 1 day; sun: 0 at sunrise, 1 at sunset
HourLight hour_light(int minute);          // scenes.cpp
vector<std::pair<wstring, wstring>> made_list(); // "make:3" and its name
long long made_stamp(const wstring& kind); // another one: its file has changed; 0: it has none
std::unique_ptr<Scene> made_scene(const wstring& kind, int w, int h);
void workshop_open(int n);                 // 0: any
void workshop_end();
bool file_plain(const wstring& s, size_t most); // mine.cpp: nothing in it that is not seen
bool file_colour(const wstring& s, unsigned& c);
bool file_number(const wstring& s, float lo, float hi, float& f);

struct Beat {                              // where the beat is, from how loud it is and nothing else
    float slow = 0, dev = 0, was = 0, phase = 0, period = .5f, energy = 0, since = 9, top = .05f, sure = 0, pull = 0, last[9]{};
    int n_ = 0, count = 0;                       // whole beats so far
    bool step(float level, float dt);      // true: one has just been heard
    float beats() const { return count + phase; }
};
struct DanceMove { float x = 0, y = 0, turn = 0, sx = 1, sy = 1; int st = PET_IDLE; float phase = 0; bool happy = false; };
DanceMove dance_move(const wstring& kind, float beats, float energy); // for one character at this moment of the song
void dance_notes(Pic& p, float t, unsigned who); // small notes above its head, now and then
void dance_tick(bool locked);              // tells the process of the characters
void dance_hear(bool on);                  // there: a song plays, or it is over
bool dancing(float dt = 0);                // there; dt: so much time has gone, listens again
extern Beat dance_beat;
void dance_rows(Rows& s);

void groups_sync();
void groups_tick(bool locked);
void groups_windows();
void groups_key(int n);
void groups_open();
void groups_end();
void groups_rows(Surface& u, Rows& s);

// ---------------------------------------------------------------- time for a program, the story of a month, how Windows started, football, long screenshots, clicks once more
// (thirteen.cpp calls them; limit, story, boots, match, tall, tapes .cpp)
void thirteen_init();
void thirteen_tick(bool locked);           // once a second
void thirteen_changed(const string& key);
void thirteen_key(int n);                  // 460 to 479
void thirteen_end();
bool thirteen_go(const wstring& what);     // "barq:matches" and so on
bool thirteen_test(int n, int l);          // for tests, 480 to 499
wstring window_title(wstring t, const wstring& app); // panels.cpp: without the name of the program
wstring note_read(const wstring& n);       // extras.cpp: the text of a note on the desktop
void note_write(const wstring& n, const wstring& t);
void side_touch(const char* part);         // this part of the board has something new: "side.match"

void limit_tick(bool locked);
void limit_menu(const App& a, POINT p);    // how long it may be used on a day
void limit_rows(Surface& u, Rows& s);
void limit_end();

string usage_months();                     // what of older days is kept as one sum for each month: "2026-12|path|name|sec", and "2026-12|*|2026-12-24|sec" for the longest day
void story_open();
void story_tick();
void story_rows(Surface& u, Rows& s);

void boots_tick(bool locked);
void boots_open();
void boots_rows(Surface& u, Rows& s);

void match_tick(bool locked);
void match_changed(const string& key);
void match_open();
void match_end();
bool match_wanted();
void match_paint(Surface& u, Rc r, bool big); // what is played today; big: on the board
wstring match_line();                      // "ريال مدريد 2 - 1 برشلونة · 61'" while a team of ours plays, or nothing
void match_rows(Surface& u, Rows& s);

void tall_open();                          // or stop
void tall_end();
extern bool tall_key_free;

void tapes_init();
void tapes_open();
void tapes_record();                       // or stop
void tapes_play(const wstring& name);
void tapes_stop();
void tapes_tick();
void tapes_end();
vector<wstring> tapes_names();
extern bool tape_key_free;
void tall_rows(Surface& u, Rows& s);        // thirteen.cpp: long screenshots and recordings
