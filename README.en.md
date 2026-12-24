<div align="center">

# Vikey for Windows — giahung24's build

**Telex typing for Windows that tells Vietnamese, English and French apart as you type.**

[![Latest release](https://img.shields.io/github/v/release/giahung24/Vikey)](https://github.com/giahung24/Vikey/releases/latest)
[![Licence: GPL-3.0](https://img.shields.io/badge/licence-GPL--3.0-blue)](LICENSE)
![Windows 10 and 11](https://img.shields.io/badge/Windows-10%20%7C%2011-0078D4)
[![Based on Vikey](https://img.shields.io/badge/based%20on-Vikey%201.0.34-555)](https://github.com/tonyminibot/Vikey)

### [⬇ Download the latest release](https://github.com/giahung24/Vikey/releases/latest)

[Tiếng Việt](README.md) · **English**

</div>

This is a fork of [Vikey](https://github.com/tonyminibot/Vikey) by [Tony Dinh](https://tonydinh.com), itself based on
[OpenKey](https://github.com/tuyenvm/OpenKey) by Tuyen Mai. Vikey lets you type Telex all day without pressing the
switch key: type an English word in Vietnamese mode and it stays English, type `treen` and you get `trên`.

This build is for people who type on Windows at work, in Vietnamese, English **and French**, often on a French
keyboard. Only the Windows app is maintained here; the macOS, iOS, Android and Linux code is upstream's.

## What's different from Vikey

| | Vikey 1.0.34 | This build |
|---|---|---|
| **Keyboard layout** | English or Vietnamese layouts only | Any Windows layout, AZERTY included: `é`, `è`, `ç`, `à` and the punctuation come out as the keyboard says ([D78](DECISIONS.md)) |
| **French** | `est`, `dans`, `mais` become `ét`, `dán`, `mái` | French words stay French, also mixed with Vietnamese and English. On held-out French text, wrong words fell from 4.6% to 0.2% ([D81](DECISIONS.md)). The word before or after picks the reading: `họp với chef`, `nấu chè`, `mes parents` ([D86](DECISIONS.md)) |
| **Tone keys** | `rejeu` becomes `rệu` | A tone key must follow its vowel: `rejeu`, `heure`, `reste` stay, `reeuj` gives `rệu` ([D79](DECISIONS.md), [D85](DECISIONS.md)) |
| **Your own words** | — | "Từ giữ nguyên": names and jargon that always stay as typed (`Pessac`, `taf`). `ESUS` and `Asus` stay too ([D82](DECISIONS.md)) |
| **Network** | Checks for updates, can send crash reports | **Never connects anywhere.** No key is ever written to disk; per-site memory is off by default; DLLs load from System32 only ([D80](DECISIONS.md)) |
| **Reliability** | — | Nothing slow runs while a key waits, and the keyboard hook comes back by itself if Windows drops it (after sleep, unlock…) ([D83](DECISIONS.md)) |
| **Look** | macOS-style windows in fixed pixels | Windows 11's own look (Mica, light or dark, your accent colour), sharp at every screen scale; a tray icon drawn for your taskbar ([D84](DECISIONS.md)) |

Vietnamese and mixed Vietnamese/English typing is measured on the same test sets as upstream and is unchanged.

## Get it

From the [latest release](https://github.com/giahung24/Vikey/releases/latest):

- `Vikey-<version>-x64-Setup.exe` — installs for your account only, **no administrator rights needed** (fine on a work PC).
- `Vikey-<version>-x64-portable.zip` — just `Vikey.exe`, nothing installed.
- `arm64` versions of both for Windows on ARM.

The files are not code-signed, so Windows SmartScreen may warn the first time: choose **More info → Run anyway**.
Some browsers also hold back `.exe` downloads; keep the file, or take the zip.

There is no automatic update: new versions are published here, on the releases page.

## Using it

- Vikey lives in the tray, bottom right. **V** means Vietnamese, **E** English. Click it for the settings, right-click for the menu.
- Switch by hand with **Alt+Z** (change it in Chung → Phím chuyển Anh/Việt). Auto switch does most of it for you.
- Telex: `aa` â, `aw` ă, `ee` ê, `oo` ô, `ow` ơ, `uw` ư, `dd` đ; tones `s` `f` `r` `x` `j`, `z` removes the tone. Type the tone key after the vowel.
- Apps where Vikey should stay out of the way (remote desktops…) go in Loại trừ.

## Build

Pushing to `main` builds the app on GitHub Actions (`.github/workflows/windows.yml`, run it by hand from the
Actions tab): every check runs first, then `Vikey.exe` for x64 and arm64 is attached to the run.

On a Windows PC with Visual Studio (C++), CMake and Ninja:

```powershell
cmake -S Windows -B Windows/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build Windows/build --target vikey
pwsh Windows/check.ps1        # the engine's rules, golden snapshots, layouts, offline check
```

**A release**: change [`Windows/VERSION`](Windows/VERSION) and `.github/release-notes.md`, then push that commit to
the `release` branch. GitHub Actions runs every check, builds x64 and arm64, and publishes the release `v<version>`
with the installers and zips, using the workflow's own token (`.github/workflows/release.yml`). A version that is out
already is left alone.

## How it decides

Every typing rule has tagged test cases, and typing whole corpora (Vietnamese, English, French, mixed) is locked by
golden snapshots: a change that makes one word worse shows up. [DECISIONS.md](DECISIONS.md) explains every rule and
why it exists, upstream's and this fork's (D78 onwards).

```sh
Tools/autoswitch/check.sh     # on macOS or Linux
```

## License and credits

GPL-3.0, like Vikey and OpenKey. See [LICENSE](LICENSE).

- [Vikey](https://github.com/tonyminibot/Vikey) by Tony Dinh — the app and its engine.
- [OpenKey](https://github.com/tuyenvm/OpenKey) by Tuyen Mai — the Telex engine Vikey grew from.
- French words: [FrequencyWords](https://github.com/hermitdave/FrequencyWords) and [UD French GSD](https://github.com/UniversalDependencies/UD_French-GSD) (CC BY-SA 4.0), checked against Grammalecte's dictionary (MPL 2.0).
- The other word lists and test sets are listed in the app, Giới thiệu → Ghi nhận.

This build is changed from Vikey 1.0.34 by giahung24; the changes are in this repository's history and in DECISIONS.md.
