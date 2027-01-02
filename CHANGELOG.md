# Changelog

## 1.2.0 - 2027-01-02

### Added
- Download manager for links, magnet links and torrents: pause and continue, categories, speed limit, slow mode, and a scan of finished files. It uses aria2
- BluntTree: shows what takes up space as a simple list and a map of large tiles, colored by file type, with a "Biggest files" view
- A Settings window with search
- Sidebar sections for cloud folders, Linux (WSL), the network and color tags. Each section can be closed or hidden
- Color tags for files and folders. Click a tag to list its files, also after they were renamed or moved on the same drive
- Eject buttons for USB drives, memory cards and discs
- Seven app icons to choose from, or your own `.ico` file, and seven accent colors
- View button: details, list, small, large and extra large icons, sort order, and the size of text and buttons
- The Downloads folder shows new files first and highlights the newest one. Both can be turned off
- Settings to replace File Explorer, start with Windows, and choose the commands of the right-click menu

### Changed
- Clearer glass on Windows 10, with four strengths
- Sizes are shown in KB, MB and GB
- Times are shown with AM and PM. The 24-hour clock is a setting
- The sidebar can be resized by dragging its edge

## 1.1.1 - 2027-01-02

### Fixed
- Text was invisible on some PCs with the see-through window, most likely all with Windows 11. On Windows 11 the window is now see-through without blur, so that the text always shows

## 1.1.0 - 2027-01-01

### Added
- Updates: the app checks GitHub once a day, asks first, verifies the download and installs it without closing open windows. The daily check can be turned off in the "..." menu, which also has "Check for updates..."
- The version number is shown in Settings > Apps

### Fixed
- Files and folders can be dragged onto a folder in the same list

## 1.0.0 - 2027-01-01

First public release, based on 7-Zip 26.07.

### Added
- Dark, see-through window with tabs, sidebar, path bar, command bar and status bar
- Dark progress, compress, extract, password, replace-file and message windows
- File Explorer pins and recent folders in the sidebar
- Right-click menus with the commands of Windows and other programs
- Search: filter the folder while typing, and search all subfolders with Enter
- Tabs come back at start, and closed tabs can be reopened
- `.bzip` archives, with right-click commands to create and extract them
- A list of files during extraction, with tick boxes to choose or skip files and folders
- Antivirus scan of copied, moved and extracted files
- Status Center and a list of recent operations
- Show or hide hidden files, open a terminal in a folder, and a list of shortcuts (F1)
- Self-extracting archives with their own module, `Bz.sfx`
- Installer that can switch over completely or work next to File Explorer, and an uninstaller

### Changed from 7-Zip
- Files dropped from File Explorer onto a folder are copied or moved, instead of opening the "Add to Archive" window
- The app asks for another folder if Windows does not allow saving an archive there
