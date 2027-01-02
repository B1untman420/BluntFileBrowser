<p align="center"><img src="docs/images/icon.png" alt="BluntFileBrowser icon" width="96"></p>
<h1 align="center">BluntFileBrowser</h1>
<p align="center">A dark, see-through file browser for Windows with tabs, built-in archives and a virus scan of the files you move.</p>
<p align="center">
  <a href="https://github.com/B1untman420/BluntFileBrowser/releases/latest"><b>Download</b></a> ·
  <a href="#install">Install</a> ·
  <a href="#features">Features</a> ·
  <a href="#build-it-yourself">Build it yourself</a> ·
  <a href="CHANGELOG.md">Changelog</a>
</p>

![The main window: tabs, sidebar, search box and file list](docs/images/main.png)

BluntFileBrowser is built on the [7-Zip](https://www.7-zip.org) File Manager. It opens the archives 7-Zip opens, and adds its own look, tabs, search, scanning and the `.bzip` archive type.

## Install

1. Download `BluntFileBrowser-Setup.zip` from the [latest release](https://github.com/B1untman420/BluntFileBrowser/releases/latest) and unzip it.
2. Double-click `Install.cmd`. It needs no admin rights and installs for your user only.
3. Choose how you want to use it:

| Choice | What happens |
|---|---|
| **1. Switch over completely** | Folders, drives, <kbd>Win</kbd>+<kbd>E</kbd> and archives open in BluntFileBrowser. |
| **2. Use it next to File Explorer** | File Explorer stays your file browser. You get the app, `.bzip` files and a few right-click commands. |

Run `Install.cmd` again to change your mind. `Uninstall.cmd`, or **Settings > Apps**, removes the app and gives your folders and archives back to the programs that had them.

**Good to know**

- It is for 64-bit Windows 10 and 11. It has been tested on Windows 10 22H2.
- The app is not code-signed, so Windows may say "Windows protected your PC". Click **More info > Run anyway** if you trust this download, or build it yourself.
- Windows lets only you change file types that you already picked a program for. If `.zip` or `.rar` still opens elsewhere, right-click such a file > **Open with > Choose another app > BluntFileBrowser > Always**.
- The desktop, the taskbar and "Show in folder" in some programs always use File Explorer. No app can replace those parts.

## Features

### Browse

- **Tabs** that come back the next time you start. Reopen a closed one with <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>T</kbd>, or middle-click a folder to open it in a new tab.
- **Your File Explorer pins and recent folders** appear in the sidebar, next to your drives and their free space.
- **The right-click menu you know**, with the commands from Windows and your other programs, plus Compress, Extract, Scan and Open terminal here.
- **Drag and drop** onto folders in the list, tabs, drives, the sidebar and the path bar.
- **Dark everywhere**, including progress, password, replace-file and compress windows. The see-through effect can be turned off. On Windows 11 it has no blur.

### Search

Type in the search box to filter the folder you are in. Press <kbd>Enter</kbd> to search every subfolder. Wildcards such as `*.txt` work too.

![Search results from all subfolders](docs/images/search.png)

### Archives

- **Make a `.bzip`** by right-clicking files or folders > **Compress to .bzip**. Everything you select goes into one archive.
- **Pick the format and settings** yourself: `.bzip`, `.7z`, `.zip`, `.tar` and more, with passwords, split files and self-extracting `.exe` files.
- **Open** `.zip`, `.rar`, `.7z`, `.tar`, `.gz`, `.xz`, `.cab` and the other types 7-Zip supports.
- **Choose what to extract** with tick boxes for folders and files. While a long extraction runs, a list shows what is done and what is left, and you can untick files to skip them.

| Choose what to extract | Choose how to compress |
|:---:|:---:|
| ![List of files with tick boxes](docs/images/choose.png) | ![The compress window](docs/images/compress.png) |

> **What is a `.bzip` file?** It is a 7z archive with its own name and icon. Any program that reads 7z can open it, if you rename it to `.7z`. It is not related to the older bzip2 (`.bz2`) format.

### Safety scan

Files that you copy, move or extract are checked by the antivirus that is already on your PC. If it finds a threat, the app tells you and offers to delete the file. It also warns about names that hide the real type, such as `photo.jpg.exe`.

The app says so when no antivirus is available, and it never calls unscanned files safe. The scan is an extra check and does not replace your antivirus. Turn it off with the **Scan** button at the top right.

### Recent operations

Every copy, move, compress, extract and scan is listed with its result. The list stays on your PC and you can clear it at any time.

![The list of recent operations](docs/images/history.png)

### Updates

Once a day the app checks GitHub for a new version and asks before it installs anything. The download is checked before it is installed, and you can keep working meanwhile. To check yourself, or to turn the daily check off, open the **...** menu.

Version 1.0.0 cannot update itself. If you have it, download the new version once and run `Install.cmd`.

## Shortcuts

| Keys | Action |
|---|---|
| <kbd>Ctrl</kbd>+<kbd>F</kbd> | Search |
| <kbd>Ctrl</kbd>+<kbd>L</kbd> | Type a path |
| <kbd>Ctrl</kbd>+<kbd>T</kbd> / <kbd>Ctrl</kbd>+<kbd>W</kbd> | New tab / close tab |
| <kbd>Ctrl</kbd>+<kbd>Tab</kbd> | Next tab |
| <kbd>Alt</kbd>+<kbd>←</kbd> / <kbd>Alt</kbd>+<kbd>→</kbd> | Back / forward |
| <kbd>F2</kbd> | Rename |
| <kbd>F5</kbd> / <kbd>F6</kbd> | Copy to / move to |
| <kbd>F7</kbd> | New folder |
| <kbd>F9</kbd> | One or two panels |
| <kbd>Shift</kbd>+<kbd>Del</kbd> | Delete permanently |
| <kbd>Ctrl</kbd>+<kbd>H</kbd> | Show or hide hidden files |
| <kbd>F1</kbd> | Show all shortcuts |

## Privacy

BluntFileBrowser has no accounts, ads or tracking, and it goes online by itself for one thing only: once a day it asks GitHub for the latest version number. GitHub sees your IP address, as with any visit to the site. Nothing else about you or your files is sent. You can turn this off with **... > Check for updates once a day**.

Settings are kept in the registry under `HKCU\Software\BluntFileBrowser` and `HKCU\Software\7-Zip`. Recent operations are kept in `%LOCALAPPDATA%\BluntFileBrowser`. Your antivirus may send files to its maker, depending on its own settings.

## Build it yourself

You need Visual Studio 2019 or newer with the **Desktop development with C++** workload. Then run:

```bat
git clone https://github.com/B1untman420/BluntFileBrowser.git
cd BluntFileBrowser
build.cmd
```

It builds all four parts and creates `BluntFileBrowser-Setup.zip`.

| Part | Source | What it does |
|---|---|---|
| `BluntFileBrowser.exe` | `CPP/7zip/UI/FileManager` | The file browser. Files that start with `Blunt` are new in this project. |
| `BzG.exe` | `CPP/7zip/UI/GUI` | Compress and extract windows |
| `Bz.dll` | `CPP/7zip/Bundles/Format7zF` | Archive formats |
| `Bz.sfx` | `CPP/7zip/Bundles/SFXWin` | Self-extracting archives |

## License and credits

BluntFileBrowser is a modified version of **7-Zip 26.07**, Copyright (C) Igor Pavlov. It is a separate project and is not made or endorsed by the 7-Zip author.

Most of the code is under the **GNU LGPL 2.1 or later**. Some parts are under BSD licenses, and the RAR code has the **unRAR license restriction**: it may not be used to recreate the RAR compression algorithm. The changes in this project are under the GNU LGPL 2.1 or later. See [LICENSE.txt](LICENSE.txt), [copying.txt](DOC/copying.txt) and [unRarLicense.txt](DOC/unRarLicense.txt). The changed and added files are listed in [docs/CHANGED_FILES.md](docs/CHANGED_FILES.md).
