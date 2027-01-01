// Commands in Start, in plain words: "shut down in an hour", "volume 30", "طفّي بعد ساعة", "اكتم".
// Only what is a command to its last word counts; everything else stays a search.
#include "core.h"

enum Do { NONE_, OFF, RESTART, SIGNOUT, SLEEP, LOCK, STAY, MUTE, UNMUTE, VOL, VOL_UP, VOL_DOWN, LIGHT_, LIGHT_UP, LIGHT_DOWN, TIMER, TIMER_END, MIC_OFF, MIC_ON, DIM_ON, DIM_OFF, DARK, BRIGHT, FOCUS, FOCUS_END, PLAY, PAUSE, NEXT, PREV, SHOT, WCLOSE, WMIN, WMAX, WMOVE, WHIDE, OWNSET, NEWTODO, SNOW_, RAIN_, SKY_OFF, BOARD_ON, BOARD_OFF, SAY_PRAY, SAY_SKY, SAY_TIME, SONG_GO };
struct Order { Do what = NONE_; double n = -1; long long at = 0; }; // n: per cent, or seconds of a timer. at: when, 0: now
// Objects of a verb: "shut down the pc". They are cut off the end of what follows.
static const struct { Do what; const wchar_t* words; } phrases[] = {
    {OFF, L"shut down|shutdown|turn off|switch off|power off|turn the pc off|turn off the pc|turn off the computer|turn my pc off|shut the pc down|طفي|اطفي|طفيه|اطفئ|اطفاء|سكر الجهاز|سكر الكمبيوتر|سكر اللابتوب|ايقاف التشغيل|وقف التشغيل|طفي الجهاز"},
    {RESTART, L"restart|reboot|restart the pc|ريستارت|رستارت|رستر|اعد التشغيل|اعادة التشغيل|اعد تشغيل|اعادة تشغيل|شغل الجهاز من جديد|طفي وشغل"},
    {SIGNOUT, L"sign out|log out|logout|log off|logoff|sign off|تسجيل خروج|تسجيل الخروج|سجل خروج|سجل الخروج"},
    {SLEEP, L"sleep|go to sleep|put the pc to sleep|نام|نوم|نيم|سكون|سليب|خليه ينام|خلي الجهاز ينام"},
    {LOCK, L"lock|lock the pc|lock the screen|lock screen|اقفل|قفل|اقفل الشاشة|قفل الشاشة"},
    {STAY, L"cancel shutdown|cancel the shutdown|cancel shut down|stop the shutdown|don't shut down|dont shut down|do not shut down|cancel sleep|cancel restart|لا تطفي|لا تطفي الجهاز|الغي الاطفاء|الغ الاطفاء|الغي السكون|بطل تطفي|خليه شغال"},
    {MUTE, L"mute|mute the sound|mute sound|sound off|volume off|turn off the sound|turn the sound off|اكتم|اكتم الصوت|كتم|كتم الصوت|سكت الصوت|طفي الصوت|سكر الصوت|بدون صوت"},
    {UNMUTE, L"unmute|unmute the sound|sound on|volume on|turn on the sound|turn the sound on|رجع الصوت|شغل الصوت|افتح الصوت|فك الكتم|الغي الكتم"},
    {VOL, L"volume|the volume|sound|set volume|set the volume|turn the volume|الصوت|صوت|خلي الصوت|حط الصوت"},
    {VOL_UP, L"volume up|turn up the volume|turn the volume up|louder|sound up|علي الصوت|ارفع الصوت|زيد الصوت|كبر الصوت"},
    {VOL_DOWN, L"volume down|turn down the volume|turn the volume down|quieter|sound down|وطي الصوت|نزل الصوت|خفض الصوت|اخفض الصوت|قلل الصوت"},
    {LIGHT_, L"brightness|screen brightness|the brightness|set brightness|set the brightness|السطوع|سطوع|سطوع الشاشة|الاضاءة|اضاءة|اضاءة الشاشة|ضو الشاشة|خلي السطوع|خلي الاضاءة|خلي اضاءة الشاشة"},
    {LIGHT_UP, L"brightness up|brighter|turn up the brightness|ارفع السطوع|زيد السطوع|علي السطوع|ارفع الاضاءة|زيد الاضاءة|علي الاضاءة"},
    {LIGHT_DOWN, L"brightness down|turn down the brightness|نزل السطوع|وطي السطوع|خفض السطوع|نزل الاضاءة|وطي الاضاءة|خفف الاضاءة"},
    {TIMER, L"timer|a timer|set timer|set a timer|start timer|start a timer|مؤقت|المؤقت|تايمر|حط مؤقت|شغل مؤقت|اعمل مؤقت|حط تايمر|شغل تايمر"},
    {TIMER_END, L"stop timer|stop the timer|cancel timer|cancel the timer|timer off|وقف المؤقت|الغي المؤقت|سكر المؤقت|وقف التايمر|الغي التايمر"},
    {MIC_OFF, L"mute mic|mute the mic|mute my mic|mic off|mute microphone|mute the microphone|turn off the mic|اكتم المايك|سكر المايك|طفي المايك|كتم المايك|اكتم المايكروفون|سكر المايكروفون"},
    {MIC_ON, L"unmute mic|unmute the mic|unmute my mic|mic on|unmute microphone|unmute the microphone|turn on the mic|افتح المايك|شغل المايك|رجع المايك|افتح المايكروفون"},
    {DIM_ON, L"dim|dim on|dim the screens|dim other screens|dim the other screens|عتم|عتم الشاشات|عتم الشاشات الثانية|تعتيم|تعتيم الشاشات"},
    {DIM_OFF, L"undim|dim off|stop dimming|طفي التعتيم|وقف التعتيم|الغي التعتيم|شيل التعتيم"},
    {DARK, L"dark|dark mode|dark theme|go dark|windows dark|غامق|داكن|الوضع الغامق|الوضع الداكن|الوضع الليلي|وضع ليلي|دارك مود|خلي الويندوز غامق"},
    {BRIGHT, L"light mode|light theme|windows light|dark mode off|الوضع الفاتح|وضع فاتح|لايت مود|خلي الويندوز فاتح"}, // "light" alone may be the beginning of a program's name
    {FOCUS, L"focus|focus mode|start focus|start focusing|ركز|تركيز|ابدا تركيز|شغل التركيز|بدي اركز"},
    {FOCUS_END, L"stop focus|end focus|stop focusing|focus off|وقف التركيز|الغي التركيز|خلص تركيز"},
    {PLAY, L"play music|play the music|resume music|شغل الموسيقى|شغل الاغنية|كمل الاغنية"},
    {PAUSE, L"pause|pause music|pause the music|stop music|stop the music|وقف الموسيقى|وقف الاغنية|وقف الاغاني|سكر الاغنية"},
    {NEXT, L"next song|next track|skip song|skip this song|الاغنية اللي بعدها|الاغنية الجاي|غير الاغنية|اغنية ثانية"},
    {PREV, L"previous song|previous track|last song again|الاغنية اللي قبلها|رجع الاغنية"},
    {SHOT, L"screenshot|take a screenshot|screen shot|لقطة شاشة|سكرين شوت|سكرينشوت|صور الشاشة|خد لقطة شاشة"},
    {WCLOSE, L"close window|close the window|close this window|close this|سكر النافذة|سكر الشباك|سكر هالنافذة|سكر هالشباك|سكر البرنامج|سكر هالبرنامج"},
    {WMIN, L"minimize|minimise|minimize window|minimize the window|minimize this window|minimize this|صغر النافذة|صغر الشباك|صغر البرنامج|نزل النافذة"},
    {WMAX, L"maximize|maximise|maximize window|maximize the window|maximize this window|maximize this|كبر النافذة|كبر الشباك|كبر البرنامج"},
    {WMOVE, L"move window|move the window|move this window|other screen|next screen|move to the other screen|move window to the other screen|move the window to the other screen|move this window to the other screen|انقل النافذة|انقل الشباك|انقل البرنامج|الشاشة الثانية|انقل النافذة للشاشة الثانية|انقل البرنامج للشاشة الثانية|ودي النافذة عالشاشة الثانية"},
    {WHIDE, L"show desktop|show the desktop|hide windows|hide the windows|hide everything|اظهر سطح المكتب|ورجيني سطح المكتب|خبي النوافذ|خبي كل النوافذ|اخفي النوافذ|اخفي كل النوافذ"},
    {OWNSET, L"open settings|open the settings|open barq settings|show settings|show the settings|افتح الاعدادات|افتح اعدادات|افتح اعدادات برق"},
    {NEWTODO, L"new task|add task|add a task|new to do|add a to do|مهمة جديدة|ضيف مهمة|اضافة مهمة"},
    {SNOW_, L"snow on|let it snow|start snow|start the snow|turn on the snow|turn the snow on|شغل الثلج|نزل الثلج|نزل ثلج"},
    {RAIN_, L"rain on|let it rain|start rain|start the rain|turn on the rain|turn the rain on|شغل المطر|نزل المطر|نزل مطر"},
    {SKY_OFF, L"snow off|stop snow|stop the snow|turn off the snow|turn the snow off|rain off|stop rain|stop the rain|turn off the rain|turn the rain off|طفي الثلج|وقف الثلج|طفي المطر|وقف المطر"},
    {BOARD_ON, L"board on|show board|show the board|turn on the board|turn the board on|شغل اللوحة|اظهر اللوحة|ورجيني اللوحة"},
    {BOARD_OFF, L"board off|hide board|hide the board|turn off the board|turn the board off|طفي اللوحة|وقف اللوحة|اخفي اللوحة|خبي اللوحة"},
    {SAY_PRAY, L"next prayer|the next prayer|when is the next prayer|when is prayer|prayer time|prayer times|الصلاة الجاية|متى الصلاة|متى الاذان|قديش باقي للصلاة|كم باقي للصلاة|قديش باقي للاذان|كم باقي للاذان|ايمتى الصلاة|ايمتى الاذان"},
    {SAY_SKY, L"weather now|how is the weather|what is the weather|whats the weather|كيف الجو|كيف الطقس|شو الجو|شو الطقس|حالة الطقس"},
    {SAY_TIME, L"what time is it|what is the time|whats the time|time now|قديش الساعة|كم الساعة|الساعة كم"},
    {SONG_GO, L"show the song|go to the song|go to the music|show the music|ورجيني الاغنية|روح على الاغنية|روح عالاغنية"},
};
using Words = vector<wstring>;
static wstring join(const Words& w, size_t a, size_t b) { wstring o; for (; a < b; ++a) o += (o.empty() ? L"" : L" ") + w[a]; return o; }
static bool any_of(const wstring& w, const wchar_t* l) { return (wstring(L" ") + l + L" ").find(L" " + w + L" ") != wstring::npos; }

// 30, 30%, "to thirty", "ل50", "خمسة وعشرين", "max". -1: it is none
static double num_of(Words w) {
    if (!w.empty() && any_of(w[0], L"to at on على علي ل ع الى الي =")) w.erase(w.begin());
    if (!w.empty() && any_of(w.back(), L"percent % بالميه بالمئه بالمايه")) w.pop_back();
    if (w.empty() || w.size() > 2) return -1;
    auto one = [](wstring x) -> double {
        static const std::pair<double, const wchar_t*> more[] = {{0, L"zero صفر"}, {60, L"sixty ستين"}, {70, L"seventy سبعين"}, {80, L"eighty تمانين ثمانين"}, {90, L"ninety تسعين"}, {100, L"hundred max maximum full ميه مايه للاخر عالاخر"}};
        if (x.size() > 1 && (x[0] == L'ل' || x[0] == L'ع') && iswdigit(x[1])) x.erase(0, 1);
        if (x.size() > 1 && (x.back() == L'%' || x.back() == L'٪')) x.pop_back();
        if (x.size() > 1 && (x[0] == L'%' || x[0] == L'٪')) x.erase(0, 1);
        for (auto& [v, l] : more) if (any_of(x, l)) return v;
        return word_number(x);
    };
    double a = one(w[0]);
    if (w.size() == 1 || a < 0) return a;
    double b = w[1].size() > 1 && w[1][0] == L'و' ? one(w[1].substr(1)) : -1;
    if (a >= 1 && a < 10 && !iswdigit(w[0][0]) && b >= 20 && b < 100) return a + b; // five and twenty
    b = one(w[1]);
    return a >= 20 && a < 100 && !iswdigit(w[0][0]) && b >= 1 && b < 10 ? a + b : -1;
}
static bool order_read(const wstring& s, long long now, const int m[6], Order& o) {
    if (s.size() > 80) return false;
    Words w = words_of(s);
    auto polite = [](const wstring& x) { return any_of(x, L"please pls plz بليز رجاء رجا barq برق"); };
    while (!w.empty() && polite(w[0])) w.erase(w.begin());
    while (!w.empty() && polite(w.back())) w.pop_back();
    if (w.size() > 1 && (join(w, 0, 2) == L"لو سمحت" || join(w, 0, 2) == L"من فضلك")) w.erase(w.begin(), w.begin() + 2);
    if (w.size() > 2 && (join(w, w.size() - 2, w.size()) == L"لو سمحت" || join(w, w.size() - 2, w.size()) == L"من فضلك")) w.resize(w.size() - 2);
    if (w.empty() || w.size() > 12) return false;
    static const std::map<wstring, Do> all = [] { std::map<wstring, Do> r; for (auto& p : phrases) for (auto& x : split(p.words, L'|')) { Words v = words_of(x); r[join(v, 0, v.size())] = p.what; } return r; }();
    auto object = [](Words& v) { // the pc, my computer, الجهاز
        size_t n = v.size() > 1 && any_of(v[0], L"the my this") ? 2 : 1;
        if (v.size() >= n && any_of(v[n - 1], L"pc computer laptop الجهاز جهازي الكمبيوتر كمبيوتري اللابتوب الحاسوب البيسي")) v.erase(v.begin(), v.begin() + n);
    };
    auto timed = [&](Words v, Order& r) { // the rest says when, or nothing
        object(v);
        if (v.empty()) return true;
        if (v.size() == 1 && v[0] == L"now") return true;
        if (v.size() == 1 && any_of(v[0], L"هسا هسه الان هلا هلق")) return true;
        if (r.what == LOCK || r.what == SIGNOUT) return false;
        if (v.size() == 1) { if (!any_of(v[0], L"tonight midnight") && v[0].find(L':') == wstring::npos) return false; } // "restart 5": five what?
        wstring t = join(v, 0, v.size());
        if (v[0] == L"for") return false;
        return words_when(t, now, m, r.at) && r.at > now && r.at - now <= 48 * 3600;
    };
    auto fits = [&](Do d, const Words& v) {
        Order r{d};
        switch (d) {
        case OFF: case RESTART: case SIGNOUT: case SLEEP: case LOCK: if (!timed(v, r)) return false; break;
        case VOL: case LIGHT_: if (v.empty()) return false; [[fallthrough]];
        case VOL_UP: case VOL_DOWN: case LIGHT_UP: case LIGHT_DOWN:
            if (v.empty()) break;
            r.n = num_of(v), r.what = d == VOL_UP || d == VOL_DOWN ? VOL : d == LIGHT_UP || d == LIGHT_DOWN ? LIGHT_ : d;
            if (r.n < 0 || r.n > 100) return false;
            break;
        case TIMER: {
            if (v.empty()) return false;
            Words z = v;
            if (any_of(z[0], L"for of ل لمده مده")) z.erase(z.begin());
            if (z.empty()) return false;
            if (z[0].size() > 1 && z[0][0] == L'ل' && iswdigit(z[0][1])) z[0].erase(0, 1);
            if (double n = num_of(z); n >= 0) r.n = n * 60;
            else if (long long at; !any_of(z[0], L"in after within بعد كمان خلال at @ الساعه") && words_when(L"in " + join(z, 0, z.size()), now, m, at)) r.n = (double)(at - now);
            if (r.n < 1 || r.n > 24 * 3600) return false;
            break;
        }
        default: if (!v.empty()) return false;
        }
        return o = r, true;
    };
    for (size_t n = w.size(); n > 0; --n) // the longest phrase it begins with
        if (auto p = all.find(join(w, 0, n)); p != all.end()) if (fits(p->second, Words(w.begin() + n, w.end()))) return true;
    for (size_t n = 1; n < w.size(); ++n) { // "in an hour shut down", "10 minute timer"
        auto p = all.find(join(w, n, w.size()));
        for (size_t e = w.size() - 1; p == all.end() && e > n; --e) { Words rest(w.begin() + e, w.end()); object(rest); if (rest.empty()) p = all.find(join(w, n, e)); }
        if (p == all.end()) continue;
        if (p->second == OFF || p->second == RESTART || p->second == SLEEP || p->second == TIMER) return fits(p->second, Words(w.begin(), w.begin() + n));
    }
    return false;
}
static bool order_now(const wstring& q, Order& o) {
    int m[6];
    sun_times(m);
    return order_read(q, clock_now(), m, o);
}

// ================================================================ Start
static wstring span_text(double sec) {
    int s = (int)std::lround(sec), h = s / 3600, m = s / 60 % 60;
    if (s < 60 || (s % 60 && !h)) return s < 60 ? fmt(T(L"%d s", L"%d ثانية"), s) : fmt(T(L"%d:%02d min", L"%d:%02d دقيقة"), s / 60, s % 60);
    if (!ar) return h && m ? fmt(L"%d h %d min", h, m) : h ? fmt(L"%d h", h) : fmt(L"%d min", m);
    auto many = [](int n, const wchar_t* one, const wchar_t* two, const wchar_t* few) { return n == 1 ? wstring(one) : n == 2 ? wstring(two) : std::to_wstring(n) + L" " + (n < 11 ? few : one); };
    wstring a = h ? many(h, L"ساعة", L"ساعتين", L"ساعات") : L"", b = m ? many(m, L"دقيقة", L"دقيقتين", L"دقايق") : L"";
    return h && m ? a + L" و" + b : a + b;
}
static wstring answer(Do d, wstring& sub) { // what is asked, and the answer
    if (d == SAY_TIME) return sub = date_text(ar ? L"dddd، d MMMM" : L"dddd, d MMMM"), time_text();
    if (d == SAY_SKY) return sub = weather.ok ? weather.city : L"", weather.ok ? fmt(L"%.0f°  ·  ", weather.t) + weather_text(weather.code) : wstring(T(L"The weather is not here yet", L"الطقس لسا ما وصل"));
    if (!pray_ready()) return sub = T(L"Settings, Start, keys and weather", L"بالإعدادات، ستارت والأزرار والطقس"), T(L"Choose your town first", L"اختار مدينتك أول");
    PrayNow p = pray_now();
    int on = p.stage ? p.cur : p.next;
    return sub = pray_words(p), wstring(pray_name(on, p.stage || on)) + L"  ·  " + clock_text(p.m[on]);
}
static void window_order(Do d, HWND h) { // to the window in front
    if (!IsWindow(h) || IsIconic(h)) return;
    LONG st = GetWindowLongW(h, GWL_STYLE);
    if (d == WCLOSE) PostMessageW(h, WM_SYSCOMMAND, SC_CLOSE, 0); // it may still ask whether to save
    if (d == WMIN && st & WS_MINIMIZEBOX) ShowWindowAsync(h, SW_MINIMIZE);
    if (d == WMAX && st & WS_MAXIMIZEBOX) ShowWindowAsync(h, IsZoomed(h) ? SW_RESTORE : SW_MAXIMIZE);
    if (d == WMOVE) window_over(h);
}
void window_over(HWND h) { // to the next screen from left to right, as large as it was there
    auto ms = screens_all();
    auto box = [](HMONITOR m) { MONITORINFO mi{sizeof mi}; GetMonitorInfoW(m, &mi); return mi.rcWork; };
    std::sort(ms.begin(), ms.end(), [&](HMONITOR a, HMONITOR b) { return box(a).left < box(b).left; });
    auto at = std::find(ms.begin(), ms.end(), MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST));
    WINDOWPLACEMENT p{sizeof p};
    if (ms.size() < 2 || at == ms.end() || !GetWindowPlacement(h, &p)) return;
    RECT a = box(*at), b = box(at + 1 == ms.end() ? ms[0] : at[1]), r{};
    bool big = IsZoomed(h);
    if (big) ShowWindow(h, SW_RESTORE);
    GetWindowRect(h, &r);
    int w = std::min(r.right - r.left, b.right - b.left), hh = std::min(r.bottom - r.top, b.bottom - b.top);
    auto place = [](int x, int from, int room, int to, int have, int size) { return to + std::clamp((int)((x - from) * (double)std::max(0, have - size) / std::max(1, room - size)), 0, std::max(0, have - size)); };
    SetWindowPos(h, nullptr, place(r.left, a.left, a.right - a.left, b.left, b.right - b.left, w), place(r.top, a.top, a.bottom - a.top, b.top, b.bottom - b.top, hh), w, hh, SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
    if (big) ShowWindowAsync(h, SW_SHOWMAXIMIZED);
}
bool order_typed(const wstring& q, wstring& name, wstring& sub, wchar_t& ic, bool& sure, bool any) {
    Order o;
    if (q.empty() || !(any || cfg.b("start.orders", true)) || !order_now(q, o)) return false;
    sure = o.what == OFF || o.what == RESTART || o.what == SIGNOUT;
    sub = T(L"Enter does it", L"Enter بيعملها");
    int n = (int)std::lround(o.n);
    auto say = [&](wchar_t i, const wchar_t* e, const wchar_t* a) { ic = i, name = T(e, a); };
    switch (o.what) {
    case OFF: say(0xE7E8, L"Switch the PC off", L"إطفاء الجهاز"); break;
    case RESTART: say(0xE777, L"Restart the PC", L"إعادة تشغيل الجهاز"); break;
    case SIGNOUT: say(0xF3B1, L"Sign out of Windows", L"تسجيل الخروج من ويندوز"); break;
    case SLEEP: say(0xE708, L"Put the PC to sleep", L"ينام الجهاز"); break;
    case LOCK: say(0xE72E, L"Lock the PC", L"قفل الجهاز"); break;
    case STAY: say(0xE73E, L"Keep the PC on", L"يضل الجهاز شغّال"); sub = off_left() ? off_words() : wstring(T(L"Nothing was planned", L"ما في إشي مخطط أصلاً")); break;
    case MUTE: say(0xE74F, L"Sound off", L"كتم الصوت"); break;
    case UNMUTE: say(0xE767, L"Sound on", L"تشغيل الصوت"); break;
    case VOL: ic = 0xE767, name = fmt(T(L"Volume %d %%", L"الصوت %d %%"), n); break;
    case VOL_UP: say(0xE995, L"Louder", L"رفع الصوت"); break;
    case VOL_DOWN: say(0xE993, L"Quieter", L"توطية الصوت"); break;
    case LIGHT_: ic = 0xE706, name = fmt(T(L"Brightness %d %%", L"السطوع %d %%"), n); break;
    case LIGHT_UP: say(0xE706, L"Brighter", L"رفع السطوع"); break;
    case LIGHT_DOWN: say(0xE706, L"Less bright", L"تنزيل السطوع"); break;
    case TIMER: ic = 0xE916, name = T(L"Timer: ", L"مؤقت: ") + span_text(o.n); break;
    case TIMER_END: say(0xE71A, L"Stop the timer", L"وقف المؤقت"); break;
    case MIC_OFF: say(0xF781, L"Microphone off", L"كتم المايك"); break;
    case MIC_ON: say(0xE720, L"Microphone on", L"فتح المايك"); break;
    case DIM_ON: say(0xE793, L"Dim the other screens", L"تعتيم الشاشات الثانية"); break;
    case DIM_OFF: say(0xE793, L"Stop dimming the screens", L"وقف تعتيم الشاشات"); break;
    case DARK: say(0xE708, L"Windows dark", L"ويندوز غامق"); break;
    case BRIGHT: say(0xE706, L"Windows light", L"ويندوز فاتح"); break;
    case FOCUS: say(0xE7C8, L"Start to focus", L"ابدأ التركيز"); break;
    case FOCUS_END: say(0xE71A, L"Stop focusing", L"وقف التركيز"); break;
    case PLAY: say(0xE768, L"Go on with the music", L"تشغيل الموسيقى"); break;
    case PAUSE: say(0xE769, L"Pause the music", L"وقف الموسيقى"); break;
    case NEXT: say(0xE893, L"Next song", L"الأغنية اللي بعدها"); break;
    case PREV: say(0xE892, L"Previous song", L"الأغنية اللي قبلها"); break;
    case WCLOSE: say(0xE711, L"Close the window in front", L"سكّر النافذة اللي قدامك"); break;
    case WMIN: say(0xE738, L"Minimise the window in front", L"صغّر النافذة اللي قدامك"); break;
    case WMAX: say(0xE739, L"Maximise the window in front, or back", L"كبّر النافذة اللي قدامك، أو رجّعها"); break;
    case WMOVE: say(0xE7C4, L"Window to the next screen", L"النافذة للشاشة اللي بعدها"); break;
    case WHIDE: say(0xE8FC, L"Hide all windows, or bring them back", L"خبّي كل النوافذ، أو رجّعها"); break;
    case OWNSET: say(0xE713, L"Barq settings", L"إعدادات برق"); break;
    case NEWTODO: say(0xE73E, L"Write a new task", L"اكتب مهمة جديدة"); break;
    case SNOW_: say(0xEA38, L"Let it snow", L"نزّل الثلج"); break;
    case RAIN_: say(0xE945, L"Let it rain", L"نزّل المطر"); break;
    case SKY_OFF: say(0xE706, L"Stop the snow and the rain", L"وقف الثلج والمطر"); break;
    case BOARD_ON: say(0xE7F4, L"Show the board on the empty screen", L"شغّل اللوحة عالشاشة الفاضية"); break;
    case BOARD_OFF: say(0xE7F4, L"Switch the board off", L"طفّي اللوحة"); break;
    case SAY_PRAY: case SAY_SKY: case SAY_TIME: ic = o.what == SAY_PRAY ? 0xE823 : o.what == SAY_SKY ? 0xE706 : 0xE823, name = answer(o.what, sub); break;
    case SONG_GO: say(0xE8D6, L"To the program that plays", L"روح عالبرنامج اللي مشغّل الصوت"); break;
    default: say(0xE722, L"Screenshot", L"لقطة شاشة");
    }
    if (o.at) sub = fmt(T(L"In %s, at %s", L"بعد %s، الساعة %s"), span_text((double)((o.at - clock_now() + 59) / 60 * 60)).c_str(), clock_text((int)(o.at % 86400 / 60)).c_str());
    if (sure && !o.at) sub = T(L"Enter, then once more to be sure", L"Enter، وكمان مرة للتأكيد");
    return true;
}
int order_power(const wstring& q) { // what it does to the PC: as power(), or -1
    Order o;
    if (!order_now(q, o)) return -1;
    return o.what == OFF ? 3 : o.what == RESTART ? 2 : o.what == SIGNOUT ? 4 : o.what == SLEEP ? 1 : -1;
}
static void louder(float d) { set_volume(std::clamp(std::round((sound.vol + d) * 20) / 20, 0.f, 1.f)); }
void order_go(const wstring& q) {
    Order o;
    if (!order_now(q, o)) return;
    if (o.what == TIMER) return timer_start(o.n, false);
    if (o.what == TIMER_END) { if (timer_.on && !timer_.focus) timer_start(0, false); return; }
    if (o.what == FOCUS) return focus_start();
    if (o.what == FOCUS_END) { if (timer_.on && timer_.focus) timer_start(0, false); return; }
    if (o.what == DIM_ON || o.what == DIM_OFF) return cfg.set("dim.on", o.what == DIM_ON);
    if (o.what == STAY) return off_cancel();
    if (o.what == OWNSET) return settings_open();
    if (o.what == NEWTODO) return panel_todo();
    if (o.what == SNOW_ || o.what == RAIN_) return cfg.set("snow.what", wstring(o.what == SNOW_ ? L"snow" : L"rain")), cfg.set("snow.on", true);
    if (o.what == SKY_OFF) return cfg.set("snow.on", false);
    if (o.what == BOARD_ON || o.what == BOARD_OFF) return cfg.set("side.on", o.what == BOARD_ON);
    if (o.what == SAY_PRAY || o.what == SAY_SKY || o.what == SAY_TIME) { wstring b, a = answer(o.what, b); return note_say({L"", (wchar_t)(o.what == SAY_SKY ? 0xE706 : 0xE823), a, b, {0, 0, 0, 0}, true}, 6000, true); }
    if (o.what == SONG_GO) { song_go(); return; }
    int what = o.what == OFF ? 3 : o.what == RESTART ? 2 : o.what == SIGNOUT ? 4 : o.what == SLEEP ? 1 : 0;
    if (o.at) return off_in((int)std::max(1ll, (o.at - clock_now() + 59) / 60), what);
#ifdef BARQ_PROF
    if (cfg.b("test.win", false) && o.what >= WCLOSE && o.what <= WMOVE) return window_order(o.what, fg); // a window of the test itself
#endif
    if (only_said(fmt(L"order %d %.0f", (int)o.what, o.n))) return; // the rest reaches beyond Barq
    switch (o.what) {
    case OFF: case RESTART: case SIGNOUT: case SLEEP: case LOCK: return power(what);
    case MUTE: case UNMUTE: return set_mute(o.what == MUTE);
    case VOL: if (sound.mute && o.n > 0) set_mute(false); return set_volume((float)o.n / 100);
    case VOL_UP: case VOL_DOWN: return louder(o.what == VOL_UP ? .1f : -.1f);
    case LIGHT_: return brightness_set((float)o.n / 100);
    case LIGHT_UP: case LIGHT_DOWN: return brightness_get([d = o.what == LIGHT_UP ? .15f : -.15f](float v) { if (v >= 0) brightness_set(std::clamp(v + d, 0.f, 1.f)); });
    case MIC_OFF: case MIC_ON: if (mic_any() && mic_muted() != (o.what == MIC_OFF)) mic_toggle(); return;
    case DARK: case BRIGHT: if (dark_mode() != (o.what == DARK)) set_dark_mode(o.what == DARK); return;
    case PLAY: case PAUSE: if (media.any && media.playing != (o.what == PLAY)) media_cmd(0); return;
    case NEXT: return media_cmd(1);
    case PREV: return media_cmd(-1);
    case SHOT: return shot_open();
    case WCLOSE: case WMIN: case WMAX: case WMOVE: return window_order(o.what, fg);
    case WHIDE: return hide_all();
    default: return;
    }
}

bool order_harmless(const wstring& q) { Order o; return order_now(q, o) && o.what != OFF && o.what != RESTART && o.what != SIGNOUT && o.what != SLEEP; }
void order_words(vector<wstring>& v) { // the English ones. "S all of it" and "N before|after" with a number in between
    for (auto& p : phrases) for (auto& x : split(p.words, L'|')) {
        bool en = !x.empty();
        for (wchar_t c : x) en &= c == L' ' || (c >= L'a' && c <= L'z');
        if (!en) continue;
        if (p.what == VOL || p.what == LIGHT_) v.insert(v.end(), {L"N " + x + L"|", L"N " + x + L" to|", L"N " + x + L"|percent"});
        else if (p.what == TIMER) { v.insert(v.end(), {L"N " + x + L"|minutes", L"S " + x + L" one minute"}); if (x.find(L' ') != wstring::npos) v.insert(v.end(), {L"N " + x + L" for|minutes", L"S " + x + L" for one minute"}); }
        else v.push_back(L"S " + x);
        if (p.what == OFF || p.what == RESTART || p.what == SLEEP) v.insert(v.end(), {L"N " + x + L" in|minutes", L"S " + x + L" in an hour"});
    }
}

bool selftest_orders() {
    const int m[6] = {240, 330, 750, 960, 1140, 1230};
    const long long day = 153800ll * 86400, now = day + 20 * 3600; // eight in the evening
    static const struct { const wchar_t* s; Do what; double n; long long in; } yes[] = {
        {L"shut down in an hour", OFF, -1, 3600}, {L"shutdown", OFF, -1, 0}, {L"Shut down the PC", OFF, -1, 0}, {L"turn off the computer in 30 minutes", OFF, -1, 1800}, {L"in an hour shut down", OFF, -1, 3600}, {L"shut down in 2 hours please", OFF, -1, 7200},
        {L"shut down at 11 pm", OFF, -1, 3 * 3600}, {L"in 10 minutes turn off the pc", OFF, -1, 600}, {L"restart", RESTART, -1, 0}, {L"reboot now", RESTART, -1, 0}, {L"sign out", SIGNOUT, -1, 0}, {L"sleep", SLEEP, -1, 0}, {L"sleep in 20 min", SLEEP, -1, 1200}, {L"lock", LOCK, -1, 0}, {L"lock the pc", LOCK, -1, 0},
        {L"cancel the shutdown", STAY, -1, 0}, {L"mute", MUTE, -1, 0}, {L"Unmute", UNMUTE, -1, 0}, {L"volume 30", VOL, 30, 0}, {L"volume to 45%", VOL, 45, 0}, {L"set the volume to thirty", VOL, 30, 0}, {L"volume twenty five", VOL, 25, 0}, {L"volume max", VOL, 100, 0}, {L"volume 0", VOL, 0, 0}, {L"volume up", VOL_UP, -1, 0}, {L"turn the volume up to 50", VOL, 50, 0}, {L"louder", VOL_UP, -1, 0},
        {L"timer 10", TIMER, 600, 0}, {L"timer 10 minutes", TIMER, 600, 0}, {L"set a timer for 1h30m", TIMER, 5400, 0}, {L"10 minute timer", TIMER, 600, 0}, {L"timer 45 seconds", TIMER, 45, 0}, {L"timer half an hour", TIMER, 1800, 0}, {L"stop the timer", TIMER_END, -1, 0},
        {L"dim", DIM_ON, -1, 0}, {L"dim off", DIM_OFF, -1, 0}, {L"dark", DARK, -1, 0}, {L"dark mode", DARK, -1, 0}, {L"light mode", BRIGHT, -1, 0}, {L"brightness 60", LIGHT_, 60, 0}, {L"set brightness to 60 percent", LIGHT_, 60, 0}, {L"mute the mic", MIC_OFF, -1, 0}, {L"focus", FOCUS, -1, 0}, {L"pause", PAUSE, -1, 0}, {L"next song", NEXT, -1, 0}, {L"screenshot", SHOT, -1, 0},
        {L"close window", WCLOSE, -1, 0}, {L"Minimize", WMIN, -1, 0}, {L"move the window to the other screen", WMOVE, -1, 0}, {L"open barq settings", OWNSET, -1, 0}, {L"open settings", OWNSET, -1, 0}, {L"turn off the snow", SKY_OFF, -1, 0}, {L"let it rain", RAIN_, -1, 0}, {L"what time is it", SAY_TIME, -1, 0}, {L"next prayer", SAY_PRAY, -1, 0},
        {L"سكّر النافذة", WCLOSE, -1, 0}, {L"انقل النافذة للشاشة الثانية", WMOVE, -1, 0}, {L"شغّل الثلج", SNOW_, -1, 0}, {L"طفّي اللوحة", BOARD_OFF, -1, 0}, {L"قديش الساعة؟", SAY_TIME, -1, 0}, {L"كيف الجو", SAY_SKY, -1, 0}, {L"مهمة جديدة", NEWTODO, -1, 0},
        {L"طفّي بعد ساعة", OFF, -1, 3600}, {L"طفي الجهاز", OFF, -1, 0}, {L"طفّي الكمبيوتر بعد نص ساعة", OFF, -1, 1800}, {L"بعد ساعة طفي الجهاز", OFF, -1, 3600}, {L"بعد ساعتين ونص طفّي", OFF, -1, 9000}, {L"طفي الجهاز الساعة 11 بالليل", OFF, -1, 3 * 3600}, {L"اطفي بعد ١٠ دقايق لو سمحت", OFF, -1, 600}, {L"إيقاف التشغيل", OFF, -1, 0},
        {L"أعد التشغيل", RESTART, -1, 0}, {L"إعادة تشغيل الجهاز", RESTART, -1, 0}, {L"تسجيل الخروج", SIGNOUT, -1, 0}, {L"نام", SLEEP, -1, 0}, {L"نام بعد ربع ساعة", SLEEP, -1, 900}, {L"اقفل", LOCK, -1, 0}, {L"اقفل الجهاز", LOCK, -1, 0}, {L"لا تطفي", STAY, -1, 0},
        {L"اكتم", MUTE, -1, 0}, {L"اكتم الصوت", MUTE, -1, 0}, {L"طفي الصوت", MUTE, -1, 0}, {L"رجّع الصوت", UNMUTE, -1, 0}, {L"الصوت 30", VOL, 30, 0}, {L"الصوت على ٥٠٪", VOL, 50, 0}, {L"خلّي الصوت خمسة وعشرين بالمية", VOL, 25, 0}, {L"حط الصوت ل40", VOL, 40, 0}, {L"علّي الصوت", VOL_UP, -1, 0}, {L"وطّي الصوت", VOL_DOWN, -1, 0}, {L"الصوت للآخر", VOL, 100, 0},
        {L"مؤقت 10", TIMER, 600, 0}, {L"مؤقت ربع ساعة", TIMER, 900, 0}, {L"حط مؤقت ل10 دقايق", TIMER, 600, 0}, {L"تايمر 5 دقايق", TIMER, 300, 0}, {L"مؤقت خمس دقايق", TIMER, 300, 0}, {L"وقّف المؤقت", TIMER_END, -1, 0}, {L"عتّم", DIM_ON, -1, 0}, {L"غامق", DARK, -1, 0}, {L"الوضع الفاتح", BRIGHT, -1, 0},
        {L"السطوع 60", LIGHT_, 60, 0}, {L"إضاءة الشاشة 40%", LIGHT_, 40, 0}, {L"اكتم المايك", MIC_OFF, -1, 0}, {L"افتح المايك", MIC_ON, -1, 0}, {L"ركّز", FOCUS, -1, 0}, {L"وقّف الموسيقى", PAUSE, -1, 0}, {L"لقطة شاشة", SHOT, -1, 0},
    };
    static const wchar_t* no[] = {L"", L"snow", L"weather", L"close", L"snow white", L"board games", L"settings", L"next screening", L"الثلج", L"سطح المكتب", L"shut", L"how to shut down", L"shut down button", L"shut down 10", L"restart 5", L"restart game", L"reboot movie", L"sleep music", L"sleep 8", L"sleeping dogs", L"lock picking", L"lock screen wallpaper", L"lock in an hour", L"mute swan", L"volume", L"volume 300", L"volume -5", L"volume 30 manga", L"volume control",
        L"sound blaster", L"timer", L"timer 0", L"timer app", L"timer 10 songs", L"timer 99999", L"dark souls", L"darktable", L"light", L"lightroom", L"brightness", L"brightness 101", L"focus tree", L"next", L"play", L"screenshot tool", L"turn off notifications", L"turn off wifi", L"shut down every day at 5", L"in an hour", L"remind me in an hour to shut down", L"sign out of google",
        L"طفي اللمبة", L"طفي النار بعد ساعة", L"كيف اطفي الجهاز", L"طفي 10", L"نام الولد", L"نام بكير", L"اقفل الباب", L"اكتم السر", L"الصوت", L"الصوت والصورة", L"الصوت 300", L"صوت المطر", L"مؤقت", L"مؤقت المطبخ", L"السطوع", L"غامق وفاتح", L"ركز معي", L"ذكرني بعد ساعة اطفي الجهاز", L"بعد ساعة", L"وقف", L"فاتح"};
    bool ok = true;
    for (auto& y : yes) {
        Order o;
        bool r = order_read(y.s, now, m, o) && o.what == y.what && (y.n < 0 ? o.n < 0 : std::abs(o.n - y.n) < .5) && (o.at ? o.at - now : 0) == y.in;
#ifdef BARQ_PROF
        if (!r) printf("   order: %s -> %d %.0f %lld\n", utf8(y.s).c_str(), (int)o.what, o.n, o.at ? o.at - now : 0);
#endif
        ok &= r;
    }
    for (auto* s : no) {
        Order o;
        bool r = !order_read(s, now, m, o);
#ifdef BARQ_PROF
        if (!r) printf("   no order: %s -> %d %.0f %lld\n", utf8(s).c_str(), (int)o.what, o.n, o.at);
#endif
        ok &= r;
    }
    return ok;
}
#ifdef BARQ_PROF
void test_orders(int n) { if (n < 0) write_file(data_dir() + L"\\order.txt", utf8(off_words() + fmt(L" | timer %d %.0f | dim %d", timer_.on, timer_.total, cfg.b("dim.on", false)))); }
#endif
