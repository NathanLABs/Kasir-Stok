# Kasir Stok

[Bahasa Indonesia](README.id.md)

A point-of-sale and stock app for small Indonesian grocery shops (*toko kelontong*). It runs on Windows without internet and keeps all data on the shop's own computer.

It is free for any shop to use. Made by Nathan William Tjang.

![Selling screen with the item rack on the left and the cart on the right](docs/gambar/en/kasir.png)

Items can be sold by piece, by weight, or by volume, and one item can have several units. Instant noodles, for example, can be sold by the pack or by the box from the same stock.

## What works in 0.1

- Selling by barcode, by name, or by clicking an item. Weighed items, discounts, and sales on hold.
- Cash, QRIS, and bank transfer, with change worked out for you.
- 58 and 80 mm receipts, reprints, and PDF.
- Sale history, and voiding a sale with a reason. The stock comes back by itself.
- Items with categories, packs, barcodes, and low-stock warnings.
- Stock received at average cost, corrections with a reason, and a history of every change.
- PINs for the owner and cashiers. Only the owner can change items and stock, void sales, and open settings.
- A backup every day, also to a flash drive if you choose one.
- Indonesian and English.

Customer credit, partial returns, closing the till, reports, import, and export are planned for 0.2. Sending reports to Google Sheets is planned for 1.0.

![Payment sheet with the total, cash received, and change](docs/gambar/en/bayar.png)

## Installing

You need Windows 10 (version 1809 or newer) or Windows 11, 64-bit. Nothing else has to be installed first.

1. Download `KasirStok-0.1.0-setup.exe` from the [Releases](https://github.com/NathanLABs/Kasir-Stok/releases) page. If it is not there yet, you can [build it yourself](#building-it-yourself).
2. Run it. Windows may show "Windows protected your PC", because the installer is not signed with a paid certificate. Choose **More info**, then **Run anyway**.
3. Open Kasir Stok and follow the first setup: shop details, the owner's PIN, and a recovery code. Write the recovery code on paper. It is the only way back in if the owner's PIN is forgotten.

It installs for your Windows account only, so it does not need administrator rights. Installing a newer version on top keeps your data.

## Using it

1. Add items from **Items**. Scan a barcode there and a new form opens with the barcode filled in.
2. Enter what you have from **Stock**, together with what you paid for it.
3. Sell from **Sell**. Scan or click, press F12, type the cash you received, and press Enter.
4. A wrong sale is voided from **History**. The owner's PIN is needed.

If an item is on the shelf but the app says it is out of stock, the owner can add it right there while selling.

| Key | What it does |
|---|---|
| F1 | List of shortcuts |
| F2 | Find an item |
| F3 | Change the last item's quantity |
| F4 | Discount |
| F6, F7 | Hold the sale, open a sale on hold |
| F12 | Pay |
| Ctrl+1, Ctrl+2, Ctrl+3 | Cash, QRIS, transfer |
| Enter | Finish the payment, or start a new sale |
| Del | Remove the highlighted row |
| Esc | Back |

QRIS and transfers are recorded by hand. The app does not talk to any bank, so check that the money has arrived before you finish the sale. To show your QRIS code on the payment screen, put `qris.png` in `Documents\Kasir Stok\Preparation` before the first setup, or choose the picture later in Settings.

The receipt printer has to be installed in Windows first. Then choose it under **Settings, Receipt and printer**, and print a sample.

![Sales history with a preview of a 58 mm receipt](docs/gambar/en/riwayat.png)

![Item list with the form for one item](docs/gambar/en/barang.png)

## Backups

A backup is made when the app opens, when the day changes, and when the app closes, also if Windows is shut down right away. Each one is opened and checked before it counts. The last 30 are kept in `%LOCALAPPDATA%\KasirStok\cadangan`.

A backup on the same computer does not help when that computer breaks. Under **Settings, Backup**, choose a flash drive or another folder as well. The flash drive is recognized even when its drive letter changes. Several shops or computers can share one flash drive: if the folder already holds other backups, this shop uses a subfolder of its own.

To restore, open **Settings, Backup, Choose a backup**. On a new computer, choose **Restore from a backup** in the first setup. After restoring, the PINs from that backup apply.

If the data file is missing or damaged, the app says so when it opens and offers the latest healthy backup.

Uninstalling the app does not delete the shop's data. It stays in `%LOCALAPPDATA%\KasirStok`.

## How it protects your data

- A sale and its stock change are saved in one database transaction, so either both are saved or neither is.
- Money is stored as whole rupiah, never as a fraction.
- Stock cannot go below zero.
- A voided sale stays in the history, its stock comes back, and it no longer counts as revenue.
- Changing a price does not change past sales.
- PINs are stored as salted hashes. Repeated wrong PINs lock the account for a while.

## Building it yourself

You need 64-bit Windows 10 or 11 and:

- Visual Studio 2026 with the "Desktop development with C++" workload, which includes CMake and Ninja. Version 2022 should work too, but that is untested.
- Qt 6.12 for MSVC 2022 64-bit, with Qt SVG
- [Inno Setup 6](https://jrsoftware.org/isdl.php), only for the installer

Build and run all tests:

```powershell
powershell -ExecutionPolicy Bypass -File tools/build.ps1 -Test
```

The program ends up in `build/release/bin/KasirStok.exe`. Qt is expected in `C:\Qt\6.12.1\msvc2022_64`; set the `KASIRSTOK_QT` environment variable if yours is somewhere else.

Make the installer, then install it into a temporary folder and try it:

```powershell
powershell -ExecutionPolicy Bypass -File installer/build-installer.ps1
```

```powershell
powershell -ExecutionPolicy Bypass -File installer/check-install.ps1
```

To run the app without touching real shop data, point it at another folder first:

```powershell
$env:KASIRSTOK_DATA_DIR = "$env:TEMP\kasir-stok-demo"
```

The rules for money, stock, users, and backups are in `src/core` and know nothing about the screens. The screens are in `src/app`. Each part has its own test in `tests`.

## Limitations

- It is made for one computer. There is no sync between devices.
- Shop data belongs to one Windows account. If two accounts use the computer, the other one starts with an empty shop. Use the same account every day.
- It has not been tried with a real thermal printer, barcode scanner, or flash drive yet, nor on Windows 10. If something does not work with yours, please [open an issue](https://github.com/NathanLABs/Kasir-Stok/issues) and name the model. The steps to check them are in [docs/uji-manual-0.1.md](docs/uji-manual-0.1.md) (Indonesian).
- Some thermal printers never report that they are out of paper, so the app cannot always tell that a receipt did not come out.
- If both the owner's PIN and the recovery code are lost, the app cannot open the data.
- The database is not encrypted. Anyone who can use your Windows account can copy the file.

## License

[MIT](LICENSE), copyright (c) 2026 Nathan William Tjang. The app uses [Qt](https://www.qt.io) under the LGPL and the [Plus Jakarta Sans](https://github.com/tokotype/PlusJakartaSans) font under the [OFL](resources/fonts/OFL.txt). Excel and ODS files are packed with [miniz](https://github.com/richgel999/miniz) (MIT).
