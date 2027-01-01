# BluntFileBrowser 1.0.0

The first release of a dark, see-through file browser for Windows with tabs, built-in archives and a virus scan of the files you move.

## Highlights

- **Tabs, sidebar and search.** Your File Explorer pins are already there. Type to filter a folder, or press Enter to search every subfolder.
- **Archives built in.** Opens `.zip`, `.rar`, `.7z` and many more. Right-click anything > **Compress to .bzip** to make one archive.
- **Extract only what you want.** Tick the folders and files you need, and skip others while it runs.
- **Safety scan.** Files that you copy, move or extract are checked by your own antivirus.
- **Your choice at install.** Switch over completely, or use it next to File Explorer.
- **Everything is dark,** including progress, password and replace-file windows.

## Install

1. Download `BluntFileBrowser-Setup.zip` below and unzip it.
2. Double-click `Install.cmd` and type **1** to switch over completely, or **2** to use it next to File Explorer.

No admin rights are needed. To remove it, run `Uninstall.cmd` or use **Settings > Apps**.

## Good to know

- For 64-bit Windows 10 and 11. Tested on Windows 10 22H2; Windows 11 has not been tested yet.
- The app is not code-signed, so Windows may show "Windows protected your PC". Click **More info > Run anyway** if you trust this download.
- If `.zip` or `.rar` still opens in another program, right-click such a file > **Open with > Choose another app > BluntFileBrowser > Always**. Windows lets only you change that.
- If you close the app while an extraction is running, the extraction continues but those files are not scanned.

If you used an early test version, install this one over it. It fixes a crash when closing the window and lost files when dragging from an archive to a drive tab.

Based on 7-Zip 26.07 by Igor Pavlov, under the GNU LGPL. This project is not made or endorsed by the 7-Zip author.
