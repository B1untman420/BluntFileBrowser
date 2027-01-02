// BluntUpdate.h
// BluntFileBrowser: it looks for new release in GitHub, downloads and installs it.

#ifndef ZIP7_INC_BLUNT_UPDATE_H
#define ZIP7_INC_BLUNT_UPDATE_H

#include "../../../Common/MyWindows.h"
#include "../../../Common/MyString.h"

namespace NBlunt {

struct CUpdateInfo
{
  bool IsNewer;
  UString Version;  // version of latest release: "1.2.0"
  UString Url;      // address of zip file
  Byte Sha256[32];
  CUpdateInfo(): IsNewer(false) {}
};

#define BLUNT_RELEASES_PAGE L"https://github.com/B1untman420/BluntFileBrowser/releases/latest"

/* These functions are slow. They must be called from worker thread.
   They return empty string, or the message about error. */
UString Update_Check(CUpdateInfo &info);
// it downloads zip file to new temporary folder (dir), and it checks SHA-256 of that file
UString Update_Download(const CUpdateInfo &info, UString &dir);
// it runs Install.ps1 from zip file. The running programs are not closed. It deletes (dir)
UString Update_Install(const UString &dir);

// true, if the program works from the folder that is used by installer
bool Update_IsInstalledCopy();

// exported for tests
bool Update_ParseVersion(const char *s, UInt32 v[3]);
UString Update_ParseRelease(const AString &json, CUpdateInfo &info);

}

#endif
