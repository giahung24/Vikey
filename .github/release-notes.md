What's new since 0.1.0. Details in [DECISIONS.md](https://github.com/giahung24/Vikey/blob/main/DECISIONS.md) (D85, D86).

- **French picks its reading from the words around it**: `le chef`, `ce soir`, `mes parents` stay French; `nấu chè`, `cho bé bú`, `bị trói` stay Vietnamese (D86). On French test text, wrong words fell by about a fifth (68 → 53 in Vietnamese mode); no Vietnamese or English test got a word worse.
- **A tone key further on doesn't split a doubled vowel**: `heure`, `reste`, `mesures`, `dense` stay as typed; `reeuj` still gives `rệu` (D85).

**Download**: `Vikey-0.2.0-x64-Setup.exe` installs for your account, no administrator rights needed. `Vikey-0.2.0-x64-portable.zip` is just the app. `arm64` files are for Windows on ARM.

The files are not code-signed: Windows SmartScreen may warn the first time (More info → Run anyway). There is no automatic update; new versions come here.
