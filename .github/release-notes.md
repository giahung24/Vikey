The first release of giahung24's Windows build of [Vikey](https://github.com/tonyminibot/Vikey), based on Vikey 1.0.34 by Tony Dinh. What's different, and why, is in the [README](https://github.com/giahung24/Vikey#whats-different-from-vikey) and [DECISIONS.md](https://github.com/giahung24/Vikey/blob/main/DECISIONS.md) (D78 to D84).

- **Any keyboard layout, AZERTY included** (D78)
- **French words stay French**: `est`, `dans`, `mais`, `pourrait` (D81)
- **A tone key follows its vowel**: `rejeu` stays, `reeuj` gives `rệu` (D79)
- **"Từ giữ nguyên"**: your own words always stay as typed; `ESUS` and `Asus` too (D82)
- **Offline**: no update checks, no crash reports sent, no keys written to disk; per-site memory off by default (D80)
- **Keys never wait for Windows**, and the keyboard comes back by itself after sleep or unlock (D83)
- **Windows 11's look**, sharp at every screen scale, light or dark; a tray icon drawn for your taskbar (D84)

**Download**: `Vikey-0.1.0-x64-Setup.exe` installs for your account, no administrator rights needed. `Vikey-0.1.0-x64-portable.zip` is just the app. `arm64` files are for Windows on ARM.

The files are not code-signed: Windows SmartScreen may warn the first time (More info → Run anyway). There is no automatic update; new versions come here.
