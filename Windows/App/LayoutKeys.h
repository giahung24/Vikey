// What a key types on the keyboard layout in use (French AZERTY, German QWERTZ...), as the engine's key and Shift.
// The engine knows punctuation and digits by their place on a US keyboard: "?" is Shift + KEY_SLASH, "2" is KEY_2. On
// AZERTY "?" is Shift + the comma key and the 2 key types "é", so reading the virtual key alone gets them wrong.
// No windows.h here: Windows/Tests/layout_test.cpp checks it on any system.
#pragma once
#include "Engine.h"
#include "Vietnamese.h"

namespace vikey {

enum class Typed {
    Nothing,   // types nothing (or the layout couldn't be read): go by the virtual key
    Ascii,     // a character a US keyboard has too: read it as that US key
    Letter,    // a letter the US keyboard doesn't have (é, ç, ß): the word isn't Telex
    Dead,      // a dead key (^ then e types ê): what comes next isn't Telex either
    Symbol,    // anything else (², §, €): ends the word
};
struct KeyRead { Typed kind = Typed::Nothing; wchar_t ch = 0; };

/// The keys whose character depends on the layout: digits and punctuation. Letter keys (VK_A..VK_Z) already follow it.
inline bool layoutKey(unsigned vk) {
    return (vk >= '0' && vk <= '9') || (vk >= 0xBA && vk <= 0xC2) || (vk >= 0xDB && vk <= 0xDF) || vk == 0xE2;
}

/// count, ch: ToUnicodeEx's answer for one key press.
inline KeyRead classifyTyped(int count, wchar_t ch) {
    KeyRead r; r.ch = ch;
    if (count < 0) r.kind = Typed::Dead;
    else if (count == 0 || ch < 0x20) r.kind = Typed::Nothing;
    else if (count > 1) r.kind = Typed::Symbol;
    else if (ch > 0x20 && ch < 0x7F) r.kind = Typed::Ascii;
    else if ((ch >= 0xC0 && ch <= 0x24F && ch != 0xD7 && ch != 0xF7) || (ch >= 0x300 && ch <= 0x36F) ||   // the Vietnamese layout types tones as combining marks
             (ch >= 0x1E00 && ch <= 0x1EFF) || ch == 0x1E9E) r.kind = Typed::Letter;
    else r.kind = Typed::Symbol;
    return r;
}

/// The US key and Shift that type this character. False when there is none.
inline bool usKeyOf(wchar_t ch, Uint16& key, bool& shift) {
    auto it = _characterMap.find((Uint32)ch);
    if (it == _characterMap.end()) return false;
    key = (Uint16)(it->second & 0xFFFF); shift = (it->second & CAPS_MASK) != 0;
    return true;
}

} // namespace vikey
