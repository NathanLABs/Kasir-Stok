# Kasir Stok

[Bahasa Indonesia](README.id.md)

A point-of-sale and stock app for small Indonesian grocery shops (*toko kelontong*). It runs on Windows without internet and keeps all data on the shop's own computer.

It is free for any shop to use. Made by Nathan William Tjang.

![Cashier screen with the item rack on the left and the cart on the right](docs/gambar/kasir.png)

Items can be sold by piece, by weight, or by volume, and one item can have several units. Instant noodles, for example, can be sold by the pack or by the box from the same stock.

![Payment sheet with the total, cash received, and change](docs/gambar/bayar.png)

## Where it stands

Version 0.1 is not finished yet and there is no installer to download. This is the current state:

| Part | State |
|---|---|
| First-time setup, PIN login for the owner and cashiers | Works |
| Selling: item rack, search, weighed items, discounts, sales on hold | Works |
| Payment by cash, QRIS, or bank transfer | Works |
| USB barcode scanner and keyboard shortcuts | Works, not yet tried with a real scanner |
| Receipts on 58 or 80 mm paper, reprints, PDF | Works, not yet tried with a real thermal printer |
| Sale history and voids, items, stock received and corrections | Works |
| Settings, automatic daily backups | In progress |
| English translation | In progress |
| Installer | In progress |
| Customer credit, partial returns, closing the till, reports, import, export | Planned for 0.2 |
| Sending reports to Google Sheets | Planned for 1.0 |

## How it protects your data

- A sale and its stock change are saved in one database transaction, so either both are saved or neither is.
- Money is stored as whole rupiah, never as a fraction.
- Stock cannot go below zero.
- A voided sale stays in the history, its stock comes back, and it no longer counts as revenue.
- PINs are stored as salted hashes. Repeated wrong PINs lock the account for a while.
- The data lives in `%LOCALAPPDATA%\KasirStok`, away from the program itself.

QRIS and transfers are recorded by hand. The app does not talk to any bank, so check that the money has arrived before you finish the sale.

## Building it yourself

You need Windows 10 or 11 (64-bit) and:

- Visual Studio 2026 with the "Desktop development with C++" workload, which includes CMake and Ninja. Version 2022 should work too, but that is untested.
- Qt 6.12 for MSVC 2022 64-bit, with Qt SVG

Build and run all tests:

```powershell
powershell -ExecutionPolicy Bypass -File tools/build.ps1 -Test
```

The program ends up in `build/release/bin/KasirStok.exe`. Qt is expected in `C:\Qt\6.12.1\msvc2022_64`; set the `KASIRSTOK_QT` environment variable if yours is somewhere else.

To try the app without touching real shop data, point it at another folder first:

```powershell
$env:KASIRSTOK_DATA_DIR = "$env:TEMP\kasir-stok-demo"
```

The rules for money, stock, users, and backups are in `src/core` and know nothing about the screens. The screens are in `src/app`. Each part has its own test in `tests`.

## Limitations

- It is made for one computer. There is no sync between devices.
- It has not been tried with a real thermal printer, barcode scanner, or flash drive yet.
- If both the owner's PIN and the recovery code are lost, the app cannot open the data.

## License

[MIT](LICENSE), copyright (c) 2026 Nathan William Tjang. The app uses [Qt](https://www.qt.io) under the LGPL and the [Plus Jakarta Sans](https://github.com/tokotype/PlusJakartaSans) font under the [OFL](resources/fonts/OFL.txt).
