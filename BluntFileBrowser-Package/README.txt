BluntFileBrowser
================
Install:    double-click Install.cmd   (no admin needed, installs for your user only)
Uninstall:  double-click Uninstall.cmd (or Settings > Apps > BluntFileBrowser)

The installer asks how you want to use it:
  1 = switch over completely: folders, drives, Win+E and archives open in
      BluntFileBrowser
  2 = use it next to File Explorer: you only get a few right-click commands
Run Install.cmd again to change your choice. Windows itself (the desktop, the
taskbar, "Show in folder" in some programs) always uses File Explorer.

Windows may show a "Windows protected your PC" warning because the app is not
code-signed: click "More info" > "Run anyway".

.zip, .rar, .7z and other archives open in BluntFileBrowser too, if no other
program opens them. If another program does, and you want to change it: right-click
such a file > Open with > Choose another app > BluntFileBrowser > Always.

Make a .bzip: right-click any files or folders > "Compress to .bzip". Everything
you selected goes into one archive next to the files. You can also right-click an
empty place > New > BZip archive, then open it and add files.

Choose what to extract: right-click an archive > "Choose files to extract...",
then tick the folders and files you want. When an extraction takes more than
about a second, a list shows what is done and what is left; untick to skip.

Search: type in the box at the top right (Ctrl+F) to filter the folder, and press
Enter to search all subfolders. Press F1 in the app for all shortcuts.

Downloads: press Ctrl+J to download files, magnet links and torrents. Downloads run
while the app is open, and unfinished ones can be continued later. While a torrent
downloads, parts of it are also sent to other people, who can see your IP address.

BluntTree (in the sidebar) shows what takes up space on a drive.

Settings (bottom of the sidebar): app icon, colors, glass, text size, sidebar,
right-click commands, "Replace File Explorer", "Start with Windows" and more.

Updates: the app asks GitHub once a day if there is a new version, and it asks you
before it installs one. To check now or to turn this off, open the "..." menu.

Recent operations: open the "..." menu > "Recent operations". The list is kept
only on this PC, and "Clear list" empties it.

BluntFileBrowser is based on 7-Zip (www.7-zip.org), which is licensed under the
GNU LGPL. See app\License.txt. Downloads use aria2 (https://aria2.github.io), a separate
program under the GNU GPL. See app\aria2-License.txt.
