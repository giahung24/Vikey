// Vikey's windows on Windows (D84): the main window, the guide, About, the acknowledgements and the typing log, in
// Windows 11's own style, the way PixelPier's Settings looks: a sidebar of pages, then each setting on a card of its
// own with what it does under its name, over Mica, light or dark as Windows is. Painted by Kit (Direct2D) in
// device-independent pixels: the same size on every screen, whatever its scale, and when a window moves to another.
#define _HAS_STD_BYTE 0   // the Engine headers say "using namespace std": std::byte would clash with Windows' byte
#include "Settings.h"
#include <shellapi.h>   // the COM headers before any C++ one (std::byte)
#include <shlobj.h>
#include <shobjidl.h>
#include "Core.h"
#include "Prefs.h"
#include "KeyMap.h"
#include "Emoji.h"
#include "ExcludedApps.h"
#include "Kit.h"
#include "resource.h"
#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace vikey { namespace ui {
using namespace kit;

static HINSTANCE _inst;

// ---- shared ------------------------------------------------------------------------------------------------
static int currentHotkey() { int hk = prefs::getInt(L"SwitchKeyStatus", 0); return hk ? hk : 0x7A000206; }
/// Same key and modifiers: the beep bit and the default's legacy high bits (0x7A000206) don't count (Hotkey.sameKeys).
static bool sameKeys(int a, int b) { return (a & 0xFFF) == (b & 0xFFF); }
static std::vector<std::wstring> hotkeyKeys(int hk) {
    std::vector<std::wstring> k;
    if (HAS_CONTROL(hk)) k.push_back(L"Ctrl");
    if (HAS_OPTION(hk)) k.push_back(L"Alt");
    if (HAS_SHIFT(hk)) k.push_back(L"Shift");
    if (HAS_COMMAND(hk)) k.push_back(L"Win");
    int key = GET_SWITCH_KEY(hk);
    if (key != 0xFE) {
        Uint16 ch = keyCodeToCharacter(key | CAPS_MASK);
        k.push_back(key == KEY_SPACE ? L"Space" : key == KEY_RETURN ? L"Enter" : key == KEY_TAB ? L"Tab" : ch ? std::wstring(1, (wchar_t)ch) : L"?");
    }
    return k;
}
static std::wstring hotkeyDisplay(int hk) {
    std::wstring s; for (auto& p : hotkeyKeys(hk)) { if (!s.empty()) s += L"+"; s += p; }
    return s.empty() ? L"—" : s;
}
static void afterHotkeyChange();

/// Records a shortcut (HotkeyRecorder.swift): a click on its box, then a combination. The language switch also takes
/// modifiers alone (Ctrl+Shift); the emoji hotkey needs a key with Ctrl, Alt or Win. Esc cancels.
struct Recorder {
    const wchar_t* pref; bool modsOnly; bool on = false;
    static bool isMod(UINT vk) { return vk == VK_CONTROL || vk == VK_MENU || vk == VK_SHIFT || vk == VK_LWIN || vk == VK_RWIN || vk == VK_LCONTROL || vk == VK_RCONTROL || vk == VK_LMENU || vk == VK_RMENU || vk == VK_LSHIFT || vk == VK_RSHIFT; }
    bool down(UINT vk) {
        if (!on) return false;
        bool ctrl = GetKeyState(VK_CONTROL) < 0, alt = GetKeyState(VK_MENU) < 0, shift = GetKeyState(VK_SHIFT) < 0, win = GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0;
        if (vk == VK_ESCAPE && !ctrl && !alt && !win && !shift) { on = false; return true; }
        if (isMod(vk)) return true;   // modifiers alone: taken when one is released
        int key = (int)engineKey(vk); if (key == KEY_EMPTY) return true;
        if (!(ctrl || alt || win || shift)) return true;   // a key alone is not a shortcut
        commit(key | (ctrl ? 0x100 : 0) | (alt ? 0x200 : 0) | (win ? 0x400 : 0) | (shift ? 0x800 : 0));
        return true;
    }
    bool up(UINT vk) {
        if (!on) return false;
        if (!modsOnly || !isMod(vk)) return true;
        // modifiers only: the combination that was held when the first one is released, at least two of them
        int mods = (vk == VK_LCONTROL || vk == VK_RCONTROL || vk == VK_CONTROL || GetKeyState(VK_CONTROL) < 0 ? 0x100 : 0) | (vk == VK_LMENU || vk == VK_RMENU || vk == VK_MENU || GetKeyState(VK_MENU) < 0 ? 0x200 : 0) |
                   (vk == VK_LWIN || vk == VK_RWIN || GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0 ? 0x400 : 0) | (vk == VK_LSHIFT || vk == VK_RSHIFT || vk == VK_SHIFT || GetKeyState(VK_SHIFT) < 0 ? 0x800 : 0);
        int n = !!(mods & 0x100) + !!(mods & 0x200) + !!(mods & 0x400) + !!(mods & 0x800);
        if (n >= 2) commit(0xFE | mods);
        return true;
    }
    void commit(int v) {
        if (!modsOnly) {   // the emoji hotkey: a key with Ctrl/Alt/Win, and not the language switch
            if (!(v & 0x700)) return;
            if ((v & 0xFFF) == (currentHotkey() & 0xFFF)) return;
            v &= ~0x8000;
        } else {           // the language switch: not the emoji picker's keys (only while the picker is on)
            if (prefs::getInt(L"EmojiPicker", 0) && (v & 0xFFF) == (prefs::getInt(L"EmojiHotkey", 0) & 0xFFF)) return;
            v |= currentHotkey() & 0x8000;
        }
        on = false; prefs::setInt(pref, v); core::reloadSettings(); afterHotkeyChange();
    }
};

static void openUrl(const wchar_t* url) { ShellExecuteW(nullptr, L"open", url, nullptr, nullptr, SW_SHOW); }

// The open windows: each one forgets itself when it closes (the function is after the class it deletes).
static void forgetMainWindow(); static void forgetGuide(); static void forgetAck(); static void forgetAbout(); static void forgetLog();

// ---- main window: one setting per card ------------------------------------------------------------------------
struct Page { const wchar_t *id, *title, *subtitle; wchar_t glyph; unsigned colour; };
static const Page PAGES[] = {   // Segoe Fluent Icons: Settings, Switch, Font, Emoji2, Blocked
    {L"general", L"Chung", L"Phím chuyển Anh/Việt và khởi động", 0xE713, 0x8A8F98},
    {L"auto", L"Tự chuyển", L"Vikey đoán từ bạn gõ là tiếng Việt, tiếng Anh hay tiếng Pháp", 0xE8AB, 0x2F80ED},
    {L"viet", L"Gõ tiếng Việt", L"Kiểu gõ Telex và chính tả", 0xE8D2, 0x6366F1},
    {L"emoji", L"Emoji", L"Bảng emoji tìm được bằng tiếng Việt và tiếng Anh", 0xE76E, 0xE8A33D},
    {L"excluded", L"Loại trừ", L"Những ứng dụng Vikey để yên", 0xE733, 0xE5484D}};
static const int PAGE_COUNT = 5;
enum {
    ID_NAV = 100, ID_LANG = 120, ID_STYLE = 130, ID_MARK = 140,
    ID_HOTKEY = 200, ID_BEEP, ID_LOGIN, ID_GUIDE, ID_ABOUT, ID_AUTO, ID_FRENCH, ID_PAUSE, ID_SMART, ID_SITE, ID_KEPT,
    ID_SPELL, ID_RESTORE, ID_TEEN, ID_EMOJI, ID_EMOJIKEY, ID_EXCL_ADD, ID_EXCL_DEFAULTS, ID_EXCL_REMOVE = 400
};
static const float SIDEBAR = 236, PAD = 28, TOP = 104, GAP = 4, GROUP = 26, CONTENT_MAX = 820;

// The excluded apps that are installed, found on a worker: finding them reads the Start menu's shortcuts, and one can
// point at a slow network share, while this thread also runs the keyboard hook. The page shows the last ones found.
struct ExclApp { std::wstring entry, path, name; HICON icon; };
static void freeExclApps(std::vector<ExclApp>& apps) { for (auto& a : apps) if (a.icon) DestroyIcon(a.icon); apps.clear(); }
static const UINT WM_EXCLAPPS = WM_APP + 31;     // a look finished: wParam = its generation, lParam = new std::vector<ExclApp>
static const UINT WM_RUNNINGAPPS = WM_APP + 32;  // lParam = new std::vector<excluded::RunningApp>

class MainWindow : public Surface {
public:
    int page = 0;
    Recorder switchRec{L"SwitchKeyStatus", true}, emojiRec{L"EmojiHotkey", false};
    std::vector<ExclApp> apps; bool appsRead = false; unsigned gen = 0; bool menuPending = false;
    std::vector<std::wstring> shown;   // the excluded entries listed, in the order of their remove buttons

    void lookForInstalled(bool again) {   // again: the page opened, so look on disk again (an app may have been installed)
        unsigned g = ++gen; HWND win = hwnd; std::vector<std::wstring> entries = excluded::all();
        std::thread([g, win, entries, again] {
            if (again) excluded::refreshInstalled();
            auto* found = new std::vector<ExclApp>();
            for (auto& e : entries) {   // installed apps only; the others stay excluded in case they get installed
                std::wstring path = excluded::installedPath(e); if (path.empty()) continue;
                HICON ic = nullptr; PrivateExtractIconsW(path.c_str(), 0, 32, 32, &ic, nullptr, 1, 0);
                found->push_back({e, path, excluded::displayName(path), ic});
            }
            if (!PostMessageW(win, WM_EXCLAPPS, g, (LPARAM)found)) { freeExclApps(*found); delete found; }   // the window closed meanwhile
        }).detach();
    }
    void choose(int p) {
        if (p < 0 || p >= PAGE_COUNT) return;
        if (p != page) scrollTo(0);
        page = p; prefs::setString(L"MainWindowTab", PAGES[p].id);
        switchRec.on = emojiRec.on = false;
        if (p == 4) lookForInstalled(true);
        redraw();
    }

protected:
    // ---- layout helpers: a card's words, and the card
    float cw = 0, x0 = 0;   // the cards' width and left edge
    static float wordsHeight(const std::wstring& title, const std::wstring& desc, float w) {
        return textHeight(title, font(14), w) + (desc.empty() ? 0 : 2 + textHeight(desc, font(12), w));
    }
    void words(Canvas& c, R r, const std::wstring& title, const std::wstring& desc, bool enabled) {
        const Theme& t = theme();
        float h = c.para(title, {r.x, r.y, r.w, 0}, font(14), enabled ? t.text : t.textOff);
        if (!desc.empty()) c.para(desc, {r.x, r.y + h + 2, r.w, 0}, font(12), enabled ? t.text2 : t.textOff);
    }
    /// A card that is one switch: clicking anywhere on it flips it.
    float toggleCard(Canvas& c, float y, int id, const std::wstring& title, const std::wstring& desc, bool on, bool enabled = true) {
        float lw = cw - 2 * INSET - toggleWidth() - 24, wh = wordsHeight(title, desc, lw), h = std::max(desc.empty() ? 50.0f : 64.0f, wh + 28);
        R r = {x0, y, cw, h};
        Look lk = enabled ? look(id) : IDLE;
        card(*this, c, r, lk != IDLE);
        words(c, {r.x + INSET, r.y + (h - wh) / 2, lw, wh}, title, desc, enabled);
        toggle(c, r.right() - INSET, r.cy(), on, lk, enabled);
        if (enabled) { hit(r, id); if (ring(id)) focusRing(c, r, R_CARD); }
        return h + GAP;
    }
    /// A card with a control: on the right, or under the words when it needs more than half the card.
    float controlCard(Canvas& c, float y, const std::wstring& title, const std::wstring& desc, float w, float h, const std::function<void(R)>& control) {
        bool below = w > (cw - 2 * INSET) * 0.5f;
        float lw = below ? cw - 2 * INSET : cw - 2 * INSET - w - 24, wh = wordsHeight(title, desc, lw);
        float ch = below ? 16 + wh + 12 + h + 16 : std::max({desc.empty() ? 50.0f : 64.0f, wh + 28, h + 24});
        R r = {x0, y, cw, ch};
        card(*this, c, r, false);
        if (below) { words(c, {r.x + INSET, r.y + 16, lw, wh}, title, desc, true); control({r.x + INSET, r.y + 16 + wh + 12, w, h}); }
        else { words(c, {r.x + INSET, r.y + (ch - wh) / 2, lw, wh}, title, desc, true); control({r.right() - INSET - w, r.cy() - h / 2, w, h}); }
        return ch + GAP;
    }
    float segmentCard(Canvas& c, float y, const std::wstring& title, const std::wstring& desc, const std::vector<std::wstring>& labels, int chosen, int id0) {
        return controlCard(c, y, title, desc, segmentsWidth(labels), 32, [&](R r) { segments(*this, c, r.x, r.cy(), labels, chosen, id0); });
    }
    float hotkeyCard(Canvas& c, float y, const std::wstring& title, const std::wstring& desc, Recorder& rec, int value, int id) {
        std::vector<std::wstring> keys = value ? hotkeyKeys(value) : std::vector<std::wstring>();
        return controlCard(c, y, title, desc, hotkeyWidth(keys, rec.on), 36, [&](R r) { hotkeyBox(*this, c, r, keys, rec.on, id, L"Chưa đặt"); });
    }
    float buttonCard(Canvas& c, float y, const std::wstring& title, const std::wstring& desc, const std::wstring& label, int id, bool accent = false, bool menu = false) {
        return controlCard(c, y, title, desc, buttonWidth(label, menu), 32, [&](R r) { button(*this, c, r, label, id, accent, true, menu); });
    }
    float groupTitle(Canvas& c, float y, const std::wstring& title) {
        c.text(title, {x0 + 2, y, cw, 20}, font(14, 600), theme().text);
        return 28;
    }

    void paint(Canvas& c) override {
        const Theme& t = theme();
        float w = W(), h = H();
        // sidebar: Vikey, how to switch, the pages, the language
        c.appIcon({20, 22, 32, 32});
        wordmark(c, 62, {0, 18, 0, 22}, 16);
        c.text(L"Bấm " + hotkeyDisplay(currentHotkey()) + L" để chuyển", {62, 40, SIDEBAR - 70, 18}, font(12), t.text2);
        for (int i = 0; i < PAGE_COUNT; i++) {
            R r = {8, 84 + i * 40.0f, SIDEBAR - 16, 36};
            int id = ID_NAV + i; bool on = i == page; Look lk = look(id);
            if (on || lk != IDLE) c.fill(r, R_CONTROL, on ? (lk == PRESSED ? t.subtleHover : t.subtle) : (lk == PRESSED ? t.subtleHover : t.subtleHover));
            if (on) c.fill({r.x, r.cy() - 8, 3, 16}, 1.5f, t.accent);
            c.glyph(PAGES[i].glyph, {r.x + 12, r.y, 20, r.h}, 16, rgb(PAGES[i].colour));
            c.text(PAGES[i].title, {r.x + 44, r.y, r.w - 50, r.h}, font(14), t.text);
            hit(r, id, HAND, on);
            if (ring(id)) focusRing(c, r, R_CONTROL);
        }
        float ly = std::max(84 + PAGE_COUNT * 40.0f + 24, h - 24 - 32);
        c.text(L"Đang gõ", {18, ly - 24, SIDEBAR - 36, 18}, font(12), t.text2);
        segments(*this, c, 16, ly + 16, {L"Tiếng Việt", L"English"}, core::language() ? 0 : 1, ID_LANG, true, SIDEBAR - 32);

        // the page: its title stays, the cards scroll under it
        x0 = SIDEBAR + PAD; cw = std::min(w - SIDEBAR - 2 * PAD, CONTENT_MAX);
        const Page& pg = PAGES[page];
        c.text(pg.title, {x0, 22, cw, 42}, font(28, 600, DISPLAY), t.text);
        c.text(pg.subtitle, {x0, 64, cw, 20}, font(13), t.text2);
        float y = beginScroll(c, {SIDEBAR, TOP, w - SIDEBAR, h - TOP});
        switch (page) {
        case 0: y = general(c, y); break;
        case 1: y = autoSwitch(c, y); break;
        case 2: y = vietnamese(c, y); break;
        case 3: y = emojiPage(c, y); break;
        case 4: y = excludedPage(c, y); break;
        }
        endScroll(c, y + 24);
    }

    float general(Canvas& c, float y) {
        int hk = currentHotkey();
        y += hotkeyCard(c, y, L"Phím chuyển Anh/Việt", L"Bấm tổ hợp phím này để chuyển giữa tiếng Việt và tiếng Anh. Bấm vào ô để đặt phím khác.", switchRec, hk, ID_HOTKEY);
        y += toggleCard(c, y, ID_BEEP, L"Âm báo khi chuyển", L"Một âm ngắn mỗi lần bạn bấm phím chuyển: lên giọng khi sang tiếng Việt, xuống giọng khi sang tiếng Anh.", HAS_BEEP(hk) != 0);
        y += GROUP - GAP;
        y += toggleCard(c, y, ID_LOGIN, L"Mở Vikey khi đăng nhập", L"Tự mở Vikey mỗi khi bạn đăng nhập vào Windows.", prefs::launchAtLogin());
        y += GROUP - GAP;
        y += groupTitle(c, y, L"Trợ giúp");
        y += buttonCard(c, y, L"Hướng dẫn", L"Kiểu gõ Telex, gõ thử, phím chuyển và bảng emoji.", L"Mở", ID_GUIDE);
        y += buttonCard(c, y, L"Giới thiệu Vikey", L"Phiên bản " VIKEY_VERSION_W L", mã nguồn và ghi nhận.", L"Mở", ID_ABOUT);
        return y;
    }
    float autoSwitch(Canvas& c, float y) {
        bool autoOn = prefs::getInt(L"AutoSwitchByTyping", 1) != 0, smart = prefs::getInt(L"UseSmartSwitchKey", 1) != 0;
        y += toggleCard(c, y, ID_AUTO, L"Tự chuyển Anh/Việt", L"Gõ một từ tiếng Anh khi đang ở tiếng Việt (hoặc ngược lại), Vikey tự sửa từ đó và chuyển chế độ. Bấm Xoá ngay sau đó để hoàn tác.", autoOn);
        y += toggleCard(c, y, ID_FRENCH, L"Gõ lẫn tiếng Pháp", L"Giữ nguyên các từ tiếng Pháp không dấu như est, dans, mais, pourrait. Từ nào cũng có nghĩa trong tiếng Việt thì Vikey xem các từ bên cạnh.", prefs::getInt(L"French", 1) != 0);
        y += toggleCard(c, y, ID_PAUSE, L"Tạm dừng 5 giây", L"Khi bạn tự bấm chuyển Anh/Việt, Vikey không tự chuyển trong 5 giây, để giữ đúng lựa chọn của bạn.", prefs::getInt(L"PauseAutoAfterManual", 1) != 0, autoOn);
        y += GROUP - GAP;
        y += toggleCard(c, y, ID_SMART, L"Nhớ theo ứng dụng", L"Vikey nhớ bạn dùng tiếng Anh hay tiếng Việt ở mỗi ứng dụng và tự chuyển lại khi bạn quay về ứng dụng đó.", smart);
        y += toggleCard(c, y, ID_SITE, L"Nhớ theo trang web", L"Trong Chrome, Edge, Brave, Vivaldi, Opera, Firefox: nhớ tiếng Anh hay tiếng Việt cho từng trang web. Vikey đọc địa chỉ tab đang mở và lưu tên trang trên máy bạn; tắt đi là xoá các tên đã lưu.", prefs::getInt(L"SmartSwitchPerSite", 0) != 0, smart);
        y += GROUP - GAP;
        // "Từ giữ nguyên" (D82): the user's own words, saved as they are typed
        const std::wstring title = L"Từ giữ nguyên", desc = L"Tên riêng, từ viết tắt… mà Vikey luôn để đúng như bạn gõ, ví dụ: Pessac, taf. Cách nhau bằng dấu cách, không cần viết hoa.";
        float lw = cw - 2 * INSET, wh = wordsHeight(title, desc, lw), bh = 92;
        R r = {x0, y, cw, 16 + wh + 12 + bh + 18};
        card(*this, c, r, false);
        words(c, {r.x + INSET, r.y + 16, lw, wh}, title, desc, true);
        TextBox& b = box(ID_KEPT);
        if (!b.multiline) { b.multiline = true; b.text = prefs::getString(L"KeptWords", L""); b.caret = b.anchor = b.text.size(); b.hint = L"Pessac taf"; }
        drawBox(c, ID_KEPT, {r.x + INSET, r.y + 16 + wh + 12, lw, bh});
        return y + r.h + GAP;
    }
    float vietnamese(Canvas& c, float y) {
        bool spell = prefs::getInt(L"Spelling", 1) != 0;
        y += segmentCard(c, y, L"Kiểu gõ", L"Telex: [ ra ơ, ] ra ư, w ra ư. Đơn giản 1: [ ] là dấu ngoặc, w đứng riêng vẫn là w. Đơn giản 2: [ ] là dấu ngoặc, w vẫn ra ư. Cả ba kiểu đều gõ uw, ow, aw ra ư, ơ, ă.",
                         {L"Telex", L"Đơn giản 1", L"Đơn giản 2"}, std::min(2, std::max(0, prefs::getInt(L"TelexStyle", 0))), ID_STYLE);
        y += segmentCard(c, y, L"Đặt dấu", L"Vị trí dấu thanh với oa, oe, uy: kiểu mới hay kiểu cũ.", {L"hoà, thuý", L"hòa, thúy"}, prefs::getInt(L"ModernOrthography", 1) ? 0 : 1, ID_MARK);
        y += GROUP - GAP;
        y += toggleCard(c, y, ID_SPELL, L"Kiểm tra chính tả", L"Chỉ bỏ dấu khi từ đang gõ đúng quy tắc chính tả tiếng Việt.", spell);
        y += toggleCard(c, y, ID_RESTORE, L"Trả lại phím khi sai", L"Khi gõ xong một từ sai chính tả tiếng Việt, Vikey trả lại đúng các phím bạn đã gõ.", prefs::getInt(L"RestoreIfInvalidWord", 1) != 0, spell);
        y += toggleCard(c, y, ID_TEEN, L"Chính tả teencode", L"Giữ các từ kiểu chat như zui zẻ, zậy, dzô, gòy, thík, bíe thay vì trả lại phím. Chỉ những từ teencode quen thuộc, nên từ tiếng Anh như zero, look vẫn giữ nguyên.", prefs::getInt(L"Teencode", 1) != 0);
        return y;
    }
    float emojiPage(Canvas& c, float y) {
        bool on = prefs::getInt(L"EmojiPicker", 0) != 0;
        y += toggleCard(c, y, ID_EMOJI, L"Bảng emoji", L"Bấm phím tắt để mở bảng emoji ở giữa màn hình. Tìm bằng tiếng Việt hoặc tiếng Anh, gõ Telex vẫn tìm được: \"ngựa\", \"horse\" đều ra 🐴. Enter để chèn, Esc để đóng.", on);
        if (on) y += hotkeyCard(c, y, L"Phím mở bảng emoji", L"Một phím kèm Ctrl, Alt hoặc Win, ví dụ Ctrl+Alt+E. Bấm vào ô để đặt phím khác.", emojiRec, prefs::getInt(L"EmojiHotkey", 0), ID_EMOJIKEY);
        return y;
    }
    float excludedPage(Canvas& c, float y) {
        const Theme& t = theme();
        y += buttonCard(c, y, L"Ứng dụng Vikey để yên", L"Trong các ứng dụng này Vikey không gõ tiếng Việt và không tự chuyển (hợp với phần mềm điều khiển máy từ xa). Phím chuyển Anh/Việt vẫn dùng được.",
                        L"Thêm ứng dụng", ID_EXCL_ADD, true, true);
        shown.clear();
        std::vector<std::wstring> list = excluded::all();
        for (auto& a : apps) {
            if (std::find(list.begin(), list.end(), a.entry) == list.end()) continue;   // removed since the last look
            int i = (int)shown.size(); shown.push_back(a.entry);
            float bw = buttonWidth(L"Bỏ"), h = 60;
            R r = {x0, y, cw, h};
            card(*this, c, r, false);
            if (a.icon) c.icon(a.icon, {r.x + INSET, r.cy() - 12, 24, 24});
            float tx = r.x + INSET + 24 + 14, tw = r.w - (tx - r.x) - INSET - bw - 20;
            c.text(a.name, {tx, r.y + 11, tw, 20}, font(14), t.text);
            c.text(a.path, {tx, r.y + 31, tw, 18}, font(12), t.text2);
            button(*this, c, {r.right() - INSET - bw, r.cy() - 16, bw, 32}, L"Bỏ", ID_EXCL_REMOVE + i, false);
            y += h + GAP;
        }
        if (shown.empty() && appsRead) {
            R r = {x0, y, cw, 50}; card(*this, c, r, false);
            c.text(L"Chưa có ứng dụng nào được loại trừ.", {r.x + INSET, r.y, r.w - 2 * INSET, r.h}, font(14), t.text2);
            y += r.h + GAP;
        }
        y += GROUP - GAP;
        y += buttonCard(c, y, L"Danh sách mặc định", L"Các phần mềm điều khiển máy từ xa thường gặp: Remote Desktop, TeamViewer, AnyDesk, Parsec, Citrix…", L"Khôi phục", ID_EXCL_DEFAULTS);
        return y;
    }

    void click(int id) override {
        auto flip = [](const wchar_t* pref, int fallback) { prefs::setInt(pref, !prefs::getInt(pref, fallback)); core::reloadSettings(); };
        if (id != ID_HOTKEY && id != ID_EMOJIKEY) switchRec.on = emojiRec.on = false;   // recording stops at a click elsewhere
        if (id >= ID_NAV && id < ID_NAV + PAGE_COUNT) { choose(id - ID_NAV); return; }
        if (id >= ID_EXCL_REMOVE && id < ID_EXCL_REMOVE + (int)shown.size()) { excluded::remove(shown[id - ID_EXCL_REMOVE]); excludedChanged(); return; }
        switch (id) {
        case ID_LANG: case ID_LANG + 1: core::setLanguageByUser(id == ID_LANG ? 1 : 0); break;
        case ID_STYLE: case ID_STYLE + 1: case ID_STYLE + 2: prefs::setInt(L"TelexStyle", id - ID_STYLE); core::reloadSettings(); break;
        case ID_MARK: case ID_MARK + 1: prefs::setInt(L"ModernOrthography", id == ID_MARK ? 1 : 0); core::reloadSettings(); break;
        case ID_HOTKEY: switchRec.on = !switchRec.on; emojiRec.on = false; break;
        case ID_EMOJIKEY: emojiRec.on = !emojiRec.on; switchRec.on = false; break;
        case ID_BEEP: { int hk = currentHotkey() ^ 0x8000; prefs::setInt(L"SwitchKeyStatus", hk); core::reloadSettings(); afterHotkeyChange(); break; }
        case ID_LOGIN: prefs::setLaunchAtLogin(!prefs::launchAtLogin()); break;
        case ID_GUIDE: showOnboarding(_inst); break;
        case ID_ABOUT: showAbout(_inst); break;
        case ID_AUTO: flip(L"AutoSwitchByTyping", 1); break;
        case ID_FRENCH: flip(L"French", 1); break;
        case ID_PAUSE: flip(L"PauseAutoAfterManual", 1); break;
        case ID_SMART: flip(L"UseSmartSwitchKey", 1); break;
        case ID_SITE: flip(L"SmartSwitchPerSite", 0); break;
        case ID_SPELL: flip(L"Spelling", 1); break;
        case ID_RESTORE: flip(L"RestoreIfInvalidWord", 1); break;
        case ID_TEEN: flip(L"Teencode", 1); break;
        case ID_EMOJI: {
            bool on = !prefs::getInt(L"EmojiPicker", 0);
            if (on && sameKeys(prefs::getInt(L"EmojiHotkey", 0), currentHotkey())) prefs::setInt(L"EmojiHotkey", 0);   // a collision left from before: record it again
            prefs::setInt(L"EmojiPicker", on); core::reloadSettings(); emoji::settingsChanged();
            if (on && prefs::getInt(L"EmojiHotkey", 0) == 0) { emojiRec.on = true; focusOn(ID_EMOJIKEY); }   // turned on for the first time: record right away
            afterHotkeyChange(); break; }
        case ID_EXCL_ADD: findRunningApps(); break;
        case ID_EXCL_DEFAULTS: excluded::resetToDefaults(); excludedChanged(); break;
        }
        redraw();
    }
    bool keyDown(UINT vk, bool sys) override {
        Recorder* rec = switchRec.on ? &switchRec : emojiRec.on ? &emojiRec : nullptr;
        if (rec) { rec->down(vk); redraw(); return true; }
        if (sys) return false;
        bool ctrl = GetKeyState(VK_CONTROL) < 0;
        if (ctrl && (vk == VK_TAB || vk == VK_NEXT || vk == VK_PRIOR)) {   // Ctrl+Tab: the next page
            bool back = vk == VK_PRIOR || (vk == VK_TAB && GetKeyState(VK_SHIFT) < 0);
            choose((page + (back ? PAGE_COUNT - 1 : 1)) % PAGE_COUNT); return true;
        }
        if (focus >= ID_NAV && focus < ID_NAV + PAGE_COUNT && (vk == VK_UP || vk == VK_DOWN)) {   // the sidebar: the arrows move
            int p = page + (vk == VK_UP ? -1 : 1);
            if (p >= 0 && p < PAGE_COUNT) { choose(p); focus = ID_NAV + p; keyboard = true; }
            return true;
        }
        for (int base : {ID_LANG, ID_STYLE, ID_MARK}) {   // a choice of segments: the arrows move it
            int n = base == ID_STYLE ? 3 : 2;
            if (focus >= base && focus < base + n && (vk == VK_LEFT || vk == VK_RIGHT)) {
                int i = focus - base + (vk == VK_LEFT ? -1 : 1);
                if (i >= 0 && i < n) { click(base + i); focus = base + i; keyboard = true; redraw(); }
                return true;
            }
        }
        return false;
    }
    bool keyUp(UINT vk, bool sys) override {
        Recorder* rec = switchRec.on ? &switchRec : emojiRec.on ? &emojiRec : nullptr;
        if (rec) { rec->up(vk); redraw(); return true; }
        return false;
    }
    void boxChanged(int id) override {
        if (id != ID_KEPT) return;
        prefs::setString(L"KeptWords", box(ID_KEPT).text); core::reloadKeptWords();
    }
    void boxFocus(int id, bool on) override { if (id == ID_KEPT) core::setRawTyping(on); }   // the words are typed as they are, not as Telex
    LRESULT message(UINT m, WPARAM w, LPARAM l, bool& done) override {
        done = true;
        switch (m) {
        case WM_SYSCHAR: if (switchRec.on || emojiRec.on) return 0; break;   // no beep for Alt+key while recording
        case WM_KILLFOCUS: switchRec.on = emojiRec.on = false; break;
        case WM_LBUTTONDOWN: if ((switchRec.on || emojiRec.on) && hover != ID_HOTKEY && hover != ID_EMOJIKEY) switchRec.on = emojiRec.on = false; break;
        case WM_EXCLAPPS: {
            auto* found = (std::vector<ExclApp>*)l;
            if ((unsigned)w == gen) { forgetIcons(); freeExclApps(apps); apps.swap(*found); appsRead = true; redraw(); }
            freeExclApps(*found); delete found; return 0; }
        case WM_RUNNINGAPPS: {
            auto* running = (std::vector<excluded::RunningApp>*)l; menuPending = false;
            if (page == 4) showAddMenu(*running);
            delete running; return 0; }
        }
        done = false; return 0;
    }
    void closed() override {
        core::setRawTyping(false);
        freeExclApps(apps);
        forgetMainWindow();   // deletes this: nothing after it
    }

    // ---- "Thêm ứng dụng": the apps with a window open (found on a worker: their names come from the exes on disk),
    // then "Chọn ứng dụng khác…" (a file picker)
    void excludedChanged() { core::reloadSettings(); lookForInstalled(false); redraw(); }
    void findRunningApps() {
        if (menuPending) return;
        menuPending = true; HWND win = hwnd;
        std::thread([win] {
            auto* running = new std::vector<excluded::RunningApp>(excluded::runningApps());
            if (!PostMessageW(win, WM_RUNNINGAPPS, 0, (LPARAM)running)) delete running;   // the window closed meanwhile
        }).detach();
    }
    std::vector<std::wstring> pickApps() {
        std::vector<std::wstring> out;
        HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        IFileOpenDialog* d = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) {
            COMDLG_FILTERSPEC types[] = {{L"Ứng dụng", L"*.exe"}}; d->SetFileTypes(1, types);
            d->SetTitle(L"Chọn ứng dụng mà Vikey không gõ tiếng Việt"); d->SetOkButtonLabel(L"Thêm");
            DWORD o = 0; d->GetOptions(&o); d->SetOptions(o | FOS_ALLOWMULTISELECT | FOS_FILEMUSTEXIST | FOS_FORCEFILESYSTEM);
            wchar_t pf[MAX_PATH] = {0}; IShellItem* folder = nullptr;
            if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_PROGRAM_FILES, nullptr, 0, pf)) && SUCCEEDED(SHCreateItemFromParsingName(pf, nullptr, IID_PPV_ARGS(&folder)))) { d->SetFolder(folder); folder->Release(); }
            IShellItemArray* items = nullptr;
            if (SUCCEEDED(d->Show(hwnd)) && SUCCEEDED(d->GetResults(&items))) {
                DWORD n = 0; items->GetCount(&n);
                for (DWORD i = 0; i < n; i++) {
                    IShellItem* it = nullptr; PWSTR path = nullptr;
                    if (SUCCEEDED(items->GetItemAt(i, &it)) && SUCCEEDED(it->GetDisplayName(SIGDN_FILESYSPATH, &path))) { out.push_back(path); CoTaskMemFree(path); }
                    if (it) it->Release();
                }
                items->Release();
            }
            d->Release();
        }
        if (SUCCEEDED(co)) CoUninitialize();
        return out;
    }
    void showAddMenu(const std::vector<excluded::RunningApp>& running) {
        HMENU m = CreatePopupMenu();
        for (size_t i = 0; i < running.size(); i++) { std::wstring t; for (wchar_t ch : running[i].name) { t += ch; if (ch == L'&') t += L'&'; } AppendMenuW(m, MF_STRING, 1000 + i, t.c_str()); }
        if (!running.empty()) AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(m, MF_STRING, 999, L"Chọn ứng dụng khác…");
        // under the button, which is the first card's: where it was painted last
        POINT p; GetCursorPos(&p);
        int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN | TPM_NONOTIFY, p.x, p.y, 0, hwnd, nullptr);
        DestroyMenu(m);
        if (cmd >= 1000 && cmd - 1000 < (int)running.size()) { excluded::add(running[cmd - 1000].path); excludedChanged(); }
        else if (cmd == 999) { auto picked = pickApps(); for (auto& p : picked) excluded::add(p); if (!picked.empty()) excludedChanged(); }
    }
};
static std::unique_ptr<MainWindow> _main;
static void forgetMainWindow() { _main.reset(); }

// ---- the guide (OnboardingView.swift: welcome, practice, hotkey, emoji; no Accessibility on Windows) -----------
enum Step { S_WELCOME, S_PRACTICE, S_HOTKEY, S_EMOJI, S_COUNT };
static const struct { const wchar_t* keys; const wchar_t* result; } PRACTICE[3] = {
    {L"order traf suwax nhes", L"order trà sữa nhé"}, {L"meeting lucs ba giowf nhes", L"meeting lúc ba giờ nhé"}, {L"thanks, camr own nhieeuf", L"thanks, cảm ơn nhiều"}};
static std::wstring normalize(const std::wstring& s) {
    std::wstring t = s; while (!t.empty() && t.back() == L' ') t.pop_back(); size_t a = t.find_first_not_of(L' '); t = a == std::wstring::npos ? L"" : t.substr(a);
    if (t.empty()) return t;
    int n = NormalizeString(NormalizationC, t.c_str(), (int)t.size(), nullptr, 0); std::wstring c(n > 0 ? n : 0, 0);
    if (n > 0) { n = NormalizeString(NormalizationC, t.c_str(), (int)t.size(), &c[0], n); c.resize(n > 0 ? n : 0); } else c = t;
    if (!c.empty()) CharLowerBuffW(&c[0], (DWORD)c.size());
    return c;
}
enum { G_BACK = 500, G_NEXT, G_REC, G_BEEP, G_EMOJI, G_EMOJIKEY, G_BOX = 520 };
static const float GW = 580, GH = 560, GP = 32;

class Guide : public Surface {
public:
    int step = S_WELCOME;
    bool ok[3] = {false, false, false};
    Recorder switchRec{L"SwitchKeyStatus", true}, emojiRec{L"EmojiHotkey", false};
    void go(int s) {
        step = s; switchRec.on = emojiRec.on = false;
        if (s == S_PRACTICE) {
            for (int i = 0; i < 3; i++) { TextBox& b = box(G_BOX + i); b.text.clear(); b.caret = b.anchor = 0; b.f = font(15); ok[i] = false; }
            core::resetTyping(); focusOn(G_BOX);
        } else focusOn(0);
        if (s == S_EMOJI && prefs::getInt(L"EmojiPicker", 0) && !prefs::getInt(L"EmojiHotkey", 0) && GetForegroundWindow() == hwnd) emojiRec.on = true;
        redraw();
    }
protected:
    std::wstring practiceText() {
        return core::language() == 1 ? L"Gõ đúng các phím bên dưới, kể cả tiếng Anh. Vikey bỏ dấu cho tiếng Việt và để nguyên tiếng Anh."
                                     : L"Bạn đang ở tiếng Anh: bấm " + hotkeyDisplay(currentHotkey()) + L" để sang tiếng Việt, rồi gõ các phím bên dưới.";
    }
    void paint(Canvas& c) override {
        const Theme& t = theme();
        float w = W(), h = H(), cw = w - 2 * GP;
        // header: Vikey, what it does, where the guide is
        c.appIcon({GP, 28, 48, 48});
        wordmark(c, GP + 62, {0, 26, 0, 28}, 22);
        c.text(L"Gõ tiếng Việt, tự chuyển Anh/Việt cho bạn.", {GP + 62, 54, cw - 130, 20}, font(13), t.text2);
        for (int i = 0; i < S_COUNT; i++) c.dot(w - GP - (S_COUNT - i) * 14 + 7, 40, 3.5f, i == step ? t.accent : alpha(t.strong, 0.5f));
        float y = 108;
        auto title = [&](const std::wstring& s) { c.text(s, {GP, y, cw, 30}, font(20, 600, DISPLAY), t.text); y += 40; };
        auto para = [&](const std::wstring& s) { y += c.para(s, {GP, y, cw, 0}, font(14), t.text2) + 16; };
        bool emojiOn = prefs::getInt(L"EmojiPicker", 0) != 0; int emojiKey = prefs::getInt(L"EmojiHotkey", 0);
        switch (step) {
        case S_WELCOME: {
            title(L"Vikey dùng kiểu gõ Telex");
            para(L"Vikey chỉ hỗ trợ Telex, kiểu gõ phổ biến nhất. Bạn gõ tiếng Anh bình thường, Vikey tự nhận ra và không bỏ dấu nhầm.");
            static const wchar_t* T[4][4][2] = {{{L"aa", L"â"}, {L"aw", L"ă"}, {L"ee", L"ê"}, {L"oo", L"ô"}}, {{L"ow", L"ơ"}, {L"uw", L"ư"}, {L"dd", L"đ"}, {L"w", L"ư"}},
                                                {{L"s", L"sắc"}, {L"f", L"huyền"}, {L"r", L"hỏi"}, {L"x", L"ngã"}}, {{L"j", L"nặng"}, {L"z", L"xoá dấu"}, {nullptr, nullptr}, {nullptr, nullptr}}};
            R box = {GP, y, cw, 18 * 2 + 4 * 34 - 8};
            card(*this, c, box, false);
            float colW = (cw - 36) / 4; Font mono = font(13, 600, MONO);
            for (int r = 0; r < 4; r++) for (int k = 0; k < 4; k++) {
                if (!T[r][k][0]) continue;
                float x = GP + 18 + k * colW, yy = y + 18 + r * 34;
                float kw = textWidth(T[r][k][0], mono) + 16;
                keycap(c, {x, yy, kw, 26}, T[r][k][0], mono);
                c.text(L"→", {x + kw + 6, yy, 16, 26}, font(12), t.text3);
                c.text(T[r][k][1], {x + kw + 24, yy, colW - kw - 24, 26}, font(14), t.text);
            }
            break; }
        case S_PRACTICE: {
            title(L"Gõ thử");
            // both texts take the same room: switching VI/EN must not move the fields (Tony)
            std::wstring a = L"Gõ đúng các phím bên dưới, kể cả tiếng Anh. Vikey bỏ dấu cho tiếng Việt và để nguyên tiếng Anh.",
                         b = L"Bạn đang ở tiếng Anh: bấm " + hotkeyDisplay(currentHotkey()) + L" để sang tiếng Việt, rồi gõ các phím bên dưới.";
            float room = std::max(textHeight(a, font(14), cw), textHeight(b, font(14), cw));
            c.para(practiceText(), {GP, y, cw, 0}, font(14), t.text2); y += room + 18;
            for (int i = 0; i < 3; i++) {
                float x = GP; Font mono = font(13, 600, MONO);
                c.text(L"Gõ", {x, y, 30, 20}, font(13), t.text2); x += textWidth(L"Gõ", font(13)) + 8;
                float kw = textWidth(PRACTICE[i].keys, mono); c.text(PRACTICE[i].keys, {x, y, kw + 2, 20}, mono, t.text); x += kw + 8;
                c.text(L"→", {x, y, 16, 20}, font(12), t.text3); x += 20;
                c.text(PRACTICE[i].result, {x, y, cw - (x - GP), 20}, font(13), t.text);
                drawBox(c, G_BOX + i, {GP, y + 24, cw - 40, 36});
                checkCircle(c, GP + cw - 12, y + 24 + 18, 11, ok[i]);
                y += 24 + 36 + 16;
            }
            break; }
        case S_HOTKEY: {
            title(L"Phím chuyển Anh/Việt");
            para(L"Vikey tự chuyển khi bạn gõ lẫn tiếng Anh. Khi muốn tự chuyển, bấm phím tắt này. Bấm vào ô để đổi phím.");
            auto keys = hotkeyKeys(currentHotkey()); float kw = hotkeyWidth(keys, switchRec.on);
            hotkeyBox(*this, c, {GP, y, kw, 38}, keys, switchRec.on, G_REC, L"Chưa đặt");
            c.text(core::language() == 1 ? L"Đang gõ: Tiếng Việt" : L"Đang gõ: English", {GP + kw + 16, y, cw - kw - 16, 38}, font(14), t.text2);
            y += 38 + 20;
            y += onOffLine(c, y, cw, L"Âm báo khi chuyển", HAS_BEEP(currentHotkey()) != 0, G_BEEP);
            break; }
        case S_EMOJI: {
            c.text(L"Bảng emoji", {GP, y, cw, 30}, font(20, 600, DISPLAY), t.text);
            c.text(L"không bắt buộc", {GP + textWidth(L"Bảng emoji", font(20, 600, DISPLAY)) + 10, y + 3, 200, 30}, font(13), t.text2);
            y += 40;
            para(L"Bấm một phím tắt để mở bảng emoji ở giữa màn hình. Tìm bằng tiếng Việt hay tiếng Anh đều được: \"ngựa\" hay \"horse\" đều ra 🐴.");
            y += onOffLine(c, y, cw, L"Bật bảng emoji", emojiOn, G_EMOJI) + 8;
            if (emojiOn) {
                std::vector<std::wstring> keys = emojiKey ? hotkeyKeys(emojiKey) : std::vector<std::wstring>();
                float lw = textWidth(L"Phím mở bảng emoji", font(14)) + 16, kw = hotkeyWidth(keys, emojiRec.on);
                c.text(L"Phím mở bảng emoji", {GP, y, lw, 38}, font(14), t.text);
                hotkeyBox(*this, c, {GP + lw, y, kw, 38}, keys, emojiRec.on, G_EMOJIKEY, L"Chưa đặt");
                y += 38 + 10;
                if (!emojiKey) c.text(L"Bấm một phím kèm Ctrl, Alt hoặc Win, ví dụ Ctrl+Alt+E.", {GP, y, cw, 20}, font(13), t.text2);
            }
            break; }
        }
        // footer
        float by = h - GP - 34;
        if (step != S_WELCOME) button(*this, c, {GP, by, 110, 34}, L"Quay lại", G_BACK, false);
        const wchar_t* next = step == S_WELCOME ? L"Bắt đầu" : step == S_EMOJI ? L"Xong" : L"Tiếp tục";
        float nw = std::max(120.0f, buttonWidth(next));
        button(*this, c, {w - GP - nw, by, nw, 34}, next, G_NEXT, true, !(step == S_EMOJI && emojiOn && !emojiKey));
    }
    /// A line with a switch after its words: the words and the switch are one control.
    float onOffLine(Canvas& c, float y, float cw, const std::wstring& label, bool on, int id) {
        float lw = textWidth(label, font(14));
        R r = {GP - 8, y, lw + 16 + 12 + toggleWidth(false) + 8, 36};
        Look lk = look(id);
        if (lk != IDLE) c.fill(r, R_CONTROL, theme().subtleHover);
        c.text(label, {GP, y, lw + 2, 36}, font(14), theme().text);
        toggle(c, GP + lw + 16 + toggleWidth(false), r.cy(), on, lk, true, false);
        hit(r, id); if (ring(id)) focusRing(c, r, R_CONTROL);
        return 36 + 6;
    }
    void click(int id) override {
        switch (id) {
        case G_BACK: if (step > 0) go(step - 1); break;
        case G_NEXT: if (step == S_EMOJI) { prefs::setInt(L"OnboardingDone", 1); PostMessageW(hwnd, WM_CLOSE, 0, 0); return; } go(step + 1); break;   // closed after this returns
        case G_REC: switchRec.on = !switchRec.on; break;
        case G_EMOJIKEY: emojiRec.on = !emojiRec.on; break;
        case G_BEEP: { prefs::setInt(L"SwitchKeyStatus", currentHotkey() ^ 0x8000); core::reloadSettings(); afterHotkeyChange(); break; }
        case G_EMOJI: {
            bool on = !prefs::getInt(L"EmojiPicker", 0);
            if (on && sameKeys(prefs::getInt(L"EmojiHotkey", 0), currentHotkey())) prefs::setInt(L"EmojiHotkey", 0);   // a collision left from before: record it again
            prefs::setInt(L"EmojiPicker", on); core::reloadSettings(); emoji::settingsChanged();
            if (on && !prefs::getInt(L"EmojiHotkey", 0)) { emojiRec.on = true; focusOn(G_EMOJIKEY); }
            afterHotkeyChange(); break; }
        }
        redraw();
    }
    bool keyDown(UINT vk, bool sys) override {
        Recorder* rec = switchRec.on ? &switchRec : emojiRec.on ? &emojiRec : nullptr;
        if (rec) { rec->down(vk); redraw(); return true; }
        return false;
    }
    bool keyUp(UINT vk, bool sys) override {
        Recorder* rec = switchRec.on ? &switchRec : emojiRec.on ? &emojiRec : nullptr;
        if (rec) { rec->up(vk); redraw(); return true; }
        return false;
    }
    void boxChanged(int id) override {
        int i = id - G_BOX; if (i < 0 || i > 2) return;
        bool good = normalize(box(id).text) == normalize(PRACTICE[i].result);
        if (good != ok[i]) {
            ok[i] = good;
            if (good && i < 2) { core::resetTyping(); focusOn(G_BOX + i + 1); }   // the next field starts a new word, as after a click
        }
    }
    void boxEnter(int id) override { int i = id - G_BOX; core::resetTyping(); focusOn(G_BOX + std::min(i + 1, 2)); }
    LRESULT message(UINT m, WPARAM w, LPARAM l, bool& done) override {
        done = m == WM_SYSCHAR && (switchRec.on || emojiRec.on);
        return 0;
    }
    void closed() override { forgetGuide(); }
};
static std::unique_ptr<Guide> _guide;
static void forgetGuide() { _guide.reset(); }

/// A hotkey or the emoji setting changed in one window: the other one shows it too.
static void afterHotkeyChange() {
    if (_main) _main->redraw();
    if (_guide) _guide->redraw();
}

// ---- acknowledgements (AcknowledgementsView.swift; App/Model/Acknowledgements.swift minus Sparkle) --------------
struct Credit { const wchar_t* name; const wchar_t* by; const wchar_t* license; const wchar_t* url; };
static const Credit ACK_CODE[] = {
    {L"OpenKey", L"Tuyen Mai", L"GPL-3.0", L"https://github.com/tuyenvm/OpenKey"},
    {L"Inno Setup", L"Jordan Russell, Martijn Laan", L"Inno Setup License", L"https://jrsoftware.org/isinfo.php"},
};
static const Credit ACK_WORDS[] = {
    {L"FrequencyWords (OpenSubtitles 2018)", L"Hermit Dave", L"CC BY-SA 4.0", L"https://github.com/hermitdave/FrequencyWords"},
    {L"UD French GSD", L"Universal Dependencies", L"CC BY-SA 4.0", L"https://github.com/UniversalDependencies/UD_French-GSD"},
    {L"FineWeb-2 and FineWeb", L"Hugging Face", L"ODC-By 1.0", L"https://huggingface.co/datasets/HuggingFaceFW/fineweb-2"},
    {L"HPLT v2", L"High Performance Language Technologies", L"CC0", L"https://hplt-project.org"},
    {L"MADLAD-400", L"Google", L"ODC-By 1.0", L"https://huggingface.co/datasets/allenai/MADLAD-400"},
    {L"Reddit comments", L"tensorshield/reddit_dataset_157", L"MIT", L"https://huggingface.co/datasets/tensorshield/reddit_dataset_157"},
    {L"Vietnamese forums and reader comments", L"VnExpress, Tuổi Trẻ, Tinhte, Otofun, Dạy Nhau Học", L"word statistics", L"https://vikey.app/acknowledgements"},
    {L"Emoji names and keywords (CLDR)", L"Unicode, Inc.", L"Unicode License v3", L"https://cldr.unicode.org"},
    {L"Emojibase", L"Miles Johnson", L"MIT", L"https://emojibase.dev"},
};
static const Credit ACK_TEST[] = {
    {L"ViLexNorm", L"Nguyen et al., EACL 2024", L"CC BY-NC-SA 4.0", L"https://github.com/ngxtnhi/ViLexNorm"},
    {L"UIT-ViCTSD", L"UIT NLP Group", L"research use", L"https://huggingface.co/datasets/tarudesu/ViCTSD"},
    {L"VietMix", L"EACL 2026", L"research use", L"https://huggingface.co/datasets/razent/vietmix"},
    {L"Tap typing with touch sensing images", L"Google Research", L"CC BY 4.0", L"https://github.com/google-research-datasets/tap-typing-with-touch-sensing-images"},
    {L"How We Type: Mobile", L"Aalto University", L"research use", L"https://userinterfaces.aalto.fi/how-we-type-mobile"},
    {L"GitHub Typo Corpus", L"Hagiwara & Mita, LREC 2020", L"research use", L"https://github.com/mhagiwara/github-typo-corpus"},
    {L"Birkbeck spelling error corpus", L"Roger Mitton", L"free to use", L"https://www.dcs.bbk.ac.uk/~roger/corpora.html"},
    {L"Lists of common misspellings", L"Wikipedia", L"CC BY-SA 4.0", L"https://en.wikipedia.org/wiki/Wikipedia:Lists_of_common_misspellings"},
};
class Ack : public Surface {
    std::vector<const Credit*> links;
protected:
    void paint(Canvas& c) override {
        const Theme& t = theme();
        float w = W(), h = H(), x = 28, cw = std::min(w - 56, 760.0f);
        c.text(L"Ghi nhận", {x, 20, cw, 42}, font(28, 600, DISPLAY), t.text);
        float y = beginScroll(c, {0, 76, w, h - 76});
        struct Sec { const wchar_t* title; const wchar_t* note; const Credit* items; int n; } secs[] = {
            {L"Mã nguồn", L"Vikey dùng mã nguồn của:", ACK_CODE, (int)(sizeof(ACK_CODE) / sizeof(*ACK_CODE))},
            {L"Dữ liệu từ ngữ", L"Vikey tự chuyển Anh/Việt nhờ thống kê từ ngữ đếm từ các nguồn này. Trong ứng dụng chỉ có số liệu thống kê, không có văn bản nào.", ACK_WORDS, (int)(sizeof(ACK_WORDS) / sizeof(*ACK_WORDS))},
            {L"Dữ liệu kiểm thử", L"Chỉ dùng để đo và cải thiện độ chính xác, không có trong ứng dụng.", ACK_TEST, (int)(sizeof(ACK_TEST) / sizeof(*ACK_TEST))}};
        links.clear();
        for (auto& s : secs) {
            c.text(s.title, {x, y, cw, 24}, font(16, 600), t.text); y += 28;
            y += c.para(s.note, {x, y, cw, 0}, font(13), t.text2) + 10;
            R r = {x, y, cw, s.n * 56.0f};
            card(*this, c, r, false);
            for (int i = 0; i < s.n; i++) {
                const Credit& cr = s.items[i]; float ry = y + i * 56;
                if (i) c.fill({x + INSET, ry, cw - 2 * INSET, 1}, 0, t.line);
                float lw = std::ceil(textWidth(cr.license, font(12))) + 2;
                int id = 600 + (int)links.size(); links.push_back(&cr);
                link(*this, c, x + INSET, ry + 9, 20, cr.name, id, font(14));
                c.text(cr.by, {x + INSET, ry + 29, cw - 2 * INSET - lw - 16, 18}, font(12), t.text2);
                c.text(cr.license, {r.right() - INSET - lw, ry, lw, 56}, font(12), t.text2, RIGHT);
            }
            y += r.h + 28;
        }
        endScroll(c, y);
    }
    void click(int id) override { int i = id - 600; if (i >= 0 && i < (int)links.size()) openUrl(links[i]->url); }
    void closed() override { forgetAck(); }
};
static std::unique_ptr<Ack> _ack;
static void forgetAck() { _ack.reset(); }
void showAcknowledgements(HINSTANCE inst) {
    _inst = inst;
    if (_ack) { _ack->show(); return; }
    _ack.reset(new Ack());
    if (!_ack->create(L"Ghi nhận", 600, 680, true, 440, 360)) { _ack.reset(); return; }
    _ack->show();
}

// ---- about (AboutPanel: the author, the OpenKey credit and links) ---------------------------------------------
class About : public Surface {
protected:
    /// One centred line of words, some of them links (id > 0).
    void line(Canvas& c, float y, const std::vector<std::pair<std::wstring, int>>& parts, Col col) {
        Font f = font(13); float total = 0;
        for (auto& p : parts) total += textWidth(p.first, f);
        float x = (W() - total) / 2;
        for (auto& p : parts) {
            if (p.second) x += link(*this, c, x, y, 20, p.first, p.second, f);
            else { float w = textWidth(p.first, f); c.text(p.first, {x, y, w + 2, 20}, f, col); x += w; }
        }
    }
    void paint(Canvas& c) override {
        const Theme& t = theme();
        float w = W();
        c.appIcon({(w - 96) / 2, 28, 96, 96});
        float mw = textWidth(L"Vi", font(26, 700, DISPLAY)) + textWidth(L"key", font(26, 700, DISPLAY));
        wordmark(c, (w - mw) / 2, {0, 132, 0, 36}, 26);
        // this fork's own build: GPL-3.0 asks a changed version to say so, and to keep its authors' names
        c.text(L"Phiên bản " VIKEY_VERSION_W L" · bản của giahung24", {0, 168, w, 20}, font(13), t.text2, CENTER);
        float y = 204;
        line(c, y, {{L"Tony Dinh", 0}}, t.text2); y += 22;
        line(c, y, {{L"Dựa trên ", 0}, {L"OpenKey", 1}, {L" của Tuyen Mai", 0}}, t.text2); y += 22;
        line(c, y, {{L"Bản sửa đổi: giahung24", 0}}, t.text2); y += 22;
        line(c, y, {{L"Mã nguồn mở theo giấy phép GPL-3.0", 0}}, t.text2); y += 34;
        line(c, y, {{L"Mã nguồn", 2}, {L"  ·  ", 0}, {L"Bản gốc", 3}, {L"  ·  ", 0}, {L"Ghi nhận", 4}}, t.text3);
    }
    void click(int id) override {
        switch (id) {
        case 1: openUrl(L"https://github.com/tuyenvm/OpenKey"); break;
        case 2: openUrl(L"https://github.com/giahung24/Vikey"); break;   // this build's source
        case 3: openUrl(L"https://github.com/tonyminibot/Vikey"); break;
        case 4: showAcknowledgements(_inst); break;
        }
    }
    void closed() override { forgetAbout(); }
};
static std::unique_ptr<About> _about;
static void forgetAbout() { _about.reset(); }
void showAbout(HINSTANCE inst) {
    _inst = inst;
    if (_about) { _about->show(); return; }
    _about.reset(new About());
    if (!_about->create(L"Giới thiệu Vikey", 360, 354, false)) { _about.reset(); return; }
    _about->show();
}

// ---- typing log -----------------------------------------------------------------------------------------------
static std::wstring fromUtf8(const std::string& s) { int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0); std::wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n); return w; }
static std::wstring jget(const std::wstring& j, const wchar_t* key) {   // flat JSON string field
    std::wstring k = L"\"" + std::wstring(key) + L"\":"; size_t p = j.find(k); if (p == std::wstring::npos) return L"";
    p += k.size(); if (p < j.size() && j[p] == L'"') { size_t e = p + 1; std::wstring out; while (e < j.size() && j[e] != L'"') { if (j[e] == L'\\' && e + 1 < j.size()) { e++; if (j[e] == L'u' && e + 4 < j.size()) { out += (wchar_t)wcstol(j.substr(e + 1, 4).c_str(), nullptr, 16); e += 4; } else out += j[e]; } else out += j[e]; e++; } return out; }
    size_t e = j.find_first_of(L",}", p); return j.substr(p, e - p);
}
struct Period { std::map<std::wstring, int> c; int get(const wchar_t* k) const { auto i = c.find(k); return i == c.end() ? 0 : i->second; } };
static Period sumStats(int days) {   // TLStat_<day>_<name> registry values
    Period p; HKEY h; if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Vikey", 0, KEY_READ, &h) != ERROR_SUCCESS) return p;
    SYSTEMTIME st; GetLocalTime(&st); FILETIME ft; SystemTimeToFileTime(&st, &ft); ULARGE_INTEGER u; u.LowPart = ft.dwLowDateTime; u.HighPart = ft.dwHighDateTime;
    std::wstring from = L"0000";
    if (days > 0) { u.QuadPart -= (ULONGLONG)(days - 1) * 864000000000ULL; ft.dwLowDateTime = u.LowPart; ft.dwHighDateTime = u.HighPart; SYSTEMTIME f; FileTimeToSystemTime(&ft, &f); wchar_t b[16]; swprintf_s(b, L"%04d-%02d-%02d", f.wYear, f.wMonth, f.wDay); from = b; }
    for (DWORD i = 0;; i++) { wchar_t name[256]; DWORD nl = 256, type, v, vs = sizeof(v); LONG rc = RegEnumValueW(h, i, name, &nl, nullptr, &type, (LPBYTE)&v, &vs);
        if (rc == ERROR_MORE_DATA) continue;   // a longer value (the smart-switch table): not a counter
        if (rc != ERROR_SUCCESS) break;
        std::wstring n = name; if (n.rfind(L"TLStat_", 0) != 0 || type != REG_DWORD) continue; std::wstring day = n.substr(7, 10); if (day < from) continue; p.c[n.substr(18)] += (int)v; }
    RegCloseKey(h); return p;
}
struct LogRow { std::wstring time, place, title, detail; int kind; };   // kind: 0 word, 1 manual/undo (warning colour), 2 other (accent)
static const UINT WM_LOGROWS = WM_APP + 30;   // a background read finished: wParam = its generation, lParam = new std::vector<LogRow>
/// The last `limit` events, reading only the end of the file (lines are a few hundred bytes; the log can be 20 MB).
static std::vector<LogRow> readLogTail(const std::wstring& path, int limit) {
    std::vector<LogRow> out;
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return out;
    LARGE_INTEGER size = {}; GetFileSizeEx(f, &size);
    long long tail = (long long)limit * 1024;
    // from one byte before the tail: everything up to the first newline is a partial line (or, when the tail starts right
    // at a line, just that newline), so a whole record at the boundary is kept
    long long start = size.QuadPart > tail ? size.QuadPart - tail - 1 : 0;
    LARGE_INTEGER at; at.QuadPart = start; SetFilePointerEx(f, at, nullptr, FILE_BEGIN);
    std::string data((size_t)(size.QuadPart - start), 0); DWORD got = 0;
    if (!data.empty()) ReadFile(f, &data[0], (DWORD)data.size(), &got, nullptr);
    CloseHandle(f); data.resize(got);
    if (start > 0) { size_t nl = data.find('\n'); if (nl == std::string::npos) return out; data.erase(0, nl + 1); }
    std::vector<std::string> lines; size_t a = 0;
    while (a < data.size()) { size_t b = data.find('\n', a); if (b == std::string::npos) b = data.size(); if (b > a) lines.push_back(data.substr(a, b - a)); a = b + 1; }
    for (auto li = lines.rbegin(); li != lines.rend() && (int)out.size() < limit; ++li) {
        std::wstring j = fromUtf8(*li); if (j.empty() || j[0] != L'{') continue;
        std::wstring e = jget(j, L"e"), to = jget(j, L"to") == L"vi" ? L"Tiếng Việt" : L"Anh", t = jget(j, L"t");
        LogRow r; r.time = t.size() >= 19 ? t.substr(5, 14) : t; for (auto& ch : r.time) if (ch == L'T') ch = L' ';
        std::wstring app = jget(j, L"app"), site = jget(j, L"site"); r.place = site.empty() ? app : app + L" · " + site;
        if (e == L"word") { r.title = jget(j, L"lang") == L"vi" ? L"Từ (Việt)" : L"Từ (Anh)"; r.detail = L"[" + jget(j, L"end") + L"]"; }
        else if (e == L"auto") { r.title = L"Tự chuyển → " + to; std::wstring rule = jget(j, L"rule"); r.detail = rule == L"vi_word_to_en" ? L"từ tiếng Anh gõ khi đang ở Tiếng Việt" : rule == L"en_word_to_vi" ? L"từ tiếng Việt gõ khi đang ở Anh" : L"gõ dấu hai lần"; }
        else if (e == L"manual") { r.title = L"Chuyển tay → " + to; r.detail = (jget(j, L"via") == L"menu" ? L"bằng menu" : L"bằng phím tắt") + std::wstring(jget(j, L"after_auto") == L"true" ? L", ngay sau tự chuyển" : L""); }
        else if (e == L"undo") { r.title = L"Hoàn tác → " + to; r.detail = L"bằng Delete"; }
        else if (e == L"context") { r.title = L"Theo app/web → " + to; }
        else r.title = e;
        r.kind = e == L"manual" || e == L"undo" ? 1 : (e == L"word" ? 0 : 2);
        out.push_back(r);
    }
    return out;
}
enum { L_REFRESH = 700, L_OPEN, L_CLEAR };
class Log : public Surface {
public:
    std::wstring summary;
    std::vector<std::vector<std::wstring>> stats;   // label, today, 7 days, all
    std::vector<LogRow> rows;
    unsigned gen = 0;
    void refresh() {
        // the stats as of the flush: a key typed while the rows are read isn't in them, so it isn't counted either
        Period p1 = sumStats(1), p7 = sumStats(7), pa = sumStats(0);
        core::flushTypingLog();
        auto autoN = [](const Period& p) { return p.get(L"auto_vi_word_to_en") + p.get(L"auto_en_word_to_vi") + p.get(L"auto_double_key"); };
        wchar_t s[200]; swprintf_s(s, L"Hôm nay: %d lần chuyển tay, %d lần tự chuyển", p1.get(L"manual"), autoN(p1)); summary = s;
        const wchar_t* names[][2] = {{L"Từ đã gõ", L"words"}, {L"Chuyển tay", L"manual"}, {L"Tự chuyển", L"auto"}, {L"    Tiếng Việt → Anh (cả từ)", L"auto_vi_word_to_en"}, {L"    Anh → Tiếng Việt (cả từ)", L"auto_en_word_to_vi"},
                                     {L"    Gõ dấu hai lần → Anh", L"auto_double_key"}, {L"Hoàn tác bằng Delete", L"undo"}, {L"Đổi theo ứng dụng / trang web", L"context"}, {L"Chuyển tay mỗi 100 từ", L"rate"}};
        const Period* ps[3] = {&p1, &p7, &pa};
        stats.clear();
        for (auto& n : names) {
            std::vector<std::wstring> row = {n[0]};
            for (const Period* pp : ps) {
                const Period& p = *pp; int words = p.get(L"words_vi") + p.get(L"words_en"); std::wstring key = n[1], v; wchar_t b[32];
                if (key == L"words") v = std::to_wstring(words); else if (key == L"auto") v = std::to_wstring(autoN(p));
                else if (key == L"rate") { if (words) { swprintf_s(b, L"%.1f", 100.0 * p.get(L"manual") / words); v = b; } else v = L"–"; }
                else v = std::to_wstring(p.get(key.c_str()));
                row.push_back(v);
            }
            stats.push_back(row);
        }
        // events, newest first: read off this thread, which also runs the keyboard hook (the file can be 20 MB)
        unsigned g = ++gen; HWND win = hwnd; std::wstring path = core::typingLogPath();
        std::thread([g, win, path] {
            auto* found = new std::vector<LogRow>(readLogTail(path, 300));
            if (!PostMessageW(win, WM_LOGROWS, g, (LPARAM)found)) delete found;   // the window closed meanwhile
        }).detach();
        redraw();
    }
protected:
    void paint(Canvas& c) override {
        const Theme& t = theme();
        float w = W(), h = H(), x = 28, cw = w - 56;
        c.text(summary, {x, 18, cw, 34}, font(20, 600, DISPLAY), t.text);
        float footer = h - 72;
        float y = beginScroll(c, {0, 64, w, footer - 64});
        // the counts
        float colW = std::min(120.0f, (cw - 2 * INSET) / 5), labelW = cw - 2 * INSET - 3 * colW, rh = 32;
        R box = {x, y, cw, rh * (stats.size() + 1) + 8};
        card(*this, c, box, false);
        const wchar_t* heads[] = {L"Hôm nay", L"7 ngày", L"Tất cả"};
        for (int k = 0; k < 3; k++) c.text(heads[k], {x + INSET + labelW + k * colW, y + 4, colW, rh}, font(12, 600), t.text2, RIGHT);
        for (size_t r = 0; r < stats.size(); r++) {
            float ry = y + 4 + (r + 1) * rh;
            c.fill({x + INSET, ry, cw - 2 * INSET, 1}, 0, t.line);
            c.text(stats[r][0], {x + INSET, ry, labelW, rh}, font(14), stats[r][0][0] == L' ' ? t.text2 : t.text);
            for (int k = 0; k < 3; k++) c.text(stats[r][k + 1], {x + INSET + labelW + k * colW, ry, colW, rh}, font(14), t.text, RIGHT);
        }
        y += box.h + 10;
        c.text(L"Chỉ đếm số từ và ghi các lần chuyển Anh/Việt. Vikey không ghi lại phím bạn gõ.", {x, y, cw, 20}, font(12), t.text2);
        y += 40;
        c.text(L"Sự kiện gần đây", {x, y, cw, 24}, font(16, 600), t.text); y += 32;
        // the events, newest first
        float cols[] = {118, 190, 170}; float dx = cols[0] + cols[1] + cols[2];
        R list = {x, y, cw, rh * (std::max<size_t>(rows.size(), 1) + 1) + 8};
        card(*this, c, list, false);
        const wchar_t* eh[] = {L"Thời gian", L"Ứng dụng / trang", L"Sự kiện", L"Chi tiết"};
        float cx = x + INSET;
        for (int k = 0; k < 4; k++) { float cw2 = k < 3 ? cols[k] : cw - 2 * INSET - dx; c.text(eh[k], {cx, y + 4, cw2 - 10, rh}, font(12, 600), t.text2); cx += k < 3 ? cols[k] : 0; }
        float viewTop = 64, viewBottom = footer;
        for (size_t r = 0; r < rows.size(); r++) {
            float ry = y + 4 + (r + 1) * rh;
            if (ry + rh < viewTop || ry > viewBottom) continue;   // only the rows that show
            const LogRow& lr = rows[r];
            Col col = lr.kind == 1 ? t.warn : lr.kind == 2 ? t.accentText : t.text;
            c.fill({x + INSET, ry, cw - 2 * INSET, 1}, 0, t.line);
            std::wstring cells[] = {lr.time, lr.place, lr.title, lr.detail};
            cx = x + INSET;
            for (int k = 0; k < 4; k++) { float cw2 = k < 3 ? cols[k] : cw - 2 * INSET - dx; c.text(cells[k], {cx, ry, cw2 - 10, rh}, font(13), k == 2 ? col : (k == 3 ? t.text2 : t.text)); cx += k < 3 ? cols[k] : 0; }
        }
        if (rows.empty()) c.text(L"Chưa có sự kiện nào.", {x + INSET, y + 4 + rh, cw, rh}, font(13), t.text2);
        y += list.h;
        endScroll(c, y + 20);
        // footer: what to do with the log
        c.fill({0, footer, w, 1}, 0, t.line);
        float bx = x;
        float b1 = buttonWidth(L"Làm mới"), b2 = buttonWidth(L"Mở file log"), b3 = buttonWidth(L"Xoá log…");
        button(*this, c, {bx, footer + 20, b1, 32}, L"Làm mới", L_REFRESH, false); bx += b1 + 8;
        button(*this, c, {bx, footer + 20, b2, 32}, L"Mở file log", L_OPEN, false);
        button(*this, c, {w - x - b3, footer + 20, b3, 32}, L"Xoá log…", L_CLEAR, false);
    }
    void click(int id) override {
        switch (id) {
        case L_REFRESH: refresh(); break;
        case L_OPEN: {
            core::flushTypingLog(); std::wstring p = core::typingLogPath();
            if (GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES) ShellExecuteW(nullptr, L"open", L"explorer.exe", (L"/select,\"" + p + L"\"").c_str(), nullptr, SW_SHOW);
            else ShellExecuteW(nullptr, L"open", prefs::appDataDir().c_str(), nullptr, nullptr, SW_SHOW);
            break; }
        case L_CLEAR:
            if (MessageBoxW(hwnd, L"Số liệu thống kê và file log sẽ bị xoá.", L"Xoá toàn bộ nhật ký gõ?", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) == IDOK) {
                core::clearTypingLog();
                HKEY k;
                if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Vikey", 0, KEY_READ | KEY_WRITE, &k) == ERROR_SUCCESS) {
                    std::vector<std::wstring> del;
                    for (DWORD i = 0;; i++) { wchar_t name[256]; DWORD nl = 256; if (RegEnumValueW(k, i, name, &nl, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break; if (wcsncmp(name, L"TLStat_", 7) == 0) del.push_back(name); }
                    for (auto& d : del) RegDeleteValueW(k, d.c_str());
                    RegCloseKey(k);
                }
                refresh();
            }
            break;
        }
    }
    LRESULT message(UINT m, WPARAM w, LPARAM l, bool& done) override {
        if (m == WM_LOGROWS) { auto* found = (std::vector<LogRow>*)l; if ((unsigned)w == gen) { rows.swap(*found); redraw(); } delete found; done = true; return 0; }
        done = false; return 0;
    }
    void closed() override { forgetLog(); }
};
static std::unique_ptr<Log> _log;
static void forgetLog() { _log.reset(); }
void showTypingLog(HINSTANCE inst) {
    _inst = inst;
    if (_log) { _log->show(); _log->refresh(); return; }
    _log.reset(new Log());
    if (!_log->create(L"Nhật ký gõ", 860, 680, true, 620, 460)) { _log.reset(); return; }
    _log->refresh();
    _log->show();
}

// ---- the windows' doors ----------------------------------------------------------------------------------------
void languageChanged(int lang) {
    if (_main) _main->redraw();
    if (_guide) _guide->redraw();
    emoji::languageChanged(lang);
}
void showOnboarding(HINSTANCE inst) {
    _inst = inst;
    if (_guide) { _guide->show(); return; }   // Mac: opened again later starts from the first step; an open one just comes forward
    _guide.reset(new Guide());
    if (!_guide->create(L"Vikey", GW, GH, false)) { _guide.reset(); return; }
    int s = prefs::getInt(L"OnboardingStep", -1);   // screenshots
    _guide->go(s >= 0 && s < S_COUNT ? s : S_WELCOME);
    _guide->show();
    prefs::setInt(L"FirstRunDone", 1);
}
void showSettings(HINSTANCE inst, bool firstRun) {
    _inst = inst;
    if (firstRun) { showOnboarding(inst); return; }
    if (_main) { _main->show(); return; }
    _main.reset(new MainWindow());
    std::wstring t = prefs::getString(L"MainWindowTab", L"general");   // reopens on the last page
    for (int i = 0; i < PAGE_COUNT; i++) if (t == PAGES[i].id) _main->page = i;
    if (!_main->create(L"Vikey", 880, 620, true, 700, 480)) { _main.reset(); return; }
    if (_main->page == 4) _main->lookForInstalled(true);
    _main->show();
}

}} // namespace
