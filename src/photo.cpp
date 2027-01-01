// A photo on the desktop, or the photos of a folder one after the other. Only a copy as large as the card
// is kept, made while reading the file, so a photo of a camera costs no more than a small one.
#include "core.h"
#include <random>

struct Photo { ComPtr<ID2D1Bitmap> now, was; wstring file; int w = 0, h = 0; unsigned n = 0; bool busy = false, bad = false, asked = false, folder = false; ULONGLONG next = 0; };
static Photo photos[2]; // the card on the desktop, and the one on the board: each has its own size

static bool picture(const wstring& f) {
    static const wchar_t* ext[] = {L".jpg", L".jpeg", L".png", L".webp", L".bmp", L".gif", L".heic", L".tif", L".tiff", L".jxl", L".avif"};
    const wchar_t* e = PathFindExtensionW(f.c_str());
    return std::any_of(std::begin(ext), std::end(ext), [&](auto* x) { return !_wcsicmp(e, x); });
}
static wstring photo_next(const wstring& dir, const wstring& old, bool shuffle) { // another one of this folder
    vector<wstring> v;
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileExW((dir + L"\\*").c_str(), FindExInfoBasic, &d, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (h == INVALID_HANDLE_VALUE) return L"";
    do if (!(d.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_OFFLINE | 0x400000 /* only in the cloud */)) && picture(d.cFileName)) v.push_back(dir + L"\\" + d.cFileName); while (v.size() < 20000 && FindNextFileW(h, &d));
    FindClose(h);
    if (v.empty()) return L"";
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return StrCmpLogicalW(a.c_str(), b.c_str()) < 0; });
    auto i = std::find(v.begin(), v.end(), old);
    if (!shuffle) return i == v.end() || ++i == v.end() ? v[0] : *i;
    if (i != v.end() && v.size() > 1) v.erase(i); // never the same one twice
    std::random_device rd;
    return v[rd() % v.size()];
}
static bool photo_read(const wstring& file, int w, int h, vector<uint32_t>& out) { // fills that size, the right way up; on any thread
    ComPtr<IWICImagingFactory> f;
    ComPtr<IWICBitmapDecoder> d;
    ComPtr<IWICBitmapFrameDecode> fr;
    ComPtr<IWICBitmapScaler> sc;
    ComPtr<IWICFormatConverter> c;
    ComPtr<IWICBitmapFlipRotator> turn;
    ComPtr<IWICMetadataQueryReader> q;
    ComPtr<IWICBitmap> small_;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f))) || FAILED(f->CreateDecoderFromFilename(file.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &d)) || FAILED(d->GetFrame(0, &fr))) return false;
    int way = 1; // how the camera was held
    if (SUCCEEDED(fr->GetMetadataQueryReader(&q))) for (const wchar_t* k : {L"/app1/ifd/{ushort=274}", L"/ifd/{ushort=274}"}) {
        PROPVARIANT v;
        PropVariantInit(&v);
        if (SUCCEEDED(q->GetMetadataByName(k, &v)) && v.vt == VT_UI2) way = v.uiVal;
        PropVariantClear(&v);
        if (way != 1) break;
    }
    bool lies = way >= 5 && way <= 8;
    UINT iw = 0, ih = 0;
    fr->GetSize(&iw, &ih);
    if (!iw || !ih) return false;
    int tw = lies ? h : w, th_ = lies ? w : h; // before it is turned
    double k = std::max((double)tw / iw, (double)th_ / ih);
    UINT sw = std::max((UINT)tw, (UINT)std::lround(iw * k)), sh = std::max((UINT)th_, (UINT)std::lround(ih * k));
    if (FAILED(f->CreateBitmapScaler(&sc)) || FAILED(sc->Initialize(fr.Get(), sw, sh, WICBitmapInterpolationModeFant)) || FAILED(f->CreateFormatConverter(&c)) || FAILED(c->Initialize(sc.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return false;
    // the middle of it; of an upright one a little more of the upper part, where the faces are
    WICRect cut{(INT)(sw - tw) / 2, (INT)((sh - th_) * (lies ? .5 : .38)), tw, th_};
    if (FAILED(f->CreateBitmapFromSourceRect(c.Get(), cut.X, cut.Y, cut.Width, cut.Height, &small_))) return false;
    IWICBitmapSource* src = small_.Get();
    static const WICBitmapTransformOptions how[] = {WICBitmapTransformRotate0, WICBitmapTransformRotate0, WICBitmapTransformFlipHorizontal, WICBitmapTransformRotate180, WICBitmapTransformFlipVertical,
        (WICBitmapTransformOptions)(WICBitmapTransformRotate270 | WICBitmapTransformFlipHorizontal), WICBitmapTransformRotate90, (WICBitmapTransformOptions)(WICBitmapTransformRotate90 | WICBitmapTransformFlipHorizontal), WICBitmapTransformRotate270};
    if (way >= 2 && way <= 8) { if (FAILED(f->CreateBitmapFlipRotator(&turn)) || FAILED(turn->Initialize(src, how[way]))) return false; src = turn.Get(); }
    out.resize((size_t)w * h);
    return SUCCEEDED(src->CopyPixels(nullptr, w * 4, (UINT)out.size() * 4, (BYTE*)out.data()));
}
static void photo_load(Photo& photo, bool other) {
    if (photo.busy || photo.w < 1 || demo) return;
    wstring path = cfg.s("photo.path");
    if (path.empty()) return;
    photo.busy = photo.asked = true;
    photo.next = GetTickCount64() + (ULONGLONG)(std::max(1.f, cfg.f("photo.every", 30)) * 60000);
    bg([at = &photo, path, other, old = photo.file, w = photo.w, h = photo.h, shuffle = cfg.b("photo.mix", true)] {
        bool dir = PathIsDirectoryW(path.c_str());
        wstring f = !dir ? path : other || old.empty() || !PathFileExistsW(old.c_str()) ? photo_next(path, old, shuffle) : old;
        vector<uint32_t> px;
        bool ok = !f.empty() && photo_read(f, w, h, px);
        ui([at, ok, f, w, h, dir, path, px = std::move(px)] {
            Photo& photo = *at;
            photo.busy = false;
            if (path != cfg.s("photo.path")) return photo_load(photo, true); // chosen anew meanwhile
            photo.bad = !ok, photo.folder = dir;
            if (!f.empty()) photo.file = f; // also when it can not be read: the next one comes after it
            if (ok) photo.was = photo.file == f && w == photo.w ? photo.now : nullptr, photo.now = make_bitmap(px.data(), w, h), ++photo.n;
            else if (!dir) photo.now = nullptr;
            at == photos ? cards_tick(true) : side_touch("side.photo");
        });
    });
}
void photo_again() { // other settings
    static wstring was;
    if (wstring p = cfg.s("photo.path"); p != was) {
        was = p;
        for (auto& photo : photos) {
            photo.file.clear(), photo.bad = false;
            if (p.empty()) photo.now = photo.was = nullptr, photo.folder = false, cards_tick(true), side_touch("side.photo"); // taken away again
            else photo_load(photo, true);
        }
    }
    for (auto& photo : photos) photo.next = GetTickCount64() + (ULONGLONG)(std::max(1.f, cfg.f("photo.every", 30)) * 60000);
}
void photo_tick() {
    for (auto& photo : photos) if (photo.folder && photo.now && !play.on && cfg.f("photo.every", 30) > 0 && GetTickCount64() >= photo.next) photo_load(photo, true);
}
void photo_gone(int n) { Photo& photo = photos[n]; photo.now = photo.was = nullptr, photo.w = 0, photo.asked = false; } // no card shows it
static SIZE photo_shape() { wstring s = cfg.s("photo.shape", L"wide"); return s == L"tall" ? SIZE{250, 350} : s == L"square" ? SIZE{290, 290} : SIZE{370, 260}; }
bool photo_size(const wstring& kind, SIZE& z) { if (kind != L"photo") return false; z = photo_shape(); return true; }
bool photo_click(const wstring& kind) {
    if (kind != L"photo" && kind != L"photo:side") return false;
    Photo& photo = photos[kind != L"photo"];
    if (cfg.s("photo.path").empty() || (photo.bad && !photo.folder)) settings_open(L"cards");
    else if (photo.folder) photo_load(photo, true);
    else run(photo.file);
    return true;
}
bool photo_card(Surface& u, const wstring& kind, Rc r) {
    if (kind != L"photo" && kind != L"photo:side") return false;
    Photo& photo = photos[kind != L"photo"];
    int w = (int)std::lround(r.w * u.s), h = (int)std::lround(r.h * u.s);
    if (demo) { // a landscape of our own
        static ComPtr<ID2D1Bitmap> b;
        if (!b) { auto px = demo_wall(370, 260); b = make_bitmap(px.data(), 370, 260); }
        u.img(b.Get(), r, 26 * th.radius);
        return true;
    }
    if (w > photo.w + 1 || h > photo.h + 1 || std::abs((float)w / h - (float)photo.w / std::max(1, photo.h)) > .03f) photo.w = w, photo.h = h, photo.asked = false; // larger, or another shape: read it anew
    if (!photo.asked) ui([at = &photo] { photo_load(*at, false); });
    float rad = 26 * th.radius;
    if (photo.now) {
        float a = u.to(id("photo", photo.n), 1, 5); // from the one before to this one
        if (a < .995f && photo.was) u.img(photo.was.Get(), r, rad); else if (photo.was) photo.was = nullptr;
        u.img(photo.now.Get(), r, rad, std::clamp(a, 0.f, 1.f));
        u.stroke(r, rad, rgb(0xffffff, .16f), 1);
        return true;
    }
    bool none = cfg.s("photo.path").empty();
    u.glyph(0xEB9F, {r.x, r.cy() - 44, r.w, 40}, 28, th.dim);
    u.text(none ? T(L"Click to choose a photo, or a folder of photos", L"اكبس لتختار صورة، أو مجلد صور") : photo.bad ? T(L"This picture can not be read", L"ما قدرت أقرأ هالصورة") : L"", {r.x + 24, r.cy() + 2, r.w - 48, 44}, 13.5f, th.dim, CENTER, 500, TF_WRAP | TF_TOP);
    return true;
}
void photo_ask(HWND h, bool folder) {
    ComPtr<IFileOpenDialog> d;
    ComPtr<IShellItem> i;
    PWSTR p = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return;
    d->SetOptions((folder ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST) | FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR);
    COMDLG_FILTERSPEC s{T(L"Pictures", L"صور"), L"*.jpg;*.jpeg;*.png;*.webp;*.bmp;*.gif;*.heic;*.tif;*.tiff;*.jxl;*.avif"};
    if (!folder) d->SetFileTypes(1, &s);
    if (SUCCEEDED(d->Show(h)) && SUCCEEDED(d->GetResult(&i)) && SUCCEEDED(i->GetDisplayName(SIGDN_FILESYSPATH, &p))) cfg.set("photo.path", wstring(p));
    CoTaskMemFree(p);
}

bool selftest_photo() {
    wstring d = data_dir() + L"\\photos";
    SHCreateDirectoryExW(nullptr, d.c_str(), nullptr);
    vector<uint32_t> px(400 * 100), out;
    for (int i = 0; i < 400 * 100; ++i) px[i] = i % 400 < 100 ? 0xffff0000 : i % 400 < 300 ? 0xff00ff00 : 0xff0000ff; // red, green in the middle, blue
    string png = png_bytes(px, 400, 100);
    for (auto* n : {L"\\a 2.png", L"\\a 10.png", L"\\notes.txt"}) write_file(d + n, png);
    bool ok = photo_read(d + L"\\a 2.png", 50, 50, out) && out[25 * 50 + 3] == 0xff00ff00 && out[25 * 50 + 46] == 0xff00ff00; // the middle fills the card
    ok &= photo_read(d + L"\\a 2.png", 200, 50, out) && out[25 * 200 + 10] == 0xffff0000 && out[25 * 200 + 190] == 0xff0000ff;
    { // the four ways to hold a camera, and the mirrored ones: a corner of its own colour must end where it belongs
        const int W = 64, H = 32;
        for (int way = 1; way <= 8; ++way) {
            ComPtr<IWICStream> st;
            ComPtr<IWICBitmapEncoder> en;
            ComPtr<IWICBitmapFrameEncode> fr;
            ComPtr<IWICMetadataQueryWriter> q;
            WICPixelFormatGUID pf = GUID_WICPixelFormat24bppBGR;
            vector<BYTE> b(W * H * 3, 0);
            for (int y = 0; y < H / 2; ++y) for (int x = 0; x < W / 2; ++x) b[(y * W + x) * 3 + 2] = 255; // red at the upper left, a little blue at the upper right
            for (int y = 0; y < H / 2; ++y) for (int x = W / 2; x < W; ++x) b[(y * W + x) * 3] = 255;
            wstring f = d + L"\\way.jpg";
            PROPVARIANT v;
            PropVariantInit(&v), v.vt = VT_UI2, v.uiVal = (USHORT)way;
            wic->CreateStream(&st), st->InitializeFromFilename(f.c_str(), GENERIC_WRITE), wic->CreateEncoder(GUID_ContainerFormatJpeg, nullptr, &en), en->Initialize(st.Get(), WICBitmapEncoderNoCache);
            en->CreateNewFrame(&fr, nullptr), fr->Initialize(nullptr), fr->SetSize(W, H), fr->SetPixelFormat(&pf), fr->GetMetadataQueryWriter(&q), q->SetMetadataByName(L"/app1/ifd/{ushort=274}", &v);
            fr->WritePixels(H, W * 3, (UINT)b.size(), b.data()), fr->Commit(), en->Commit(), st.Reset(), en.Reset(), fr.Reset(), q.Reset();
            bool up = way > 4;
            int w = up ? H : W, h = up ? W : H;
            bool good = photo_read(f, w, h, out);
            auto at = [&](int x, int y) { return out[(size_t)y * w + x]; };
            // where the two upper corners of the file are seen: right or left, down or up
            static const int red[] = {0, 0, 1, 3, 2, 0, 1, 3, 2}, blue[] = {0, 1, 0, 2, 3, 2, 3, 1, 0};
            auto corner = [&](int c) { return at(c & 1 ? w - 5 : 4, c & 2 ? h - 5 : 4); };
            good = good && (corner(red[way]) >> 16 & 255) > 200 && (corner(blue[way]) & 255) > 200 && (corner(red[way]) & 255) < 60;
#ifdef BARQ_PROF
            if (!good) wprintf(L"  photo held in way %d: %08x %08x %08x %08x\n", way, corner(0), corner(1), corner(2), corner(3));
#endif
            ok &= good, DeleteFileW(f.c_str());
        }
    }
    ok &= photo_next(d, L"", false) == d + L"\\a 2.png" && photo_next(d, d + L"\\a 2.png", false) == d + L"\\a 10.png" && photo_next(d, d + L"\\a 10.png", false) == d + L"\\a 2.png";
    for (int i = 0; i < 5; ++i) ok &= photo_next(d, d + L"\\a 2.png", true) == d + L"\\a 10.png";
    ok &= photo_next(d + L"\\nothing", L"", true).empty() && !photo_read(d + L"\\missing.png", 50, 50, out);
    for (auto* n : {L"\\a 2.png", L"\\a 10.png", L"\\notes.txt"}) DeleteFileW((d + n).c_str());
    RemoveDirectoryW(d.c_str());
    return ok;
}
