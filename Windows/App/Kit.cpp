// The drawing kit for Vikey's windows (Kit.h, D84).
#include "Kit.h"
#include "resource.h"
#include <dwmapi.h>
#include <windowsx.h>
#include <algorithm>
#include <cmath>
#include <cwctype>
#include <tuple>
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "dwmapi.lib")

namespace vikey { namespace kit {

// ---- geometry and colours ------------------------------------------------------------------------------------
R R::meet(const R& o) const {
    float l = std::max(x, o.x), t = std::max(y, o.y), r = std::min(right(), o.right()), b = std::min(bottom(), o.bottom());
    return {l, t, std::max(0.0f, r - l), std::max(0.0f, b - t)};
}
Col rgb(unsigned hex, float a) { return D2D1::ColorF(((hex >> 16) & 0xFF) / 255.0f, ((hex >> 8) & 0xFF) / 255.0f, (hex & 0xFF) / 255.0f, a); }
Col alpha(Col c, float a) { c.a *= a; return c; }
Col mix(Col a, Col b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t}; }
static Col white(float a) { return D2D1::ColorF(1, 1, 1, a); }
static Col black(float a) { return D2D1::ColorF(0, 0, 0, a); }

// ---- Windows' settings ---------------------------------------------------------------------------------------
static DWORD regDword(const wchar_t* path, const wchar_t* name, DWORD fallback) {
    DWORD v = fallback, size = sizeof(v);
    if (RegGetValueW(HKEY_CURRENT_USER, path, name, RRF_RT_REG_DWORD, nullptr, &v, &size) != ERROR_SUCCESS) return fallback;
    return v;
}
static DWORD windowsBuild() {
    static DWORD build = 0;
    if (build) return build;
    typedef LONG(WINAPI * Fn)(OSVERSIONINFOW*);
    OSVERSIONINFOW v = {sizeof(v)};
    if (HMODULE nt = GetModuleHandleW(L"ntdll.dll"))
        if (Fn f = (Fn)(void*)GetProcAddress(nt, "RtlGetVersion")) f(&v);   // GetVersionEx lies to apps without a manifest entry
    build = v.dwBuildNumber ? v.dwBuildNumber : 1;
    return build;
}
static const wchar_t* PERSONALIZE = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";

static Theme _theme;
static bool _themeRead = false;
static DWORD _themeKey[12];   // what the theme was made from: when it changes, the windows repaint

static Theme makeTheme(bool dark, bool mica, const BYTE* palette) {
    Theme t; t.dark = dark; t.mica = mica;
    // Windows' accent in shades (AccentPalette: light 3, 2, 1, the accent, dark 1, 2, 3): its controls use dark 1 on a
    // light window and light 2 on a dark one
    auto shade = [&](int i, unsigned fallback) { return palette ? D2D1::ColorF(palette[i * 4] / 255.0f, palette[i * 4 + 1] / 255.0f, palette[i * 4 + 2] / 255.0f, 1.0f) : rgb(fallback); };
    if (dark) {
        t.base = rgb(0x202020);
        t.text = white(1); t.text2 = white(0.786f); t.text3 = white(0.545f); t.textOff = white(0.36f);
        t.card = white(0.051f); t.cardHover = white(0.084f); t.cardEdge = black(0.2f); t.line = white(0.084f);
        t.ctrl = white(0.061f); t.ctrlHover = white(0.084f); t.ctrlPress = white(0.033f); t.ctrlEdge = white(0.07f); t.ctrlEdgeLow = white(0.09f);
        t.field = white(0.061f); t.fieldFocus = rgb(0x1E1E1E, 0.7f); t.fieldLine = white(0.545f);
        t.strong = white(0.6f); t.subtle = white(0.061f); t.subtleHover = white(0.04f);
        t.accent = shade(1, 0x60CDFF); t.onAccent = black(1); t.accentText = shade(1, 0x60CDFF);
        t.brand = rgb(0x8B8BFA);
        t.ok = rgb(0x6CCB5F); t.warn = rgb(0xFC9D3F); t.focus = white(1);
    } else {
        t.base = rgb(0xF3F3F3);
        t.text = black(0.894f); t.text2 = black(0.62f); t.text3 = black(0.447f); t.textOff = black(0.36f);
        t.card = white(0.7f); t.cardHover = rgb(0xF6F6F6, 0.5f); t.cardEdge = black(0.059f); t.line = black(0.08f);
        t.ctrl = white(0.7f); t.ctrlHover = rgb(0xF9F9F9, 0.5f); t.ctrlPress = rgb(0xF9F9F9, 0.3f); t.ctrlEdge = black(0.059f); t.ctrlEdgeLow = black(0.16f);
        t.field = white(0.7f); t.fieldFocus = white(1); t.fieldLine = black(0.447f);
        t.strong = black(0.45f); t.subtle = black(0.055f); t.subtleHover = black(0.035f);
        t.accent = shade(4, 0x005FB8); t.onAccent = white(1); t.accentText = shade(5, 0x003E92);
        t.brand = rgb(0x4F46E5);
        t.ok = rgb(0x0F7B0F); t.warn = rgb(0xC75F00); t.focus = black(0.894f);
    }
    t.accentHover = alpha(t.accent, 0.9f); t.accentPress = alpha(t.accent, 0.8f);
    t.selection = alpha(t.accent, dark ? 0.45f : 0.3f);
    return t;
}
bool refreshTheme() {
    DWORD key[12] = {};
    key[0] = regDword(PERSONALIZE, L"AppsUseLightTheme", 1) == 0;
    key[1] = windowsBuild() >= 22000 && regDword(PERSONALIZE, L"EnableTransparency", 1) != 0;   // Mica: Windows 11, transparency on
    BYTE palette[32] = {}; DWORD size = sizeof(palette);
    bool hasPalette = RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Accent", L"AccentPalette", RRF_RT_REG_BINARY, nullptr, palette, &size) == ERROR_SUCCESS && size >= 28;
    if (hasPalette) memcpy(&key[2], palette, 32); else key[2] = 0xFFFFFFFF;
    if (_themeRead && !memcmp(key, _themeKey, sizeof(key))) return false;
    memcpy(_themeKey, key, sizeof(key)); _themeRead = true;
    _theme = makeTheme(key[0] != 0, key[1] != 0, hasPalette ? palette : nullptr);
    return true;
}
const Theme& theme() { if (!_themeRead) refreshTheme(); return _theme; }

void allowDarkMenus() {
    // uxtheme's SetPreferredAppMode(AllowDark) and FlushMenuThemes (by ordinal: not in its header). Notepad and Explorer
    // use them for their own menus; without them a Win32 menu stays light in dark mode.
    HMODULE ux = LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!ux || windowsBuild() < 18362) return;
    typedef int(WINAPI * Mode)(int); typedef void(WINAPI * Flush)();
    if (Mode m = (Mode)(void*)GetProcAddress(ux, MAKEINTRESOURCEA(135))) m(1);
    if (Flush f = (Flush)(void*)GetProcAddress(ux, MAKEINTRESOURCEA(136))) f();
}

// ---- Direct2D and DirectWrite --------------------------------------------------------------------------------
static ID2D1Factory* _d2d;
static IDWriteFactory* _dw;
static std::wstring _faces[5];
ID2D1Factory* d2d() { if (!_d2d) D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &_d2d); return _d2d; }
IDWriteFactory* dwrite() {
    if (_dw) return _dw;
    DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)&_dw);
    if (!_dw) return nullptr;
    // Windows 11's own faces when the PC has them, Windows 10's otherwise
    IDWriteFontCollection* fonts = nullptr; _dw->GetSystemFontCollection(&fonts);
    auto pick = [&](std::initializer_list<const wchar_t*> names) -> std::wstring {
        for (const wchar_t* n : names) { UINT32 i = 0; BOOL ok = FALSE; if (fonts && SUCCEEDED(fonts->FindFamilyName(n, &i, &ok)) && ok) return n; }
        return *(names.end() - 1);
    };
    _faces[TEXT] = pick({L"Segoe UI Variable Text", L"Segoe UI"});
    _faces[DISPLAY] = pick({L"Segoe UI Variable Display", L"Segoe UI"});
    _faces[ICONS] = pick({L"Segoe Fluent Icons", L"Segoe MDL2 Assets"});
    _faces[MONO] = pick({L"Cascadia Mono", L"Consolas"});
    _faces[EMOJI] = L"Segoe UI Emoji";
    if (fonts) fonts->Release();
    return _dw;
}

struct FormatKey {
    int face, size, weight, align; bool wrap, trim;
    bool operator<(const FormatKey& o) const { return std::tie(face, size, weight, align, wrap, trim) < std::tie(o.face, o.size, o.weight, o.align, o.wrap, o.trim); }
};
static std::map<FormatKey, IDWriteTextFormat*> _formats;
static IDWriteTextFormat* format(Font f, Align a, bool wrap, bool trim) {
    FormatKey k = {}; k.face = f.face; k.size = (int)std::lround(f.size * 100); k.weight = f.weight; k.align = a; k.wrap = wrap; k.trim = trim;
    auto it = _formats.find(k); if (it != _formats.end()) return it->second;
    IDWriteFactory* dw = dwrite(); if (!dw) return nullptr;
    IDWriteTextFormat* t = nullptr;
    dw->CreateTextFormat(_faces[f.face].c_str(), nullptr, (DWRITE_FONT_WEIGHT)f.weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, f.size, L"vi-VN", &t);
    if (t) {
        t->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
        t->SetTextAlignment(a == CENTER ? DWRITE_TEXT_ALIGNMENT_CENTER : a == RIGHT ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_LEADING);
        t->SetParagraphAlignment(wrap ? DWRITE_PARAGRAPH_ALIGNMENT_NEAR : DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        if (trim) {
            IDWriteInlineObject* sign = nullptr; dw->CreateEllipsisTrimmingSign(t, &sign);
            DWRITE_TRIMMING tr = {DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0}; t->SetTrimming(&tr, sign);
            if (sign) sign->Release();
        }
    }
    _formats[k] = t;
    return t;
}
static IDWriteTextLayout* makeLayout(const std::wstring& s, Font f, float maxW, float maxH, Align a, bool wrap, bool trim) {
    IDWriteTextFormat* t = format(f, a, wrap, trim); if (!t) return nullptr;
    IDWriteTextLayout* l = nullptr;
    dwrite()->CreateTextLayout(s.c_str(), (UINT32)s.size(), t, std::max(1.0f, maxW), std::max(1.0f, maxH), &l);
    return l;
}
IDWriteTextLayout* layout(const std::wstring& s, Font f, float maxW, float maxH, Align a, bool wrap) { return makeLayout(s, f, maxW, maxH, a, wrap, !wrap); }
float textWidth(const std::wstring& s, Font f) {
    if (s.empty()) return 0;
    IDWriteTextLayout* l = makeLayout(s, f, 100000, 1000, LEFT, false, false); if (!l) return 0;
    DWRITE_TEXT_METRICS m; l->GetMetrics(&m); l->Release(); return m.widthIncludingTrailingWhitespace;
}
float textHeight(const std::wstring& s, Font f, float maxW) {
    IDWriteTextLayout* l = makeLayout(s.empty() ? L" " : s, f, maxW, 100000, LEFT, true, false); if (!l) return f.size * 1.33f;
    DWRITE_TEXT_METRICS m; l->GetMetrics(&m); l->Release(); return m.height;
}

// ---- Canvas --------------------------------------------------------------------------------------------------
ID2D1SolidColorBrush* Canvas::brush(Col c) {
    if (!_b) rt->CreateSolidColorBrush(c, &_b); else _b->SetColor(c);
    return _b;
}
void Canvas::drop() {
    if (_b) { _b->Release(); _b = nullptr; }
    for (auto& i : _icons) if (i.second) i.second->Release();
    for (auto& i : _app) if (i.second) i.second->Release();
    _icons.clear(); _app.clear(); rt = nullptr;
}
void Canvas::forgetIcons() { for (auto& i : _icons) if (i.second) i.second->Release(); _icons.clear(); }
void Canvas::fill(R r, float radius, Col c) {
    if (c.a <= 0 || r.w <= 0 || r.h <= 0) return;
    if (radius <= 0) rt->FillRectangle(D2D1::RectF(r.x, r.y, r.right(), r.bottom()), brush(c));
    else rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(r.x, r.y, r.right(), r.bottom()), radius, radius), brush(c));
}
void Canvas::stroke(R r, float radius, float width, Col c) {
    if (c.a <= 0) return;
    R i = r.inset(width / 2);
    rt->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(i.x, i.y, i.right(), i.bottom()), std::max(0.0f, radius - width / 2), std::max(0.0f, radius - width / 2)), brush(c), width);
}
void Canvas::line(float x1, float y1, float x2, float y2, float width, Col c) { rt->DrawLine(D2D1::Point2F(x1, y1), D2D1::Point2F(x2, y2), brush(c), width); }
void Canvas::dot(float cx, float cy, float radius, Col c) { rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), radius, radius), brush(c)); }
void Canvas::ring(float cx, float cy, float radius, float width, Col c) { rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), radius - width / 2, radius - width / 2), brush(c), width); }
static const D2D1_DRAW_TEXT_OPTIONS TEXT_OPTIONS = D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT;
void Canvas::text(const std::wstring& s, R r, Font f, Col c, Align a) {
    if (s.empty() || r.w <= 0) return;
    IDWriteTextLayout* l = layout(s, f, r.w, r.h, a, false); if (!l) return;
    rt->DrawTextLayout(D2D1::Point2F(r.x, r.y), l, brush(c), TEXT_OPTIONS);
    l->Release();
}
float Canvas::para(const std::wstring& s, R r, Font f, Col c, Align a) {
    if (s.empty()) return 0;
    IDWriteTextLayout* l = layout(s, f, r.w, 100000, a, true); if (!l) return 0;
    rt->DrawTextLayout(D2D1::Point2F(r.x, r.y), l, brush(c), TEXT_OPTIONS);
    DWRITE_TEXT_METRICS m; l->GetMetrics(&m); l->Release();
    return m.height;
}
void Canvas::draw(IDWriteTextLayout* l, float x, float y, Col c) { if (l) rt->DrawTextLayout(D2D1::Point2F(x, y), l, brush(c), TEXT_OPTIONS); }
void Canvas::glyph(wchar_t g, R r, float size, Col c) { text(std::wstring(1, g), r, font(size, 400, ICONS), c, CENTER); }

/// An icon's pixels for Direct2D (premultiplied BGRA): its colour bitmap, with the mask's when it has no alpha.
static ID2D1Bitmap* iconBitmap(ID2D1RenderTarget* rt, HICON icon) {
    ICONINFO ii = {}; if (!GetIconInfo(icon, &ii)) return nullptr;
    ID2D1Bitmap* out = nullptr;
    BITMAP bm = {};
    if (ii.hbmColor && GetObjectW(ii.hbmColor, sizeof(bm), &bm)) {
        int w = bm.bmWidth, h = bm.bmHeight;
        std::vector<DWORD> px(w * h), mask(w * h);
        BITMAPINFO bi = {}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
        HDC dc = GetDC(nullptr);
        GetDIBits(dc, ii.hbmColor, 0, h, px.data(), &bi, DIB_RGB_COLORS);
        bool hasAlpha = false; for (DWORD p : px) if (p >> 24) { hasAlpha = true; break; }
        if (!hasAlpha && ii.hbmMask) GetDIBits(dc, ii.hbmMask, 0, h, mask.data(), &bi, DIB_RGB_COLORS);
        ReleaseDC(nullptr, dc);
        for (int i = 0; i < w * h; i++) {
            DWORD p = px[i]; unsigned a = hasAlpha ? p >> 24 : ((mask[i] & 0xFFFFFF) ? 0 : 255);
            unsigned r = ((p >> 16) & 0xFF) * a / 255, g = ((p >> 8) & 0xFF) * a / 255, b = (p & 0xFF) * a / 255;
            px[i] = (a << 24) | (r << 16) | (g << 8) | b;
        }
        rt->CreateBitmap(D2D1::SizeU(w, h), px.data(), w * 4, D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), &out);
    }
    if (ii.hbmColor) DeleteObject(ii.hbmColor);
    if (ii.hbmMask) DeleteObject(ii.hbmMask);
    return out;
}
void Canvas::icon(HICON h, R r) {
    if (!h) return;
    auto it = _icons.find(h);
    ID2D1Bitmap* b = it != _icons.end() ? it->second : (_icons[h] = iconBitmap(rt, h));
    if (b) rt->DrawBitmap(b, D2D1::RectF(r.x, r.y, r.right(), r.bottom()), 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
}
void Canvas::appIcon(R r) {
    float dpiX, dpiY; rt->GetDpi(&dpiX, &dpiY);
    int px = (int)std::lround(r.w * dpiX / 96);   // the icon's own image for that size, not a scaled one
    auto it = _app.find(px);
    if (it == _app.end()) {
        HICON h = (HICON)LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, px, px, LR_DEFAULTCOLOR);
        _app[px] = h ? iconBitmap(rt, h) : nullptr;
        if (h) DestroyIcon(h);
        it = _app.find(px);
    }
    if (it->second) rt->DrawBitmap(it->second, D2D1::RectF(r.x, r.y, r.right(), r.bottom()), 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
}
void Canvas::clip(R r) { rt->PushAxisAlignedClip(D2D1::RectF(r.x, r.y, r.right(), r.bottom()), D2D1_ANTIALIAS_MODE_ALIASED); }
void Canvas::unclip() { rt->PopAxisAlignedClip(); }

// ---- Surface -------------------------------------------------------------------------------------------------
static const wchar_t* CLASS = L"VikeyKitWindow";
static const UINT_PTR TIMER_CARET = 1;
// Windows 11's DWM attributes (dwmapi.h of older SDKs doesn't have them)
static const DWORD ATTR_DARK = 20, ATTR_BACKDROP = 38, ATTR_MICA_OLD = 1029;

Surface::~Surface() { if (hwnd) { SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0); DestroyWindow(hwnd); } _canvas.drop(); if (_rt) _rt->Release(); }
float Surface::W() const { RECT rc = {}; if (hwnd) GetClientRect(hwnd, &rc); return rc.right * 96.0f / dpi; }
float Surface::H() const { RECT rc = {}; if (hwnd) GetClientRect(hwnd, &rc); return rc.bottom * 96.0f / dpi; }

bool Surface::create(const wchar_t* title, float w, float h, bool resizable, float minW, float minH) {
    static bool reg = false;
    HINSTANCE inst = GetModuleHandleW(nullptr);
    if (!reg) {
        WNDCLASSEXW wc = {sizeof(wc)}; wc.style = CS_DBLCLKS; wc.lpfnWndProc = proc; wc.hInstance = inst; wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(IDI_APP));
        wc.hIconSm = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
        wc.lpszClassName = CLASS; RegisterClassExW(&wc); reg = true;
    }
    _resizable = resizable; _minW = minW; _minH = minH;
    DWORD style = resizable ? WS_OVERLAPPEDWINDOW : (WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX);
    // made on the screen with the pointer, so it takes that screen's scale; then sized and centred there
    POINT p; GetCursorPos(&p); MONITORINFO mi = {sizeof(mi)}; GetMonitorInfoW(MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), &mi);
    hwnd = CreateWindowExW(0, CLASS, title, style, mi.rcWork.left + 40, mi.rcWork.top + 40, 200, 200, nullptr, nullptr, inst, this);
    if (!hwnd) return false;
    dpi = (float)GetDpiForWindow(hwnd);
    RECT wr = {0, 0, (LONG)std::lround(w * dpi / 96), (LONG)std::lround(h * dpi / 96)};
    AdjustWindowRectExForDpi(&wr, style, FALSE, 0, (UINT)dpi);
    RECT a = mi.rcWork;
    int ww = std::min((int)(wr.right - wr.left), (int)(a.right - a.left)), hh = std::min((int)(wr.bottom - wr.top), (int)(a.bottom - a.top));
    SetWindowPos(hwnd, nullptr, (a.left + a.right - ww) / 2, (a.top + a.bottom - hh) / 2, ww, hh, SWP_NOZORDER | SWP_NOACTIVATE);
    backdrop();
    return true;
}
void Surface::show() { ShowWindow(hwnd, SW_SHOW); if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE); SetForegroundWindow(hwnd); }
void Surface::redraw() { if (hwnd) InvalidateRect(hwnd, nullptr, FALSE); }

void Surface::backdrop() {
    const Theme& t = theme();
    BOOL dark = t.dark; DwmSetWindowAttribute(hwnd, ATTR_DARK, &dark, sizeof(dark));
    DWORD build = windowsBuild();
    if (build >= 22621) { int kind = t.mica ? 2 : 1; DwmSetWindowAttribute(hwnd, ATTR_BACKDROP, &kind, sizeof(kind)); }   // DWMSBT_MAINWINDOW / DWMSBT_NONE
    else if (build >= 22000) { BOOL on = t.mica; DwmSetWindowAttribute(hwnd, ATTR_MICA_OLD, &on, sizeof(on)); }
    MARGINS m = t.mica ? MARGINS{-1, -1, -1, -1} : MARGINS{0, 0, 0, 0};
    DwmExtendFrameIntoClientArea(hwnd, &m);
}

void Surface::render() {
    const Theme& t = theme();
    if (_rt && _rtMica != t.mica) { _canvas.drop(); _rt->Release(); _rt = nullptr; }
    if (!_rt) {
        RECT rc; GetClientRect(hwnd, &rc);
        // through Mica: see-through where nothing is drawn; else opaque, which also lets text use ClearType
        D2D1_RENDER_TARGET_PROPERTIES p = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, t.mica ? D2D1_ALPHA_MODE_PREMULTIPLIED : D2D1_ALPHA_MODE_IGNORE));
        // IMMEDIATELY: never wait for the screen's refresh; this thread also runs the keyboard hook
        if (FAILED(d2d()->CreateHwndRenderTarget(p, D2D1::HwndRenderTargetProperties(hwnd, D2D1::SizeU(rc.right, rc.bottom), D2D1_PRESENT_OPTIONS_IMMEDIATELY), &_rt))) return;
        _rt->SetDpi(dpi, dpi); _rtMica = t.mica; _canvas.rt = _rt;
    }
    _canvas.rt = _rt;
    _rt->BeginDraw();
    _rt->SetTransform(D2D1::Matrix3x2F::Identity());
    _rt->SetTextAntialiasMode(t.mica ? D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE : D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
    _rt->Clear(t.mica ? D2D1::ColorF(0, 0, 0, 0) : t.base);
    _hits.clear(); _inScroll = false;
    paint(_canvas);
    if (_inScroll) { _canvas.unclip(); _inScroll = false; }
    if (_rt->EndDraw() == D2DERR_RECREATE_TARGET) { _canvas.drop(); _rt->Release(); _rt = nullptr; redraw(); }
}

void Surface::hit(R r, int id, Cursor c, bool focusable) {
    Hit h; h.full = r; h.r = _inScroll ? r.meet(_view) : r; h.id = id; h.cursor = c; h.focusable = focusable;
    _hits.push_back(h);
}
int Surface::at(float x, float y) const {
    for (auto it = _hits.rbegin(); it != _hits.rend(); ++it) if (it->r.w > 0 && it->r.h > 0 && it->r.has(x, y)) return it->id;
    return 0;
}
const Hit* Surface::hitOf(int id) const { for (auto& h : _hits) if (h.id == id) return &h; return nullptr; }
Surface::Look Surface::look(int id) const {
    if (!id) return IDLE;
    if (pressed == id) return hover == id ? PRESSED : IDLE;
    return hover == id && !_down ? HOVER : IDLE;
}
void Surface::focusRing(Canvas& c, R r, float radius) { c.stroke(r.inset(-3), radius + 3, 2, theme().focus); }

float Surface::beginScroll(Canvas& c, R view) {
    _view = view; _inScroll = true; c.clip(view);
    return view.y - _scroll;
}
R Surface::thumb() const {
    if (_contentH <= _view.h + 0.5f || _view.h <= 0) return {};
    float th = std::max(32.0f, _view.h * _view.h / _contentH), maxS = _contentH - _view.h;
    return {_view.right() - 12, _view.y + (_view.h - th) * (_scroll / maxS), 12, th};
}
void Surface::endScroll(Canvas& c, float bottom) {
    if (_inScroll) { c.unclip(); _inScroll = false; }
    _contentH = bottom - (_view.y - _scroll);
    float maxS = std::max(0.0f, _contentH - _view.h);
    if (_scroll > maxS) { _scroll = maxS; redraw(); }
    R t = thumb();
    if (t.w > 0) {   // Windows 11's thin scroll bar: a line, wider under the pointer or while dragged
        bool wide = _thumbDrag || (_mx >= _view.right() - 16 && _mx < _view.right() && _my >= _view.y && _my < _view.bottom());
        float w = wide ? 6 : 3;
        c.fill({_view.right() - 4 - w, t.y + 2, w, t.h - 4}, w / 2, wide ? theme().text2 : theme().text3);
    }
}
void Surface::scrollTo(float y) {
    float maxS = std::max(0.0f, _contentH - _view.h);
    y = std::max(0.0f, std::min(y, maxS));
    if (y != _scroll) { _scroll = y; redraw(); }
}
void Surface::reveal(R r) {
    if (_view.h <= 0) return;
    if (r.y < _view.y) scrollTo(_scroll - (_view.y - r.y) - 12);
    else if (r.bottom() > _view.bottom()) scrollTo(_scroll + (r.bottom() - _view.bottom()) + 12);
}

// ---- focus ---------------------------------------------------------------------------------------------------
void Surface::setFocus(int id, bool byKeyboard) {
    int old = focus; focus = id; keyboard = byKeyboard;
    if (old != id && isBox(old)) boxFocus(old, false);
    if (isBox(id)) {
        if (old != id) boxFocus(id, _active);
        _caretOn = true; SetTimer(hwnd, TIMER_CARET, GetCaretBlinkTime(), nullptr);
    } else KillTimer(hwnd, TIMER_CARET);
    redraw();
}
void Surface::focusOn(int id) { setFocus(id, false); if (const Hit* h = hitOf(id)) reveal(h->full); }
void Surface::moveFocus(bool back) {
    std::vector<int> ids;
    for (auto& h : _hits) if (h.focusable && std::find(ids.begin(), ids.end(), h.id) == ids.end()) ids.push_back(h.id);
    if (ids.empty()) return;
    auto it = std::find(ids.begin(), ids.end(), focus);
    int i = it == ids.end() ? (back ? (int)ids.size() - 1 : 0) : (int)(it - ids.begin()) + (back ? -1 : 1);
    i = (i + (int)ids.size()) % (int)ids.size();
    setFocus(ids[i], true);
    if (const Hit* h = hitOf(ids[i])) reveal(h->full);
}
void Surface::blink() { _caretOn = !_caretOn; redraw(); }

// ---- text boxes ----------------------------------------------------------------------------------------------
TextBox& Surface::box(int id) { return _boxes[id]; }
static IDWriteTextLayout* boxLayout(const TextBox& b) {
    return b.multiline ? makeLayout(b.text, b.f, std::max(1.0f, b.wrapW), 100000, LEFT, true, false) : makeLayout(b.text, b.f, 100000, 1000, LEFT, false, false);
}
static size_t prevPos(const std::wstring& s, size_t i) { if (i == 0) return 0; if (i >= 2 && IS_LOW_SURROGATE(s[i - 1]) && IS_HIGH_SURROGATE(s[i - 2])) return i - 2; return i - 1; }
static size_t nextPos(const std::wstring& s, size_t i) { if (i >= s.size()) return s.size(); if (i + 1 < s.size() && IS_HIGH_SURROGATE(s[i]) && IS_LOW_SURROGATE(s[i + 1])) return i + 2; return i + 1; }
static bool spaceAt(const std::wstring& s, size_t i) { return iswspace(s[i]) != 0; }
static size_t wordLeft(const std::wstring& s, size_t i) { while (i > 0 && spaceAt(s, i - 1)) i--; while (i > 0 && !spaceAt(s, i - 1)) i--; return i; }
static size_t wordRight(const std::wstring& s, size_t i) { while (i < s.size() && !spaceAt(s, i)) i++; while (i < s.size() && spaceAt(s, i)) i++; return i; }

void Surface::drawBox(Canvas& c, int id, R r) {
    const Theme& t = theme();
    TextBox& b = _boxes[id]; b.r = r;
    hit(r, id, IBEAM, true);
    bool on = focus == id && _active;
    c.fill(r, R_CONTROL, on ? t.fieldFocus : look(id) == HOVER ? t.ctrlHover : t.field);
    c.stroke(r, R_CONTROL, 1, t.ctrlEdge);
    // the line under it: thin, or the accent and thicker with the keyboard in it (WinUI TextBox)
    if (on) c.fill({r.x + 1, r.bottom() - 2, r.w - 2, 2}, 1, t.accent);
    else c.fill({r.x + R_CONTROL / 2, r.bottom() - 1, r.w - R_CONTROL, 1}, 0, t.fieldLine);
    R in = b.multiline ? r.inset(11, 7) : r.inset(11, 0);
    b.wrapW = in.w;
    IDWriteTextLayout* l = boxLayout(b); if (!l) return;
    DWRITE_TEXT_METRICS tm; l->GetMetrics(&tm);
    float cx = 0, cy = 0; DWRITE_HIT_TEST_METRICS cm = {};
    l->HitTestTextPosition((UINT32)std::min(b.caret, b.text.size()), FALSE, &cx, &cy, &cm);
    float lineH = cm.height > 0 ? cm.height : b.f.size * 1.33f;
    if (b.multiline) {   // scroll down to the caret's line
        if (on) { if (cy + lineH - b.scroll > in.h) b.scroll = cy + lineH - in.h; if (cy < b.scroll) b.scroll = cy; }
        b.scroll = std::max(0.0f, std::min(b.scroll, std::max(0.0f, tm.height - in.h)));
        b.ox = in.x; b.oy = in.y - b.scroll;
    } else {             // across to the caret
        if (on) { if (cx - b.scroll > in.w - 2) b.scroll = cx - in.w + 2; if (cx < b.scroll) b.scroll = cx; }
        b.scroll = std::max(0.0f, std::min(b.scroll, std::max(0.0f, tm.widthIncludingTrailingWhitespace - in.w + 2)));
        b.ox = in.x - b.scroll; b.oy = in.y + (in.h - lineH) / 2;
    }
    c.clip(b.multiline ? in : R{in.x - 1, r.y + 1, in.w + 2, r.h - 2});
    if (b.caret != b.anchor && on) {
        size_t s = std::min(b.caret, b.anchor), e = std::max(b.caret, b.anchor);
        UINT32 n = 0; l->HitTestTextRange((UINT32)s, (UINT32)(e - s), 0, 0, nullptr, 0, &n);
        std::vector<DWRITE_HIT_TEST_METRICS> ms(n);
        if (n && SUCCEEDED(l->HitTestTextRange((UINT32)s, (UINT32)(e - s), 0, 0, ms.data(), n, &n)))
            for (auto& m : ms) c.fill({b.ox + m.left, b.oy + m.top, std::max(2.0f, m.width), m.height}, 0, t.selection);
    }
    if (b.text.empty()) c.text(b.hint, {in.x, b.oy, in.w, lineH}, b.f, t.text3);
    else c.draw(l, b.ox, b.oy, t.text);
    if (on && _caretOn) c.fill({b.ox + cx - 0.5f, b.oy + cy + 1, 1.5f, lineH - 2}, 0, t.text);
    c.unclip();
    l->Release();
}
void Surface::boxPoint(TextBox& b, float x, float y, bool extend) {
    IDWriteTextLayout* l = boxLayout(b); if (!l) return;
    BOOL trailing = FALSE, inside = FALSE; DWRITE_HIT_TEST_METRICS m = {};
    l->HitTestPoint(x - b.ox, y - b.oy, &trailing, &inside, &m);
    l->Release();
    size_t pos = std::min(b.text.size(), (size_t)m.textPosition + (trailing ? m.length : 0));
    b.caret = pos; if (!extend) b.anchor = pos;
    _caretOn = true;
}
void Surface::boxEdit(int id, TextBox& b, const std::wstring& insert) {
    size_t s = std::min(b.caret, b.anchor), e = std::max(b.caret, b.anchor);
    s = std::min(s, b.text.size()); e = std::min(e, b.text.size());
    b.text.replace(s, e - s, insert);
    b.caret = b.anchor = s + insert.size();
    _caretOn = true;
    boxChanged(id);
}
static void copyText(HWND h, const std::wstring& s) {
    if (s.empty() || !OpenClipboard(h)) return;
    EmptyClipboard();
    if (HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, (s.size() + 1) * sizeof(wchar_t))) {
        memcpy(GlobalLock(g), s.c_str(), (s.size() + 1) * sizeof(wchar_t)); GlobalUnlock(g);
        if (!SetClipboardData(CF_UNICODETEXT, g)) GlobalFree(g);
    }
    CloseClipboard();
}
static std::wstring pasteText(HWND h) {
    std::wstring out;
    if (!OpenClipboard(h)) return out;
    if (HANDLE g = GetClipboardData(CF_UNICODETEXT)) { if (const wchar_t* p = (const wchar_t*)GlobalLock(g)) { out = p; GlobalUnlock(g); } }
    CloseClipboard();
    return out;
}
void Surface::boxKey(TextBox& b, UINT vk) {
    bool shift = GetKeyState(VK_SHIFT) < 0, ctrl = GetKeyState(VK_CONTROL) < 0;
    const std::wstring& s = b.text;
    b.caret = std::min(b.caret, s.size()); b.anchor = std::min(b.anchor, s.size());
    size_t lo = std::min(b.caret, b.anchor), hi = std::max(b.caret, b.anchor);
    auto move = [&](size_t to) { b.caret = to; if (!shift) b.anchor = to; };
    // the start or the end of the caret's line, or the place above or below it (several lines)
    auto lineEdge = [&](float dx, float dy) -> size_t {
        IDWriteTextLayout* l = boxLayout(b); if (!l) return b.caret;
        float x, y; DWRITE_HIT_TEST_METRICS m; l->HitTestTextPosition((UINT32)b.caret, FALSE, &x, &y, &m);
        BOOL tr, in; DWRITE_HIT_TEST_METRICS h;
        l->HitTestPoint(dx == 0 ? x : dx, y + m.height / 2 + dy * m.height, &tr, &in, &h); l->Release();
        return std::min(s.size(), (size_t)h.textPosition + (tr ? h.length : 0));
    };
    switch (vk) {
    case VK_LEFT: if (!shift && lo != hi) move(lo); else move(ctrl ? wordLeft(s, b.caret) : prevPos(s, b.caret)); break;
    case VK_RIGHT: if (!shift && lo != hi) move(hi); else move(ctrl ? wordRight(s, b.caret) : nextPos(s, b.caret)); break;
    case VK_HOME: move(ctrl || !b.multiline ? 0 : lineEdge(-100000, 0)); break;
    case VK_END: move(ctrl || !b.multiline ? s.size() : lineEdge(100000, 0)); break;
    case VK_UP: if (b.multiline) move(lineEdge(0, -1)); else move(0); break;
    case VK_DOWN: if (b.multiline) move(lineEdge(0, 1)); else move(s.size()); break;
    case VK_BACK:
        if (lo == hi) { if (!lo) return; b.anchor = ctrl ? wordLeft(s, lo) : prevPos(s, lo); b.caret = lo; }
        boxEdit(focus, b, L""); break;
    case VK_DELETE:
        if (lo == hi) { if (hi >= s.size()) return; b.anchor = lo; b.caret = ctrl ? wordRight(s, lo) : nextPos(s, lo); }
        boxEdit(focus, b, L""); break;
    case VK_RETURN: if (b.multiline) boxEdit(focus, b, L"\n"); break;
    case 'A': if (ctrl) { b.anchor = 0; b.caret = s.size(); } break;
    case 'C': case VK_INSERT: if (ctrl && hi > lo) copyText(hwnd, s.substr(lo, hi - lo)); else if (vk == VK_INSERT && shift) boxEdit(focus, b, pasteText(hwnd)); break;
    case 'X': if (ctrl && hi > lo) { copyText(hwnd, s.substr(lo, hi - lo)); boxEdit(focus, b, L""); } break;
    case 'V':
        if (ctrl) {
            std::wstring p = pasteText(hwnd), clean;
            for (size_t i = 0; i < p.size(); i++) {   // Windows' line ends as one; a box of one line gets spaces
                wchar_t ch = p[i];
                if (ch == L'\r') { if (i + 1 < p.size() && p[i + 1] == L'\n') continue; ch = L'\n'; }
                if (ch == L'\n' && !b.multiline) ch = L' ';
                if (ch == L'\t') ch = L' ';
                if (ch >= 0x20 || ch == L'\n') clean += ch;
            }
            boxEdit(focus, b, clean);
        }
        break;
    default: return;
    }
    _caretOn = true; SetTimer(hwnd, TIMER_CARET, GetCaretBlinkTime(), nullptr);
    redraw();
}
void Surface::boxChar(TextBox& b, wchar_t ch) {
    if (ch < 0x20 || ch == 0x7F) return;   // Backspace, Enter, Tab, Ctrl+letters: handled as keys
    boxEdit(focus, b, std::wstring(1, ch));
    redraw();
}

// ---- messages ------------------------------------------------------------------------------------------------
LRESULT CALLBACK Surface::proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCCREATE) {
        Surface* s = (Surface*)((CREATESTRUCTW*)l)->lpCreateParams;
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)s); s->hwnd = h;
    }
    Surface* s = (Surface*)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (!s) return DefWindowProcW(h, m, w, l);
    if (m == WM_NCDESTROY) {   // the last message: the owner may delete the Surface in closed()
        SetWindowLongPtrW(h, GWLP_USERDATA, 0);
        s->_canvas.drop(); if (s->_rt) { s->_rt->Release(); s->_rt = nullptr; }
        s->hwnd = nullptr;
        s->closed();
        return DefWindowProcW(h, m, w, l);
    }
    return s->handle(m, w, l);
}
LRESULT Surface::handle(UINT m, WPARAM w, LPARAM l) {
    bool done = false;
    LRESULT r = message(m, w, l, done);
    if (done) return r;
    auto dipX = [&]() { return GET_X_LPARAM(l) * 96.0f / dpi; };
    auto dipY = [&]() { return GET_Y_LPARAM(l) * 96.0f / dpi; };
    switch (m) {
    case WM_PAINT: { PAINTSTRUCT ps; BeginPaint(hwnd, &ps); render(); EndPaint(hwnd, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: if (_rt) _rt->Resize(D2D1::SizeU(LOWORD(l), HIWORD(l))); redraw(); return 0;
    case WM_DPICHANGED: {
        dpi = (float)HIWORD(w);
        RECT* s = (RECT*)l;
        SetWindowPos(hwnd, nullptr, s->left, s->top, s->right - s->left, s->bottom - s->top, SWP_NOZORDER | SWP_NOACTIVATE);
        if (_rt) _rt->SetDpi(dpi, dpi);
        redraw(); return 0; }
    case WM_GETMINMAXINFO:
        if (_minW > 0 && hwnd) {
            UINT d = GetDpiForWindow(hwnd);
            RECT wr = {0, 0, (LONG)(_minW * d / 96), (LONG)(_minH * d / 96)};
            AdjustWindowRectExForDpi(&wr, (DWORD)GetWindowLongPtrW(hwnd, GWL_STYLE), FALSE, 0, d);
            ((MINMAXINFO*)l)->ptMinTrackSize = {wr.right - wr.left, wr.bottom - wr.top};
        }
        return 0;
    case WM_SETTINGCHANGE: case WM_THEMECHANGED: case WM_DWMCOLORIZATIONCOLORCHANGED: case WM_SYSCOLORCHANGE:
        refreshTheme(); backdrop(); redraw(); break;
    case WM_SETFOCUS: _active = true; if (isBox(focus)) { boxFocus(focus, true); _caretOn = true; SetTimer(hwnd, TIMER_CARET, GetCaretBlinkTime(), nullptr); } redraw(); return 0;
    case WM_KILLFOCUS: _active = false; if (isBox(focus)) boxFocus(focus, false); KillTimer(hwnd, TIMER_CARET); redraw(); return 0;
    case WM_TIMER: if (w == TIMER_CARET) { blink(); return 0; } break;
    case WM_MOUSEMOVE: {
        float x = dipX(), y = dipY(); _mx = x; _my = y;
        if (!_tracking) { TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, hwnd, 0}; TrackMouseEvent(&t); _tracking = true; }
        if (_thumbDrag) {
            R t = thumb(); float room = _view.h - t.h;
            if (room > 0) scrollTo(_thumbScroll + (y - _thumbFrom) * (_contentH - _view.h) / room);
            return 0;
        }
        if (_down && isBox(pressed)) { boxPoint(_boxes[pressed], x, y, true); redraw(); return 0; }
        int h = at(x, y);
        bool nearBar = x >= _view.right() - 16 && x < _view.right() && y >= _view.y && y < _view.bottom();
        if (h != hover || nearBar != _wasNear) { hover = h; _wasNear = nearBar; redraw(); }
        return 0; }
    case WM_MOUSELEAVE: _tracking = false; _mx = _my = -1; if (hover) { hover = 0; } redraw(); return 0;
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: {
        float x = dipX(), y = dipY();
        SetCapture(hwnd); _down = true; keyboard = false;   // the focus ring is for the keyboard only
        R t = thumb();
        if (t.w > 0 && t.has(x, y)) { _thumbDrag = true; _thumbFrom = y; _thumbScroll = _scroll; return 0; }
        int id = at(x, y); pressed = id; hover = id;
        if (id && isBox(id)) {
            TextBox& b = _boxes[id];
            setFocus(id, false);
            boxPoint(b, x, y, GetKeyState(VK_SHIFT) < 0);
            if (m == WM_LBUTTONDBLCLK) { b.anchor = wordLeft(b.text, std::min(b.caret, b.text.size())); size_t e = b.caret; while (e < b.text.size() && !spaceAt(b.text, e)) e++; b.caret = e; }
        } else if (id) {
            const Hit* h = hitOf(id);
            if (h && h->focusable) setFocus(id, false); else if (isBox(focus)) setFocus(0, false);
        } else setFocus(0, false);
        redraw(); return 0; }
    case WM_LBUTTONUP: {
        // what was pressed, read before ReleaseCapture: it sends WM_CAPTURECHANGED at once, which forgets it
        float x = dipX(), y = dipY();
        int id = at(x, y), p = pressed; bool thumbDrag = _thumbDrag;
        _down = false; pressed = 0; _thumbDrag = false; hover = id;
        if (GetCapture() == hwnd) ReleaseCapture();
        redraw();
        if (!thumbDrag && p && p == id && !isBox(id)) click(id);   // last: the click may close the window
        return 0; }
    case WM_CAPTURECHANGED: if ((HWND)l != hwnd) { _down = false; _thumbDrag = false; if (pressed) { pressed = 0; redraw(); } } return 0;
    case WM_MOUSEWHEEL: {
        float step = GET_WHEEL_DELTA_WPARAM(w) * 60.0f / WHEEL_DELTA;
        POINT p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)}; ScreenToClient(hwnd, &p);
        float x = p.x * 96.0f / dpi, y = p.y * 96.0f / dpi;
        int id = at(x, y);
        if (id && isBox(id) && _boxes[id].multiline) { _boxes[id].scroll -= step; redraw(); return 0; }
        scrollTo(_scroll - step);
        return 0; }
    case WM_SETCURSOR:
        if (LOWORD(l) == HTCLIENT) {
            POINT p; GetCursorPos(&p); ScreenToClient(hwnd, &p);
            const Hit* h = hitOf(at(p.x * 96.0f / dpi, p.y * 96.0f / dpi));
            SetCursor(LoadCursor(nullptr, !h ? IDC_ARROW : h->cursor == HAND ? IDC_HAND : h->cursor == IBEAM ? IDC_IBEAM : IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_KEYDOWN: case WM_SYSKEYDOWN: {
        bool sys = m == WM_SYSKEYDOWN; UINT vk = (UINT)w;
        if (keyDown(vk, sys)) return 0;
        if (sys) break;
        if (isBox(focus)) {
            if (vk == VK_TAB) { moveFocus(GetKeyState(VK_SHIFT) < 0); return 0; }
            if (vk == VK_RETURN && !_boxes[focus].multiline) { boxEnter(focus); return 0; }
            boxKey(_boxes[focus], vk); return 0;
        }
        switch (vk) {
        case VK_TAB: moveFocus(GetKeyState(VK_SHIFT) < 0); return 0;
        case VK_SPACE: case VK_RETURN: if (focus) { keyboard = true; redraw(); click(focus); } return 0;
        case VK_PRIOR: scrollTo(_scroll - _view.h * 0.9f); return 0;
        case VK_NEXT: scrollTo(_scroll + _view.h * 0.9f); return 0;
        case VK_HOME: if (GetKeyState(VK_CONTROL) < 0) scrollTo(0); return 0;
        case VK_END: if (GetKeyState(VK_CONTROL) < 0) scrollTo(_contentH); return 0;
        case VK_UP: scrollTo(_scroll - 40); return 0;
        case VK_DOWN: scrollTo(_scroll + 40); return 0;
        }
        return 0; }
    case WM_KEYUP: case WM_SYSKEYUP: if (keyUp((UINT)w, m == WM_SYSKEYUP)) return 0; break;
    case WM_CHAR: if (isBox(focus)) boxChar(_boxes[focus], (wchar_t)w); return 0;
    case WM_CLOSE: DestroyWindow(hwnd); return 0;
    }
    return DefWindowProcW(hwnd, m, w, l);
}

// ---- controls ------------------------------------------------------------------------------------------------
void card(Surface& s, Canvas& c, R r, bool lit) {
    const Theme& t = theme();
    c.fill(r, R_CARD, lit ? t.cardHover : t.card);
    c.stroke(r, R_CARD, 1, t.cardEdge);
}
static const float SW_W = 40, SW_H = 20, SW_GAP = 12;
static const wchar_t *ON_WORD = L"Bật", *OFF_WORD = L"Tắt";
float toggleWidth(bool words) { return SW_W + (words ? SW_GAP + std::max(textWidth(ON_WORD, font(14)), textWidth(OFF_WORD, font(14))) : 0); }
R toggle(Canvas& c, float right, float cy, bool on, Surface::Look look, bool enabled, bool words) {
    const Theme& t = theme();
    R tr = {right - SW_W, cy - SW_H / 2, SW_W, SW_H};
    float k = enabled ? 1.0f : 0.4f;
    float knobR = enabled && look != Surface::IDLE ? 7.0f : 6.0f, stretch = enabled && look == Surface::PRESSED ? 3.0f : 0.0f;
    if (on) {
        c.fill(tr, SW_H / 2, alpha(!enabled ? t.strong : look == Surface::HOVER ? t.accentHover : look == Surface::PRESSED ? t.accentPress : t.accent, k));
        float cx = tr.right() - SW_H / 2;
        c.fill({cx - knobR - stretch, tr.cy() - knobR, 2 * knobR + stretch, 2 * knobR}, knobR, alpha(t.onAccent, enabled ? 1.0f : 0.7f));
    } else {
        if (enabled && look != Surface::IDLE) c.fill(tr, SW_H / 2, alpha(t.strong, look == Surface::PRESSED ? 0.14f : 0.08f));
        c.stroke(tr, SW_H / 2, 1, alpha(t.strong, k));
        float cx = tr.x + SW_H / 2;
        c.fill({cx - knobR, tr.cy() - knobR, 2 * knobR + stretch, 2 * knobR}, knobR, alpha(t.dark ? t.text2 : t.text2, k));
    }
    if (words) c.text(on ? ON_WORD : OFF_WORD, {tr.x - SW_GAP - 60, cy - 10, 60, 20}, font(14), enabled ? t.text : t.textOff, RIGHT);
    return tr;
}

static const float SEG_H = 32, SEG_PAD = 3, SEG_ROOM = 14;
static float segW(const std::wstring& l) { return std::ceil(textWidth(l, font(13, 600))) + 2 * SEG_ROOM; }   // measured bold: the same when chosen
float segmentsWidth(const std::vector<std::wstring>& labels) { float w = 2 * SEG_PAD; for (auto& l : labels) w += segW(l); return w; }
float segments(Surface& s, Canvas& c, float x, float cy, const std::vector<std::wstring>& labels, int chosen, int id0, bool enabled, float width) {
    const Theme& t = theme();
    float natural = segmentsWidth(labels), total = width > 0 ? width : natural;
    R bg = {x, cy - SEG_H / 2, total, SEG_H};
    float k = enabled ? 1.0f : 0.4f;
    c.fill(bg, R_CONTROL, alpha(t.dark ? white(0.043f) : black(0.03f), k));
    c.stroke(bg, R_CONTROL, 1, alpha(t.ctrlEdge, k));
    float extra = (total - natural) / std::max<size_t>(1, labels.size()), sx = bg.x + SEG_PAD;
    for (size_t i = 0; i < labels.size(); i++) {
        float w = segW(labels[i]) + extra;
        R sg = {sx, bg.y + SEG_PAD, w, SEG_H - 2 * SEG_PAD};
        int id = id0 + (int)i;
        bool on = (int)i == chosen;
        Surface::Look lk = enabled ? s.look(id) : Surface::IDLE;
        if (on) {   // raised, with a short accent bar under its words (Windows' selector bar)
            c.fill(sg, R_CONTROL - 1, alpha(lk == Surface::PRESSED ? t.ctrlPress : lk == Surface::HOVER ? t.ctrlHover : t.ctrl, k));
            c.stroke(sg, R_CONTROL - 1, 1, alpha(t.ctrlEdge, k));
            c.fill({sg.x + (sg.w - 16) / 2, sg.bottom() - 4, 16, 3}, 1.5f, alpha(t.accent, k));
        } else if (lk != Surface::IDLE) c.fill(sg, R_CONTROL - 1, alpha(t.dark ? white(0.04f) : black(0.035f), 1));
        c.text(labels[i], {sg.x, sg.y - 2, sg.w, sg.h}, font(13, on ? 600 : 400), on ? (enabled ? t.text : t.textOff) : (enabled ? t.text2 : t.textOff), CENTER);
        if (enabled) {
            s.hit(sg, id, HAND, on);   // Tab stops on the chosen one; the arrows move it (the page's keys)
            if (s.ring(id)) s.focusRing(c, sg, R_CONTROL - 1);
        }
        sx += w;
    }
    return total;
}

float buttonWidth(const std::wstring& label, bool menu) { return std::max(72.0f, std::ceil(textWidth(label, font(14))) + 2 * 14 + (menu ? 24 : 0)); }
void button(Surface& s, Canvas& c, R r, const std::wstring& label, int id, bool accent, bool enabled, bool menu) {
    const Theme& t = theme();
    Surface::Look lk = enabled ? s.look(id) : Surface::IDLE;
    Col words;
    if (accent) {
        c.fill(r, R_CONTROL, !enabled ? alpha(t.strong, 0.25f) : lk == Surface::HOVER ? t.accentHover : lk == Surface::PRESSED ? t.accentPress : t.accent);
        words = enabled ? t.onAccent : t.textOff;
    } else {
        c.fill(r, R_CONTROL, lk == Surface::HOVER ? t.ctrlHover : lk == Surface::PRESSED ? t.ctrlPress : t.ctrl);
        c.stroke(r, R_CONTROL, 1, t.ctrlEdge);
        if (lk != Surface::PRESSED) c.fill({r.x + R_CONTROL, r.bottom() - 1, r.w - 2 * R_CONTROL, 1}, 0, t.ctrlEdgeLow);   // Windows' buttons stand up a little
        words = !enabled ? t.textOff : lk == Surface::PRESSED ? t.text2 : t.text;
    }
    R tr = menu ? R{r.x, r.y, r.w - 22, r.h} : r;
    c.text(label, {tr.x, tr.y - 1, tr.w, tr.h}, font(14), words, CENTER);
    if (menu) c.glyph(0xE70D, {r.right() - 30, r.y, 22, r.h}, 10, words);   // ChevronDown
    if (enabled) { s.hit(r, id); if (s.ring(id)) s.focusRing(c, r, R_CONTROL); }
}

void keycap(Canvas& c, R r, const std::wstring& label, Font f) {
    const Theme& t = theme();
    c.fill(r, R_CONTROL, t.ctrl);
    c.stroke(r, R_CONTROL, 1, t.ctrlEdge);
    c.fill({r.x + R_CONTROL, r.bottom() - 1, r.w - 2 * R_CONTROL, 1}, 0, t.ctrlEdgeLow);
    c.text(label, {r.x, r.y - 1, r.w, r.h}, f, t.text, CENTER);
}
static const Font CAP = {12.5f, 600, TEXT};
static float capW(const std::wstring& k) { return std::max(30.0f, std::ceil(textWidth(k, CAP)) + 18); }
float hotkeyWidth(const std::vector<std::wstring>& keys, bool recording) {
    if (recording) return std::max(160.0f, textWidth(L"Bấm phím tắt…", font(14)) + 40);
    float w = 24; for (auto& k : keys) w += capW(k) + 6;
    return std::max(160.0f, w);
}
void hotkeyBox(Surface& s, Canvas& c, R r, const std::vector<std::wstring>& keys, bool recording, int id, const std::wstring& empty) {
    const Theme& t = theme();
    Surface::Look lk = s.look(id);
    c.fill(r, R_CONTROL, recording ? t.fieldFocus : lk == Surface::HOVER ? t.ctrlHover : lk == Surface::PRESSED ? t.ctrlPress : t.ctrl);
    c.stroke(r, R_CONTROL, recording ? 2.0f : 1.0f, recording ? t.accent : t.ctrlEdge);
    if (recording) c.text(L"Bấm phím tắt…", r, font(14), t.text2, CENTER);
    else if (keys.empty()) c.text(empty, r, font(14), t.text2, CENTER);
    else {   // each key on a cap in the accent colour, as Windows' PowerToys show a shortcut
        float w = -6; for (auto& k : keys) w += capW(k) + 6;
        float x = r.x + (r.w - w) / 2;
        for (auto& k : keys) {
            R cap = {x, r.cy() - 12, capW(k), 24};
            c.fill(cap, R_CONTROL, t.accent);
            c.text(k, {cap.x, cap.y - 1, cap.w, cap.h}, CAP, t.onAccent, CENTER);
            x += cap.w + 6;
        }
    }
    s.hit(r, id);
    if (s.ring(id)) s.focusRing(c, r, R_CONTROL);
}

float link(Surface& s, Canvas& c, float x, float y, float h, const std::wstring& label, int id, Font f) {
    const Theme& t = theme();
    float w = std::ceil(textWidth(label, f));
    Surface::Look lk = s.look(id);
    Col col = lk == Surface::PRESSED ? alpha(t.accentText, 0.7f) : lk == Surface::HOVER ? alpha(t.accentText, 0.85f) : t.accentText;
    c.text(label, {x, y, w + 2, h}, f, col);
    if (lk != Surface::IDLE) c.fill({x, y + h / 2 + f.size * 0.62f, w, 1}, 0, col);
    s.hit({x, y, w, h}, id);
    if (s.ring(id)) s.focusRing(c, {x - 2, y, w + 4, h}, 2);
    return w;
}
float wordmark(Canvas& c, float x, R line, float size) {
    const Theme& t = theme();
    Font f = font(size, 700, size >= 20 ? DISPLAY : TEXT);
    float vi = textWidth(L"Vi", f), key = textWidth(L"key", f);
    c.text(L"Vi", {x, line.y, vi + 2, line.h}, f, t.text);
    c.text(L"key", {x + vi, line.y, key + 2, line.h}, f, t.brand);
    return vi + key;
}
void checkCircle(Canvas& c, float cx, float cy, float r, bool ok) {
    const Theme& t = theme();
    if (ok) {
        c.dot(cx, cy, r, t.ok);
        Col w = t.dark ? black(0.9f) : white(1);
        c.line(cx - r * 0.42f, cy + r * 0.02f, cx - r * 0.1f, cy + r * 0.34f, r * 0.2f, w);
        c.line(cx - r * 0.1f, cy + r * 0.34f, cx + r * 0.45f, cy - r * 0.3f, r * 0.2f, w);
    } else c.ring(cx, cy, r, 1.5f, t.strong);
}

}} // namespace

namespace vikey { namespace kit {

int trayIconSize() {
    HWND bar = FindWindowW(L"Shell_TrayWnd", nullptr);
    UINT d = bar ? GetDpiForWindow(bar) : 0;
    if (!d) d = GetDpiForSystem();
    return GetSystemMetricsForDpi(SM_CXSMICON, d);
}
/// The letter's outline from the font itself (not text drawing): its ink can be measured and cut out of the square.
static ID2D1PathGeometry* glyphOutline(wchar_t letter, float em) {
    IDWriteFactory* dw = dwrite(); if (!dw) return nullptr;
    IDWriteFontCollection* fonts = nullptr; dw->GetSystemFontCollection(&fonts); if (!fonts) return nullptr;
    ID2D1PathGeometry* path = nullptr;
    for (const wchar_t* name : {L"Segoe UI Variable Display", L"Segoe UI", L"Arial"}) {
        UINT32 i = 0; BOOL ok = FALSE;
        if (FAILED(fonts->FindFamilyName(name, &i, &ok)) || !ok) continue;
        IDWriteFontFamily* fam = nullptr; IDWriteFont* f = nullptr; IDWriteFontFace* face = nullptr;
        if (SUCCEEDED(fonts->GetFontFamily(i, &fam)) && SUCCEEDED(fam->GetFirstMatchingFont(DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STRETCH_NORMAL, DWRITE_FONT_STYLE_NORMAL, &f)) && SUCCEEDED(f->CreateFontFace(&face))) {
            UINT32 cp = letter; UINT16 index = 0;
            if (SUCCEEDED(face->GetGlyphIndices(&cp, 1, &index)) && index && SUCCEEDED(d2d()->CreatePathGeometry(&path))) {
                ID2D1GeometrySink* sink = nullptr;
                if (SUCCEEDED(path->Open(&sink))) { face->GetGlyphRunOutline(em, &index, nullptr, nullptr, 1, FALSE, FALSE, sink); sink->Close(); sink->Release(); }
            }
        }
        if (face) face->Release(); if (f) f->Release(); if (fam) fam->Release();
        if (path) break;
    }
    fonts->Release();
    return path;
}
HICON trayIcon(wchar_t letter, int px, bool darkTaskbar) {
    if (px < 8) px = 16;
    HDC mem = CreateCompatibleDC(nullptr);
    BITMAPINFO bi = {}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = px; bi.bmiHeader.biHeight = -px; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr; HBITMAP color = CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!color || !bits) { DeleteDC(mem); return nullptr; }
    HGDIOBJ old = SelectObject(mem, color);
    memset(bits, 0, px * px * 4);
    // drawn in pixels (96 DPI) into a 32-bit bitmap that keeps the alpha
    ID2D1DCRenderTarget* rt = nullptr;
    D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
    if (d2d() && SUCCEEDED(d2d()->CreateDCRenderTarget(&props, &rt))) {
        RECT rc = {0, 0, px, px}; rt->BindDC(mem, &rc);
        rt->BeginDraw(); rt->Clear(D2D1::ColorF(0, 0, 0, 0));
        rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        float m = std::max(1.0f, std::round(px / 16.0f)), side = px - 2 * m, radius = side * 0.24f;
        ID2D1RoundedRectangleGeometry* square = nullptr;
        d2d()->CreateRoundedRectangleGeometry(D2D1::RoundedRect(D2D1::RectF(m, m, m + side, m + side), radius, radius), &square);
        // the letter's ink 62% of the square's height, whatever the font's own spacing
        ID2D1PathGeometry* glyph = glyphOutline(letter, 100);
        ID2D1PathGeometry* cut = nullptr; ID2D1TransformedGeometry* placed = nullptr;
        if (glyph && square) {
            D2D1_RECT_F b; glyph->GetBounds(nullptr, &b);
            float inkH = b.bottom - b.top, scale = inkH > 0 ? std::round(side * 0.62f) / inkH : 1;
            float w = (b.right - b.left) * scale, h = inkH * scale;
            // centred on its ink, its top and left on whole pixels so the strokes stay sharp at 16 px
            float x = std::round(m + (side - w) / 2), y = std::round(m + (side - h) / 2);
            D2D1_MATRIX_3X2_F t = D2D1::Matrix3x2F::Scale(scale, scale) * D2D1::Matrix3x2F::Translation(x - b.left * scale, y - b.top * scale);
            d2d()->CreateTransformedGeometry(glyph, t, &placed);
            if (placed && SUCCEEDED(d2d()->CreatePathGeometry(&cut))) {
                ID2D1GeometrySink* sink = nullptr;
                if (SUCCEEDED(cut->Open(&sink))) { square->CombineWithGeometry(placed, D2D1_COMBINE_MODE_EXCLUDE, nullptr, sink); sink->Close(); sink->Release(); }
            }
        }
        ID2D1SolidColorBrush* br = nullptr;
        rt->CreateSolidColorBrush(darkTaskbar ? D2D1::ColorF(1, 1, 1, 1) : D2D1::ColorF(0x1B1B1B), &br);
        if (br) { if (cut) rt->FillGeometry(cut, br); else if (square) rt->FillGeometry(square, br); br->Release(); }
        rt->EndDraw();
        if (cut) cut->Release(); if (placed) placed->Release(); if (glyph) glyph->Release(); if (square) square->Release();
        rt->Release();
    }
    GdiFlush();
    // an icon's colour bitmap has straight alpha: undo the premultiplication
    DWORD* p = (DWORD*)bits;
    for (int i = 0; i < px * px; i++) {
        unsigned a = (unsigned)(p[i] >> 24);
        if (!a) { p[i] = 0; continue; }
        unsigned px_ = (unsigned)p[i], r = std::min(255u, ((px_ >> 16) & 0xFFu) * 255u / a), g = std::min(255u, ((px_ >> 8) & 0xFFu) * 255u / a), b = std::min(255u, (px_ & 0xFFu) * 255u / a);
        p[i] = (a << 24) | (r << 16) | (g << 8) | b;
    }
    SelectObject(mem, old); DeleteDC(mem);
    HBITMAP mask = CreateBitmap(px, px, 1, 1, nullptr);
    ICONINFO ii = {TRUE, 0, 0, mask, color};
    HICON icon = CreateIconIndirect(&ii);
    DeleteObject(mask); DeleteObject(color);
    return icon;
}

}} // namespace
