// HelpUtils.cpp

#include "StdAfx.h"

#include "HelpUtils.h"

#if defined(BLUNT_LIST)

// BluntFileBrowser has no .chm file



void ShowHelpWindow(LPCSTR)
{
  MessageBoxW(GetActiveWindow(),
      L"Ctrl+F\tSearch. Type to filter this folder, Enter: search subfolders\n"
      L"Ctrl+L\tType a path\n"
      L"Ctrl+T\tNew tab\n"
      L"Ctrl+W\tClose tab\n"
      L"Ctrl+Shift+T\tReopen closed tab\n"
      L"Ctrl+Tab\tNext tab\n"
      L"Middle click\tOpen a folder in a new tab, or close a tab\n"
      L"Alt+Left, Alt+Right\tBack, forward\n"
      L"Backspace\tParent folder\n"
      L"Ctrl+C, Ctrl+X, Ctrl+V\tCopy, cut, paste\n"
      L"F2\tRename\n"
      L"F5, F6\tCopy to, move to\n"
      L"F7\tNew folder\n"
      L"F9\tOne or two panels\n"
      L"Del, Shift+Del\tRecycle Bin, delete permanently\n"
      L"Ctrl+H\tShow or hide hidden files\n"
      L"Ctrl+J\tDownload manager\n"
      L"Ctrl+1, 2, 3, 4\tLarge icons, small icons, list, details\n"
      L"Ctrl+R\tRefresh\n\n"
      L"Right-click files for Compress, Extract and Scan. "
      L"The \x22EF button at the top right has all other commands.",
      L"BluntFileBrowser - Shortcuts", MB_OK);
}

#elif defined(UNDER_CE) || defined(__MINGW32_VERSION)

void ShowHelpWindow(LPCSTR)
{
}

#else

/* USE_EXTERNAL_HELP creates new help process window for each HtmlHelp() call.
   HtmlHelp() call uses one window. */

#if defined(__MINGW32_VERSION) /* || defined(Z7_OLD_WIN_SDK) */
#define USE_EXTERNAL_HELP
#endif

// #define USE_EXTERNAL_HELP

#ifdef USE_EXTERNAL_HELP

#include "../../../Windows/ProcessUtils.h"
#include "../../../Windows/FileDir.h"
#include "../../../Windows/FileName.h"

#else
#include <HtmlHelp.h>
#endif

#include "../../../Common/StringConvert.h"

#include "../../../Windows/DLL.h"

#define kHelpFileName "7-zip.chm::/"

void ShowHelpWindow(LPCSTR topicFile)
{
  FString path = NWindows::NDLL::GetModuleDirPrefix();
  path += kHelpFileName;
  path += topicFile;
 #ifdef USE_EXTERNAL_HELP
  FString prog;

  #ifdef UNDER_CE
    prog = "\\Windows\\";
  #else
    if (!NWindows::NFile::NDir::GetWindowsDir(prog))
      return;
    NWindows::NFile::NName::NormalizeDirPathPrefix(prog);
  #endif
  prog += "hh.exe";

  UString params;
  params += '"';
  params += fs2us(path);
  params += '"';

  NWindows::CProcess process;
  const WRes wres = process.Create(fs2us(prog), params, NULL); // curDir);
  if (wres != 0)
  {
    /*
    HRESULT hres = HRESULT_FROM_WIN32(wres);
    ErrorMessageHRESULT(hres, imageName);
    return hres;
    */
  }
 #else
  // HWND hwnd = NULL;
  HtmlHelp(NULL, GetSystemString(fs2us(path)), HH_DISPLAY_TOPIC, 0);
 #endif
}

#endif
