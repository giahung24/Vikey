// Keyboard layouts (D78): what a key types becomes the engine's US key, and a word with a letter Telex doesn't have goes
// back to the keys typed. Plain C++: runs on Windows (check.ps1) and anywhere else, linked with the engine.
#include "../App/LayoutKeys.h"
#include <cstdio>
#include <string>

int vLanguage = 1, vSwitchKeyStatus = 0, vCheckSpelling = 1, vUseModernOrthography = 1, vRestoreIfWrongSpelling = 1,
    vFixRecommendBrowser = 0, vUseSmartSwitchKey = 0, vOtherLanguage = 1, vAutoSwitchByTyping = 1;
using namespace vikey;
static int failed = 0;
static void check(bool ok, const char* what) { if (!ok) { failed++; printf("FAIL %s\n", what); } }
static bool reads(wchar_t ch, Uint16 key, bool shift) { Uint16 k; bool s; return classifyTyped(1, ch).kind == Typed::Ascii && usKeyOf(ch, k, s) && k == key && s == shift; }

/// Types a word in Vietnamese mode, then gives back the keys the way an é after it would. "" when nothing needs changing.
static std::string giveBack(const char* word) {
    static vKeyHookState* H = (vKeyHookState*)vKeyInit();
    static Uint32 en[MAX_BUFF]; int n = 0;
    vLanguage = 1; startNewSession(); vAutoSwitchForget();
    for (const char* c = word; *c; c++) {
        Uint16 key; bool shift; usKeyOf((wchar_t)*c, key, shift);
        if (vLanguage == 0) { en[n++] = key; continue; }
        vAutoSwitchRequest = -1;
        vKeyHandleEvent(vKeyEvent::Keyboard, vKeyEventState::KeyDown, key, shift ? 1 : 0, false);
        if (vAutoSwitchRequest == 0) { vLanguage = 0; startNewSession(); }   // a doubled tone key, as Core.cpp does
    }
    if (!vRestoreTypedKeys(en, n)) return "";
    std::string s = std::to_string(H->backspaceCount) + ":";
    for (int i = H->newCharCount - 1; i >= 0; i--) s += (char)keyCodeToCharacter(H->charData[i]);
    return s;
}

int main() {
    // AZERTY: the character decides, not the key's place
    check(reads(L'?', KEY_SLASH, true), "? is Shift + /");
    check(reads(L'!', KEY_1, true), "! is Shift + 1");
    check(reads(L'(', KEY_9, true) && reads(L')', KEY_0, true), "( ) end a word like on a US keyboard");
    check(reads(L'2', KEY_2, false), "2 (Shift + é) is a digit without Shift");
    check(reads(L'.', KEY_DOT, false) && reads(L';', KEY_SEMICOLON, false) && reads(L'-', KEY_MINUS, false), ". ; -");
    for (wchar_t c : {L'é', L'è', L'ç', L'à', L'ù', L'ß', L'ñ', L'ă'}) check(classifyTyped(1, c).kind == Typed::Letter, "accented letters are letters");
    for (wchar_t c : {L'²', L'°', L'§', L'£', L'µ', L'€', L'×', L'÷'}) check(classifyTyped(1, c).kind == Typed::Symbol, "symbols end the word");
    check(classifyTyped(-1, L'^').kind == Typed::Dead, "^ is a dead key");
    check(classifyTyped(0, 0).kind == Typed::Nothing, "a key that types nothing");
    check(layoutKey('2') && layoutKey(0xDF) && layoutKey(0xE2) && !layoutKey('A') && !layoutKey(0x0D) && !layoutKey(0x62), "only digits and punctuation keys depend on the layout");
    // the first letters of a French word go back to the keys typed (backspaces:text)
    check(giveBack("apr") == "2:apr", "apr(ès)");
    check(giveBack("coop") == "3:coop", "coop(érer)");
    check(giveBack("verr") == "3:verr", "verr(ière): both presses of the doubled key");
    check(giveBack("diff") == "", "diff(érent): an English word too, both are on screen already");
    check(giveBack("cr") == "", "cr(éer): nothing to change");
    printf(failed ? "%d layout checks failed\n" : "keyboard layouts: ok\n", failed);
    return failed ? 1 : 0;
}
