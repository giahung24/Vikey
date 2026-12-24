<div align="center">

# Vikey cho Windows — bản của giahung24

**Gõ Telex trên Windows, tự nhận ra bạn đang gõ tiếng Việt, tiếng Anh hay tiếng Pháp.**

[![Bản mới nhất](https://img.shields.io/github/v/release/giahung24/Vikey?label=b%E1%BA%A3n%20m%E1%BB%9Bi%20nh%E1%BA%A5t)](https://github.com/giahung24/Vikey/releases/latest)
[![Giấy phép GPL-3.0](https://img.shields.io/badge/gi%E1%BA%A5y%20ph%C3%A9p-GPL--3.0-blue)](LICENSE)
![Windows 10 và 11](https://img.shields.io/badge/Windows-10%20%7C%2011-0078D4)
[![Dựa trên Vikey](https://img.shields.io/badge/d%E1%BB%B1a%20tr%C3%AAn-Vikey%201.0.34-555)](https://github.com/tonyminibot/Vikey)

### [⬇ Tải bản mới nhất](https://github.com/giahung24/Vikey/releases/latest)

**Tiếng Việt** · [English](README.en.md)

</div>

Đây là bản sửa từ [Vikey](https://github.com/tonyminibot/Vikey) của [Tony Dinh](https://tonydinh.com). Vikey lại dựa trên
[OpenKey](https://github.com/tuyenvm/OpenKey) của Tuyen Mai. Với Vikey, bạn gõ Telex cả ngày mà gần như không phải
bấm phím chuyển: đang ở tiếng Việt mà gõ một từ tiếng Anh thì từ đó giữ nguyên, gõ `treen` thì ra `trên`.

Bản này dành cho người gõ trên Windows ở chỗ làm, bằng tiếng Việt, tiếng Anh **và tiếng Pháp**, nhiều khi trên bàn
phím kiểu Pháp. Ở đây chỉ có bản Windows được sửa và bảo trì. Mã cho macOS, iOS, Android và Linux vẫn là của bản gốc.

## Khác gì so với Vikey

| | Vikey 1.0.34 | Bản này |
|---|---|---|
| **Bàn phím** | Chỉ chạy với bàn phím tiếng Anh hoặc tiếng Việt | Mọi kiểu bàn phím của Windows, kể cả AZERTY: `é`, `è`, `ç`, `à` và dấu câu ra đúng như trên bàn phím ([D78](DECISIONS.md)) |
| **Tiếng Pháp** | `est`, `dans`, `mais` thành `ét`, `dán`, `mái` | Từ tiếng Pháp giữ nguyên, kể cả khi gõ lẫn với tiếng Việt và tiếng Anh. Trên văn bản tiếng Pháp chưa dùng để chỉnh, tỉ lệ từ sai giảm từ 4,6% còn 0,2% ([D81](DECISIONS.md)). Từ đứng trước hoặc sau giúp chọn nghĩa: `họp với chef`, `nấu chè`, `mes parents` ([D86](DECISIONS.md)) |
| **Phím dấu** | `rejeu` thành `rệu` | Phím dấu phải đi sau nguyên âm của nó: `rejeu`, `heure`, `reste` giữ nguyên, `reeuj` ra `rệu` ([D79](DECISIONS.md), [D85](DECISIONS.md)) |
| **Từ của bạn** | — | "Từ giữ nguyên": tên riêng, từ chuyên môn luôn để đúng như bạn gõ (`Pessac`, `taf`). `ESUS`, `Asus` cũng giữ nguyên ([D82](DECISIONS.md)) |
| **Mạng** | Tự kiểm tra bản mới, có thể gửi báo cáo lỗi | **Không kết nối đi đâu cả.** Không bao giờ ghi phím bạn gõ xuống máy; "Nhớ theo trang web" tắt sẵn; chỉ nạp thư viện (DLL) từ thư mục hệ thống ([D80](DECISIONS.md)) |
| **Độ ổn định** | — | Không việc chậm nào chạy trong lúc một phím đang chờ; Windows ngắt bộ bắt phím (sau khi ngủ, mở khoá…) thì Vikey tự bật lại ([D83](DECISIONS.md)) |
| **Giao diện** | Kiểu macOS, vẽ theo pixel cố định | Kiểu Windows 11 (nền Mica, sáng hay tối theo Windows, màu nhấn của bạn), sắc nét ở mọi tỉ lệ màn hình; icon khay vẽ đúng cỡ thanh tác vụ ([D84](DECISIONS.md)) |

Gõ tiếng Việt, và tiếng Việt lẫn tiếng Anh, được đo trên cùng bộ dữ liệu với bản gốc và không kém đi.

## Tải về

Ở [bản mới nhất](https://github.com/giahung24/Vikey/releases/latest):

- `Vikey-<phiên bản>-x64-Setup.exe`: cài cho riêng tài khoản của bạn, **không cần quyền quản trị** (dùng được trên máy công ty).
- `Vikey-<phiên bản>-x64-portable.zip`: chỉ có `Vikey.exe`, không cài gì cả.
- Bản `arm64` của cả hai cho máy Windows chạy chip ARM.

Các file chưa được ký số, nên lần đầu SmartScreen của Windows có thể cảnh báo: chọn **More info → Run anyway**.
Một số trình duyệt cũng chặn file `.exe` tải về; khi đó bạn giữ lại file, hoặc tải bản zip.

Vikey không tự cập nhật: bản mới được đăng ở trang release của repo này.

## Cách dùng

- Vikey nằm ở khay hệ thống, góc dưới bên phải. **V** là tiếng Việt, **E** là tiếng Anh. Bấm vào để mở cài đặt, bấm chuột phải để mở menu.
- Chuyển tay bằng **Alt+Z** (đổi ở Chung → Phím chuyển Anh/Việt). Phần lớn thời gian Vikey tự chuyển cho bạn.
- Telex: `aa` â, `aw` ă, `ee` ê, `oo` ô, `ow` ơ, `uw` ư, `dd` đ; dấu `s` `f` `r` `x` `j`, `z` xoá dấu. Gõ phím dấu sau nguyên âm.
- Ứng dụng nào Vikey nên để yên (điều khiển máy từ xa…) thì thêm vào mục Loại trừ.

## Build

Mỗi lần đẩy lên `main`, GitHub Actions build app (`.github/workflows/windows.yml`, cũng chạy tay được ở tab
Actions): chạy hết các bài kiểm tra trước, rồi build `Vikey.exe` cho x64 và arm64 và gắn vào lần chạy đó.

Trên máy Windows có Visual Studio (C++), CMake và Ninja:

```powershell
cmake -S Windows -B Windows/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build Windows/build --target vikey
pwsh Windows/check.ps1        # luật gõ, ảnh chụp chuẩn (golden), bàn phím, kiểm tra không kết nối mạng
```

**Ra bản mới**: sửa [`Windows/VERSION`](Windows/VERSION) và `.github/release-notes.md`, rồi đẩy commit đó lên nhánh
`release`. GitHub Actions chạy hết các bài kiểm tra, build x64 và arm64, rồi đăng release `v<phiên bản>` kèm bản cài đặt
và bản zip, bằng token riêng của workflow (`.github/workflows/release.yml`). Phiên bản nào đã phát hành rồi thì để yên.

## Vikey quyết định thế nào

Mỗi luật gõ đều có các ca kiểm tra gắn tên luật, và việc gõ nguyên các bộ văn bản (tiếng Việt, tiếng Anh, tiếng Pháp,
gõ lẫn) được khoá bằng ảnh chụp chuẩn: thay đổi nào làm một từ tệ đi là lộ ra ngay. [DECISIONS.md](DECISIONS.md) giải
thích từng luật và lý do, của bản gốc lẫn của bản này (từ D78 trở đi).

```sh
Tools/autoswitch/check.sh     # trên macOS hoặc Linux
```

## Giấy phép và ghi nhận

GPL-3.0, như Vikey và OpenKey. Xem [LICENSE](LICENSE).

- [Vikey](https://github.com/tonyminibot/Vikey) của Tony Dinh: ứng dụng và bộ máy gõ.
- [OpenKey](https://github.com/tuyenvm/OpenKey) của Tuyen Mai: bộ gõ Telex mà Vikey phát triển từ đó.
- Từ tiếng Pháp: [FrequencyWords](https://github.com/hermitdave/FrequencyWords) và [UD French GSD](https://github.com/UniversalDependencies/UD_French-GSD) (CC BY-SA 4.0), đối chiếu với từ điển của Grammalecte (MPL 2.0).
- Các danh sách từ và bộ dữ liệu kiểm thử khác có trong app, ở Giới thiệu → Ghi nhận.

Bản này do giahung24 sửa từ Vikey 1.0.34; các thay đổi nằm trong lịch sử của repo này và trong DECISIONS.md.
