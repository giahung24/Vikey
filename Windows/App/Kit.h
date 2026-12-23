// Vikey's windows in Windows 11's own style (D84), drawn the way PixelPier draws its Settings: one window, painted
// whole with Direct2D and DirectWrite in device-independent pixels, so it is as sharp and as big on every screen,
// whatever its scale. Mica behind the window, light or dark as Windows is, the accent colour Windows uses. No child
// windows: their GDI text would show the Mica through (DWM reads its alpha as 0), so the text boxes are drawn here too.
#pragma once
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace vikey { namespace kit {

/// A rectangle in device-independent pixels (1/96 inch).
struct R {
    float x = 0, y = 0, w = 0, h = 0;
    float right() const { return x + w; }
    float bottom() const { return y + h; }
    float cy() const { return y + h / 2; }
    bool has(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
    R inset(float dx, float dy) const { return {x + dx, y + dy, w - 2 * dx, h - 2 * dy}; }
    R inset(float d) const { return inset(d, d); }
    R meet(const R& o) const;   // the part of both (w or h 0 when none)
};
typedef D2D1_COLOR_F Col;
Col rgb(unsigned hex, float alpha = 1);   // 0xRRGGBB
Col alpha(Col c, float a);                // c with its alpha times a
Col mix(Col a, Col b, float t);           // a to b, t of the way

/// Windows' colours for its own controls (WinUI 3), light or dark.
struct Theme {
    bool dark = false, mica = false;
    Col base;                                       // the window where no Mica shows
    Col text, text2, text3, textOff;                // primary, secondary, tertiary, disabled
    Col card, cardHover, cardEdge, line;            // a settings card, under the pointer, its edge; a hairline
    Col ctrl, ctrlHover, ctrlPress, ctrlEdge, ctrlEdgeLow;   // a button or a box, and its edge (its bottom edge darker)
    Col field, fieldFocus, fieldLine;               // a text box, focused, the line under it
    Col strong;                                     // a switch that is off: its edge and its knob
    Col subtle, subtleHover;                        // a sidebar line: chosen, under the pointer
    Col accent, accentHover, accentPress, onAccent, accentText;   // Windows' accent: a fill, words on it, words in it
    Col brand;                                      // Vikey's indigo
    Col ok, warn, focus, selection;
};
const Theme& theme();
/// Reads Windows' settings again (light or dark, accent, transparency); true when something changed.
bool refreshTheme();

enum Face { TEXT, DISPLAY, ICONS, MONO, EMOJI };
struct Font { float size; int weight; Face face; };
inline Font font(float size, int weight = 400, Face face = TEXT) { return {size, weight, face}; }
enum Align { LEFT, CENTER, RIGHT };

ID2D1Factory* d2d();
IDWriteFactory* dwrite();
/// A text layout (the caller releases it): one line with "…" when it doesn't fit, or wrapped at maxW.
IDWriteTextLayout* layout(const std::wstring& s, Font f, float maxW, float maxH, Align a, bool wrap);
float textWidth(const std::wstring& s, Font f);
float textHeight(const std::wstring& s, Font f, float maxW);   // wrapped

class Canvas {
public:
    ID2D1RenderTarget* rt = nullptr;
    void fill(R r, float radius, Col c);
    void stroke(R r, float radius, float width, Col c);   // inside r
    void line(float x1, float y1, float x2, float y2, float width, Col c);
    void dot(float cx, float cy, float radius, Col c);
    void ring(float cx, float cy, float radius, float width, Col c);
    /// One line, centred on r's height, "…" when it doesn't fit.
    void text(const std::wstring& s, R r, Font f, Col c, Align a = LEFT);
    /// Wrapped from r's top; returns the height it took.
    float para(const std::wstring& s, R r, Font f, Col c, Align a = LEFT);
    void glyph(wchar_t g, R r, float size, Col c);   // an icon of Windows' icon font, centred in r
    void draw(IDWriteTextLayout* l, float x, float y, Col c);   // a layout made with layout()
    void icon(HICON icon, R r);
    void appIcon(R r);   // Vikey's
    void clip(R r);
    void unclip();
    void drop();         // the render target is going away
    void forgetIcons();  // the icons drawn with icon() were destroyed
private:
    ID2D1SolidColorBrush* brush(Col c);
    ID2D1SolidColorBrush* _b = nullptr;
    std::map<HICON, ID2D1Bitmap*> _icons;
    std::map<int, ID2D1Bitmap*> _app;
};

enum Cursor { ARROW, HAND, IBEAM };
struct Hit { R r, full; int id; Cursor cursor; bool focusable; };   // r: where it can be clicked (inside the scrolling view)

/// A text box drawn by the window: one line, or several that wrap.
struct TextBox {
    std::wstring text, hint;
    bool multiline = false;
    size_t caret = 0, anchor = 0;   // the selection is between them
    float scroll = 0;               // across for one line, down for several
    R r;                            // where it was drawn last
    float ox = 0, oy = 0, wrapW = 0;   // where its text starts, and how wide it wraps (several lines)
    Font f = font(14);
};

/// One window of Vikey's. A page paints itself and says where its controls are (hit); the window does the rest:
/// pointer, keyboard focus, text boxes, scrolling, screen scale, theme.
class Surface {
public:
    virtual ~Surface();
    HWND hwnd = nullptr;
    float dpi = 96;
    float W() const;   // the client area, in DIPs
    float H() const;

    /// Makes the window (hidden), sized for the screen with the pointer and centred on it. Then show().
    bool create(const wchar_t* title, float w, float h, bool resizable, float minW = 0, float minH = 0);
    void show();
    void redraw();
    void close() { if (hwnd) DestroyWindow(hwnd); }

    // ---- while painting ----
    /// A control: where, what (non-zero), and whether Tab stops on it. Clipped to the scrolling view while in it.
    void hit(R r, int id, Cursor c = HAND, bool focusable = true);
    enum Look { IDLE, HOVER, PRESSED };
    Look look(int id) const;
    bool ring(int id) const { return focus == id && keyboard; }   // show the focus ring
    void focusRing(Canvas& c, R r, float radius);
    /// The scrolling part of the window: from here on, until endScroll, y is in the page (scroll it off).
    float beginScroll(Canvas& c, R view);   // returns the y to draw from (view.y - scrolled)
    void endScroll(Canvas& c, float contentBottom);   // where the page ends, in the same y
    void scrollTo(float y);
    void reveal(R r);   // scroll so r shows (r in window y)

    // ---- text boxes ----
    TextBox& box(int id);
    void drawBox(Canvas& c, int id, R r);
    void focusOn(int id);   // a control or a text box gets the keyboard
    void forgetIcons() { _canvas.forgetIcons(); }

    int hover = 0, pressed = 0, focus = 0;   // ids; 0 = none
    bool keyboard = false;                   // the focus was moved with the keyboard: show it

protected:
    virtual void paint(Canvas& c) = 0;
    virtual void click(int id) {}
    virtual bool keyDown(UINT vk, bool sys) { return false; }   // true: handled (before Tab, Space, Enter, the text boxes)
    virtual bool keyUp(UINT vk, bool sys) { return false; }
    virtual void boxChanged(int id) {}
    virtual void boxFocus(int id, bool on) {}   // a text box got or lost the keyboard (the window's too)
    virtual void boxEnter(int id) {}            // Enter in a one-line box
    virtual LRESULT message(UINT m, WPARAM w, LPARAM l, bool& done) { done = false; return 0; }
    virtual void closed() {}

private:
    friend struct Impl;
    static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l);
    LRESULT handle(UINT m, WPARAM w, LPARAM l);
    void render();
    void backdrop();
    int at(float x, float y) const;
    const Hit* hitOf(int id) const;
    void boxKey(TextBox& b, UINT vk);
    void boxChar(TextBox& b, wchar_t ch);
    void boxPoint(TextBox& b, float x, float y, bool extend);
    void boxEdit(int id, TextBox& b, const std::wstring& insert);
    bool isBox(int id) const { return _boxes.count(id) != 0; }
    void moveFocus(bool back);
    void setFocus(int id, bool byKeyboard);
    void blink();

    Canvas _canvas;
    ID2D1HwndRenderTarget* _rt = nullptr;
    std::vector<Hit> _hits;
    std::map<int, TextBox> _boxes;
    float _mx = -1, _my = -1;
    bool _down = false, _tracking = false, _caretOn = true, _active = false, _rtMica = false, _wasNear = false;
    float _minW = 0, _minH = 0;
    bool _resizable = false;
    // scrolling
    R _view; float _scroll = 0, _contentH = 0; bool _inScroll = false;
    bool _thumbDrag = false; float _thumbFrom = 0, _thumbScroll = 0;
    R thumb() const;
};

// ---- controls (Windows 11's, as PixelPier draws them) ----------------------------------------------------
const float R_CARD = 6, R_CONTROL = 4, INSET = 18;
void card(Surface& s, Canvas& c, R r, bool lit);   // lit: the whole card is a button, under the pointer
/// An on/off switch with "Bật" / "Tắt" before it, its right edge at `right`; returns the switch's rect.
R toggle(Canvas& c, float right, float cy, bool on, Surface::Look look, bool enabled, bool words = true);
float toggleWidth(bool words = true);
/// Segments side by side from x; each is a control (id0 + i). Returns their total width.
float segments(Surface& s, Canvas& c, float x, float cy, const std::vector<std::wstring>& labels, int chosen, int id0, bool enabled = true, float width = 0);
float segmentsWidth(const std::vector<std::wstring>& labels);
/// A button: accent (filled) or standard; menu: a chevron after the words.
void button(Surface& s, Canvas& c, R r, const std::wstring& label, int id, bool accent, bool enabled = true, bool menu = false);
float buttonWidth(const std::wstring& label, bool menu = false);
/// A shortcut as Windows shows one (PowerToys): each key on its own cap, in a box that records a new one on a click.
void hotkeyBox(Surface& s, Canvas& c, R r, const std::vector<std::wstring>& keys, bool recording, int id, const std::wstring& empty);
float hotkeyWidth(const std::vector<std::wstring>& keys, bool recording);
void keycap(Canvas& c, R r, const std::wstring& label, Font f);
/// Words that open something: accent, underlined under the pointer.
float link(Surface& s, Canvas& c, float x, float y, float h, const std::wstring& label, int id, Font f);
/// "Vi" + "key" in Vikey's indigo.
float wordmark(Canvas& c, float x, R line, float size);
/// Done (a green tick) or not yet (an empty ring).
void checkCircle(Canvas& c, float cx, float cy, float radius, bool ok);

/// Windows' own menus (the tray's, "Thêm ứng dụng") in dark when Windows is: call once at launch.
void allowDarkMenus();

/// The tray's icon (D84): a rounded square with the letter cut out of it, drawn at the size the taskbar shows it
/// (px), the letter centred on its own ink and its edges on whole pixels. White on a dark taskbar, near black on a
/// light one.
HICON trayIcon(wchar_t letter, int px, bool darkTaskbar);
/// That size: the taskbar's small icon, at the taskbar's scale.
int trayIconSize();

}} // namespace
