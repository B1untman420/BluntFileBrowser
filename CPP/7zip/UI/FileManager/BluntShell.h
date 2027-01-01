// BluntShell.h : commands that Windows calls for files selected in any file browser

#ifndef ZIP7_INC_BLUNT_SHELL_H
#define ZIP7_INC_BLUNT_SHELL_H

namespace NBlunt {

// "BluntFileBrowser.exe --bzip files..." : makes one .bzip archive next to these files.
// "--extract-here archives...", "--extract-to archives..." : extract next to the archive, or to folder with name of archive.
// returns false, if there is no such command in command line.
bool Shell_ProcessCommand();

}

#endif
