# BluntFileBrowser 1.2.0

## New

- **Download manager** (Ctrl+J): files, magnet links and torrents. Pause and continue, categories, speed limit, slow mode, and an antivirus scan of finished files.
- **BluntTree**: see what takes up space on a drive. Large tiles are colored by file type, and **Biggest files** takes you straight to the largest ones.
- **Settings window** with search: app icon, accent color, text size, tabs, sidebar, right-click commands, Replace File Explorer, Start with Windows and more.
- **Color tags** for files and folders. Click a tag in the sidebar to list its files.
- **Sidebar**: cloud folders, Linux (WSL), network and eject buttons. Sections can be closed, and the sidebar can be resized.
- **Clearer glass** on Windows 10, still blurred, in four strengths.
- **View button**: details, list, small to extra large icons, sort order, and size of text and buttons.
- **Downloads folder**: new files come first and the newest one is highlighted.
- Sizes are shown in KB, MB and GB, and times with AM and PM. You can switch to the 24-hour clock in Settings.

## Update

If you have 1.1.0 or later, the app offers this update by itself. You can also use **... > Check for updates...**

## Install

1. Download `BluntFileBrowser-Setup.zip` below and unzip it.
2. Double-click `Install.cmd` and type **1** to switch over completely, or **2** to use it next to File Explorer.

If you have 1.0.0, install this version yourself once. Your settings are kept.

## Good to know

- Downloads run while BluntFileBrowser is open.
- While a torrent downloads, parts of it are also sent to other people, who can see your IP address. Sending stops when the download is finished. Windows may ask if aria2c can use the network.
- For 64-bit Windows 10 and 11. Tested mainly on Windows 10 22H2; Windows 11 has had little testing so far, and the glass has no blur there.
- The app is not code-signed, so Windows may show "Windows protected your PC". Click **More info > Run anyway** if you trust this download.

Based on 7-Zip 26.07 by Igor Pavlov, under the GNU LGPL. Downloads use aria2 1.37.0 by Tatsuhiro Tsujikawa, a separate program under the GNU GPL; its source code is attached as `aria2-1.37.0.tar.xz`. This project is not made or endorsed by the authors of 7-Zip or aria2.
