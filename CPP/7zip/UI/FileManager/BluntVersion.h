// BluntVersion.h

#ifndef ZIP7_INC_BLUNT_VERSION_H
#define ZIP7_INC_BLUNT_VERSION_H

// the tag of release in GitHub must be "v" + BLUNT_VERSION
// Install.ps1 also contains the version (DisplayVersion)
#ifndef BLUNT_VERSION
#define BLUNT_VERSION "1.2.0"
#endif

// rc.exe can not join strings in dialogs: change the version here also
#define BLUNT_ABOUT_TEXT "BluntFileBrowser 1.2.0 is based on 7-Zip (www.7-zip.org), the version shown above. Both are free software."

#endif
