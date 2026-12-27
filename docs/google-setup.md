# Registering Kasir Stok with Google

[Bahasa Indonesia](daftar-google.md)

Sending to Google Sheets needs one registration in Google Cloud. The app's maker registers once, and other shops only sign in with their own Google account. It is free, needs no credit card, and takes 10 to 15 minutes.

If you use the installer from the releases page, skip this page. It is only for people who build the app themselves.

Before you start: people who sign in with Google can see the email address used here. If you don't want your personal address to be visible, use a separate Google account for the app.

## 1. Create a project

1. Open [console.cloud.google.com/projectcreate](https://console.cloud.google.com/projectcreate) and sign in with a Google account.
2. The first time, choose your country and accept the terms.
3. Enter `Kasir Stok` as the **Project name**, then choose **Create**.
4. Wait until the project is ready, and make sure `Kasir Stok` is the one selected at the top of the page.

## 2. Turn on two services

Open these two pages and choose **Enable** on each:

- [Google Sheets API](https://console.cloud.google.com/apis/library/sheets.googleapis.com)
- [Google Drive API](https://console.cloud.google.com/apis/library/drive.googleapis.com)

## 3. Describe the app

1. Open [console.cloud.google.com/auth/overview](https://console.cloud.google.com/auth/overview), then choose **Get started**.
2. **App name**: `Kasir Stok`. **User support email**: choose your address. Continue with **Next**.
3. **Audience**: choose **External**, then **Next**.
4. **Contact information**: enter your email address, then **Next**.
5. Read and tick the agreement, choose **Continue**, then **Create**.
6. Open [console.cloud.google.com/auth/branding](https://console.cloud.google.com/auth/branding), fill in the links, then choose **Save**. Google requires a privacy page for apps that are open to everyone.
   - **Application home page**: `https://github.com/NathanLABs/Kasir-Stok`
   - **Application privacy policy link**: `https://github.com/NathanLABs/Kasir-Stok/blob/main/docs/privacy.md`
   - **Authorized domains**: choose **Add domain**, then enter `github.com`

Leave the logo empty. With a logo, Google has to verify the app first.

## 4. Choose the permission

1. Open [console.cloud.google.com/auth/scopes](https://console.cloud.google.com/auth/scopes), then choose **Add or remove scopes**.
2. Paste this line into the **Manually add scopes** box at the bottom:

   ```
   https://www.googleapis.com/auth/drive.file
   ```

3. Choose **Add to table**, then **Update**, then **Save**.

This permission only opens files that Kasir Stok made itself. Other files in Google Drive cannot be read.

## 5. Publish

1. Open [console.cloud.google.com/auth/audience](https://console.cloud.google.com/auth/audience).
2. Choose **Publish app**, then **Confirm**. The status changes to **In production**.

Don't skip this. While the status is still **Testing**, every shop's sign-in runs out after seven days.

The app does not need to be verified by Google, because the permission is a non-sensitive one. Without verification, Google's permission page may leave out the name Kasir Stok. Verifying the name takes a domain of your own.

## 6. Get the key

1. Open [console.cloud.google.com/auth/clients](https://console.cloud.google.com/auth/clients), then choose **Create client**.
2. **Application type**: **Desktop app**. **Name**: `Kasir Stok Windows`. Leave the rest empty. Choose **Create**.
3. In the window that appears, choose **Download JSON**. Google shows it only once.
4. Rename the file to `google-client.json` and move it into this project's folder, next to `README.md`.

Don't upload or share that file. Git already ignores it. After that, build the installer as usual, and Google Sheets appears in Settings.
