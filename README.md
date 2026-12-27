# Kasir Stok

[Bahasa Indonesia](README.id.md)

A point-of-sale and stock app for small Indonesian grocery shops (*toko kelontong*). It runs on Windows without internet and keeps all data on the shop's own computer. Reports can go to Google Sheets if you want to see them on your phone.

It is free for any shop to use. Made by Nathan William Tjang.

[Download the latest version](https://github.com/NathanLABs/Kasir-Stok/releases/latest) for Windows 10 and 11.

![Selling screen with the item rack on the left and the cart on the right](docs/gambar/en/kasir.png)

Items can be sold by piece, by weight, or by volume, and one item can have several units. Instant noodles, for example, can be sold by the pack or by the box from the same stock.

## What it does

- Selling by barcode, by name, or by clicking an item. Weighed items, discounts, and sales on hold.
- Cash, QRIS, bank transfer, and customer credit, with change worked out for you.
- 58 and 80 mm receipts, reprints, and PDF.
- Sale history, partial returns, and voiding a sale with a reason. The stock comes back by itself.
- Credit per customer that can be paid off in parts.
- Closing the register: count the cash first, then see the difference.
- Reports with revenue, gross profit, payment methods, and best sellers.
- Export to PDF, Excel, CSV, ODS, HTML, and Google Sheets. Import items from Excel or CSV.
- Items with categories, packs, barcodes, and low-stock warnings.
- Stock received at average cost, corrections with a reason, and a history of every change.
- PINs for the owner and cashiers. Only the owner can change items and stock, void sales, see reports, and open settings.
- A backup every day, also to a flash drive if you choose one.
- Indonesian and English.

![Payment sheet with the total, cash received, and change](docs/gambar/en/bayar.png)

## New in 1.0

- Reports can be sent to Google Sheets with the Export button, then opened on your phone.
- Automatic sending every time the register is closed, one file per month.
- If the internet is down, selling goes on and the report is sent later.

The details are in the [1.0.0 release notes](https://github.com/NathanLABs/Kasir-Stok/releases/tag/v1.0.0).

## Installing

You need Windows 10 (version 1809 or newer) or Windows 11, 64-bit. Nothing else has to be installed first.

1. Download `KasirStok-1.0.0-setup.exe` from the [latest release](https://github.com/NathanLABs/Kasir-Stok/releases/latest).
2. Run it. Windows may show "Windows protected your PC", because the installer is not signed with a paid certificate. Choose **More info**, then **Run anyway**.
3. Open Kasir Stok and follow the first setup: shop details, the owner's PIN, and a recovery code. Write the recovery code on paper. It is the only way back in if the owner's PIN is forgotten.

It installs for your Windows account only, so it does not need administrator rights. Installing a newer version on top keeps your data.

Already on an earlier version? Just install over it. Data from 0.1 is backed up first and then opened by itself. After that, 0.1 can no longer open it.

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
| Ctrl+1, Ctrl+2, Ctrl+3, Ctrl+4 | Cash, QRIS, transfer, credit |
| Enter | Finish the payment, or start a new sale |
| Del | Remove the highlighted row |
| Esc | Back |

QRIS and transfers are recorded by hand. The app does not talk to any bank, so check that the money has arrived before you finish the sale. To show your QRIS code on the payment screen, put `qris.png` in `Documents\Kasir Stok\Preparation` before the first setup, or choose the picture later in Settings.

The receipt printer has to be installed in Windows first. Then choose it under **Settings, Receipt and printer**, and print a sample.

![Sales history with a preview of a 58 mm receipt](docs/gambar/en/riwayat.png)

![Item list with the form for one item](docs/gambar/en/barang.png)

### Credit

When paying, choose **Credit** and then the customer. Part of it can be paid right away. Later payments go into the **Credit** menu and pay off the oldest sale first. The owner can enter old credit from a notebook with **Correct credit**.

![Customer list and one customer's credit history](docs/gambar/en/kasbon.png)

### Returns

Open the sale in **History**, choose **Return items**, and enter how many. Items from a pack can come back one by one. For credit sales, the balance owed goes down first, and only money that was really paid is handed back. History keeps showing how much to hand over. Damaged items are taken out of stock right away, so they are not sold again.

### Closing the register

The app asks for the opening cash when you start selling. You can skip it, or turn the question off in Settings. Cash taken from the drawer, for example to buy ice, is recorded under **Register**. At closing time, count the cash and enter it, and the app shows the difference. The slip can be printed.

![Closing the register, one thousand rupiah short](docs/gambar/en/tutup-kasir.png)

### Reports

Pick the dates to see revenue, gross profit, payment methods, and best sellers. A return lowers the revenue of the day the item came back. **Export** saves it as PDF, Excel, CSV, ODS, or HTML. CSV files use the separator set in Windows, so Excel opens them neatly.

![A report for one week](docs/gambar/en/laporan.png)

### Google Sheets

Open **Settings, Google Sheets**, then choose **Sign in with Google**. The browser opens and you choose the account there. You only do this once.

After that there are two ways to send reports to your Google Drive:

- On the **Reports** screen, pick the dates, then **Export** and **Google Sheets**. Every report becomes a new file.
- Turn on **Send a report every time the register is closed**. There is one file per month, and it is rewritten each time. Your own notes are safe on another sheet or in the columns to the right.

![Google Sheets settings with automatic sending turned on](docs/gambar/en/google-sheets.png)

After signing in, your Google account stays open in that computer's browser. If cashiers use the computer too, sign out of Google in the browser, so nobody else can open your email and reports. Kasir Stok can still send reports.

Kasir Stok can only open files it made itself, and the reports do not pass through the app's maker. What exactly is sent is listed on the [privacy page](docs/privacy.md).

### Importing items

Under **Items**, choose **Import**, then **Open example folder**. Fill `contoh-barang.xlsx` with your own items and save it under another name. Before anything is saved, the app shows the price, cost, and stock it read, and which items have a problem, with the reason. The columns are explained in [CARA-IMPOR.txt](Preparation/CARA-IMPOR.txt).

To change many prices at once, export the item list to Excel, edit the prices, then import it again and choose **Update their price**.

If a barcode in Excel turns into `8.99E+12`, it is already damaged. Set the column to Text and type it again.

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
- Credit, drawer cash, and closing results can only be added to. The database itself refuses any change to them.
- PINs are stored as salted hashes. Repeated wrong PINs lock the account for a while.
- The internet is only used for Google Sheets, and only after the owner signs in with Google. The sign-in is locked by Windows and left out of backups.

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

Google Sheets only appears when there is a `google-client.json` in the project folder. You get that file by [registering the app with Google](docs/google-setup.md), which is free. Without it, everything else still works.

To run the app without touching real shop data, point it at another folder first:

```powershell
$env:KASIRSTOK_DATA_DIR = "$env:TEMP\kasir-stok-demo"
```

The rules for money, stock, users, and backups are in `src/core` and know nothing about the screens. The screens are in `src/app`, and everything that uses the internet is in `src/app/google`. Each part has its own test in `tests`.

## Limitations

- It is made for one computer. There is no sync between devices. Google Sheets only receives reports, so changing a number there does not change the shop's data.
- Shop data belongs to one Windows account. If two accounts use the computer, the other one starts with an empty shop. Use the same account every day.
- It has not been tried with a real thermal printer, barcode scanner, or flash drive yet, nor on Windows 10. Its Excel and ODS files have not been opened in the real Excel or LibreOffice yet. If something does not work with yours, please [open an issue](https://github.com/NathanLABs/Kasir-Stok/issues) and name the model. The steps to check them are in [docs/uji-manual-1.0.md](docs/uji-manual-1.0.md) (Indonesian).
- Old Excel files (`.xls`) cannot be imported. Save them again as `.xlsx`.
- Correcting credit only changes what is owed. Record money you really received with **Receive payment**, so the drawer count stays right.
- Some thermal printers never report that they are out of paper, so the app cannot always tell that a receipt did not come out.
- If both the owner's PIN and the recovery code are lost, the app cannot open the data.
- The database is not encrypted. Anyone who can use your Windows account can copy the file.

## License

[MIT](LICENSE), copyright (c) 2026 Nathan William Tjang. The app uses [Qt](https://www.qt.io) under the LGPL and the [Plus Jakarta Sans](https://github.com/tokotype/PlusJakartaSans) font under the [OFL](resources/fonts/OFL.txt). Excel and ODS files are packed with [miniz](https://github.com/richgel999/miniz) (MIT).
