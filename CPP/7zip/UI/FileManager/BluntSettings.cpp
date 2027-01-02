// BluntSettings.cpp
// BluntFileBrowser: the window of settings, and the icon of program.

#include "StdAfx.h"

#ifdef _MSC_VER
#pragma warning(disable : 5220 4365 4514 4571 4625 4626 4710 4711 4820 5026 5027 5039 5045 4061 4062 4191 4774 4668 4355)
#endif

#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <commdlg.h>
#include <commctrl.h>

#include "../../../Common/MyCom.h"

#include "App.h"
#include "BluntDraw.h"
#include "BluntUI.h"
#include "BluntVersion.h"
#include "BrowseDialog.h"
#include "RegistryUtils.h"

extern HINSTANCE g_hInstance;
void OptionsDialog(HWND hwndOwner, HINSTANCE hInstance);

namespace NBlunt {

// ---------- icon of program ----------

static UString GetExePath()
{
  wchar_t s[MAX_PATH * 2];
  s[0] = 0;
  GetModuleFileNameW(NULL, s, MAX_PATH * 2 - 1);
  return UString(s);
}

static HICON Icon_Load(int id, int size)
{
  HICON icon = NULL;
  if (id == k_AppIcon_Custom)
    icon = (HICON)LoadImageW(NULL, GetAppDataPath(L"icon.ico"), IMAGE_ICON, size, size, LR_LOADFROMFILE);
  if (!icon)
  {
    if (id < 0 || id >= k_AppIcon_Num)
      id = 2;
    icon = (HICON)LoadImageW(g_hInstance, MAKEINTRESOURCEW(201 + id), IMAGE_ICON, size, size, 0);
  }
  return icon;
}

static void Icon_UpdateLink(const UString &path, const UString &iconPath, int iconIndex)
{
  CMyComPtr<IShellLinkW> link;
  if (FAILED(CoCreateInstance(CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, IID_IShellLinkW, (void **)&link)))
    return;
  CMyComPtr<IPersistFile> file;
  if (FAILED(link->QueryInterface(IID_IPersistFile, (void **)&file)) || FAILED(file->Load(path, STGM_READWRITE)))
    return;
  wchar_t target[MAX_PATH * 2];
  target[0] = 0;
  // we change only the shortcuts of this program
  if (link->GetPath(target, MAX_PATH * 2, NULL, 0) != S_OK || !GetExePath().IsEqualTo_NoCase(target))
    return;
  if (SUCCEEDED(link->SetIconLocation(iconPath, iconIndex)) && SUCCEEDED(file->Save(path, TRUE)))
    SHChangeNotify(SHCNE_UPDATEITEM, SHCNF_PATHW, path.Ptr(), NULL);
}

static void Icon_UpdateLinks(int id)
{
  const bool custom = (id == k_AppIcon_Custom);
  const UString iconPath = custom ? GetAppDataPath(L"icon.ico") : GetExePath();
  const int index = custom ? 0 : -(201 + id);
  static const int k_Folders[] = { CSIDL_DESKTOPDIRECTORY, CSIDL_PROGRAMS, CSIDL_APPDATA };
  for (unsigned i = 0; i < Z7_ARRAY_SIZE(k_Folders); i++)
  {
    wchar_t s[MAX_PATH];
    if (SHGetFolderPathW(NULL, k_Folders[i], NULL, SHGFP_TYPE_CURRENT, s) != S_OK)
      continue;
    UString dir (s);
    if (i == 2)
      dir += L"\\Microsoft\\Internet Explorer\\Quick Launch\\User Pinned\\TaskBar";
    dir.Add_PathSepar();
    WIN32_FIND_DATAW fd;
    const HANDLE h = FindFirstFileW(dir + L"*.lnk", &fd);
    if (h == INVALID_HANDLE_VALUE)
      continue;
    do
      if (StrStrIW(fd.cFileName, L"Blunt"))
        Icon_UpdateLink(dir + fd.cFileName, iconPath, index);
    while (FindNextFileW(h, &fd));
    FindClose(h);
  }
}

struct CIconPair { HICON Big, Small; };

static BOOL CALLBACK Icon_Enum(HWND hwnd, LPARAM lParam)
{
  const CIconPair &p = *(const CIconPair *)lParam;
  if (!GetParent(hwnd) && (GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_SYSMENU))
  {
    SendMessageW(hwnd, WM_SETICON, ICON_BIG, (LPARAM)p.Big);
    SendMessageW(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)p.Small);
  }
  return TRUE;
}

void AppIcon_Apply(bool updateLinks)
{
  const int id = Set_Get(k_Set_AppIcon);
  CIconPair p;
  p.Big = Icon_Load(id, GetSystemMetrics(SM_CXICON) * 2); // the taskbar can use larger icon
  p.Small = Icon_Load(id, GetSystemMetrics(SM_CXSMICON));
  // old icons are not deleted, because other windows can use them
  Icon_Enum(g_Main, (LPARAM)&p);
  EnumThreadWindows(GetCurrentThreadId(), Icon_Enum, (LPARAM)&p);
  if (updateLinks)
    Icon_UpdateLinks(id);
}

static bool Icon_Choose(HWND owner)
{
  wchar_t path[MAX_PATH * 2];
  path[0] = 0;
  OPENFILENAMEW o;
  memset(&o, 0, sizeof(o));
  o.lStructSize = sizeof(o);
  o.hwndOwner = owner;
  o.lpstrFilter = L"Icons (*.ico)\0*.ico\0";
  o.lpstrFile = path;
  o.nMaxFile = Z7_ARRAY_SIZE(path);
  o.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
  if (!GetOpenFileNameW(&o))
    return false;
  const HICON icon = (HICON)LoadImageW(NULL, path, IMAGE_ICON, 32, 32, LR_LOADFROMFILE);
  if (!icon)
  {
    Msg(owner, L"This file is not an icon. Choose an .ico file.", MB_ICONWARNING);
    return false;
  }
  DestroyIcon(icon);
  const UString dest = GetAppDataPath(L"icon.ico");
  if (!dest.IsEqualTo_NoCase(path) && !CopyFileW(path, dest, FALSE))
  {
    Msg(owner, L"The icon can not be copied.", MB_ICONERROR);
    return false;
  }
  SetFileAttributesW(dest, FILE_ATTRIBUTE_NORMAL);
  return true;
}


// ---------- Windows ----------

static UString Reg_Get(const wchar_t *path, const wchar_t *name)
{
  wchar_t s[1024];
  DWORD size = sizeof(s);
  s[0] = 0;
  if (RegGetValueW(HKEY_CURRENT_USER, path, name, RRF_RT_REG_SZ, NULL, s, &size) != ERROR_SUCCESS)
    return UString();
  return UString(s);
}

static bool Reg_Exists(const wchar_t *path, const wchar_t *name)
{
  return RegGetValueW(HKEY_CURRENT_USER, path, name, RRF_RT_ANY, NULL, NULL, NULL) == ERROR_SUCCESS;
}

static bool Reg_Set(const wchar_t *path, const wchar_t *name, const UString &val)
{
  HKEY key;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, path, 0, NULL, 0, KEY_WRITE, NULL, &key, NULL) != ERROR_SUCCESS)
    return false;
  const LONG res = RegSetValueExW(key, name, 0, REG_SZ, (const BYTE *)val.Ptr(), (val.Len() + 1) * 2);
  RegCloseKey(key);
  return res == ERROR_SUCCESS;
}

static void Reg_Delete(const wchar_t *path, const wchar_t *name)
{
  HKEY key;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, path, 0, KEY_WRITE, &key) != ERROR_SUCCESS)
    return;
  RegDeleteValueW(key, name);
  RegCloseKey(key);
}

static const wchar_t * const k_Key_Dir = L"Software\\Classes\\Directory\\shell";
static const wchar_t * const k_Key_Drive = L"Software\\Classes\\Drive\\shell";
static const wchar_t * const k_Key_WinE_Root = L"Software\\Classes\\CLSID\\{52205fd8-5dfb-447d-801a-d0b52f2e83e1}";
static const wchar_t * const k_Key_WinE = L"Software\\Classes\\CLSID\\{52205fd8-5dfb-447d-801a-d0b52f2e83e1}\\shell\\opennewwindow\\command";
static const wchar_t * const k_Key_Run = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const wchar_t * const k_Key_Menu = L"Software\\Classes\\AllFilesystemObjects\\shell\\BluntMakeBzip";

static UString GetQuotedExe()
{
  UString s (L"\"");
  s += GetExePath();
  s += L"\"";
  return s;
}

enum
{
  k_Spec_Explorer = 1000,
  k_Spec_Startup,
  k_Spec_ShellMenu,
  k_Spec_SingleClick,
  k_Spec_FullRow,
  k_Spec_Grid,
  k_Spec_Dots,
  k_Spec_RealIcons
};

static bool IsWinESet() { return Reg_Get(k_Key_WinE, NULL).Find(BLUNT_APP_NAME) >= 0; }

static int Val_Get(int id)
{
  if (id < k_Spec_Explorer)
    return Set_Get((unsigned)id);
  if (id == k_Spec_Explorer)
    return Reg_Get(k_Key_Dir, NULL).IsEqualTo_NoCase(BLUNT_APP_NAME) && IsWinESet();
  if (id == k_Spec_Startup)
    return Reg_Get(k_Key_Run, BLUNT_APP_NAME).IsPrefixedBy_NoCase(GetQuotedExe());
  if (id == k_Spec_ShellMenu)
    return Reg_Exists(k_Key_Menu, NULL) && !Reg_Exists(k_Key_Menu, L"LegacyDisable");
  CFmSettings st;
  st.Load();
  switch (id)
  {
    case k_Spec_SingleClick: return st.SingleClick;
    case k_Spec_FullRow: return st.FullRow;
    case k_Spec_Grid: return st.ShowGrid;
    case k_Spec_Dots: return st.ShowDots;
    case k_Spec_RealIcons: return st.ShowRealFileIcons;
  }
  return 0;
}

static void Val_Put(HWND hwnd, int id, int val)
{
  if (id < k_Spec_Explorer)
  {
    Set_Put((unsigned)id, val);
    Set_OnChanged((unsigned)id);
    return;
  }
  if (id <= k_Spec_ShellMenu && !IsInstalledCopy())
  {
    Msg(hwnd, L"This works only in the installed program. Run Install.cmd first.", MB_ICONINFORMATION);
    return;
  }
  if (id == k_Spec_Explorer)
  {
    if (val)
    {
      // these verbs are created by installer
      if (!Reg_Exists(L"Software\\Classes\\Directory\\shell\\BluntFileBrowser\\command", NULL)
          || !Reg_Exists(L"Software\\Classes\\Drive\\shell\\BluntFileBrowser\\command", NULL))
      {
        Msg(hwnd, L"The installation is not complete. Run Install.cmd again.", MB_ICONWARNING);
        return;
      }
      if (!Reg_Set(k_Key_WinE, NULL, GetQuotedExe()) || !Reg_Set(k_Key_WinE, L"DelegateExecute", UString())
          || !Reg_Set(k_Key_Dir, NULL, UString(BLUNT_APP_NAME)) || !Reg_Set(k_Key_Drive, NULL, UString(BLUNT_APP_NAME)))
        Msg(hwnd, L"Windows didn't allow this change.", MB_ICONERROR);
    }
    else
    {
      if (Reg_Get(k_Key_Dir, NULL).IsEqualTo_NoCase(BLUNT_APP_NAME)) Reg_Delete(k_Key_Dir, NULL);
      if (Reg_Get(k_Key_Drive, NULL).IsEqualTo_NoCase(BLUNT_APP_NAME)) Reg_Delete(k_Key_Drive, NULL);
      if (IsWinESet())
        SHDeleteKeyW(HKEY_CURRENT_USER, k_Key_WinE_Root);
    }
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
    return;
  }
  if (id == k_Spec_Startup)
  {
    if (val) Reg_Set(k_Key_Run, BLUNT_APP_NAME, GetQuotedExe());
    else Reg_Delete(k_Key_Run, BLUNT_APP_NAME);
    return;
  }
  if (id == k_Spec_ShellMenu)
  {
    if (val) Reg_Delete(k_Key_Menu, L"LegacyDisable");
    else Reg_Set(k_Key_Menu, L"LegacyDisable", UString());
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
    return;
  }
  CFmSettings st;
  st.Load();
  const bool b = (val != 0);
  switch (id)
  {
    case k_Spec_SingleClick: st.SingleClick = b; break;
    case k_Spec_FullRow: st.FullRow = b; break;
    case k_Spec_Grid: st.ShowGrid = b; break;
    case k_Spec_Dots: st.ShowDots = b; break;
    case k_Spec_RealIcons: st.ShowRealFileIcons = b; break;
  }
  st.Save();
  g_App.SetListSettings();
  g_App.RefreshAllPanels();
}


// ---------- table of settings ----------

enum { k_Row_Head, k_Row_Toggle, k_Row_Choice, k_Row_Button, k_Row_Icons, k_Row_Accent, k_Row_Info, k_Row_Folder };

enum
{
  k_Page_Overview, k_Page_Look, k_Page_Tabs, k_Page_Files, k_Page_Side, k_Page_Menu, k_Page_Keys,
  k_Page_Search, k_Page_Down, k_Page_Archives, k_Page_Safety, k_Page_Windows, k_Page_Updates, k_Page_Num
};

static const struct { const wchar_t *Name; wchar_t Glyph; } k_Pages[k_Page_Num] =
{
  { L"Overview", 0xE80F }, { L"Appearance", 0xE790 }, { L"Tabs and windows", 0xE737 }, { L"Files", 0xE8B7 },
  { L"Sidebar", 0xE90C }, { L"Right-click menu", 0xE8FD }, { L"Keyboard and mouse", 0xE765 }, { L"Search", 0xE721 },
  { L"Downloads", 0xE896 }, { L"Archives", 0xE7B8 }, { L"Safety and privacy", 0xE72E }, { L"Windows", 0xE770 }, { L"Updates and about", 0xE946 }
};

struct CSetRow
{
  Byte Page;
  Byte Kind;
  int Id;                 // setting, or command
  const wchar_t *Title;
  const wchar_t *Desc;
  const wchar_t *Names;   // "A|B|C" for choice, text of button
  const int *Vals;        // values for choice. NULL: 0, 1, 2 ...
};

static const int k_Vals_Zoom[] = { 90, 100, 110, 125, 150 };
static const int k_Vals_Max[] = { 1, 2, 3, 5, 10 };
static const int k_Vals_Conns[] = { 1, 4, 8, 16 };
static const int k_Vals_Limit[] = { 0, 1024, 5120, 10240, 25600 };

static const int k_Cmd_Options = 2000;
static const int k_Cmd_Web = 2001;
static const int k_Cmd_DefaultApps = 2002;

static const CSetRow k_Rows[] =
{
  { k_Page_Overview, k_Row_Toggle, k_Spec_Explorer, L"Replace File Explorer", L"Folders, drives and Win+E open in BluntFileBrowser", NULL, NULL },
  { k_Page_Overview, k_Row_Toggle, k_Set_Transparent, L"Glass window", L"See what is behind the window, blurred", NULL, NULL },
  { k_Page_Overview, k_Row_Toggle, k_Set_Scan, L"Scan transferred files", L"Your antivirus checks files after you copy, move or extract them", NULL, NULL },
  { k_Page_Overview, k_Row_Toggle, k_Set_AutoUpdate, L"Look for updates", L"Once a day. Nothing is installed without your click", NULL, NULL },
  { k_Page_Overview, k_Row_Button, IDM_BLUNT_DOWNLOADS, L"Download manager", L"Files, magnet links and torrents", L"Open", NULL },
  { k_Page_Overview, k_Row_Button, IDM_BLUNT_TREE, L"BluntTree", L"See what takes up the space on a drive", L"Open", NULL },

  { k_Page_Look, k_Row_Icons, k_Set_AppIcon, L"App icon", L"For the window, the taskbar and your shortcuts", NULL, NULL },
  { k_Page_Look, k_Row_Accent, k_Set_Accent, L"Accent color", NULL, NULL, NULL },
  { k_Page_Look, k_Row_Toggle, k_Set_Transparent, L"Glass window", L"See what is behind the window, blurred", NULL, NULL },
  { k_Page_Look, k_Row_Choice, k_Set_Glass, L"Strength of the glass", L"Darker glass is easier to read over bright pictures", L"Very clear|Clear|Medium|Dark", NULL },
  { k_Page_Look, k_Row_Choice, k_Set_Zoom, L"Size of text and buttons", NULL, L"90%|100%|110%|125%|150%", k_Vals_Zoom },
  { k_Page_Look, k_Row_Choice, k_Set_IconSize, L"Large icons", L"The size for the view with large icons", L"32 px|48 px", NULL },

  { k_Page_Tabs, k_Row_Toggle, k_Set_RestoreTabs, L"Open my last tabs at start", NULL, NULL, NULL },
  { k_Page_Tabs, k_Row_Choice, k_Set_NewTab, L"A new tab opens", NULL, L"Home|Downloads|The same folder", NULL },
  { k_Page_Tabs, k_Row_Choice, k_Set_LastTab, L"When I close the last tab", NULL, L"Close the window|Open Home", NULL },

  { k_Page_Files, k_Row_Toggle, k_Set_SizeUnits, L"Sizes as KB, MB and GB", L"Off: the exact number of bytes", NULL, NULL },
  { k_Page_Files, k_Row_Choice, k_Set_Clock24, L"Time", NULL, L"2:05 PM|14:05", NULL },
  { k_Page_Files, k_Row_Toggle, k_Set_NewestFirst, L"Newest files first in Downloads", L"Other folders keep their own order", NULL, NULL },
  { k_Page_Files, k_Row_Toggle, k_Set_NewestMark, L"Highlight the newest download", L"The last file gets a color and a NEWEST label", NULL, NULL },
  { k_Page_Files, k_Row_Toggle, k_Set_ShowHidden, L"Show hidden files", L"Ctrl+H", NULL, NULL },
  { k_Page_Files, k_Row_Toggle, k_Set_TagDots, L"Show color tags in the list", NULL, NULL, NULL },
  { k_Page_Files, k_Row_Toggle, k_Spec_RealIcons, L"Show the real icons of files", NULL, NULL, NULL },
  { k_Page_Files, k_Row_Toggle, k_Spec_FullRow, L"Select the full row", NULL, NULL, NULL },
  { k_Page_Files, k_Row_Toggle, k_Spec_Grid, L"Show grid lines", NULL, NULL, NULL },
  { k_Page_Files, k_Row_Toggle, k_Spec_Dots, L"Show \"..\" item", L"It opens the parent folder", NULL, NULL },

  { k_Page_Side, k_Row_Toggle, k_Set_DriveBars, L"Space bars for drives", NULL, NULL, NULL },
  { k_Page_Side, k_Row_Toggle, k_Set_SideRecent, L"Recent folders", L"From File Explorer's Quick access", NULL, NULL },
  { k_Page_Side, k_Row_Toggle, k_Set_SideCloud, L"Cloud and Linux", L"OneDrive, Google Drive, Dropbox and WSL, if you have them", NULL, NULL },
  { k_Page_Side, k_Row_Toggle, k_Set_SideNetwork, L"Network", NULL, NULL, NULL },
  { k_Page_Side, k_Row_Toggle, k_Set_SideTags, L"Tags", NULL, NULL, NULL },
  { k_Page_Side, k_Row_Toggle, k_Set_SideTools, L"Download manager and BluntTree", NULL, NULL, NULL },
  { k_Page_Side, k_Row_Info, 0, L"Width", L"Drag the right edge of the sidebar. A double click returns the normal width", NULL, NULL },

  { k_Page_Menu, k_Row_Toggle, k_Set_CtxCompress, L"Compress", NULL, NULL, NULL },
  { k_Page_Menu, k_Row_Toggle, k_Set_CtxExtract, L"Extract", NULL, NULL, NULL },
  { k_Page_Menu, k_Row_Toggle, k_Set_CtxCopyMove, L"Copy to and Move to", NULL, NULL, NULL },
  { k_Page_Menu, k_Row_Toggle, k_Set_CtxCopyPath, L"Copy as path", NULL, NULL, NULL },
  { k_Page_Menu, k_Row_Toggle, k_Set_CtxScan, L"Scan with your antivirus", NULL, NULL, NULL },
  { k_Page_Menu, k_Row_Toggle, k_Set_CtxTerminal, L"Open terminal here", NULL, NULL, NULL },
  { k_Page_Menu, k_Row_Toggle, k_Set_CtxTags, L"Tags", NULL, NULL, NULL },

  { k_Page_Keys, k_Row_Toggle, k_Spec_SingleClick, L"Open items with a single click", NULL, NULL, NULL },
  { k_Page_Keys, k_Row_Toggle, k_Set_MiddleClick, L"Middle click opens a folder in a new tab", NULL, NULL, NULL },
  { k_Page_Keys, k_Row_Info, 0, L"Ctrl+T, Ctrl+W, Ctrl+Shift+T", L"New tab, close tab, reopen closed tab", NULL, NULL },
  { k_Page_Keys, k_Row_Info, 0, L"Ctrl+1, 2, 3, 4", L"Large icons, small icons, list, details", NULL, NULL },
  { k_Page_Keys, k_Row_Info, 0, L"Ctrl+F", L"Search in the current folder", NULL, NULL },
  { k_Page_Keys, k_Row_Info, 0, L"Ctrl+J", L"Download manager", NULL, NULL },
  { k_Page_Keys, k_Row_Info, 0, L"Ctrl+H", L"Show or hide hidden files", NULL, NULL },
  { k_Page_Keys, k_Row_Info, 0, L"F2, F5, F6, F9", L"Rename, copy to, move to, two panels", NULL, NULL },

  { k_Page_Search, k_Row_Toggle, k_Set_SearchHidden, L"Search hidden files too", NULL, NULL, NULL },
  { k_Page_Search, k_Row_Toggle, k_Set_SearchFolders, L"Show folders in the results", NULL, NULL, NULL },

  { k_Page_Down, k_Row_Folder, 0, L"Folder for downloads", NULL, L"Change...", NULL },
  { k_Page_Down, k_Row_Choice, k_Set_DlMax, L"Downloads at the same time", NULL, L"1|2|3|5|10", k_Vals_Max },
  { k_Page_Down, k_Row_Choice, k_Set_DlConns, L"Connections for one file", L"More can be faster, but some sites allow only a few", L"1|4|8|16", k_Vals_Conns },
  { k_Page_Down, k_Row_Choice, k_Set_DlLimit, L"Speed limit", NULL, L"None|1 MB/s|5 MB/s|10 MB/s|25 MB/s", k_Vals_Limit },
  { k_Page_Down, k_Row_Toggle, k_Set_DlSlow, L"Slow mode", L"At most 256 KB/s, so others can use the internet", NULL, NULL },
  { k_Page_Down, k_Row_Toggle, k_Set_DlScan, L"Scan finished downloads", L"With your antivirus", NULL, NULL },
  { k_Page_Down, k_Row_Info, 0, L"Torrents", L"Parts of a torrent are sent to other people while it downloads. It stops when the download is finished", NULL, NULL },

  { k_Page_Archives, k_Row_Button, k_Cmd_Options, L"More options for archives and the editor", L"File types, folders for temporary files, viewer, memory", L"Open", NULL },

  { k_Page_Safety, k_Row_Toggle, k_Set_Scan, L"Scan transferred files", L"Your antivirus checks files after you copy, move or extract them", NULL, NULL },
  { k_Page_Safety, k_Row_Toggle, k_Set_KeepHistory, L"Keep the list of recent operations", L"It stays on this computer", NULL, NULL },
  { k_Page_Safety, k_Row_Button, IDM_BLUNT_HISTORY, L"Recent operations", L"See the list or clear it", L"Open", NULL },

  { k_Page_Windows, k_Row_Toggle, k_Spec_Explorer, L"Replace File Explorer", L"Folders, drives and Win+E open in BluntFileBrowser", NULL, NULL },
  { k_Page_Windows, k_Row_Toggle, k_Spec_Startup, L"Start with Windows", L"A window opens after you sign in", NULL, NULL },
  { k_Page_Windows, k_Row_Toggle, k_Spec_ShellMenu, L"\"Compress to .bzip\" in File Explorer", L"The command in the right-click menu of files and folders", NULL, NULL },
  { k_Page_Windows, k_Row_Button, k_Cmd_DefaultApps, L"Default programs for archives", L"Windows Settings: choose what opens .zip, .rar and .7z", L"Open", NULL },

  { k_Page_Updates, k_Row_Info, 0, BLUNT_APP_NAME, NULL, NULL, NULL }, // the version is shown there
  { k_Page_Updates, k_Row_Toggle, k_Set_AutoUpdate, L"Look for updates", L"Once a day. Nothing is installed without your click", NULL, NULL },
  { k_Page_Updates, k_Row_Button, IDM_BLUNT_UPDATE, L"Check for updates now", NULL, L"Check", NULL },
  { k_Page_Updates, k_Row_Button, k_Cmd_Web, L"Website", L"Source code, help and release notes", L"Open", NULL },
  { k_Page_Updates, k_Row_Info, 0, L"Made with", L"7-Zip by Igor Pavlov (archives) and aria2 by Tatsuhiro Tsujikawa (downloads)", NULL, NULL }
};


// ---------- window ----------

enum { k_Hit_None, k_Hit_Page, k_Hit_Row, k_Hit_Choice, k_Hit_Icon, k_Hit_Accent };

static HWND g_SetWnd, g_SetSearch;
static CRecordVector<CHit> g_SetHits;
static CScroll g_SetScroll;
static int g_Page, g_SetHotKind, g_SetHotIndex;
static UString g_SetFilter;
static HICON g_Icons[k_AppIcon_Num];

static const COLORREF k_Accents[] =
{
  RGB(76, 194, 255), RGB(64, 224, 170), RGB(255, 110, 110), RGB(255, 166, 77), RGB(186, 130, 255), RGB(255, 120, 190), RGB(220, 220, 220)
};

static bool IsHot(int kind, int index) { return g_SetHotKind == kind && g_SetHotIndex == index; }

static bool Row_IsVisible(const CSetRow &row)
{
  if (g_SetFilter.IsEmpty())
    return row.Page == g_Page;
  // the settings of overview page are also in other pages
  if (row.Page == k_Page_Overview)
    return false;
  return StrStrIW(row.Title, g_SetFilter) || (row.Desc && StrStrIW(row.Desc, g_SetFilter))
      || (row.Names && StrStrIW(row.Names, g_SetFilter)) || StrStrIW(k_Pages[row.Page].Name, g_SetFilter);
}

static void AddClipped(const RECT &r, const RECT &clip, int kind, int index)
{
  RECT r2;
  if (IntersectRect(&r2, &r, &clip))
    Hit_Add(g_SetHits, r2, kind, index);
}

static void PaintToggle(HDC dc, int x, int y, bool on)
{
  const RECT r = MakeRect(x, y, S(42), S(22));
  RoundR(dc, r, S(22), on ? k_Clr_Accent : k_Clr_Window, on ? k_Clr_Accent : k_Clr_TextDim);
  const int d = S(14);
  const RECT k = MakeRect(on ? r.right - d - S(4) : r.left + S(4), y + S(4), d, d);
  RoundR(dc, k, d, on ? RGB(0, 0, 0) : k_Clr_TextDim, on ? RGB(0, 0, 0) : k_Clr_TextDim);
}

static void Set_Paint(HWND hwnd)
{
  CPaintBuf p(hwnd);
  const HDC dc = p.dc;
  g_SetHits.Clear();
  FillR(dc, p.rc, k_Clr_Window);
  const int left = S(220);
  RoundR(dc, MakeRect(S(12), S(14), left - S(24), S(32)), S(8), k_Clr_Content, k_Clr_Border);
  for (int i = 0; i < k_Page_Num; i++)
  {
    const RECT r = MakeRect(S(8), S(58) + i * S(36), left - S(16), S(34));
    const bool sel = (g_SetFilter.IsEmpty() && i == g_Page);
    if (sel || IsHot(k_Hit_Page, i))
      RoundR(dc, r, S(8), sel ? k_Clr_Active : k_Clr_Hover, sel ? k_Clr_Active : k_Clr_Hover);
    Glyph(dc, MakeRect(r.left + S(6), r.top, S(26), S(34)), k_Pages[i].Glyph, sel ? k_Clr_Accent : k_Clr_TextDim, g_FontIconSmall);
    Text(dc, g_Font, k_Clr_Text, MakeRect(r.left + S(38), r.top, r.right - r.left - S(40), S(34)), k_Pages[i].Name, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
    Hit_Add(g_SetHits, r, k_Hit_Page, i);
  }

  const RECT area = { left, 0, p.rc.right, p.rc.bottom };
  FillR(dc, area, k_Clr_Content);
  const int x = left + S(24), w = p.rc.right - x - S(28);
  int y = S(16) - g_SetScroll.Pos;
  const int saved = SaveDC(dc);
  IntersectClipRect(dc, area.left, area.top, area.right, area.bottom);
  Text(dc, g_FontTitle, k_Clr_Text, MakeRect(x, y, w, S(36)), g_SetFilter.IsEmpty() ? k_Pages[g_Page].Name : L"Search results", DT_LEFT | DT_VCENTER);
  y += S(48);
  bool found = false;
  for (unsigned i = 0; i < Z7_ARRAY_SIZE(k_Rows); i++)
  {
    const CSetRow &row = k_Rows[i];
    if (!Row_IsVisible(row))
      continue;
    found = true;
    UString desc (row.Desc ? row.Desc : L"");
    if (!g_SetFilter.IsEmpty() && desc.IsEmpty())
      desc = k_Pages[row.Page].Name;
    if (row.Kind == k_Row_Folder)
      desc = Down_GetFolder();
    if (row.Page == k_Page_Updates && row.Kind == k_Row_Info && !row.Desc)
    {
      desc = L"Version ";
      desc += BLUNT_VERSION;
    }
    const int h = S(row.Kind == k_Row_Icons ? 128 : 60);
    const RECT r = MakeRect(x, y, w, h);
    y += h + S(6);
    if (r.bottom <= area.top || r.top >= area.bottom)
      continue;
    const bool clickable = (row.Kind == k_Row_Toggle || row.Kind == k_Row_Button || row.Kind == k_Row_Folder);
    RoundR(dc, r, S(8), (clickable && IsHot(k_Hit_Row, (int)i)) ? k_Clr_Hover : k_Clr_Card, k_Clr_Border);
    if (clickable)
      AddClipped(r, area, k_Hit_Row, (int)i);

    int right = r.right - S(16); // the left side of control
    const int cy = r.top + S(30);
    if (row.Kind == k_Row_Toggle)
    {
      right -= S(42);
      const bool on = (Val_Get(row.Id) != 0);
      PaintToggle(dc, right, cy - S(11), on);
      if (on)
        p.AddSolid(MakeRect(right, cy - S(11), S(42), S(22)), S(22), &area);
    }
    else if (row.Kind == k_Row_Button || row.Kind == k_Row_Folder)
    {
      const int bw = TextWidth(dc, g_Font, row.Names) + S(28);
      right -= bw;
      const RECT rb = MakeRect(right, cy - S(15), bw, S(30));
      RoundR(dc, rb, S(8), k_Clr_Active, k_Clr_Border);
      Text(dc, g_Font, k_Clr_Text, rb, row.Names, DT_CENTER | DT_VCENTER);
    }
    else if (row.Kind == k_Row_Choice)
    {
      UStringVector names;
      {
        UString s;
        for (const wchar_t *c = row.Names;; c++)
        {
          if (*c && *c != L'|') { s += *c; continue; }
          names.Add(s);
          s.Empty();
          if (!*c) break;
        }
      }
      const int cur = Val_Get(row.Id);
      for (unsigned k = names.Size(); k != 0;)
      {
        k--;
        const int bw = TextWidth(dc, g_Font, names[k]) + S(20);
        right -= bw;
        const RECT rb = MakeRect(right, cy - S(15), bw, S(30));
        const bool sel = ((row.Vals ? row.Vals[k] : (int)k) == cur);
        const int hit = (int)(i * 16 + k);
        if (sel || IsHot(k_Hit_Choice, hit))
          RoundR(dc, rb, S(8), sel ? k_Clr_Accent : k_Clr_Active, sel ? k_Clr_Accent : k_Clr_Active);
        if (sel)
          p.AddSolid(rb, S(8), &area);
        Text(dc, g_Font, sel ? RGB(0, 0, 0) : k_Clr_Text, rb, names[k], DT_CENTER | DT_VCENTER);
        AddClipped(rb, area, k_Hit_Choice, hit);
        right -= S(2);
      }
    }
    else if (row.Kind == k_Row_Accent)
    {
      for (unsigned k = Z7_ARRAY_SIZE(k_Accents); k != 0;)
      {
        k--;
        right -= S(34);
        const RECT rb = MakeRect(right, cy - S(13), S(26), S(26));
        const bool sel = (Val_Get(row.Id) == (int)k);
        if (sel)
          RoundR(dc, MakeRect(rb.left - S(3), rb.top - S(3), S(32), S(32)), S(32), k_Clr_Card, k_Clr_Text);
        RoundR(dc, rb, S(26), k_Accents[k], IsHot(k_Hit_Accent, (int)k) ? k_Clr_Text : k_Accents[k]);
        p.AddSolid(rb, S(26), &area);
        AddClipped(rb, area, k_Hit_Accent, (int)k);
      }
    }
    else if (row.Kind == k_Row_Icons)
    {
      const int cur = Val_Get(row.Id);
      int ix = r.left + S(12);
      for (int k = 0; k <= k_AppIcon_Num; k++)
      {
        const bool custom = (k == k_AppIcon_Num);
        const RECT rb = MakeRect(ix, r.top + S(60), S(58), S(58));
        const bool sel = (cur == (custom ? k_AppIcon_Custom : k));
        RoundR(dc, rb, S(10), IsHot(k_Hit_Icon, k) ? k_Clr_Active : k_Clr_Window, sel ? k_Clr_Accent : k_Clr_Border);
        if (sel)
          FillR(dc, MakeRect(rb.left + S(14), rb.bottom - S(4), S(30), S(2)), k_Clr_Accent);
        if (custom)
          Glyph(dc, rb, 0xE710, k_Clr_Text);
        else
        {
          if (!g_Icons[k])
            g_Icons[k] = Icon_Load(k, S(42));
          DrawIconEx(dc, rb.left + S(8), rb.top + S(7), g_Icons[k], S(42), S(42), 0, NULL, DI_NORMAL);
        }
        AddClipped(rb, area, k_Hit_Icon, k);
        ix += S(66);
      }
    }
    const int tw = right - r.left - S(30);
    if (desc.IsEmpty())
      Text(dc, g_Font, k_Clr_Text, MakeRect(r.left + S(16), r.top, tw, S(60)), row.Title, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
    else
    {
      Text(dc, g_Font, k_Clr_Text, MakeRect(r.left + S(16), r.top + S(9), tw, S(22)), row.Title, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
      Text(dc, g_FontSmall, k_Clr_TextDim, MakeRect(r.left + S(16), r.top + S(31), tw, S(20)), desc, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
    }
  }
  if (!found)
    Text(dc, g_Font, k_Clr_TextDim, MakeRect(x, y, w, S(30)), L"No setting has these words.", DT_LEFT | DT_VCENTER);
  const int pos = g_SetScroll.Pos;
  g_SetScroll.Set(area, y + g_SetScroll.Pos + S(12));
  if (pos != g_SetScroll.Pos)
    InvalidateRect(hwnd, NULL, FALSE);
  g_SetScroll.Draw(dc);
  RestoreDC(dc, saved);
}

static void Row_Click(HWND hwnd, const CSetRow &row)
{
  if (row.Kind == k_Row_Toggle)
    Val_Put(hwnd, row.Id, !Val_Get(row.Id));
  else if (row.Kind == k_Row_Folder)
  {
    UString res;
    if (MyBrowseForFolder(hwnd, L"Folder for downloads", Down_GetFolder(), res) && !res.IsEmpty())
    {
      Set_PutStr(L"DlFolder", res);
      Down_ApplySettings();
    }
  }
  else if (row.Kind == k_Row_Button)
  {
    if (row.Id == k_Cmd_Options)
      OptionsDialog(g_Main, g_hInstance);
    else if (row.Id == k_Cmd_Web)
      ShellExecuteW(hwnd, L"open", L"https://github.com/B1untman420/BluntFileBrowser", NULL, NULL, SW_SHOWNORMAL);
    else if (row.Id == k_Cmd_DefaultApps)
      ShellExecuteW(hwnd, L"open", L"ms-settings:defaultapps", NULL, NULL, SW_SHOWNORMAL);
    else
      Chrome_OnCommand((unsigned)row.Id);
  }
}

static void Set_Click(HWND hwnd, int kind, int index)
{
  if (kind == k_Hit_Page)
  {
    g_Page = index;
    g_SetScroll.Pos = 0;
    SetWindowTextW(g_SetSearch, L"");
  }
  else if (kind == k_Hit_Row)
    Row_Click(hwnd, k_Rows[index]);
  else if (kind == k_Hit_Choice)
  {
    const CSetRow &row = k_Rows[index / 16];
    Val_Put(hwnd, row.Id, row.Vals ? row.Vals[index % 16] : index % 16);
  }
  else if (kind == k_Hit_Accent)
    Val_Put(hwnd, k_Set_Accent, index);
  else if (kind == k_Hit_Icon)
  {
    if (index < k_AppIcon_Num)
      Val_Put(hwnd, k_Set_AppIcon, index);
    else if (Icon_Choose(hwnd))
      Val_Put(hwnd, k_Set_AppIcon, k_AppIcon_Custom);
  }
  InvalidateRect(hwnd, NULL, FALSE);
}

static LRESULT CALLBACK SetSearch_Proc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR)
{
  if (message == WM_KEYDOWN && wParam == VK_ESCAPE)
  {
    if (GetWindowTextLengthW(hwnd) != 0)
      SetWindowTextW(hwnd, L"");
    else
      PostMessageW(g_SetWnd, WM_CLOSE, 0, 0);
    return 0;
  }
  if (message == WM_MOUSEWHEEL)
    return SendMessageW(g_SetWnd, message, wParam, lParam);
  if (message == WM_CHAR && (wParam == 27 || wParam == 13))
    return 0;
  return DefSubclassProc(hwnd, message, wParam, lParam);
}

static void Set_Layout()
{
  SendMessageW(g_SetSearch, WM_SETFONT, (WPARAM)g_Font, TRUE); // the size of text can be changed
  MoveWindow(g_SetSearch, S(22), S(21), S(176), S(19), TRUE);
}

static LRESULT CALLBACK Set_WndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
  const POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
  int kind, index;
  switch (message)
  {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: Set_Paint(hwnd); return 0;
    case WM_CLOSE: ShowWindow(hwnd, SW_HIDE); return 0;
    case WM_ACTIVATE:
    case WM_SIZE:
      InvalidateRect(hwnd, NULL, FALSE);
      break;
    case WM_GETMINMAXINFO:
      ((MINMAXINFO *)lParam)->ptMinTrackSize.x = S(820);
      ((MINMAXINFO *)lParam)->ptMinTrackSize.y = S(580);
      return 0;
    case WM_CTLCOLOREDIT:
      SetTextColor((HDC)wParam, k_Clr_Text);
      SetBkColor((HDC)wParam, k_Clr_Content);
      return (LRESULT)g_Brush_Content;
    case WM_COMMAND:
      if (HIWORD(wParam) == EN_CHANGE)
      {
        const int len = GetWindowTextLengthW(g_SetSearch);
        GetWindowTextW(g_SetSearch, g_SetFilter.GetBuf((unsigned)len + 1), len + 1);
        g_SetFilter.ReleaseBuf_CalcLen((unsigned)len + 1);
        g_SetFilter.Trim();
        g_SetScroll.Pos = 0;
        InvalidateRect(hwnd, NULL, FALSE);
      }
      return 0;
    case WM_KEYDOWN:
      if (wParam == VK_ESCAPE)
        PostMessageW(hwnd, WM_CLOSE, 0, 0);
      else if (wParam == VK_UP || wParam == VK_DOWN)
      {
        const int i = g_Page + (wParam == VK_DOWN ? 1 : -1);
        if (i >= 0 && i < k_Page_Num)
          Set_Click(hwnd, k_Hit_Page, i);
      }
      return 0;
    case WM_MOUSEWHEEL:
      g_SetScroll.Wheel(GET_WHEEL_DELTA_WPARAM(wParam));
      InvalidateRect(hwnd, NULL, FALSE);
      return 0;
    case WM_MOUSEMOVE:
      if (g_SetScroll.Move(pt))
      {
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
      }
      FindHit(g_SetHits, pt, kind, index);
      if (kind != g_SetHotKind || index != g_SetHotIndex)
      {
        g_SetHotKind = kind;
        g_SetHotIndex = index;
        InvalidateRect(hwnd, NULL, FALSE);
        TRACKMOUSEEVENT t = { sizeof(t), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&t);
      }
      return 0;
    case WM_MOUSELEAVE:
      g_SetHotKind = g_SetHotIndex = 0;
      InvalidateRect(hwnd, NULL, FALSE);
      return 0;
    case WM_LBUTTONDOWN:
      SetFocus(hwnd);
      g_SetScroll.Down(hwnd, pt);
      return 0;
    case WM_LBUTTONUP:
      if (g_SetScroll.Up())
        return 0;
      FindHit(g_SetHits, pt, kind, index);
      Set_Click(hwnd, kind, index);
      Set_Layout();
      return 0;
  }
  return DefWindowProcW(hwnd, message, wParam, lParam);
}

void SettingsWnd_Show()
{
  if (!g_SetWnd)
  {
    g_SetWnd = Win_Create(BLUNT_APP_NAME L"::Settings", Set_WndProc, L"Settings", 920, 660);
    if (!g_SetWnd)
      return;
    g_SetSearch = Win_AddEdit(g_SetWnd, 1, L"Search settings");
    SetWindowSubclass(g_SetSearch, SetSearch_Proc, 1, 0);
  }
  Set_Layout();
  Win_Show(g_SetWnd);
  SetFocus(g_SetWnd);
}

}
