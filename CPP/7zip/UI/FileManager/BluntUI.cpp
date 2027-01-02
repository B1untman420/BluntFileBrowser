// BluntUI.cpp
// BluntFileBrowser: dark window chrome, tabs, sidebar, Status Center.

#include "StdAfx.h"

#ifdef _MSC_VER
#pragma warning(disable : 5220 4365 4514 4571 4625 4626 4710 4711 4820 5026 5027 5039 5045 4061 4062 4191 4774 4668 4355)
#endif

#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <dbt.h>
#include <uxtheme.h>
#include <dwmapi.h>
#include <stdio.h>

#include "../../../Common/StringConvert.h"
#include "../../../Common/UTFConvert.h"
#include "../../../Common/Wildcard.h"

#include "../../../Windows/FileName.h"
#include "../../../Windows/Clipboard.h"
#include "../../../Windows/Menu.h"

#include "../Common/CompressCall.h"

#include "App.h"
#include "BrowseDialog.h"
#include "ComboDialog.h"
#include "BluntDownload.h"
#include "BluntDraw.h"
#include "BluntExtract.h"
#include "BluntScan.h"
#include "BluntTags.h"
#include "BluntTime.h"
#include "BluntUI.h"
#include "BluntUpdate.h"
#include "BluntVersion.h"
#include "MyLoadMenu.h"
#include "ProgressDialog2Res.h"
#include "resource.h"

using namespace NWindows;

extern HINSTANCE g_hInstance;
UString RootFolder_GetName_Computer(int &iconIndex);
UString RootFolder_GetName_Network(int &iconIndex);
void OptionsDialog(HWND hwndOwner, HINSTANCE hInstance);

namespace NBlunt {

// ---------- glyphs of "Segoe MDL2 Assets" font ----------

static const wchar_t k_Gl_Back = 0xE72B;
static const wchar_t k_Gl_Forward = 0xE72A;
static const wchar_t k_Gl_Up = 0xE74A;
static const wchar_t k_Gl_Refresh = 0xE72C;
static const wchar_t k_Gl_Home = 0xE80F;
static const wchar_t k_Gl_Add = 0xE710;
static const wchar_t k_Gl_Close = 0xE711;
static const wchar_t k_Gl_More = 0xE712;
static const wchar_t k_Gl_WinMin = 0xE921;
static const wchar_t k_Gl_WinMax = 0xE922;
static const wchar_t k_Gl_WinRestore = 0xE923;
static const wchar_t k_Gl_WinClose = 0xE8BB;
static const wchar_t k_Gl_Settings = 0xE713;
static const wchar_t k_Gl_Cut = 0xE8C6;
static const wchar_t k_Gl_Copy = 0xE8C8;
static const wchar_t k_Gl_Paste = 0xE77F;
static const wchar_t k_Gl_Rename = 0xE8AC;
static const wchar_t k_Gl_Delete = 0xE74D;
static const wchar_t k_Gl_Info = 0xE946;
static const wchar_t k_Gl_Pause = 0xE769;
static const wchar_t k_Gl_Play = 0xE768;
static const wchar_t k_Gl_Check = 0xE73E;
static const wchar_t k_Gl_Warning = 0xE7BA;
static const wchar_t k_Gl_Shield = 0xE83D;
static const wchar_t k_Gl_Sync = 0xE895;
static const wchar_t k_Gl_Chevron = 0xE76C;
static const wchar_t k_Gl_ChevronDown = 0xE70D;
static const wchar_t k_Gl_Folder = 0xE8B7;
static const wchar_t k_Gl_Error = 0xEA39;
static const wchar_t k_Gl_Search = 0xE721;
static const wchar_t k_Gl_Network = 0xE968;
static const wchar_t k_Gl_Tag = 0xE8EC;
static const wchar_t k_Gl_Cloud = 0xE753;
static const wchar_t k_Gl_Linux = 0xE756;
static const wchar_t k_Gl_Download = 0xE896;
static const wchar_t k_Gl_Tree = 0xE9F9;
static const wchar_t k_Gl_View = 0xE8A9;

// ---------- sizes for 96 DPI ----------

static const int k_Cap_H = 32;     // title bar that is painted by us
static const int k_TabBar_H = 38;
static const int k_Nav_H = 44;
static const int k_Side_W_Default = 216;
static const int k_Side_W_Min = 130;
static const int k_Side_W_Max = 480;
static int g_SideW = k_Side_W_Default; // the user can change it with mouse
static const int k_Cmd_H = 42;
static const int k_Status_H = 28;
static const int k_Center_W = 348;

static const UINT_PTR k_Timer_Drives = 0xB101;
static const UINT_PTR k_Timer_Search = 0xB102;
static const UINT_PTR k_Timer_Update = 0xB103;
static const UINT k_Msg_SearchKey = WM_APP + 0x217; // wParam : virtual key
static const UINT k_Msg_AddrCommit = WM_APP + 0x213;
static const UINT k_Msg_Import = WM_APP + 0x214; // lParam : (CImportResult *)

HWND g_Main;
static HWND g_AddrEdit;
static HWND g_SearchEdit;
static WNDPROC g_SearchEdit_OrigProc;
static bool g_Search_IgnoreChange;
static bool g_ShellMode; // there is no main window. The program was called from menu of File Explorer
static HWND g_Center;
static WNDPROC g_AddrEdit_OrigProc;
static bool g_AddrEdit_Visible;
static int g_Dpi = 96; // it includes the size that was selected by user
HFONT g_Font, g_FontBold, g_FontSmall, g_FontIcon, g_FontIconSmall, g_FontTitle;
HBRUSH g_Brush_Content;
static HIMAGELIST g_SysImageList;
static int g_Icon_Folder = -1;

int S(int v) { return MulDiv(v, g_Dpi, 96); }


// ---------- settings in registry ----------

static const wchar_t * const k_RegPath = L"Software\\" BLUNT_APP_NAME;

static bool g_ScanEnabled = true;
static bool g_Transparent = true;
static bool g_ShowHidden = true;
static bool g_RestoreTabs = true;
static bool g_AutoUpdate = true;
static UStringVector g_Pins;

static UString g_Collapsed; // keys of closed sections of sidebar

// ---------- table of settings ----------

COLORREF g_Clr_Accent = RGB(76, 194, 255);

static bool * const k_BoolSettings[] = { &g_ScanEnabled, &g_Transparent, &g_ShowHidden, &g_RestoreTabs, &g_AutoUpdate };

struct CSetInfo
{
  const wchar_t *Name;
  int Def;
};

// the order is as in enum in BluntDraw.h
static const CSetInfo k_SetInfo[k_Set_NumItems] =
{
  { L"ScanTransfers", 1 }, { L"Transparent", 1 }, { L"ShowHidden", 1 }, { L"RestoreTabs", 1 }, { L"AutoUpdate", 1 },
  { L"Glass", 1 }, { L"Accent", 0 }, { L"AppIcon", 2 }, { L"NewTab", 0 }, { L"LastTab", 0 }, { L"MiddleClick", 1 },
  { L"SideRecent", 1 }, { L"SideCloud", 1 }, { L"SideNetwork", 1 }, { L"SideTags", 1 }, { L"SideTools", 1 },
  { L"DriveBars", 1 }, { L"TagDots", 1 }, { L"SizeUnits", 1 }, { L"IconSize", 0 }, { L"Zoom", 100 },
  { L"NewestFirst", 1 }, { L"NewestMark", 1 },
  { L"CtxCompress", 1 }, { L"CtxExtract", 1 }, { L"CtxCopyMove", 1 }, { L"CtxCopyPath", 1 }, { L"CtxScan", 1 },
  { L"CtxTerminal", 1 }, { L"CtxTags", 1 },
  { L"SearchHidden", 1 }, { L"SearchFolders", 1 }, { L"KeepHistory", 1 },
  { L"Clock24", 0 }, { L"DlMax", 3 }, { L"DlConns", 8 }, { L"DlLimit", 0 }, { L"DlSlow", 0 }, { L"DlScan", 1 }
};

static int g_SetVals[k_Set_NumItems];

static const COLORREF k_AccentColors[] =
{
  RGB(76, 194, 255), RGB(64, 224, 170), RGB(255, 110, 110), RGB(255, 166, 77), RGB(186, 130, 255), RGB(255, 120, 190), RGB(220, 220, 220)
};

static const wchar_t * const k_RegPath2 = L"Software\\" BLUNT_APP_NAME;

int Set_Get(unsigned id)
{
  return id < Z7_ARRAY_SIZE(k_BoolSettings) ? (*k_BoolSettings[id] ? 1 : 0) : g_SetVals[id];
}

static void Set_ApplyAccent()
{
  const unsigned i = (unsigned)g_SetVals[k_Set_Accent];
  g_Clr_Accent = k_AccentColors[i < Z7_ARRAY_SIZE(k_AccentColors) ? i : 0];
}

void Set_Put(unsigned id, int val)
{
  if (id < Z7_ARRAY_SIZE(k_BoolSettings))
    *k_BoolSettings[id] = (val != 0);
  else
    g_SetVals[id] = val;
  HKEY key;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, k_RegPath2, 0, NULL, 0, KEY_WRITE, NULL, &key, NULL) != ERROR_SUCCESS)
    return;
  const DWORD v = (DWORD)val;
  RegSetValueExW(key, k_SetInfo[id].Name, 0, REG_DWORD, (const BYTE *)&v, sizeof(v));
  RegCloseKey(key);
}

static void Set_LoadAll()
{
  for (unsigned i = 0; i < k_Set_NumItems; i++)
  {
    DWORD v = 0, size = sizeof(v);
    const bool ok = RegGetValueW(HKEY_CURRENT_USER, k_RegPath2, k_SetInfo[i].Name, RRF_RT_REG_DWORD, NULL, &v, &size) == ERROR_SUCCESS;
    g_SetVals[i] = ok ? (int)v : k_SetInfo[i].Def;
  }
  if (g_SetVals[k_Set_Zoom] < 80 || g_SetVals[k_Set_Zoom] > 200)
    g_SetVals[k_Set_Zoom] = 100;
  Set_ApplyAccent();
}

UString Set_GetStr(const wchar_t *name)
{
  UString s;
  DWORD size = 0;
  if (RegGetValueW(HKEY_CURRENT_USER, k_RegPath2, name, RRF_RT_REG_SZ, NULL, NULL, &size) == ERROR_SUCCESS
      && size != 0 && size < (1 << 16))
  {
    wchar_t *buf = new wchar_t[size / 2 + 2];
    buf[0] = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, k_RegPath2, name, RRF_RT_REG_SZ, NULL, buf, &size) == ERROR_SUCCESS)
      s = buf;
    delete []buf;
  }
  return s;
}

void Set_PutStr(const wchar_t *name, const UString &val)
{
  HKEY key;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, k_RegPath2, 0, NULL, 0, KEY_WRITE, NULL, &key, NULL) != ERROR_SUCCESS)
    return;
  RegSetValueExW(key, name, 0, REG_SZ, (const BYTE *)val.Ptr(), (DWORD)((val.Len() + 1) * sizeof(wchar_t)));
  RegCloseKey(key);
}

static UStringVector g_HiddenPins; // pins of File Explorer that were removed from sidebar by user

static void Settings_LoadList(HKEY key, const wchar_t *name, UStringVector &list)
{
  DWORD size = 0, type = 0;
  if (RegQueryValueExW(key, name, NULL, &type, NULL, &size) == ERROR_SUCCESS
      && type == REG_MULTI_SZ && size >= sizeof(wchar_t) && size < (1 << 20))
  {
    const unsigned num = size / sizeof(wchar_t);
    wchar_t *buf = new wchar_t[num + 2];
    if (RegQueryValueExW(key, name, NULL, &type, (LPBYTE)buf, &size) == ERROR_SUCCESS)
    {
      buf[num] = 0;
      buf[num + 1] = 0;
      for (const wchar_t *p = buf; *p != 0; p += wcslen(p) + 1)
        list.Add(UString(p));
    }
    delete []buf;
  }
}

static void Settings_LoadBool(HKEY key, const wchar_t *name, bool &val)
{
  DWORD v = 1, size = sizeof(v), type = 0;
  if (RegQueryValueExW(key, name, NULL, &type, (LPBYTE)&v, &size) == ERROR_SUCCESS && type == REG_DWORD)
    val = (v != 0);
}

static void Settings_SaveBool(HKEY key, const wchar_t *name, bool val)
{
  const DWORD v = val ? 1 : 0;
  RegSetValueExW(key, name, 0, REG_DWORD, (const BYTE *)&v, sizeof(v));
}

static void Settings_Load()
{
  Set_LoadAll();
  g_Collapsed = Set_GetStr(L"Collapsed");
  {
    DWORD v = 0, size = sizeof(v);
    if (RegGetValueW(HKEY_CURRENT_USER, k_RegPath, L"SideWidth", RRF_RT_REG_DWORD, NULL, &v, &size) == ERROR_SUCCESS
        && v >= (DWORD)k_Side_W_Min && v <= (DWORD)k_Side_W_Max)
      g_SideW = (int)v;
  }
  HKEY key;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, k_RegPath, 0, KEY_READ, &key) != ERROR_SUCCESS)
    return;
  Settings_LoadBool(key, L"ScanTransfers", g_ScanEnabled);
  Settings_LoadBool(key, L"Transparent", g_Transparent);
  Settings_LoadBool(key, L"ShowHidden", g_ShowHidden);
  Settings_LoadBool(key, L"RestoreTabs", g_RestoreTabs);
  Settings_LoadBool(key, L"AutoUpdate", g_AutoUpdate);
  Settings_LoadList(key, L"Pins", g_Pins);
  Settings_LoadList(key, L"HiddenPins", g_HiddenPins);
  RegCloseKey(key);
}

static void Settings_SaveList(HKEY key, const wchar_t *name, const UStringVector &list)
{
  UString s;
  FOR_VECTOR (i, list)
  {
    s += list[i];
    s.Add_Char(L'\x01');
  }
  s.Add_Char(L'\x01');
  const unsigned len = s.Len();
  wchar_t *buf = new wchar_t[len + 1];
  for (unsigned i = 0; i < len; i++)
    buf[i] = (s[i] == 1) ? (wchar_t)0 : s[i];
  RegSetValueExW(key, name, 0, REG_MULTI_SZ, (const BYTE *)buf, (DWORD)(len * sizeof(wchar_t)));
  delete []buf;
}

static void Settings_Save()
{
  HKEY key;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, k_RegPath, 0, NULL, 0, KEY_WRITE, NULL, &key, NULL) != ERROR_SUCCESS)
    return;
  Settings_SaveBool(key, L"ScanTransfers", g_ScanEnabled);
  Settings_SaveBool(key, L"Transparent", g_Transparent);
  Settings_SaveBool(key, L"ShowHidden", g_ShowHidden);
  Settings_SaveBool(key, L"RestoreTabs", g_RestoreTabs);
  Settings_SaveBool(key, L"AutoUpdate", g_AutoUpdate);
  Settings_SaveList(key, L"Pins", g_Pins);
  Settings_SaveList(key, L"HiddenPins", g_HiddenPins);
  RegCloseKey(key);
}


// ---------- dark mode ----------

typedef int (WINAPI *Func_SetPreferredAppMode)(int appMode);
typedef BOOL (WINAPI *Func_AllowDarkModeForWindow)(HWND hwnd, BOOL allow);
typedef void (WINAPI *Func_FlushMenuThemes)();

static Func_AllowDarkModeForWindow g_AllowDarkModeForWindow;

void InitDarkMode()
{
  // undocumented functions of uxtheme.dll (Windows 10 1903+).
  // They switch context menus and scroll bars to dark colors.
  const HMODULE h = LoadLibraryExW(L"uxtheme.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (!h)
    return;
  OSVERSIONINFOW vi;
  memset(&vi, 0, sizeof(vi));
  vi.dwOSVersionInfoSize = sizeof(vi);
  #pragma warning(push)
  #pragma warning(disable : 4996 28159)
  GetVersionExW(&vi);
  #pragma warning(pop)
  if (vi.dwMajorVersion < 10 || vi.dwBuildNumber < 18362)
    return;
  const Func_SetPreferredAppMode setMode = (Func_SetPreferredAppMode)(void *)GetProcAddress(h, MAKEINTRESOURCEA(135));
  g_AllowDarkModeForWindow = (Func_AllowDarkModeForWindow)(void *)GetProcAddress(h, MAKEINTRESOURCEA(133));
  const Func_FlushMenuThemes flush = (Func_FlushMenuThemes)(void *)GetProcAddress(h, MAKEINTRESOURCEA(136));
  if (setMode)
    setMode(2); // ForceDark
  if (flush)
    flush();
}

void ApplyDarkTitleBar(HWND hwnd)
{
  BOOL val = TRUE;
  if (FAILED(DwmSetWindowAttribute(hwnd, 20, &val, sizeof(val)))) // DWMWA_USE_IMMERSIVE_DARK_MODE
    DwmSetWindowAttribute(hwnd, 19, &val, sizeof(val));           // Windows 10 before 2004
  const COLORREF caption = k_Clr_TabBar;
  DwmSetWindowAttribute(hwnd, 35, &caption, sizeof(caption));     // DWMWA_CAPTION_COLOR (Windows 11)
}

/* Transparent window (blurred glass):
   we ask the system compositor to draw blurred and tinted desktop behind the window.
   The window is painted with GDI (alpha = 0). So dark colors of window are added
   to the glass, and bright text and icons are still bright.
   Windows 11 doesn't show the pixels with (alpha = 0), so the text would be invisible.
   So there we use constant alpha for whole window instead: it ignores alpha of pixels. */

struct CAccentPolicy
{
  int AccentState;
  int AccentFlags;
  DWORD GradientColor; // AABBGGRR
  int AnimationId;
};

struct CWinCompAttrData
{
  int Attribute;
  PVOID Data;
  SIZE_T SizeOfData;
};

static bool IsWindows11()
{
  // GetVersionEx() can return the version from manifest. RtlGetVersion() returns real version
  typedef LONG (WINAPI *Func_RtlGetVersion)(OSVERSIONINFOW *);
  const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
  if (!ntdll)
    return false;
  const Func_RtlGetVersion f = (Func_RtlGetVersion)(void *)(void (*)())GetProcAddress(ntdll, "RtlGetVersion");
  OSVERSIONINFOW vi;
  memset(&vi, 0, sizeof(vi));
  vi.dwOSVersionInfoSize = sizeof(vi);
  return f && f(&vi) == 0 && vi.dwMajorVersion >= 10 && vi.dwBuildNumber >= 22000;
}

static void ApplyConstantAlpha(HWND hwnd, bool enable)
{
  const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
  const LONG_PTR style2 = enable ? (style | WS_EX_LAYERED) : (style & ~(LONG_PTR)WS_EX_LAYERED);
  if (style2 != style)
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, style2);
  if (enable)
  {
    static const BYTE k_Alpha[] = { 200, 214, 226, 240 };
    SetLayeredWindowAttributes(hwnd, 0, k_Alpha[(unsigned)Set_Get(k_Set_Glass) % 4], LWA_ALPHA);
  }
  RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
}

void ApplyTransparency(HWND hwnd, bool enable)
{
  if (IsWindows11())
  {
    ApplyConstantAlpha(hwnd, enable);
    return;
  }
  typedef BOOL (WINAPI *Func_SetWindowCompositionAttribute)(HWND, CWinCompAttrData *);
  const HMODULE user = GetModuleHandleW(L"user32.dll");
  if (!user)
    return;
  const Func_SetWindowCompositionAttribute f = (Func_SetWindowCompositionAttribute)(void *)(void (*)())
      GetProcAddress(user, "SetWindowCompositionAttribute");
  if (!f)
    return;
  CAccentPolicy policy;
  memset(&policy, 0, sizeof(policy));
  if (enable)
  {
    /* ACCENT_ENABLE_BLURBEHIND (3). We don't use acrylic mode (4):
       Windows 10 moves and resizes acrylic windows very slowly. */
    policy.AccentState = 3;
    policy.AccentFlags = 2;
    static const DWORD k_Tint[] = { 0x600A0A0A, 0x8C0A0A0A, 0xA40C0C0C, 0xC0101010 }; // dark tint
    policy.GradientColor = k_Tint[(unsigned)Set_Get(k_Set_Glass) % 4];
  }
  CWinCompAttrData data;
  data.Attribute = 19; // WCA_ACCENT_POLICY
  data.Data = &policy;
  data.SizeOfData = sizeof(policy);
  f(hwnd, &data);
  if (hwnd != g_Main && !(GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_CHILD))
  {
    // the system draws dark box behind the title of such window. So we hide that title
    typedef HRESULT (WINAPI *Func_SetWindowThemeAttribute)(HWND, int, PVOID, DWORD);
    const HMODULE ux = GetModuleHandleW(L"uxtheme.dll");
    const Func_SetWindowThemeAttribute g = ux ? (Func_SetWindowThemeAttribute)(void *)(void (*)())
        GetProcAddress(ux, "SetWindowThemeAttribute") : NULL;
    DWORD o[2] = { enable ? 1u : 0u, 1 }; // WTA_OPTIONS : flags, mask : WTNCA_NODRAWCAPTION
    if (g)
      g(hwnd, 1, o, sizeof(o)); // WTA_NONCLIENT
  }
  RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
}

static void CreateFonts()
{
  if (g_Font)
    return;
  {
    const HDC dc = GetDC(NULL);
    g_Dpi = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(NULL, dc);
    if (g_Dpi < 96)
      g_Dpi = 96;
    g_Dpi = MulDiv(g_Dpi, g_SetVals[k_Set_Zoom] ? g_SetVals[k_Set_Zoom] : 100, 100);
  }
  LOGFONTW lf;
  memset(&lf, 0, sizeof(lf));
  lf.lfCharSet = DEFAULT_CHARSET;
  lf.lfQuality = CLEARTYPE_QUALITY;
  wcscpy_s(lf.lfFaceName, L"Segoe UI");
  lf.lfHeight = -MulDiv(9, g_Dpi, 72);
  lf.lfWeight = FW_NORMAL;
  g_Font = CreateFontIndirectW(&lf);
  lf.lfWeight = FW_SEMIBOLD;
  g_FontBold = CreateFontIndirectW(&lf);
  lf.lfWeight = FW_NORMAL;
  lf.lfHeight = -MulDiv(8, g_Dpi, 72);
  g_FontSmall = CreateFontIndirectW(&lf);
  lf.lfWeight = FW_SEMIBOLD;
  lf.lfHeight = -MulDiv(15, g_Dpi, 72);
  g_FontTitle = CreateFontIndirectW(&lf);
  lf.lfWeight = FW_NORMAL;
  wcscpy_s(lf.lfFaceName, L"Segoe MDL2 Assets");
  lf.lfHeight = -MulDiv(11, g_Dpi, 72);
  g_FontIcon = CreateFontIndirectW(&lf);
  lf.lfHeight = -MulDiv(8, g_Dpi, 72);
  g_FontIconSmall = CreateFontIndirectW(&lf);
  g_Brush_Content = CreateSolidBrush(k_Clr_Content);
}

void ThemeListView(HWND listView)
{
  CreateFonts();
  if (g_AllowDarkModeForWindow)
    g_AllowDarkModeForWindow(listView, TRUE);
  SetWindowTheme(listView, L"DarkMode_Explorer", NULL);
  ListView_SetBkColor(listView, k_Clr_Content);
  ListView_SetTextBkColor(listView, k_Clr_Content);
  ListView_SetTextColor(listView, k_Clr_Text);
  SendMessageW(listView, WM_SETFONT, (WPARAM)g_Font, TRUE);
  const HWND header = ListView_GetHeader(listView);
  if (header)
  {
    if (g_AllowDarkModeForWindow)
      g_AllowDarkModeForWindow(header, TRUE);
    SetWindowTheme(header, L"ItemsView", NULL);
    SendMessageW(header, WM_SETFONT, (WPARAM)g_Font, TRUE);
  }
  const HWND tips = ListView_GetToolTips(listView);
  if (tips)
    SetWindowTheme(tips, L"DarkMode_Explorer", NULL);
}

void ThemeButton(HWND button)
{
  if (g_AllowDarkModeForWindow)
    g_AllowDarkModeForWindow(button, TRUE);
  SetWindowTheme(button, L"DarkMode_Explorer", NULL);
}

bool ListView_OnNotify(HWND listView, LPARAM lParam, LRESULT &result)
{
  const NMHDR *hdr = (const NMHDR *)lParam;
  if (hdr->code != (UINT)NM_CUSTOMDRAW || hdr->hwndFrom != ListView_GetHeader(listView))
    return false;
  NMCUSTOMDRAW *cd = (NMCUSTOMDRAW *)lParam;
  switch (cd->dwDrawStage)
  {
    case CDDS_PREPAINT:
      result = CDRF_NOTIFYITEMDRAW;
      return true;
    case CDDS_ITEMPREPAINT:
      // the theme draws dark background. We only change color of text
      SetTextColor(cd->hdc, k_Clr_TextDim);
      result = CDRF_DODEFAULT;
      return true;
  }
  return false;
}

static LRESULT CALLBACK OwnListView_Proc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR)
{
  if (message == WM_NOTIFY)
  {
    LRESULT result;
    if (ListView_OnNotify(hwnd, lParam, result))
      return result;
  }
  else if (message == WM_NCDESTROY)
    RemoveWindowSubclass(hwnd, OwnListView_Proc, id);
  return DefSubclassProc(hwnd, message, wParam, lParam);
}

void ThemeOwnListView(HWND listView)
{
  ThemeListView(listView);
  SetWindowSubclass(listView, OwnListView_Proc, 1, 0);
}


// ---------- drawing helpers ----------

void FillR(HDC dc, const RECT &r, COLORREF c)
{
  SetBkColor(dc, c);
  ExtTextOutW(dc, 0, 0, ETO_OPAQUE, &r, NULL, 0, NULL);
}

void RoundR(HDC dc, const RECT &r, int radius, COLORREF fill, COLORREF border)
{
  const HBRUSH brush = CreateSolidBrush(fill);
  const HPEN pen = CreatePen(PS_SOLID, 1, border);
  const HGDIOBJ oldB = SelectObject(dc, brush);
  const HGDIOBJ oldP = SelectObject(dc, pen);
  RoundRect(dc, r.left, r.top, r.right, r.bottom, radius, radius);
  SelectObject(dc, oldB);
  SelectObject(dc, oldP);
  DeleteObject(brush);
  DeleteObject(pen);
}

void Text(HDC dc, HFONT font, COLORREF color, const RECT &r, const wchar_t *s, UINT flags)
{
  const HGDIOBJ old = SelectObject(dc, font);
  SetTextColor(dc, color);
  SetBkMode(dc, TRANSPARENT);
  RECT r2 = r;
  DrawTextW(dc, s, -1, &r2, flags | DT_NOPREFIX | DT_SINGLELINE);
  SelectObject(dc, old);
}

int TextWidth(HDC dc, HFONT font, const wchar_t *s)
{
  const HGDIOBJ old = SelectObject(dc, font);
  SIZE size;
  size.cx = 0;
  GetTextExtentPoint32W(dc, s, (int)wcslen(s), &size);
  SelectObject(dc, old);
  return size.cx;
}

void Glyph(HDC dc, const RECT &r, wchar_t glyph, COLORREF color, HFONT font)
{
  const wchar_t s[2] = { glyph, 0 };
  Text(dc, font ? font : g_FontIcon, color, r, s, DT_CENTER | DT_VCENTER);
}

RECT MakeRect(int x, int y, int w, int h)
{
  RECT r;
  r.left = x; r.top = y; r.right = x + w; r.bottom = y + h;
  return r;
}

UString FormatSize(UInt64 v)
{
  static const wchar_t * const k_Units[] = { L"bytes", L"KB", L"MB", L"GB", L"TB" };
  wchar_t s[64];
  if (v < 1024)
  {
    swprintf_s(s, L"%u bytes", (unsigned)v);
    return UString(s);
  }
  double d = (double)v;
  unsigned u = 0;
  while (d >= 1024 && u < 4)
  {
    d /= 1024;
    u++;
  }
  if (d < 10)
    swprintf_s(s, L"%.2f %s", d, k_Units[u]);
  else if (d < 100)
    swprintf_s(s, L"%.1f %s", d, k_Units[u]);
  else
    swprintf_s(s, L"%.0f %s", d, k_Units[u]);
  return UString(s);
}

static UString FormatDuration(UInt64 ms)
{
  wchar_t s[64];
  if (ms < 60000)
    swprintf_s(s, L"%.1f s", (double)ms / 1000);
  else
    swprintf_s(s, L"%u min %u s", (unsigned)(ms / 60000), (unsigned)(ms / 1000 % 60));
  return UString(s);
}

UString FormatTimeLeft(UInt64 sec)
{
  wchar_t s[64];
  if (sec < 60)
    swprintf_s(s, L"%u s left", (unsigned)sec);
  else if (sec < 3600)
    swprintf_s(s, L"%u min left", (unsigned)((sec + 59) / 60));
  else
    swprintf_s(s, L"%u h %u min left", (unsigned)(sec / 3600), (unsigned)(sec / 60 % 60));
  return UString(s);
}

UString GetLeafName(const UString &pathSpec)
{
  UString path = pathSpec;
  while (path.Len() > 1 && IS_PATH_SEPAR(path.Back()))
    path.DeleteBack();
  const int pos = path.ReverseFind_PathSepar();
  if (pos >= 0 && (unsigned)pos + 1 < path.Len())
    return UString(path.Ptr((unsigned)pos + 1));
  return path;
}

static bool ArePathsEqual(const UString &a, const UString &b)
{
  UString a2 = a, b2 = b;
  if (!a2.IsEmpty() && !IS_PATH_SEPAR(a2.Back())) a2.Add_PathSepar();
  if (!b2.IsEmpty() && !IS_PATH_SEPAR(b2.Back())) b2.Add_PathSepar();
  return a2.IsEqualTo_NoCase(b2);
}

static UString HomePath()
{
  int iconIndex;
  UString s = RootFolder_GetName_Computer(iconIndex);
  s.Add_PathSepar();
  return s;
}

static bool IsHomePath(const UString &path)
{
  return path.IsEmpty() || ArePathsEqual(path, HomePath());
}

static int GetSysIconIndex(const UString &path)
{
  SHFILEINFOW sfi;
  memset(&sfi, 0, sizeof(sfi));
  const DWORD_PTR res = SHGetFileInfoW(path, 0, &sfi, sizeof(sfi), SHGFI_SYSICONINDEX | SHGFI_SMALLICON);
  if (res == 0)
    return -1;
  if (!g_SysImageList)
    g_SysImageList = (HIMAGELIST)res;
  return sfi.iIcon;
}

static void DrawSysIcon(HDC dc, int icon, int x, int y)
{
  if (g_SysImageList && icon >= 0)
    ImageList_Draw(g_SysImageList, icon, dc, x, y, ILD_TRANSPARENT);
}

static int SysIconSize()
{
  int cx = 16, cy = 16;
  if (g_SysImageList)
    ImageList_GetIconSize(g_SysImageList, &cx, &cy);
  return cx;
}

void NavigateTo(const UString &path)
{
  CPanel &panel = g_App.GetFocusedPanel();
  if (IsHomePath(path))
    panel.BindToPathAndRefresh(HomePath());
  else
    panel.BindToPathAndRefresh(path);
  panel.SetFocusToList();
}


// ---------- common functions of our windows ----------

int DrawButton(HDC dc, CRecordVector<CHit> &hits, int x, int y, const wchar_t *text, wchar_t glyph,
    int kind, int index, bool hot, bool enabled, bool primary)
{
  const int h = S(32);
  int w = S(24);
  if (glyph) w += S(18);
  if (*text) w += TextWidth(dc, g_Font, text) + (glyph ? S(6) : 0);
  const RECT r = MakeRect(x, y, w, h);
  const COLORREF fill = !enabled ? k_Clr_Window : primary ? k_Clr_Accent : hot ? k_Clr_Active : k_Clr_Card;
  RoundR(dc, r, S(8), fill, (enabled && primary) ? k_Clr_Accent : k_Clr_Border);
  const COLORREF color = !enabled ? k_Clr_Disabled : primary ? RGB(0, 0, 0) : k_Clr_Text;
  int tx = x + S(12);
  if (glyph)
  {
    Glyph(dc, MakeRect(tx, y, S(18), h), glyph, color, g_FontIconSmall);
    tx += S(24);
  }
  Text(dc, g_Font, color, MakeRect(tx, y, x + w - tx, h), text, DT_LEFT | DT_VCENTER);
  if (enabled)
    Hit_Add(hits, r, kind, index);
  return x + w;
}

bool IsInstalledCopy()
{
  wchar_t s[MAX_PATH * 2];
  s[0] = 0;
  GetModuleFileNameW(NULL, s, MAX_PATH * 2 - 1);
  const UString path (s);
  const DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", s, MAX_PATH * 2);
  if (len == 0 || len >= MAX_PATH * 2)
    return false;
  return path.IsEqualTo_NoCase(UString(s) + L"\\Programs\\" BLUNT_APP_NAME L"\\" BLUNT_APP_NAME L".exe");
}

CPaintBuf::CPaintBuf(HWND wnd): Wnd(wnd)
{
  Screen = BeginPaint(wnd, &ps);
  GetClientRect(wnd, &rc);
  dc = CreateCompatibleDC(Screen);
  BITMAPINFO bi;
  memset(&bi, 0, sizeof(bi));
  bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
  bi.bmiHeader.biWidth = rc.right > 0 ? rc.right : 1;
  bi.bmiHeader.biHeight = -(rc.bottom > 0 ? rc.bottom : 1);
  bi.bmiHeader.biPlanes = 1;
  bi.bmiHeader.biBitCount = 32;
  void *bits = NULL;
  Bmp = CreateDIBSection(Screen, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
  Bits = (DWORD *)bits;
  OldBmp = SelectObject(dc, Bmp);
}

void CPaintBuf::AddSolid(const RECT &r, int diameter, const RECT *clip)
{
  // the part that is clipped has no round corners, but it's a very small mistake
  CSolid s;
  s.r = r;
  s.Radius = diameter / 2;
  if (clip && !IntersectRect(&s.r, &r, clip))
    return;
  Solid.Add(s);
}

CPaintBuf::~CPaintBuf()
{
  if (g_Transparent && Bits && rc.right > 0 && rc.bottom > 0)
  {
    /* GDI writes zero to alpha channel. So the system adds our colors to the picture behind the window.
       It's good for text, but some parts must cover the picture. */
    GdiFlush();
    FOR_VECTOR (k, Solid)
    {
      const RECT &r = Solid[k].r;
      const int radius = Solid[k].Radius;
      for (int y = r.top < 0 ? 0 : r.top; y < r.bottom && y < rc.bottom; y++)
      {
        int dx = 0;
        const int dy = (y < r.top + radius) ? r.top + radius - y : (y >= r.bottom - radius) ? y - (r.bottom - radius) + 1 : 0;
        while (dy != 0 && dx < radius && (radius - dx) * (radius - dx) + dy * dy > radius * radius)
          dx++;
        for (int x = (r.left + dx < 0 ? 0 : r.left + dx); x < r.right - dx && x < rc.right; x++)
          Bits[(size_t)y * (size_t)rc.right + (size_t)x] |= 0xFF000000;
      }
    }
  }
  BitBlt(Screen, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
  SelectObject(dc, OldBmp);
  DeleteObject(Bmp);
  DeleteDC(dc);
  EndPaint(Wnd, &ps);
}

HWND Win_Create(const wchar_t *className, WNDPROC proc, const wchar_t *title, int w, int h)
{
  WNDCLASSW wc;
  memset(&wc, 0, sizeof(wc));
  wc.style = CS_DBLCLKS;
  wc.lpfnWndProc = proc;
  wc.hInstance = g_hInstance;
  wc.hCursor = LoadCursor(NULL, IDC_ARROW);
  wc.hIcon = (HICON)GetClassLongPtrW(g_Main, GCLP_HICON);
  wc.lpszClassName = className;
  RegisterClassW(&wc); // it fails, if the class was registered already
  RECT r;
  GetWindowRect(g_Main, &r);
  w = S(w);
  h = S(h);
  const HWND hwnd = CreateWindowExW(0, className, title, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
      r.left + (r.right - r.left - w) / 2, r.top + (r.bottom - r.top - h) / 2, w, h, NULL, NULL, g_hInstance, NULL);
  if (!hwnd)
    return NULL;
  const HICON icon = (HICON)SendMessageW(g_Main, WM_GETICON, ICON_BIG, 0);
  if (icon)
  {
    SendMessageW(hwnd, WM_SETICON, ICON_BIG, (LPARAM)icon);
    SendMessageW(hwnd, WM_SETICON, ICON_SMALL, SendMessageW(g_Main, WM_GETICON, ICON_SMALL, 0));
  }
  ApplyDarkTitleBar(hwnd);
  if (g_Transparent)
    ApplyTransparency(hwnd, true);
  return hwnd;
}

void Win_Show(HWND hwnd)
{
  ShowWindow(hwnd, IsIconic(hwnd) ? SW_RESTORE : SW_SHOW);
  SetForegroundWindow(hwnd);
}

HWND Win_AddEdit(HWND parent, int id, const wchar_t *cue)
{
  const HWND e = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
      0, 0, 10, 10, parent, (HMENU)(INT_PTR)id, g_hInstance, NULL);
  SendMessageW(e, WM_SETFONT, (WPARAM)g_Font, TRUE);
  SendMessageW(e, EM_LIMITTEXT, 250, 0);
  SendMessageW(e, 0x1501 /* EM_SETCUEBANNER */, TRUE, (LPARAM)cue);
  return e;
}

int Msg(HWND owner, const wchar_t *text, UINT flags) { return MessageBoxW(owner, text, BLUNT_APP_NAME, flags); }

static BOOL CALLBACK ApplyGlass_Enum(HWND hwnd, LPARAM)
{
  wchar_t name[64];
  name[0] = 0;
  GetClassNameW(hwnd, name, 60);
  if (wcsncmp(name, BLUNT_APP_NAME L"::", 18) == 0)
    ApplyTransparency(hwnd, g_Transparent);
  return TRUE;
}

void ApplyTransparencyAll() { EnumThreadWindows(GetCurrentThreadId(), ApplyGlass_Enum, 0); }

bool DeleteToRecycleBin(HWND owner, const UStringVector &paths, bool silent)
{
  size_t size = 1;
  FOR_VECTOR (i, paths)
    size += paths[i].Len() + 1;
  wchar_t *buf = new wchar_t[size]; // double null at the end
  wchar_t *p = buf;
  FOR_VECTOR (i, paths)
  {
    memcpy(p, paths[i].Ptr(), (paths[i].Len() + 1) * sizeof(wchar_t));
    p += paths[i].Len() + 1;
  }
  *p = 0;
  SHFILEOPSTRUCTW op;
  memset(&op, 0, sizeof(op));
  op.hwnd = owner;
  op.wFunc = FO_DELETE;
  op.pFrom = buf;
  // FOF_WANTNUKEWARNING : the system asks, if the files are too big for Recycle Bin
  op.fFlags = (FILEOP_FLAGS)(FOF_ALLOWUNDO | FOF_WANTNUKEWARNING | (silent ? FOF_NOCONFIRMATION : 0));
  const bool ok = !paths.IsEmpty() && SHFileOperationW(&op) == 0 && !op.fAnyOperationsAborted;
  delete []buf;
  return ok;
}


static void Find_ShowTag(UInt32 tagId);
static void ShowViewMenu(POINT ptScreen);
static void Update_SaveValue(const wchar_t *name, DWORD type, const void *data, DWORD size);

// ---------- hit regions ----------

enum
{
  k_Hit_None,
  k_Hit_Tab,
  k_Hit_TabClose,
  k_Hit_TabNew,
  k_Hit_Back,
  k_Hit_Forward,
  k_Hit_Up,
  k_Hit_Refresh,
  k_Hit_Addr,
  k_Hit_Crumb,
  k_Hit_Center,
  k_Hit_SearchBox,
  k_Hit_SearchButton,
  k_Hit_Menu,
  k_Hit_Side,
  k_Hit_Cmd,
  k_Hit_SideHead,
  k_Hit_SideEject,
  k_Hit_SideAddTag,
  k_Hit_WinMin,
  k_Hit_WinMax,
  k_Hit_WinClose
};

static CRecordVector<CHit> g_Hits;
static int g_Hot_Kind = k_Hit_None;
static int g_Hot_Index = -1;
static bool g_MouseTracking = false;
static int g_Cap_DownKind = k_Hit_None;

void Hit_Add(CRecordVector<CHit> &hits, const RECT &r, int kind, int index)
{
  CHit h;
  h.r = r;
  h.Kind = kind;
  h.Index = index;
  hits.Add(h);
}

static void AddHit(const RECT &r, int kind, int index = 0) { Hit_Add(g_Hits, r, kind, index); }

bool FindHit(const CRecordVector<CHit> &hits, POINT pt, int &kind, int &index)
{
  for (unsigned i = hits.Size(); i != 0;)
  {
    const CHit &h = hits[--i];
    if (PtInRect(&h.r, pt))
    {
      kind = h.Kind;
      index = h.Index;
      return true;
    }
  }
  kind = k_Hit_None;
  index = -1;
  return false;
}

static bool IsHot(int kind, int index = 0)
{
  return g_Hot_Kind == kind && g_Hot_Index == index;
}


// ---------- tabs ----------

struct CTab
{
  UString Path;
  UStringVector Hist;
  int HistPos;
  CTab(): HistPos(-1) {}
};

static CObjectVector<CTab> g_Tabs;
static unsigned g_CurTab = 0;
static UStringVector g_ClosedTabs; // new items are at the end
static bool g_Session_Enabled = false; // the tabs must be saved at exit
static bool g_InHistNav = false;

static CTab &CurTab()
{
  if (g_Tabs.IsEmpty())
    g_Tabs.AddNew();
  if (g_CurTab >= g_Tabs.Size())
    g_CurTab = g_Tabs.Size() - 1;
  return g_Tabs[g_CurTab];
}

static UString GetTabTitle(const UString &path)
{
  if (IsHomePath(path))
    return UString(L"Home");
  const UString name = GetLeafName(path);
  return name.IsEmpty() ? path : name;
}

static void Search_SetText(const UString &s);

static void Tab_BindCurrent()
{
  const UString path = CurTab().Path;
  g_InHistNav = true;
  NavigateTo(path);
  g_InHistNav = false;
}

static void Tab_New()
{
  UString path = HomePath();
  const int mode = Set_Get(k_Set_NewTab);
  if (mode == 1 && !GetDownloadsFolder().IsEmpty())
  {
    path = GetDownloadsFolder();
    path.Add_PathSepar();
  }
  else if (mode == 2 && !CurTab().Path.IsEmpty())
    path = CurTab().Path;
  CTab &tab = g_Tabs.AddNew();
  tab.Path = path;
  g_CurTab = g_Tabs.Size() - 1;
  // new tab gets its own history
  g_InHistNav = false;
  NavigateTo(tab.Path);
  Chrome_Invalidate();
}

static void Tab_Switch(unsigned index)
{
  if (index >= g_Tabs.Size() || index == g_CurTab)
    return;
  g_CurTab = index;
  Tab_BindCurrent();
  Chrome_Invalidate();
}

static void Tab_Close(unsigned index)
{
  if (index >= g_Tabs.Size())
    return;
  if (g_Tabs.Size() == 1)
  {
    if (Set_Get(k_Set_LastTab) == 1 && !IsHomePath(g_Tabs[0].Path))
      NavigateTo(HomePath());
    else
      PostMessageW(g_Main, WM_CLOSE, 0, 0);
    return;
  }
  const bool wasCurrent = (index == g_CurTab);
  g_ClosedTabs.Add(g_Tabs[index].Path);
  if (g_ClosedTabs.Size() > 20)
    g_ClosedTabs.Delete(0);
  g_Tabs.Delete(index);
  if (index < g_CurTab)
    g_CurTab--;
  if (g_CurTab >= g_Tabs.Size())
    g_CurTab = g_Tabs.Size() - 1;
  if (wasCurrent)
    Tab_BindCurrent();
  Chrome_Invalidate();
}

static bool CanGoBack() { return CurTab().HistPos > 0; }
static bool CanGoForward() { const CTab &t = CurTab(); return t.HistPos >= 0 && (unsigned)(t.HistPos + 1) < t.Hist.Size(); }

static void GoHistory(int delta)
{
  CTab &tab = CurTab();
  const int pos = tab.HistPos + delta;
  if (pos < 0 || (unsigned)pos >= tab.Hist.Size())
    return;
  tab.HistPos = pos;
  const UString path = tab.Hist[(unsigned)pos];
  g_InHistNav = true;
  NavigateTo(path);
  g_InHistNav = false;
  Chrome_Invalidate();
}

static void Session_Save()
{
  if (!g_Session_Enabled || !g_RestoreTabs)
    return;
  HKEY key;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, k_RegPath, 0, NULL, 0, KEY_WRITE, NULL, &key, NULL) != ERROR_SUCCESS)
    return;
  UStringVector paths;
  FOR_VECTOR (i, g_Tabs)
    paths.Add(IsHomePath(g_Tabs[i].Path) ? UString(L"*") : g_Tabs[i].Path); // empty strings are not allowed in list
  Settings_SaveList(key, L"Tabs", paths);
  const DWORD cur = g_CurTab;
  RegSetValueExW(key, L"CurTab", 0, REG_DWORD, (const BYTE *)&cur, sizeof(cur));
  RegCloseKey(key);
}

UString Session_GetStartPath()
{
  g_Session_Enabled = true;
  UStringVector paths;
  DWORD cur = 0;
  HKEY key;
  if (!g_RestoreTabs || RegOpenKeyExW(HKEY_CURRENT_USER, k_RegPath, 0, KEY_READ, &key) != ERROR_SUCCESS)
    return UString();
  Settings_LoadList(key, L"Tabs", paths);
  {
    DWORD size = sizeof(cur), type = 0;
    if (RegQueryValueExW(key, L"CurTab", NULL, &type, (LPBYTE)&cur, &size) != ERROR_SUCCESS || type != REG_DWORD)
      cur = 0;
  }
  RegCloseKey(key);
  if (paths.IsEmpty() || paths.Size() > 100)
    return UString();
  if (cur >= paths.Size())
    cur = 0;
  g_Tabs.Clear();
  FOR_VECTOR (i, paths)
    g_Tabs.AddNew().Path = paths[i].IsEqualTo("*") ? HomePath() : paths[i];
  g_CurTab = (unsigned)cur;
  const UString path = g_Tabs[(unsigned)cur].Path;
  const DWORD attrib = IsHomePath(path) ? INVALID_FILE_ATTRIBUTES : GetFileAttributesW(path);
  if (attrib == INVALID_FILE_ATTRIBUTES || (attrib & FILE_ATTRIBUTE_DIRECTORY) == 0)
    return HomePath(); // the folder was deleted, or it's not a folder
  return path;
}

void OnPanelPathChanged(CPanel *panel)
{
  if (!(panel->_bluntFilterPath == panel->_currentFolderPrefix))
  {
    // the filter of search box works only for one folder
    panel->_bluntFilter.Empty();
    panel->_bluntFilterPath = panel->_currentFolderPrefix;
  }
  if (g_Main && panel == &g_App.GetFocusedPanel())
    Search_SetText(panel->_bluntFilter);
  if (!g_Main || panel != &g_App.GetFocusedPanel())
    return;
  CTab &tab = CurTab();
  const UString &path = panel->_currentFolderPrefix;
  const bool changed = !(tab.Path == path);
  tab.Path = path;
  if (g_InHistNav)
  {
    if (tab.HistPos >= 0 && (unsigned)tab.HistPos < tab.Hist.Size())
      tab.Hist[(unsigned)tab.HistPos] = path;
    else
    {
      tab.Hist.Add(path);
      tab.HistPos = (int)tab.Hist.Size() - 1;
    }
  }
  else if (tab.HistPos < 0 || !(tab.Hist[(unsigned)tab.HistPos] == path))
  {
    tab.Hist.DeleteFrom((unsigned)(tab.HistPos + 1));
    tab.Hist.Add(path);
    if (tab.Hist.Size() > 200)
      tab.Hist.Delete(0);
    tab.HistPos = (int)tab.Hist.Size() - 1;
  }
  if (changed)
    Chrome_Invalidate();
}

void OnPanelFocused()
{
  if (!g_Main)
    return;
  // tabs show the folder of focused panel
  g_InHistNav = true;
  OnPanelPathChanged(&g_App.GetFocusedPanel());
  g_InHistNav = false;
  Chrome_Invalidate();
}


// ---------- status of focused panel ----------

static unsigned g_St_NumSelected, g_St_NumItems;
static UInt64 g_St_SelectedSize;

void OnPanelStatus(CPanel *panel, unsigned numSelected, unsigned numItems, UInt64 selectedSize)
{
  if (!g_Main || panel != &g_App.GetFocusedPanel())
    return;
  if (g_St_NumSelected == numSelected && g_St_NumItems == numItems && g_St_SelectedSize == selectedSize)
    return;
  g_St_NumSelected = numSelected;
  g_St_NumItems = numItems;
  g_St_SelectedSize = selectedSize;
  Chrome_Invalidate();
}


// ---------- sidebar ----------

enum
{
  k_Side_Header,
  k_Side_Link,
  k_Side_Drive,
  k_Side_Network,
  k_Side_Tag,
  k_Side_Tool,     // Id : 0 - download manager, 1 - BluntTree
  k_Side_Recycle,
  k_Side_Settings
};

struct CSideItem
{
  int Kind;
  UString Text;
  UString Path;
  int Icon;
  wchar_t GlyphChar;
  bool UserPin;
  bool Imported; // from Quick Access of File Explorer
  bool SizeDefined;
  bool Ejectable;
  bool Collapsed;  // for header
  wchar_t Section; // for header
  UInt32 Id;
  COLORREF Color;  // for tag
  UInt64 Total;
  UInt64 Free;
  CSideItem():
      Kind(k_Side_Link), Icon(-1), GlyphChar(0), UserPin(false), Imported(false), SizeDefined(false),
      Ejectable(false), Collapsed(false), Section(0), Id(0), Color(0), Total(0), Free(0) {}
  bool IsBottom() const { return Kind == k_Side_Tool || Kind == k_Side_Recycle || Kind == k_Side_Settings; }
  bool IsFolder() const { return Kind == k_Side_Link || Kind == k_Side_Drive; }
};

static CObjectVector<CSideItem> g_Side;

// it returns false, if the section is closed
static bool Side_AddHeader(const wchar_t *text, wchar_t section)
{
  CSideItem &item = g_Side.AddNew();
  item.Kind = k_Side_Header;
  item.Text = text;
  item.Section = section;
  item.Collapsed = (g_Collapsed.Find(section) >= 0);
  return !item.Collapsed;
}

// the icon of network path can be slow. So we draw glyph for such items
static void Side_AddGlyphLink(const UString &text, const UString &path, wchar_t glyph)
{
  CSideItem &item = g_Side.AddNew();
  item.Text = text;
  item.Path = path;
  item.GlyphChar = glyph;
}

static void Side_AddLink(const UString &text, const UString &pathSpec, bool userPin)
{
  if (pathSpec.IsEmpty())
    return;
  UString path = pathSpec;
  if (!IS_PATH_SEPAR(path.Back()))
    path.Add_PathSepar();
  CSideItem &item = g_Side.AddNew();
  item.Kind = k_Side_Link;
  item.Text = text;
  item.Path = path;
  item.UserPin = userPin;
  item.Icon = GetSysIconIndex(path);
}

static UString GetShellFolder(int csidl)
{
  wchar_t s[MAX_PATH + 2];
  s[0] = 0;
  if (FAILED(SHGetFolderPathW(NULL, csidl, NULL, SHGFP_TYPE_CURRENT, s)))
    return UString();
  return UString(s);
}

UString GetDownloadsFolder()
{
  // FOLDERID_Downloads
  static const GUID k_Downloads = { 0x374DE290, 0x123F, 0x4565, { 0x91, 0x64, 0x39, 0xC4, 0x92, 0x5E, 0x46, 0x7B } };
  PWSTR p = NULL;
  UString s;
  // the headers can hide SHGetKnownFolderPath for old _WIN32_WINNT
  typedef HRESULT (WINAPI *Func_SHGetKnownFolderPath)(const GUID &, DWORD, HANDLE, PWSTR *);
  const HMODULE shell = ::GetModuleHandleW(L"shell32.dll");
  const Func_SHGetKnownFolderPath f = shell ? (Func_SHGetKnownFolderPath)(void *)(void (*)())
      ::GetProcAddress(shell, "SHGetKnownFolderPath") : NULL;
  if (f && SUCCEEDED(f(k_Downloads, 0, NULL, &p)) && p)
    s = p;
  if (p)
    CoTaskMemFree(p);
  return s;
}

/* ---------- import from File Explorer ----------
   Quick Access of File Explorer contains pinned folders and recent folders.
   That enumeration can be slow (1 second and more). So it works in another thread. */

struct CImportItem
{
  UString Name;
  UString Path;
  int Icon;
  bool Pinned;
};

struct CImportResult
{
  CObjectVector<CImportItem> Items;
  bool Ok;
};

static CObjectVector<CImportItem> g_Import;
static volatile LONG g_Import_Running = 0;
static const unsigned k_Import_NumRecent_Max = 5;

static UString StrRet_ToString(IShellFolder *folder, LPCITEMIDLIST pidl, DWORD flags)
{
  UString res;
  STRRET sr;
  memset(&sr, 0, sizeof(sr));
  sr.uType = STRRET_WSTR;
  if (folder->GetDisplayNameOf(pidl, flags, &sr) != S_OK)
    return res;
  if (sr.uType == STRRET_WSTR)
  {
    if (sr.pOleStr)
    {
      res = sr.pOleStr;
      CoTaskMemFree(sr.pOleStr);
    }
  }
  else if (sr.uType == STRRET_CSTR)
    res = GetUnicodeString(sr.cStr);
  return res;
}

static bool Import_Enumerate(CObjectVector<CImportItem> &items)
{
  CMyComPtr<IShellFolder> desktop;
  if (SHGetDesktopFolder(&desktop) != S_OK || !desktop)
    return false;
  wchar_t name[] = L"shell:::{3936E9E4-D92C-4EEE-A85A-BC16D5EA0819}"; // pinned and frequent folders of Quick Access
  LPITEMIDLIST pidl = NULL;
  if (desktop->ParseDisplayName(NULL, NULL, name, NULL, &pidl, NULL) != S_OK || !pidl)
    return false;
  CMyComPtr<IShellFolder2> folder;
  const HRESULT hr = desktop->BindToObject(pidl, NULL, IID_IShellFolder2, (void **)&folder);
  CoTaskMemFree(pidl);
  if (hr != S_OK || !folder)
    return false;
  CMyComPtr<IEnumIDList> en;
  if (folder->EnumObjects(NULL, SHCONTF_FOLDERS | SHCONTF_NONFOLDERS, &en) != S_OK || !en)
    return false;
  // System.Home.IsPinned
  SHCOLUMNID scid;
  static const GUID k_Home = { 0x30C8EEF4, 0xA832, 0x41E2, { 0xAB, 0x32, 0xE3, 0xC3, 0xCA, 0x28, 0xFD, 0x29 } };
  scid.fmtid = k_Home;
  scid.pid = 4;
  unsigned numRecent = 0;
  LPITEMIDLIST item = NULL;
  ULONG fetched = 0;
  while (en->Next(1, &item, &fetched) == S_OK && item)
  {
    {
      VARIANT v;
      VariantInit(&v);
      bool pinned = false;
      if (SUCCEEDED(folder->GetDetailsEx(item, &scid, &v)))
        pinned = (v.vt == VT_BOOL && v.boolVal != VARIANT_FALSE) || (v.vt == VT_I4 && v.lVal != 0) || (v.vt == VT_UI4 && v.ulVal != 0);
      VariantClear(&v);
      if (pinned || numRecent < k_Import_NumRecent_Max * 2)
      {
        CImportItem ii;
        ii.Path = StrRet_ToString(folder, item, SHGDN_FORPARSING);
        ii.Name = StrRet_ToString(folder, item, SHGDN_NORMAL);
        ii.Pinned = pinned;
        ii.Icon = -1;
        if (!ii.Path.IsEmpty() && ii.Path[0] != ':') // "::{guid}" is virtual folder
        {
          SHFILEINFOW sfi;
          memset(&sfi, 0, sizeof(sfi));
          if (SHGetFileInfoW(ii.Path, 0, &sfi, sizeof(sfi), SHGFI_SYSICONINDEX | SHGFI_SMALLICON))
            ii.Icon = sfi.iIcon;
          items.Add(ii);
          if (!pinned)
            numRecent++;
        }
      }
    }
    CoTaskMemFree(item);
    item = NULL;
  }
  return true;
}

static DWORD WINAPI Import_Thread(LPVOID param)
{
  CImportResult *res = new CImportResult;
  res->Ok = false;
  const HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
  if (SUCCEEDED(hr))
  {
    // the system can return empty or partial list, if File Explorer updates that list now
    for (unsigned i = 0; i < 3; i++)
    {
      if (i != 0)
        Sleep(1500);
      res->Items.Clear();
      if (Import_Enumerate(res->Items) && !res->Items.IsEmpty())
      {
        res->Ok = true;
        break;
      }
    }
    CoUninitialize();
  }
  if (!PostMessageW((HWND)param, k_Msg_Import, 0, (LPARAM)res))
    delete res;
  InterlockedExchange(&g_Import_Running, 0);
  return 0;
}

static void Import_Start()
{
  if (!g_Main || InterlockedCompareExchange(&g_Import_Running, 1, 0) != 0)
    return;
  const HANDLE h = CreateThread(NULL, 0, Import_Thread, g_Main, 0, NULL);
  if (h)
    CloseHandle(h);
  else
    InterlockedExchange(&g_Import_Running, 0);
}

static bool IsInList(const UStringVector &list, const UString &path)
{
  FOR_VECTOR (i, list)
    if (ArePathsEqual(list[i], path))
      return true;
  return false;
}

static bool Side_IsThere(const UString &path)
{
  FOR_VECTOR (i, g_Side)
    if (g_Side[i].Kind == k_Side_Link && ArePathsEqual(g_Side[i].Path, path))
      return true;
  return false;
}

static void Side_AddImported(bool pinned)
{
  unsigned num = 0;
  FOR_VECTOR (i, g_Import)
  {
    const CImportItem &ii = g_Import[i];
    if (ii.Pinned != pinned || IsInList(g_HiddenPins, ii.Path) || Side_IsThere(ii.Path))
      continue;
    if (!pinned)
    {
      if (num == k_Import_NumRecent_Max)
        break;
      if (num == 0 && !Side_AddHeader(L"Recent folders", L'R'))
        break;
    }
    num++;
    CSideItem &item = g_Side.AddNew();
    item.Text = ii.Name.IsEmpty() ? GetLeafName(ii.Path) : ii.Name;
    item.Path = ii.Path;
    if (!IS_PATH_SEPAR(item.Path.Back()))
      item.Path.Add_PathSepar();
    item.Icon = ii.Icon;
    item.Imported = true;
  }
}

/* ---------- list of drives ----------
   The hard drive can sleep, and its wake up needs several seconds.
   So we never read the information about drives in the thread of window. */

static const UINT k_Msg_Drives = WM_APP + 0x215; // lParam : (CObjectVector<CSideItem> *)

static CObjectVector<CSideItem> g_Drives;
static volatile LONG g_Drives_Running = 0;
static volatile LONG g_Drives_Again = 0;

static void SetThreadErrorMode_Blunt(DWORD mode, DWORD *oldMode)
{
  typedef BOOL (WINAPI *Func_SetThreadErrorMode)(DWORD, LPDWORD);
  const Func_SetThreadErrorMode f = (Func_SetThreadErrorMode)(void *)(void (*)())
      GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetThreadErrorMode");
  if (f)
    f(mode, oldMode);
}

static int GetSysIconIndex_NoList(const UString &path)
{
  SHFILEINFOW sfi;
  memset(&sfi, 0, sizeof(sfi));
  if (!SHGetFileInfoW(path, 0, &sfi, sizeof(sfi), SHGFI_SYSICONINDEX | SHGFI_SMALLICON))
    return -1;
  return sfi.iIcon;
}

static bool Drive_IsUsb(wchar_t letter)
{
  const wchar_t path[] = { L'\\', L'\\', L'.', L'\\', letter, L':', 0 };
  const HANDLE h = CreateFileW(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
  if (h == INVALID_HANDLE_VALUE)
    return false;
  // IOCTL_STORAGE_QUERY_PROPERTY : STORAGE_DEVICE_DESCRIPTOR
  struct { DWORD PropertyId, QueryType; Byte Additional[4]; } q;
  memset(&q, 0, sizeof(q));
  DWORD d[256];
  memset(d, 0, sizeof(d));
  DWORD num = 0;
  const bool ok = DeviceIoControl(h, 0x2D1400, &q, sizeof(q), d, sizeof(d), &num, NULL) && num >= 32;
  CloseHandle(h);
  return ok && d[7] == 7; // BusType == BusTypeUsb
}

static void Drives_Enumerate(CObjectVector<CSideItem> &items)
{
  DWORD oldMode = 0;
  SetThreadErrorMode_Blunt(SEM_FAILCRITICALERRORS, &oldMode);
  wchar_t drives[512];
  const DWORD len = GetLogicalDriveStringsW(510, drives);
  if (len != 0 && len < 510)
    for (const wchar_t *p = drives; *p != 0; p += wcslen(p) + 1)
    {
      CSideItem &item = items.AddNew();
      item.Kind = k_Side_Drive;
      item.Path = p;
      const UINT type = GetDriveTypeW(p);
      item.Ejectable = (type == DRIVE_REMOVABLE || type == DRIVE_CDROM || (type == DRIVE_FIXED && Drive_IsUsb(p[0])));
      wchar_t label[MAX_PATH + 2];
      label[0] = 0;
      // we don't wait for empty CD drive or disconnected network drive
      if (type == DRIVE_FIXED || type == DRIVE_REMOVABLE || type == DRIVE_RAMDISK)
        GetVolumeInformationW(p, label, MAX_PATH, NULL, NULL, NULL, NULL, 0);
      UString text = label;
      if (text.IsEmpty())
      {
        switch (type)
        {
          case DRIVE_REMOVABLE: text = L"Removable Disk"; break;
          case DRIVE_REMOTE: text = L"Network Drive"; break;
          case DRIVE_CDROM: text = L"CD Drive"; break;
          default: text = L"Local Disk";
        }
      }
      text += L" (";
      text += (wchar_t)p[0];
      text += L":)";
      item.Text = text;
      if (type == DRIVE_FIXED || type == DRIVE_REMOVABLE || type == DRIVE_RAMDISK)
      {
        ULARGE_INTEGER freeAvail, total, freeTotal;
        if (GetDiskFreeSpaceExW(p, &freeAvail, &total, &freeTotal) && total.QuadPart != 0)
        {
          item.SizeDefined = true;
          item.Total = total.QuadPart;
          item.Free = freeTotal.QuadPart;
        }
        item.Icon = GetSysIconIndex_NoList(item.Path);
      }
    }
  SetThreadErrorMode_Blunt(oldMode, NULL);
}

static DWORD WINAPI Drives_Thread(LPVOID param)
{
  const HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
  do
  {
    InterlockedExchange(&g_Drives_Again, 0);
    CObjectVector<CSideItem> *items = new CObjectVector<CSideItem>;
    Drives_Enumerate(*items);
    if (!PostMessageW((HWND)param, k_Msg_Drives, 0, (LPARAM)items))
      delete items;
  }
  while (g_Drives_Again != 0);
  if (SUCCEEDED(hr))
    CoUninitialize();
  InterlockedExchange(&g_Drives_Running, 0);
  return 0;
}

static void Drives_Start()
{
  if (!g_Main)
    return;
  if (InterlockedCompareExchange(&g_Drives_Running, 1, 0) != 0)
  {
    InterlockedExchange(&g_Drives_Again, 1);
    return;
  }
  const HANDLE h = CreateThread(NULL, 0, Drives_Thread, g_Main, 0, NULL);
  if (h)
    CloseHandle(h);
  else
    InterlockedExchange(&g_Drives_Running, 0);
}

static bool Drives_AreSame(const CObjectVector<CSideItem> &a, const CObjectVector<CSideItem> &b)
{
  if (a.Size() != b.Size())
    return false;
  FOR_VECTOR (i, a)
  {
    const CSideItem &x = a[i];
    const CSideItem &y = b[i];
    if (x.Path != y.Path || x.Text != y.Text || x.Icon != y.Icon || x.SizeDefined != y.SizeDefined
        || x.Total != y.Total || x.Free != y.Free || x.Ejectable != y.Ejectable)
      return false;
  }
  return true;
}

/* ---------- cloud folders and Linux systems ----------
   We read only the registry and local settings of these programs. So it's fast. */

static CObjectVector<CSideItem> g_Cloud;

static void Cloud_Add(const UString &pathSpec, const UString &name, wchar_t glyph)
{
  UString path = pathSpec;
  if (path.Len() < 4)
    return;
  if (!IS_PATH_SEPAR(path.Back()))
    path.Add_PathSepar();
  FOR_VECTOR (i, g_Cloud)
    if (ArePathsEqual(g_Cloud[i].Path, path))
      return;
  CSideItem &item = g_Cloud.AddNew();
  item.Text = name.IsEmpty() ? GetLeafName(pathSpec) : name;
  item.Path = path;
  item.GlyphChar = glyph;
}

static UString Env_Get(const wchar_t *name)
{
  wchar_t s[MAX_PATH * 2];
  const DWORD len = GetEnvironmentVariableW(name, s, Z7_ARRAY_SIZE(s));
  return (len == 0 || len >= Z7_ARRAY_SIZE(s)) ? UString() : UString(s);
}

static void Cloud_Load()
{
  g_Cloud.Clear();
  HKEY root;
  // OneDrive, Google Drive, iCloud, Dropbox and other programs register their folders there
  if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Explorer\\SyncRootManager",
      0, KEY_READ | KEY_WOW64_64KEY, &root) == ERROR_SUCCESS)
  {
    wchar_t name[300];
    for (DWORD i = 0; RegEnumKeyW(root, i, name, 256) == ERROR_SUCCESS; i++)
    {
      UString sub (name);
      sub += L"\\UserSyncRoots";
      HKEY key;
      if (RegOpenKeyExW(root, sub, 0, KEY_READ, &key) != ERROR_SUCCESS)
        continue;
      for (DWORD k = 0;; k++)
      {
        wchar_t val[200], data[MAX_PATH * 2];
        DWORD valLen = Z7_ARRAY_SIZE(val), size = sizeof(data) - 2, type = 0;
        memset(data, 0, sizeof(data));
        if (RegEnumValueW(key, k, val, &valLen, NULL, &type, (LPBYTE)data, &size) != ERROR_SUCCESS)
          break;
        // another user can have own folder
        if (type == REG_SZ && GetFileAttributesW(data) != INVALID_FILE_ATTRIBUTES)
          Cloud_Add(UString(data), UString(), k_Gl_Cloud);
      }
      RegCloseKey(key);
    }
    RegCloseKey(root);
  }
  Cloud_Add(Env_Get(L"OneDriveConsumer"), UString(), k_Gl_Cloud);
  Cloud_Add(Env_Get(L"OneDriveCommercial"), UString(), k_Gl_Cloud);
  {
    const UString s = Env_Get(L"USERPROFILE") + L"\\Dropbox";
    if (Hist_IsDir(s))
      Cloud_Add(s, UString(), k_Gl_Cloud);
  }
  if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Lxss", 0, KEY_READ, &root) == ERROR_SUCCESS)
  {
    wchar_t name[300];
    for (DWORD i = 0; RegEnumKeyW(root, i, name, 256) == ERROR_SUCCESS; i++)
    {
      wchar_t distr[200];
      DWORD size = sizeof(distr);
      if (RegGetValueW(root, name, L"DistributionName", RRF_RT_REG_SZ, NULL, distr, &size) != ERROR_SUCCESS)
        continue;
      const UString d (distr);
      if (!d.IsPrefixedBy(L"docker-desktop"))
        Cloud_Add(UString(L"\\\\wsl$\\") + d, d, k_Gl_Linux);
    }
    RegCloseKey(root);
  }
}

static void Side_Build()
{
  g_Side.Clear();
  {
    CSideItem &item = g_Side.AddNew();
    item.Text = L"Home";
    item.Path = HomePath();
    item.GlyphChar = k_Gl_Home;
  }
  if (Side_AddHeader(L"Pinned", L'P'))
  {
  Side_AddLink(UString(L"Desktop"), GetShellFolder(CSIDL_DESKTOPDIRECTORY), false);
  Side_AddLink(UString(L"Downloads"), GetDownloadsFolder(), false);
  Side_AddLink(UString(L"Documents"), GetShellFolder(CSIDL_PERSONAL), false);
  Side_AddLink(UString(L"Pictures"), GetShellFolder(CSIDL_MYPICTURES), false);
  Side_AddLink(UString(L"Music"), GetShellFolder(CSIDL_MYMUSIC), false);
  Side_AddLink(UString(L"Videos"), GetShellFolder(CSIDL_MYVIDEO), false);
  FOR_VECTOR (i, g_Pins)
    Side_AddLink(GetLeafName(g_Pins[i]), g_Pins[i], true);
  Side_AddImported(true);
  }

  if (Side_AddHeader(L"Drives", L'D'))
    FOR_VECTOR (i, g_Drives)
      g_Side.Add(g_Drives[i]);
  if (Set_Get(k_Set_SideRecent))
    Side_AddImported(false);
  if (Set_Get(k_Set_SideCloud) && !g_Cloud.IsEmpty() && Side_AddHeader(L"Cloud and Linux", L'C'))
    FOR_VECTOR (i, g_Cloud)
      Side_AddGlyphLink(g_Cloud[i].Text, g_Cloud[i].Path, g_Cloud[i].GlyphChar);
  if (Set_Get(k_Set_SideNetwork) && Side_AddHeader(L"Network", L'N'))
  {
    int iconIndex;
    CSideItem &item = g_Side.AddNew();
    item.Kind = k_Side_Network;
    item.Text = L"Network";
    item.Path = RootFolder_GetName_Network(iconIndex);
    item.Path.Add_PathSepar();
    item.GlyphChar = k_Gl_Network;
  }
  if (Set_Get(k_Set_SideTags) && Side_AddHeader(L"Tags", L'T'))
  {
    const CObjectVector<CTag> &tags = Tags_Get();
    FOR_VECTOR (i, tags)
    {
      CSideItem &item = g_Side.AddNew();
      item.Kind = k_Side_Tag;
      item.Text = tags[i].Name;
      item.Id = tags[i].Id;
      item.Color = tags[i].Color;
      item.GlyphChar = k_Gl_Tag;
    }
  }
  if (Set_Get(k_Set_SideTools))
    for (unsigned i = 0; i < 2; i++)
    {
      CSideItem &item = g_Side.AddNew();
      item.Kind = k_Side_Tool;
      item.Id = i;
      item.Text = (i == 0) ? L"Download manager" : L"BluntTree";
      item.GlyphChar = (i == 0) ? k_Gl_Download : k_Gl_Tree;
    }
  {
    CSideItem &item = g_Side.AddNew();
    item.Kind = k_Side_Recycle;
    item.Text = L"Recycle Bin";
    item.GlyphChar = k_Gl_Delete;
  }
  {
    CSideItem &item = g_Side.AddNew();
    item.Kind = k_Side_Settings;
    item.Text = L"Settings";
    item.GlyphChar = k_Gl_Settings;
  }
  if (g_Icon_Folder < 0)
  {
    SHFILEINFOW sfi;
    memset(&sfi, 0, sizeof(sfi));
    const DWORD_PTR res = SHGetFileInfoW(L"folder", FILE_ATTRIBUTE_DIRECTORY, &sfi, sizeof(sfi),
        SHGFI_SYSICONINDEX | SHGFI_SMALLICON | SHGFI_USEFILEATTRIBUTES);
    if (res)
    {
      g_Icon_Folder = sfi.iIcon;
      if (!g_SysImageList)
        g_SysImageList = (HIMAGELIST)res;
    }
  }
}

void Side_Refresh()
{
  Side_Build();
  Chrome_Invalidate();
}

static void Side_ToggleSection(wchar_t section)
{
  const int pos = g_Collapsed.Find(section);
  if (pos >= 0)
    g_Collapsed.Delete((unsigned)pos);
  else
    g_Collapsed += section;
  Set_PutStr(L"Collapsed", g_Collapsed);
  Side_Refresh();
}

static void Pin_Current()
{
  const UString path = g_App.GetFocusedPanel().GetFsPath();
  if (path.IsEmpty() || NFile::NName::GetRootPrefixSize(path) == 0)
    return;
  FOR_VECTOR (i, g_Pins)
    if (ArePathsEqual(g_Pins[i], path))
      return;
  g_Pins.Add(path);
  Settings_Save();
  Side_Build();
  Chrome_Invalidate();
}

static void Pin_Remove(const UString &path)
{
  FOR_VECTOR (i, g_Pins)
    if (ArePathsEqual(g_Pins[i], path))
    {
      g_Pins.Delete(i);
      break;
    }
  Settings_Save();
  Side_Build();
  Chrome_Invalidate();
}


// ---------- command bar ----------

enum
{
  k_Cmd_Sep = 0,
  k_Cmd_New = -1,
  k_Cmd_Cut = -2,
  k_Cmd_Copy = -3,
  k_Cmd_Paste = -4,
  k_Cmd_Scan = -5,
  k_Cmd_View = -6
};

struct CCmdButton
{
  wchar_t GlyphChar;
  const wchar_t *Text;
  int Cmd;
};

static const CCmdButton k_CmdButtons[] =
{
  { k_Gl_Add, L"New", k_Cmd_New },
  { 0, NULL, k_Cmd_Sep },
  { k_Gl_Cut, NULL, k_Cmd_Cut },
  { k_Gl_Copy, NULL, k_Cmd_Copy },
  { k_Gl_Paste, NULL, k_Cmd_Paste },
  { k_Gl_Rename, NULL, IDM_RENAME },
  { k_Gl_Delete, NULL, IDM_DELETE },
  { k_Gl_Info, NULL, IDM_PROPERTIES },
  { 0, NULL, k_Cmd_Sep },
  { k_Gl_View, L"View", k_Cmd_View },
  { 0, NULL, k_Cmd_Sep },
  { 0, L"Copy to", IDM_COPY_TO },
  { 0, L"Move to", IDM_MOVE_TO },
  { 0, NULL, k_Cmd_Sep },
  { 0, L"Compress", kMenuCmdID_Toolbar_Add },
  { 0, L"Extract", kMenuCmdID_Toolbar_Extract },
  { 0, L"Test", kMenuCmdID_Toolbar_Test }
};


// ---------- Status Center : data ----------

enum
{
  k_Op_Active,
  k_Op_Done,
  k_Op_Cancelled,
  k_Op_Errors,
  k_Op_Scanning,
  k_Op_ScanClean,
  k_Op_ScanThreat,
  k_Op_ScanWarning,
  k_Op_ScanUnavailable
};

struct COp
{
  int Id;
  int State;
  bool Paused;
  bool External; // it works in another process
  HWND Dlg;
  UInt64 Total;
  UInt64 Completed;
  UInt64 ElapsedMs;
  UString Title;
  UString Src;
  UString Dst;
  UString Detail;
  UString ScanList; // the file with the list of extracted files
  COp(): Id(0), State(k_Op_Active), Paused(false), External(false), Dlg(NULL), Total(0), Completed(0), ElapsedMs(0) {}
  bool IsRunning() const { return State == k_Op_Active || State == k_Op_Scanning; }
};

static CObjectVector<COp> g_Ops; // new operations are at the end
static int g_Op_NextId = 1;
static bool g_Desc_Defined = false;
static UString g_Desc_Verb, g_Desc_What, g_Desc_Src, g_Desc_Dst;

static void Center_Update();
static void Center_Show(bool show);

static int Op_Find(int id)
{
  FOR_VECTOR (i, g_Ops)
    if (g_Ops[i].Id == id)
      return (int)i;
  return -1;
}

static const COp *Op_GetRunning()
{
  for (unsigned i = g_Ops.Size(); i != 0;)
  {
    const COp &op = g_Ops[--i];
    if (op.IsRunning() && !op.External)
      return &op;
  }
  for (unsigned i = g_Ops.Size(); i != 0;)
  {
    const COp &op = g_Ops[--i];
    if (op.IsRunning())
      return &op;
  }
  return NULL;
}

static UString Op_GetProgressText(const COp &op)
{
  UString s;
  if (op.State == k_Op_Scanning)
    return op.Detail;
  if (op.External)
    return op.Detail.IsEmpty() ? UString(L"Running in its own window") : op.Detail;
  if (op.Paused)
    s = L"Paused";
  if (op.Total != 0 && op.Total != (UInt64)(Int64)-1)
  {
    if (!s.IsEmpty())
      s += L"  \x00B7  ";
    UInt64 percent = op.Completed * 100 / op.Total;
    if (percent > 100)
      percent = 100;
    s.Add_UInt64(percent);
    s += L"%";
    if (!op.Paused && op.ElapsedMs >= 500 && op.Completed != 0)
    {
      const UInt64 speed = op.Completed * 1000 / op.ElapsedMs;
      s += L"  \x00B7  ";
      s += FormatSize(speed);
      s += L"/s";
      if (op.Completed < op.Total && speed != 0)
      {
        s += L"  \x00B7  ";
        s += FormatTimeLeft((op.Total - op.Completed) / speed + 1);
      }
    }
  }
  else if (s.IsEmpty())
    s = L"Preparing...";
  return s;
}

static void Op_Trim()
{
  // we keep only limited number of finished operations
  while (g_Ops.Size() > 12)
  {
    unsigned i;
    for (i = 0; i < g_Ops.Size(); i++)
      if (!g_Ops[i].IsRunning())
        break;
    if (i == g_Ops.Size())
      break;
    g_Ops.Delete(i);
  }
}


// ---------- recent operations ----------

/* The list of finished operations is stored in UTF-8 text file:
     %LOCALAPPDATA%\BluntFileBrowser\history.txt
   one line for operation: time, state, title, result, source, destination (separated with TAB) */

struct CHistItem
{
  UString Time;
  int State;
  UString Title;
  UString Detail;
  UString Src;
  UString Dst;
  CHistItem(): State(k_Op_Done) {}
};

static const unsigned k_Hist_NumItems_Max = 500;
static const wchar_t * const k_Hist_FileName = L"history.txt";
static HWND g_HistWnd;
static void Hist_Reload();

static UString Hist_GetPath(bool createDir);

UString GetAppDataPath(const wchar_t *name)
{
  UString s = Hist_GetPath(true);
  s.DeleteFrom((unsigned)(s.ReverseFind_PathSepar() + 1));
  return s.IsEmpty() ? s : s + name;
}

static UString Hist_GetPath(bool createDir)
{
  wchar_t buf[MAX_PATH + 2];
  buf[0] = 0;
  const DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
  if (len == 0 || len >= MAX_PATH)
    return UString();
  UString s (buf);
  s += L"\\" BLUNT_APP_NAME;
  if (createDir)
    CreateDirectoryW(s, NULL);
  s.Add_PathSepar();
  s += k_Hist_FileName;
  return s;
}

static void Hist_AddField(UString &line, const UString &s, wchar_t separ)
{
  for (unsigned i = 0; i < s.Len(); i++)
    line += (wchar_t)(s[i] < 0x20 ? L' ' : s[i]);
  line += separ;
}

static void Hist_AddLine(UString &line, const CHistItem &h)
{
  Hist_AddField(line, h.Time, L'\t');
  line.Add_UInt32((UInt32)h.State);
  line.Add_Char(L'\t');
  Hist_AddField(line, h.Title, L'\t');
  Hist_AddField(line, h.Detail, L'\t');
  Hist_AddField(line, h.Src, L'\t');
  Hist_AddField(line, h.Dst, L'\n');
}

static void Hist_Write(const UString &text, bool append)
{
  if (append && !Set_Get(k_Set_KeepHistory))
    return;
  const UString path = Hist_GetPath(true);
  if (path.IsEmpty())
    return;
  const HANDLE h = CreateFileW(path, append ? FILE_APPEND_DATA : GENERIC_WRITE,
      FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
      append ? OPEN_ALWAYS : CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
  if (h == INVALID_HANDLE_VALUE)
    return;
  AString a;
  ConvertUnicodeToUTF8(text, a);
  DWORD written;
  WriteFile(h, a.Ptr(), a.Len(), &written, NULL);
  CloseHandle(h);
}

// old items are first
static void Hist_Load(CObjectVector<CHistItem> &items)
{
  items.Clear();
  const UString path = Hist_GetPath(false);
  if (path.IsEmpty())
    return;
  const HANDLE h = CreateFileW(path, GENERIC_READ,
      FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
  if (h == INVALID_HANDLE_VALUE)
    return;
  const DWORD size = GetFileSize(h, NULL);
  AString a;
  if (size != INVALID_FILE_SIZE && size != 0 && size < (1 << 24))
  {
    DWORD processed = 0;
    char *buf = a.GetBuf(size);
    if (!ReadFile(h, buf, size, &processed, NULL))
      processed = 0;
    buf[processed] = 0;
    a.ReleaseBuf_CalcLen(size);
  }
  CloseHandle(h);
  UString text;
  ConvertUTF8ToUnicode(a, text);
  const wchar_t *p = text;
  while (*p != 0)
  {
    UStringVector fields;
    fields.AddNew();
    for (; *p != 0 && *p != '\n'; p++)
      if (*p == '\t')
        fields.AddNew();
      else if (*p != '\r')
        fields.Back() += *p;
    if (*p != 0)
      p++;
    if (fields.Size() != 6)
      continue;
    CHistItem &item = items.AddNew();
    item.Time = fields[0];
    item.State = (int)wcstol(fields[1], NULL, 10);
    item.Title = fields[2];
    item.Detail = fields[3];
    item.Src = fields[4];
    item.Dst = fields[5];
  }
}

static void Hist_Trim()
{
  CObjectVector<CHistItem> items;
  Hist_Load(items);
  if (items.Size() <= k_Hist_NumItems_Max * 2)
    return;
  UString text;
  for (unsigned i = items.Size() - k_Hist_NumItems_Max; i < items.Size(); i++)
    Hist_AddLine(text, items[i]);
  Hist_Write(text, false);
}

static void Hist_Add(const COp &op)
{
  CHistItem h;
  SYSTEMTIME t;
  GetLocalTime(&t);
  wchar_t s[64];
  swprintf_s(s, L"%04u-%02u-%02u %02u:%02u:%02u", (unsigned)t.wYear, (unsigned)t.wMonth, (unsigned)t.wDay,
      (unsigned)t.wHour, (unsigned)t.wMinute, (unsigned)t.wSecond);
  h.Time = s;
  h.State = op.State;
  h.Title = op.Title;
  h.Detail = op.Detail;
  h.Src = op.Src;
  h.Dst = op.Dst;
  UString line;
  Hist_AddLine(line, h);
  Hist_Write(line, true);
  if (g_HistWnd)
    Hist_Reload();
}


void Op_Describe(const UString &verb, const UString &what, const UString &src, const UString &dest)
{
  g_Desc_Defined = true;
  g_Desc_Verb = verb;
  g_Desc_What = what;
  g_Desc_Src = src;
  g_Desc_Dst = dest;
}

bool Op_HideProgressDialog()
{
  return g_Main != NULL;
}

int Op_Begin(const UString &titleSpec, HWND progressDialog)
{
  if (!g_Main)
    return 0;
  COp &op = g_Ops.AddNew();
  op.Id = g_Op_NextId++;
  op.Dlg = progressDialog;
  UString title = titleSpec;
  if (g_Desc_Defined && !g_Desc_Verb.IsEmpty())
    title = g_Desc_Verb;
  while (!title.IsEmpty() && (title.Back() == '.' || title.Back() == ' '))
    title.DeleteBack();
  if (g_Desc_Defined)
  {
    if (!g_Desc_What.IsEmpty())
    {
      title += L": ";
      title += g_Desc_What;
    }
    if (!g_Desc_Dst.IsEmpty())
    {
      title += L" \x2192 ";
      title += GetLeafName(g_Desc_Dst);
    }
    op.Src = g_Desc_Src;
    op.Dst = g_Desc_Dst;
  }
  g_Desc_Defined = false;
  op.Title = title;
  const int id = op.Id;
  Op_Trim();
  Center_Show(true);
  Center_Update();
  return id;
}

void Op_Update(int id, UInt64 total, UInt64 completed, UInt64 elapsedMs, bool paused, const UString &curPath)
{
  const int index = Op_Find(id);
  if (index < 0)
    return;
  COp &op = g_Ops[(unsigned)index];
  op.Total = total;
  op.Completed = completed;
  op.ElapsedMs = elapsedMs;
  op.Paused = paused;
  if (!curPath.IsEmpty())
    op.Detail = curPath;
  Center_Update();
}

void Op_End(int id, bool cancelled, unsigned numErrors)
{
  const int index = Op_Find(id);
  if (index < 0)
    return;
  COp &op = g_Ops[(unsigned)index];
  if (!op.IsRunning())
    return;
  op.Dlg = NULL;
  op.Paused = false;
  if (cancelled)
  {
    op.State = k_Op_Cancelled;
    op.Detail = L"Cancelled";
  }
  else if (numErrors != 0)
  {
    op.State = k_Op_Errors;
    op.Detail = L"Finished with errors: ";
    op.Detail.Add_UInt32(numErrors);
  }
  else
  {
    op.State = k_Op_Done;
    op.Detail = L"Completed in ";
    op.Detail += FormatDuration(op.ElapsedMs);
    const unsigned numSkipped = NBluntList::GetNumSkipped();
    if (numSkipped != 0)
    {
      op.Detail += L"  \x00B7  ";
      op.Detail.Add_UInt32(numSkipped);
      op.Detail += L" skipped";
    }
  }
  Hist_Add(op);
  Center_Update();
}


// ---------- operations of 7zG.exe ----------

static const UINT k_Msg_ExtDone = WM_APP + 0x216; // wParam : id of operation, lParam : exit code of process

static UString g_Ext_Title, g_Ext_Src, g_Ext_Dst;
static bool g_Ext_IsExtract;
static UString g_Ext_ScanList; // BzG.exe writes the paths of extracted files to that temporary file

struct CExtJob
{
  HANDLE Process;
  HWND Wnd;
  int OpId;
};

void Ext_Describe(const wchar_t *verb, const UStringVector &paths, const UString &destDir, const UString &destName)
{
  g_Ext_Title = verb;
  g_Ext_IsExtract = UString(verb).IsEqualTo("Extracting");
  g_Ext_Src.Empty();
  g_Ext_Dst = destDir;
  {
    // "*" will be replaced with the name of archive
    const int star = destDir.Find(UString(L"*\\"));
    if (star >= 0 && paths.Size() == 1)
    {
      UString name = GetLeafName(paths[0]);
      const int dot = name.ReverseFind_Dot();
      if (dot > 0)
        name.DeleteFrom((unsigned)dot);
      g_Ext_Dst.DeleteFrom((unsigned)star);
      g_Ext_Dst += name;
      g_Ext_Dst.Add_PathSepar();
    }
  }
  if (!paths.IsEmpty())
  {
    g_Ext_Title += L": ";
    g_Ext_Title += GetLeafName(paths[0]);
    const int pos = paths[0].ReverseFind_PathSepar();
    g_Ext_Src = paths[0].Left((unsigned)(pos + 1));
  }
  if (paths.Size() > 1)
  {
    g_Ext_Title += L" and ";
    g_Ext_Title.Add_UInt32(paths.Size() - 1);
    g_Ext_Title += L" more";
  }
  const UString dest = destName.IsEmpty() ? GetLeafName(g_Ext_Dst) : destName;
  if (!dest.IsEmpty())
  {
    g_Ext_Title += L" \x2192 ";
    g_Ext_Title += dest;
  }
}

static DWORD WINAPI Ext_Thread(LPVOID param)
{
  CExtJob *job = (CExtJob *)param;
  WaitForSingleObject(job->Process, INFINITE);
  DWORD code = (DWORD)(Int32)-1;
  GetExitCodeProcess(job->Process, &code);
  CloseHandle(job->Process);
  PostMessageW(job->Wnd, k_Msg_ExtDone, (WPARAM)job->OpId, (LPARAM)code);
  delete job;
  return 0;
}

void Ext_BeforeStart()
{
  g_Ext_ScanList.Empty();
  if (!g_Main || !g_Ext_IsExtract || !g_ScanEnabled || g_Ext_Title.IsEmpty())
    return;
  wchar_t dir[MAX_PATH + 2], path[MAX_PATH + 2];
  const DWORD len = GetTempPathW(MAX_PATH, dir);
  if (len == 0 || len >= MAX_PATH || GetTempFileNameW(dir, L"BzS", 0, path) == 0)
    return;
  g_Ext_ScanList = path;
  SetEnvironmentVariableW(L"BLUNT_SCAN_LIST", path); // BzG.exe inherits it
}

// it returns the files that were extracted by BzG.exe
static void Ext_ReadScanList(const UString &listPath, UStringVector &paths)
{
  const HANDLE h = CreateFileW(listPath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
      NULL, OPEN_EXISTING, 0, NULL);
  if (h != INVALID_HANDLE_VALUE)
  {
    const DWORD size = GetFileSize(h, NULL);
    if (size != INVALID_FILE_SIZE && size >= sizeof(wchar_t) && size < (1 << 29))
    {
      const unsigned num = size / sizeof(wchar_t);
      wchar_t *buf = new wchar_t[num];
      DWORD processed = 0;
      if (ReadFile(h, buf, num * (DWORD)sizeof(wchar_t), &processed, NULL))
      {
        const unsigned num2 = processed / sizeof(wchar_t);
        unsigned start = 0;
        for (unsigned i = 0; i < num2; i++)
          if (buf[i] == '\n')
          {
            buf[i] = 0;
            paths.Add(UString(buf + start));
            start = i + 1;
          }
      }
      delete []buf;
    }
    CloseHandle(h);
  }
  DeleteFileW(listPath);
}

void Ext_Started(HANDLE process)
{
  const UString scanList = g_Ext_ScanList;
  if (!scanList.IsEmpty())
    SetEnvironmentVariableW(L"BLUNT_SCAN_LIST", NULL);
  g_Ext_ScanList.Empty();
  if (!process)
  {
    g_Ext_Title.Empty();
    if (!scanList.IsEmpty())
      DeleteFileW(scanList);
    return;
  }
  if (!g_Main || g_Ext_Title.IsEmpty())
    return;
  HANDLE h = NULL;
  if (!DuplicateHandle(GetCurrentProcess(), process, GetCurrentProcess(), &h, 0, FALSE, DUPLICATE_SAME_ACCESS))
    return;
  CExtJob *job = new CExtJob;
  job->Process = h;
  job->Wnd = g_Main;
  job->OpId = g_Op_NextId++;
  {
    COp &op = g_Ops.AddNew();
    op.Id = job->OpId;
    op.External = true;
    op.Title = g_Ext_Title;
    op.Src = g_Ext_Src;
    op.Dst = g_Ext_Dst;
    op.ScanList = scanList;
    op.ElapsedMs = GetTickCount();
  }
  g_Ext_Title.Empty();
  const int id = job->OpId;
  const HANDLE thread = CreateThread(NULL, 0, Ext_Thread, job, 0, NULL);
  if (thread)
    CloseHandle(thread);
  else
  {
    CloseHandle(h);
    delete job;
    g_Ops.Delete((unsigned)Op_Find(id));
  }
  Op_Trim();
  Center_Update();
}

static void Scan_Start(const UStringVector &paths, const UString &name);

static void Ext_OnDone(int id, DWORD code)
{
  const int index = Op_Find(id);
  if (index < 0)
    return;
  COp &op = g_Ops[(unsigned)index];
  op.ElapsedMs = (DWORD)(GetTickCount() - (DWORD)op.ElapsedMs);
  // exit codes of 7-Zip: 0 : ok, 1 : warning, 255 : it was stopped by user
  if (code == 0)
  {
    op.State = k_Op_Done;
    op.Detail = L"Completed in ";
    op.Detail += FormatDuration(op.ElapsedMs);
  }
  else if (code == 255)
  {
    op.State = k_Op_Cancelled;
    op.Detail = L"Cancelled";
  }
  else
  {
    op.State = k_Op_Errors;
    op.Detail = (code == 1) ? L"Finished with warnings" : L"Failed";
  }
  Hist_Add(op);
  const UString scanList = op.ScanList;
  const UString arcName = op.Title.Mid(12, op.Title.Len()); // without "Extracting: "
  op.ScanList.Empty();
  if (code != 255)
    Center_Show(true);
  Center_Update();
  if (!scanList.IsEmpty())
  {
    // also after cancelling: some files were written already
    UStringVector paths;
    Ext_ReadScanList(scanList, paths);
    Scan_Start(paths, arcName);
  }
}



// ---------- safety scan ----------

bool Scan_IsEnabled() { return g_ScanEnabled; }

void Scan_Queue(const UStringVector &paths)
{
  Scan_Start(paths, UString());
}

// (name) is optional description of (paths)
static void Scan_Start(const UStringVector &paths, const UString &name)
{
  if (!g_Main || !g_ScanEnabled || paths.IsEmpty())
    return;
  COp &op = g_Ops.AddNew();
  op.Id = g_Op_NextId++;
  op.State = k_Op_Scanning;
  op.Title = L"Safety scan: ";
  op.Title += name.IsEmpty() ? GetLeafName(paths[0]) : name;
  if (paths.Size() > 1 && name.IsEmpty())
  {
    op.Title += L" and ";
    op.Title.Add_UInt32(paths.Size() - 1);
    op.Title += L" more";
  }
  op.Detail = L"Scanning with your antivirus...";
  const int id = op.Id;
  Op_Trim();
  ScanEngine_Start(g_Main, id, paths);
  Center_Update();
}

static void Scan_OnProgress(int id, unsigned progress)
{
  const int index = Op_Find(id);
  if (index < 0)
    return;
  COp &op = g_Ops[(unsigned)index];
  if (op.State != k_Op_Scanning)
    return;
  if (progress > 1000)
    progress = 1000;
  op.Total = 1000;
  op.Completed = progress;
  op.Detail = L"Scanning with your antivirus  \x00B7  ";
  op.Detail.Add_UInt32(progress / 10);
  op.Detail += L"%";
  Center_Update();
}

static void AddLines(UString &s, const UStringVector &v, unsigned limit)
{
  FOR_VECTOR (i, v)
  {
    if (i == limit)
    {
      s += L"\n  ...";
      break;
    }
    s += L"\n  ";
    s += v[i];
  }
}

static void Scan_OnDone(CScanResult *res)
{
  const HWND owner = g_ShellMode ? NULL : g_Main;
  const int index = Op_Find(res->OpId);
  if (index >= 0)
  {
    COp &op = g_Ops[(unsigned)index];
    op.ElapsedMs = res->ElapsedMs;
    op.Total = 0;
    if (res->Cancelled)
    {
      op.State = k_Op_Cancelled;
      op.Detail = L"Scan was cancelled";
    }
    else if (!res->Threats.IsEmpty() || !res->ThreatFiles.IsEmpty())
    {
      op.State = k_Op_ScanThreat;
      op.Detail = L"Threat found: ";
      op.Detail += res->Threats.IsEmpty() ? UString(L"see details") : res->Threats[0];
    }
    else if (res->Engine == k_ScanEngine_None)
    {
      // we must not say "safe", if nothing was scanned
      op.State = k_Op_ScanUnavailable;
      op.Detail = L"NOT scanned: no working antivirus was found";
    }
    else if (!res->SuspiciousNames.IsEmpty())
    {
      op.State = k_Op_ScanWarning;
      op.Detail = L"Deceptive file name: ";
      op.Detail += GetLeafName(res->SuspiciousNames[0]);
    }
    else if (res->NumFailed != 0)
    {
      op.State = k_Op_ScanWarning;
      op.Detail = L"No threats found, but ";
      op.Detail.Add_UInt32(res->NumFailed);
      op.Detail += L" of ";
      op.Detail.Add_UInt32(res->NumFilesTotal);
      op.Detail += L" files could not be read";
    }
    else
    {
      op.State = k_Op_ScanClean;
      op.Detail = L"No threats found  \x00B7  ";
      op.Detail.Add_UInt32(res->NumFiles);
      op.Detail += res->NumFiles == 1 ? L" file  \x00B7  " : L" files  \x00B7  ";
      op.Detail += FormatDuration(res->ElapsedMs);
    }
    Hist_Add(op);
    Center_Show(true);
    Center_Update();
  }

  if (!res->Cancelled && (!res->Threats.IsEmpty() || !res->ThreatFiles.IsEmpty()))
  {
    UString m (L"Your antivirus found a threat in the files that were just transferred.\n");
    if (!res->Threats.IsEmpty())
    {
      m += L"\nThreat:";
      AddLines(m, res->Threats, 8);
      m += L"\n";
    }
    if (!res->ThreatFiles.IsEmpty())
    {
      m += L"\nFiles:";
      AddLines(m, res->ThreatFiles, 12);
      m += L"\n\nDo you want to delete these files now?";
      if (MessageBoxW(owner, m, BLUNT_APP_NAME L" - Safety scan",
          MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2 | MB_SETFOREGROUND) == IDYES)
      {
        unsigned numFailed = 0;
        FOR_VECTOR (i, res->ThreatFiles)
        {
          const UString &path = res->ThreatFiles[i];
          SetFileAttributesW(path, FILE_ATTRIBUTE_NORMAL);
          if (!DeleteFileW(path) && GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES)
            numFailed++;
        }
        if (numFailed != 0)
          MessageBoxW(owner, L"Some files could not be deleted.", BLUNT_APP_NAME, MB_ICONERROR);
        if (!g_ShellMode)
          g_App.RefreshAllPanels();
      }
    }
    else
      MessageBoxW(owner, m, BLUNT_APP_NAME L" - Safety scan", MB_ICONWARNING | MB_SETFOREGROUND);
  }
  else if (!res->Cancelled && !res->SuspiciousNames.IsEmpty())
  {
    UString m (L"These transferred files have deceptive names (hidden real extension). "
        L"Don't open them unless you trust the source.\n");
    AddLines(m, res->SuspiciousNames, 12);
    MessageBoxW(owner, m, BLUNT_APP_NAME L" - Safety scan", MB_ICONWARNING | MB_SETFOREGROUND);
  }
  delete res;
}



void Down_OnFinished(const UString &name, const UString &path, bool ok, const UString &detail)
{
  COp op;
  op.State = ok ? k_Op_Done : k_Op_Errors;
  op.Title = L"Download: ";
  op.Title += name;
  op.Detail = detail;
  op.Dst = path;
  Hist_Add(op);
  if (ok && !path.IsEmpty() && Set_Get(k_Set_DlScan))
  {
    UStringVector paths;
    paths.Add(path);
    const bool enabled = g_ScanEnabled;
    g_ScanEnabled = true;
    Scan_Start(paths, UString());
    g_ScanEnabled = enabled;
  }
  Chrome_Invalidate();
}


// ---------- updates ----------

static const UINT k_Msg_Update = WM_APP + 0x219; // lParam : (CUpdateJob *)

struct CUpdateJob
{
  HWND Wnd;
  bool Manual;   // the user has called the command
  bool Install;  // download and install. Otherwise it only checks
  int OpId;
  CUpdateInfo Info;
  UString Error;
  CUpdateJob(): Wnd(NULL), Manual(false), Install(false), OpId(0) {}
};

static bool g_Update_Running;

static DWORD WINAPI Update_Thread(LPVOID param)
{
  CUpdateJob *job = (CUpdateJob *)param;
  if (!job->Install)
    job->Error = Update_Check(job->Info);
  else
  {
    UString dir;
    job->Error = Update_Download(job->Info, dir);
    if (job->Error.IsEmpty())
      job->Error = Update_Install(dir);
  }
  if (!PostMessageW(job->Wnd, k_Msg_Update, 0, (LPARAM)job))
    delete job;
  return 0;
}

static void Update_StartThread(CUpdateJob *job)
{
  job->Wnd = g_Main;
  const HANDLE h = CreateThread(NULL, 0, Update_Thread, job, 0, NULL);
  g_Update_Running = (h != NULL);
  if (h)
    CloseHandle(h);
  else
    delete job;
}

static UInt32 Update_GetDay()
{
  FILETIME ft;
  GetSystemTimeAsFileTime(&ft);
  const UInt64 v = ((UInt64)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
  return (UInt32)(v / ((UInt64)10000000 * 24 * 3600));
}

static DWORD Update_LoadDay()
{
  DWORD v = 0, size = sizeof(v);
  if (RegGetValueW(HKEY_CURRENT_USER, k_RegPath, L"UpdateCheckDay", RRF_RT_REG_DWORD, NULL, &v, &size) != ERROR_SUCCESS)
    return 0;
  return v;
}

static void Update_SaveValue(const wchar_t *name, DWORD type, const void *data, DWORD size)
{
  HKEY key;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, k_RegPath, 0, NULL, 0, KEY_SET_VALUE, NULL, &key, NULL) != ERROR_SUCCESS)
    return;
  RegSetValueExW(key, name, 0, type, (const BYTE *)data, size);
  RegCloseKey(key);
}

// automatic check: once a day
static void Update_AutoCheck()
{
  if (!g_AutoUpdate || g_Update_Running || !Update_IsInstalledCopy())
    return;
  const DWORD day = Update_GetDay();
  if (Update_LoadDay() == day)
    return;
  Update_SaveValue(L"UpdateCheckDay", REG_DWORD, &day, sizeof(day));
  Update_StartThread(new CUpdateJob);
}

static void Update_ManualCheck()
{
  if (g_Update_Running)
  {
    MessageBoxW(g_Main, L"The update is in progress already.", BLUNT_APP_NAME, MB_ICONINFORMATION);
    return;
  }
  CUpdateJob *job = new CUpdateJob;
  job->Manual = true;
  Update_StartThread(job);
}

static bool Update_IsSkipped(const UString &version)
{
  wchar_t s[64];
  DWORD size = sizeof(s);
  return RegGetValueW(HKEY_CURRENT_USER, k_RegPath, L"UpdateSkip", RRF_RT_REG_SZ, NULL, s, &size) == ERROR_SUCCESS
      && version == s;
}

static void Update_OnChecked(const CUpdateJob &job)
{
  if (!job.Error.IsEmpty())
  {
    if (job.Manual)
      MessageBoxW(g_Main, job.Error, BLUNT_APP_NAME L" - Update", MB_ICONWARNING);
    return;
  }
  const UString cur = GetUnicodeString(AString(BLUNT_VERSION));
  if (!job.Info.IsNewer)
  {
    if (job.Manual)
    {
      UString m (L"You have the latest version: ");
      m += cur;
      MessageBoxW(g_Main, m, BLUNT_APP_NAME L" - Update", MB_ICONINFORMATION);
    }
    return;
  }
  if (!job.Manual)
  {
    if (Update_IsSkipped(job.Info.Version))
      return;
    if (!IsWindowEnabled(g_Main))
    {
      // another message is open now, so we ask after the next check
      const DWORD day = 0;
      Update_SaveValue(L"UpdateCheckDay", REG_DWORD, &day, sizeof(day));
      return;
    }
  }
  UString m (L"BluntFileBrowser ");
  m += job.Info.Version;
  m += L" is available. You have ";
  m += cur;
  m += L".\n\n";
  if (!Update_IsInstalledCopy())
  {
    // this copy was not installed by installer
    m += L"Do you want to open the download page?";
    if (MessageBoxW(g_Main, m, BLUNT_APP_NAME L" - Update", MB_ICONQUESTION | MB_YESNO) == IDYES)
      ShellExecuteW(g_Main, NULL, BLUNT_RELEASES_PAGE, NULL, NULL, SW_SHOWNORMAL);
    return;
  }
  m += L"Do you want to install it now? You can keep working while it installs.";
  if (!job.Manual)
    m += L"\n\nIf you choose No, you will be asked again only for the next version.";
  if (MessageBoxW(g_Main, m, BLUNT_APP_NAME L" - Update", MB_ICONQUESTION | MB_YESNO) != IDYES)
  {
    if (!job.Manual)
      Update_SaveValue(L"UpdateSkip", REG_SZ, job.Info.Version.Ptr(),
          (job.Info.Version.Len() + 1) * (DWORD)sizeof(wchar_t));
    return;
  }
  if (!g_Main)
    return;
  CUpdateJob *job2 = new CUpdateJob;
  job2->Install = true;
  job2->Info = job.Info;
  job2->OpId = g_Op_NextId++;
  {
    COp &op = g_Ops.AddNew();
    op.Id = job2->OpId;
    op.External = true;
    op.Title = L"Updating to version ";
    op.Title += job.Info.Version;
    op.Detail = L"Downloading and installing...";
  }
  Op_Trim();
  Update_StartThread(job2);
  Center_Show(true);
  Center_Update();
}

static void Update_OnInstalled(const CUpdateJob &job)
{
  const int index = Op_Find(job.OpId);
  if (index >= 0)
  {
    COp &op = g_Ops[(unsigned)index];
    op.State = job.Error.IsEmpty() ? k_Op_Done : k_Op_Errors;
    op.Detail = job.Error.IsEmpty() ? UString(L"Installed") : job.Error;
    Hist_Add(op);
    Center_Update();
  }
  if (!job.Error.IsEmpty())
  {
    UString m = job.Error;
    m += L"\n\nYour current version still works. Do you want to open the download page?";
    if (MessageBoxW(g_Main, m, BLUNT_APP_NAME L" - Update", MB_ICONWARNING | MB_YESNO) == IDYES)
      ShellExecuteW(g_Main, NULL, BLUNT_RELEASES_PAGE, NULL, NULL, SW_SHOWNORMAL);
    return;
  }
  UString m (L"Version ");
  m += job.Info.Version;
  m += L" is installed. ";
  if (Op_GetRunning())
  {
    m += L"It starts when you open BluntFileBrowser the next time.";
    MessageBoxW(g_Main, m, BLUNT_APP_NAME L" - Update", MB_ICONINFORMATION);
    return;
  }
  m += L"Do you want to restart BluntFileBrowser now?";
  if (MessageBoxW(g_Main, m, BLUNT_APP_NAME L" - Update", MB_ICONQUESTION | MB_YESNO) != IDYES || !g_Main)
    return;
  wchar_t exe[MAX_PATH + 2];
  const DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", exe, MAX_PATH);
  if (len == 0 || len >= MAX_PATH)
    return;
  // the file of running program was renamed by installer
  UString path (exe);
  path += L"\\Programs\\BluntFileBrowser\\BluntFileBrowser.exe";
  g_Session_Enabled = true; // new process opens the tabs of this window
  Session_Save();
  if ((INT_PTR)ShellExecuteW(g_Main, NULL, path, NULL, NULL, SW_SHOWNORMAL) > 32)
    PostMessageW(g_Main, WM_CLOSE, 0, 0);
}

static void Update_OnMessage(CUpdateJob *job)
{
  g_Update_Running = false;
  if (job->Install)
    Update_OnInstalled(*job);
  else
    Update_OnChecked(*job);
  delete job;
}


// ---------- commands of File Explorer menu ----------

static LRESULT CALLBACK ShellMode_WndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
  if (message == k_Msg_ExtDone)
  {
    Ext_OnDone((int)wParam, (DWORD)lParam);
    return 0;
  }
  if (message == k_Msg_ScanDone)
  {
    Scan_OnDone((CScanResult *)lParam);
    return 0;
  }
  return DefWindowProcW(hwnd, message, wParam, lParam);
}

void Shell_Begin()
{
  Settings_Load();
  WNDCLASSW wc;
  memset(&wc, 0, sizeof(wc));
  wc.lpfnWndProc = ShellMode_WndProc;
  wc.hInstance = g_hInstance;
  wc.lpszClassName = L"BluntFileBrowser::ShellMode";
  RegisterClassW(&wc);
  g_ShellMode = true;
  g_Main = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, g_hInstance, NULL);
}

void Shell_WaitOperations()
{
  MSG msg;
  while (g_Main && Op_GetRunning() && GetMessageW(&msg, NULL, 0, 0) > 0)
  {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
}


// ---------- window of recent operations ----------

enum { k_HistId_List = 100, k_HistId_Open, k_HistId_Clear };

static HWND g_HistList;
static CObjectVector<CHistItem> g_HistItems; // new items are first

static void Hist_Reload()
{
  CObjectVector<CHistItem> items;
  Hist_Load(items);
  g_HistItems.Clear();
  for (unsigned i = items.Size(); i != 0 && g_HistItems.Size() < k_Hist_NumItems_Max;)
    g_HistItems.Add(items[--i]);
  ListView_SetItemCountEx(g_HistList, (int)g_HistItems.Size(), 0);
  InvalidateRect(g_HistList, NULL, TRUE);
  EnableWindow(GetDlgItem(g_HistWnd, k_HistId_Clear), !g_HistItems.IsEmpty());
}

static void Hist_Layout()
{
  RECT rc;
  GetClientRect(g_HistWnd, &rc);
  const int barH = S(48);
  MoveWindow(g_HistList, 0, 0, rc.right, rc.bottom - barH, TRUE);
  const int y = rc.bottom - barH + S(9);
  MoveWindow(GetDlgItem(g_HistWnd, k_HistId_Open), S(12), y, S(130), S(30), TRUE);
  MoveWindow(GetDlgItem(g_HistWnd, k_HistId_Clear), rc.right - S(12) - S(130), y, S(130), S(30), TRUE);
}

bool Hist_IsDir(const UString &path)
{
  const DWORD attrib = GetFileAttributesW(path);
  return attrib != INVALID_FILE_ATTRIBUTES && (attrib & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

static void Hist_OpenSelected()
{
  const int index = ListView_GetNextItem(g_HistList, -1, LVNI_SELECTED);
  if (index < 0 || (unsigned)index >= g_HistItems.Size())
    return;
  const CHistItem &item = g_HistItems[(unsigned)index];
  UString path = item.Dst.IsEmpty() ? item.Src : item.Dst;
  if (!path.IsEmpty() && !Hist_IsDir(path))
    path.DeleteFrom((unsigned)(path.ReverseFind_PathSepar() + 1));
  if (path.IsEmpty() || !Hist_IsDir(path))
  {
    MessageBoxW(g_HistWnd, path.IsEmpty() ?
        L"The folder of this operation is not known." :
        L"This folder doesn't exist anymore.", BLUNT_APP_NAME, MB_ICONINFORMATION);
    return;
  }
  NavigateTo(path);
  SetForegroundWindow(g_Main);
}

static LRESULT CALLBACK Hist_WndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
  switch (message)
  {
    case WM_ERASEBKGND:
    {
      RECT rc;
      GetClientRect(hwnd, &rc);
      FillR((HDC)wParam, rc, k_Clr_Window);
      return 1;
    }
    case WM_SIZE:
      if (g_HistWnd)
        Hist_Layout();
      return 0;
    case WM_GETMINMAXINFO:
      ((MINMAXINFO *)lParam)->ptMinTrackSize.x = S(420);
      ((MINMAXINFO *)lParam)->ptMinTrackSize.y = S(240);
      return 0;
    case WM_SETFOCUS:
      SetFocus(g_HistList);
      return 0;
    case WM_COMMAND:
      if (LOWORD(wParam) == k_HistId_Open)
        Hist_OpenSelected();
      else if (LOWORD(wParam) == k_HistId_Clear)
      {
        if (MessageBoxW(hwnd, L"Clear the list of recent operations?\nYour files are not changed.",
            BLUNT_APP_NAME, MB_ICONQUESTION | MB_YESNO) == IDYES)
        {
          DeleteFileW(Hist_GetPath(false));
          Hist_Reload();
        }
        SetFocus(g_HistList);
      }
      return 0;
    case WM_NOTIFY:
    {
      LRESULT result;
      if (ListView_OnNotify(g_HistList, lParam, result))
        return result;
      const NMHDR *hdr = (const NMHDR *)lParam;
      if (hdr->hwndFrom != g_HistList)
        break;
      if (hdr->code == LVN_GETDISPINFOW)
      {
        LVITEMW &item = ((NMLVDISPINFOW *)lParam)->item;
        if ((item.mask & LVIF_TEXT) && (unsigned)item.iItem < g_HistItems.Size())
        {
          const CHistItem &h = g_HistItems[(unsigned)item.iItem];
          wchar_t time[64];
          lstrcpynW(time, h.Time, 60);
          Time_FixText(time);
          const UString timeString (time);
          const UString &s =
              item.iSubItem == 0 ? timeString :
              item.iSubItem == 1 ? h.Title :
              item.iSubItem == 2 ? h.Detail :
              item.iSubItem == 3 ? h.Src : h.Dst;
          lstrcpynW(item.pszText, s, item.cchTextMax);
        }
        return 0;
      }
      if (hdr->code == (UINT)NM_CUSTOMDRAW)
      {
        NMLVCUSTOMDRAW *cd = (NMLVCUSTOMDRAW *)lParam;
        if (cd->nmcd.dwDrawStage == CDDS_PREPAINT)
          return CDRF_NOTIFYITEMDRAW;
        if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT && cd->nmcd.dwItemSpec < g_HistItems.Size())
        {
          const int state = g_HistItems[(unsigned)cd->nmcd.dwItemSpec].State;
          if (state == k_Op_Errors || state == k_Op_ScanThreat)
            cd->clrText = k_Clr_Red;
          else if (state == k_Op_ScanWarning || state == k_Op_ScanUnavailable)
            cd->clrText = k_Clr_Yellow;
          else if (state == k_Op_Cancelled)
            cd->clrText = k_Clr_TextDim;
        }
        return CDRF_DODEFAULT;
      }
      if (hdr->code == (UINT)NM_DBLCLK || hdr->code == (UINT)NM_RETURN)
        Hist_OpenSelected();
      else if (hdr->code == LVN_KEYDOWN && ((const NMLVKEYDOWN *)lParam)->wVKey == VK_ESCAPE)
        PostMessageW(hwnd, WM_CLOSE, 0, 0);
      return 0;
    }
    case WM_DESTROY:
      g_HistWnd = NULL;
      g_HistList = NULL;
      g_HistItems.Clear();
      return 0;
  }
  return DefWindowProcW(hwnd, message, wParam, lParam);
}

static void Hist_Show()
{
  if (g_HistWnd)
  {
    ShowWindow(g_HistWnd, IsIconic(g_HistWnd) ? SW_RESTORE : SW_SHOW);
    SetForegroundWindow(g_HistWnd);
    return;
  }
  static const wchar_t * const k_Class = L"BluntFileBrowser::History";
  WNDCLASSW wc;
  memset(&wc, 0, sizeof(wc));
  wc.lpfnWndProc = Hist_WndProc;
  wc.hInstance = g_hInstance;
  wc.hCursor = LoadCursor(NULL, IDC_ARROW);
  wc.hIcon = (HICON)GetClassLongPtrW(g_Main, GCLP_HICON);
  wc.lpszClassName = k_Class;
  RegisterClassW(&wc); // it fails, if the class was registered already

  RECT r;
  GetWindowRect(g_Main, &r);
  const int w = S(900), h = S(480);
  const HWND hwnd = CreateWindowExW(0, k_Class, L"Recent operations",
      WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
      r.left + (r.right - r.left - w) / 2, r.top + (r.bottom - r.top - h) / 2, w, h,
      g_Main, NULL, g_hInstance, NULL);
  if (!hwnd)
    return;
  ApplyDarkTitleBar(hwnd);
  g_HistList = CreateWindowExW(0, WC_LISTVIEWW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP
      | LVS_REPORT | LVS_OWNERDATA | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
      0, 0, 10, 10, hwnd, (HMENU)(UINT_PTR)k_HistId_List, g_hInstance, NULL);
  ListView_SetExtendedListViewStyle(g_HistList, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP);
  ThemeOwnListView(g_HistList);
  static const struct { const wchar_t *Name; int Width; } k_Cols[] =
  {
    { L"Time", 130 }, { L"Operation", 270 }, { L"Result", 180 }, { L"From", 150 }, { L"To", 150 }
  };
  for (unsigned i = 0; i < Z7_ARRAY_SIZE(k_Cols); i++)
  {
    LVCOLUMNW col;
    memset(&col, 0, sizeof(col));
    col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
    col.pszText = (LPWSTR)(void *)k_Cols[i].Name;
    col.cx = S(k_Cols[i].Width);
    col.iSubItem = (int)i;
    SendMessageW(g_HistList, LVM_INSERTCOLUMNW, i, (LPARAM)&col);
  }
  for (unsigned i = 0; i < 2; i++)
  {
    const HWND b = CreateWindowExW(0, L"BUTTON", i == 0 ? L"Open folder" : L"Clear list",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 10, 10, hwnd,
        (HMENU)(UINT_PTR)(i == 0 ? k_HistId_Open : k_HistId_Clear), g_hInstance, NULL);
    ThemeButton(b);
    SendMessageW(b, WM_SETFONT, (WPARAM)g_Font, TRUE);
  }
  g_HistWnd = hwnd;
  Hist_Layout();
  Hist_Reload();
  ShowWindow(hwnd, SW_SHOW);
  SetFocus(g_HistList);
}


// ---------- Status Center : window ----------

enum
{
  k_CHit_Clear = 1,
  k_CHit_History,
  k_CHit_Files,
  k_CHit_Pause,
  k_CHit_Cancel,
  k_CHit_Dismiss
};

static CRecordVector<CHit> g_Center_Hits;
static int g_Center_Hot_Kind, g_Center_Hot_Index;
static bool g_Center_Tracking;
static bool g_Center_Visible;

static const int k_Center_Footer_H = 42;

static int Op_GetCardHeight(const COp &op)
{
  if (op.State == k_Op_Active)
    return S((op.Src.IsEmpty() && op.Dst.IsEmpty()) ? 92 : 128);
  if (op.State == k_Op_Scanning)
    return S(76);
  return S(62);
}

static int Center_GetHeight()
{
  int h = S(52);
  if (g_Ops.IsEmpty())
    return h + S(56) + S(k_Center_Footer_H);
  FOR_VECTOR (i, g_Ops)
    h += Op_GetCardHeight(g_Ops[i]) + S(8);
  return h + S(k_Center_Footer_H);
}

static void Center_Layout()
{
  if (!g_Center || !g_Main)
    return;
  RECT rc;
  GetClientRect(g_Main, &rc);
  POINT pt;
  pt.x = rc.right - S(k_Center_W) - S(10);
  pt.y = S(k_Cap_H + k_TabBar_H + k_Nav_H) + S(4);
  ClientToScreen(g_Main, &pt);
  int h = Center_GetHeight();
  const int maxH = rc.bottom - S(k_Cap_H + k_TabBar_H + k_Nav_H) - S(16);
  if (h > maxH)
    h = maxH;
  if (h < S(120))
    h = S(120);
  SetWindowPos(g_Center, NULL, pt.x, pt.y, S(k_Center_W), h, SWP_NOZORDER | SWP_NOACTIVATE);
  const HRGN rgn = CreateRoundRectRgn(0, 0, S(k_Center_W) + 1, h + 1, S(10), S(10));
  SetWindowRgn(g_Center, rgn, TRUE);
}

static void Center_Show(bool show)
{
  if (!g_Center)
    return;
  g_Center_Visible = show;
  if (show)
  {
    Center_Layout();
    ShowWindow(g_Center, SW_SHOWNOACTIVATE);
  }
  else
    ShowWindow(g_Center, SW_HIDE);
  Chrome_Invalidate();
}

static void Center_Update()
{
  if (g_Center && g_Center_Visible)
  {
    Center_Layout();
    InvalidateRect(g_Center, NULL, FALSE);
  }
  Chrome_Invalidate();
}

void DrawProgressBar(HDC dc, const RECT &r, UInt64 completed, UInt64 total, COLORREF color)
{
  FillR(dc, r, k_Clr_Active);
  if (total == 0 || total == (UInt64)(Int64)-1)
    return;
  if (completed > total)
    completed = total;
  RECT r2 = r;
  r2.right = r.left + (int)((double)(r.right - r.left) * (double)completed / (double)total);
  FillR(dc, r2, color);
}

static void Center_Paint(HWND hwnd)
{
  PAINTSTRUCT ps;
  const HDC hdc = BeginPaint(hwnd, &ps);
  RECT rc;
  GetClientRect(hwnd, &rc);
  const HDC dc = CreateCompatibleDC(hdc);
  const HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
  const HGDIOBJ oldBmp = SelectObject(dc, bmp);
  g_Center_Hits.Clear();

  FillR(dc, rc, k_Clr_Window);
  {
    RECT r = rc;
    r.right--; r.bottom--;
    RoundR(dc, rc, S(10), k_Clr_Window, k_Clr_Border);
  }

  const int pad = S(12);
  {
    RECT r = MakeRect(pad + S(2), S(8), S(160), S(34));
    Text(dc, g_FontBold, k_Clr_Text, r, L"Status Center", DT_LEFT | DT_VCENTER);
    const wchar_t *clearText = L"Clear completed";
    const int w = TextWidth(dc, g_Font, clearText) + S(20);
    RECT rb = MakeRect(rc.right - pad - w, S(10), w, S(28));
    const bool hot = (g_Center_Hot_Kind == k_CHit_Clear);
    RoundR(dc, rb, S(8), hot ? k_Clr_Hover : k_Clr_Card, k_Clr_Border);
    Text(dc, g_Font, k_Clr_Text, rb, clearText, DT_CENTER | DT_VCENTER);
    CHit h;
    h.r = rb; h.Kind = k_CHit_Clear; h.Index = 0;
    g_Center_Hits.Add(h);
  }

  int y = S(48);
  if (g_Ops.IsEmpty())
  {
    RECT r = MakeRect(pad, y, rc.right - pad * 2, S(44));
    Text(dc, g_Font, k_Clr_TextDim, r, L"No recent operations", DT_CENTER | DT_VCENTER);
  }

  for (unsigned k = g_Ops.Size(); k != 0;)
  {
    const COp &op = g_Ops[--k];
    const int cardH = Op_GetCardHeight(op);
    if (y + cardH > rc.bottom - S(k_Center_Footer_H))
      break;
    RECT card = MakeRect(pad, y, rc.right - pad * 2, cardH);
    RoundR(dc, card, S(8), k_Clr_Card, k_Clr_Border);

    wchar_t glyph = k_Gl_Sync;
    COLORREF glyphColor = k_Clr_Accent;
    switch (op.State)
    {
      case k_Op_Done:
      case k_Op_ScanClean: glyph = k_Gl_Check; glyphColor = k_Clr_Green; break;
      case k_Op_Cancelled: glyph = k_Gl_Close; glyphColor = k_Clr_TextDim; break;
      case k_Op_Errors:
      case k_Op_ScanThreat: glyph = k_Gl_Error; glyphColor = k_Clr_Red; break;
      case k_Op_ScanWarning:
      case k_Op_ScanUnavailable: glyph = k_Gl_Warning; glyphColor = k_Clr_Yellow; break;
      case k_Op_Scanning: glyph = k_Gl_Shield; break;
    }
    {
      RECT r = MakeRect(card.left + S(8), card.top + S(8), S(24), S(22));
      Glyph(dc, r, glyph, glyphColor);
    }

    // buttons in right top corner
    int xBut = card.right - S(8);
    if (!op.External || !op.IsRunning())
    {
      xBut -= S(24);
      RECT r = MakeRect(xBut, card.top + S(7), S(24), S(24));
      const int kind = op.IsRunning() ? k_CHit_Cancel : k_CHit_Dismiss;
      const bool hot = (g_Center_Hot_Kind == kind && g_Center_Hot_Index == op.Id);
      if (hot)
        RoundR(dc, r, S(6), k_Clr_Active, k_Clr_Active);
      Glyph(dc, r, k_Gl_Close, hot ? k_Clr_Text : k_Clr_TextDim, g_FontIconSmall);
      CHit h;
      h.r = r; h.Kind = kind; h.Index = op.Id;
      g_Center_Hits.Add(h);
    }
    if (op.State == k_Op_Active && op.Dlg)
    {
      xBut -= S(26);
      RECT r = MakeRect(xBut, card.top + S(7), S(24), S(24));
      const bool hot = (g_Center_Hot_Kind == k_CHit_Pause && g_Center_Hot_Index == op.Id);
      if (hot)
        RoundR(dc, r, S(6), k_Clr_Active, k_Clr_Active);
      Glyph(dc, r, op.Paused ? k_Gl_Play : k_Gl_Pause, hot ? k_Clr_Text : k_Clr_TextDim, g_FontIconSmall);
      CHit h;
      h.r = r; h.Kind = k_CHit_Pause; h.Index = op.Id;
      g_Center_Hits.Add(h);
    }
    if (op.State == k_Op_Active && op.Dlg && NBluntList::GetNumFiles() > 1)
    {
      // list of files
      xBut -= S(26);
      RECT r = MakeRect(xBut, card.top + S(7), S(24), S(24));
      const bool hot = (g_Center_Hot_Kind == k_CHit_Files && g_Center_Hot_Index == op.Id);
      if (hot)
        RoundR(dc, r, S(6), k_Clr_Active, k_Clr_Active);
      Glyph(dc, r, 0xE8FD, hot ? k_Clr_Text : k_Clr_TextDim, g_FontIconSmall);
      CHit h;
      h.r = r; h.Kind = k_CHit_Files; h.Index = op.Id;
      g_Center_Hits.Add(h);
    }

    const int xText = card.left + S(38);
    const int wText = xBut - S(4) - xText;
    int yy = card.top + S(8);
    {
      RECT r = MakeRect(xText, yy, wText, S(22));
      Text(dc, g_Font, k_Clr_Text, r, op.Title, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
      yy += S(24);
    }
    const int wFull = card.right - S(12) - xText;
    if (op.State == k_Op_Active)
    {
      if (!op.Src.IsEmpty())
      {
        UString s (L"Source:  ");
        s += op.Src;
        RECT r = MakeRect(xText, yy, wFull, S(17));
        Text(dc, g_FontSmall, k_Clr_TextDim, r, s, DT_LEFT | DT_VCENTER | DT_PATH_ELLIPSIS);
        yy += S(17);
      }
      if (!op.Dst.IsEmpty())
      {
        UString s (L"Destination:  ");
        s += op.Dst;
        RECT r = MakeRect(xText, yy, wFull, S(17));
        Text(dc, g_FontSmall, k_Clr_TextDim, r, s, DT_LEFT | DT_VCENTER | DT_PATH_ELLIPSIS);
        yy += S(17);
      }
      yy += S(6);
      {
        RECT r = MakeRect(xText, yy, wFull, S(4));
        DrawProgressBar(dc, r, op.Completed, op.Total, op.Paused ? k_Clr_Yellow : k_Clr_Accent);
        yy += S(10);
      }
      {
        RECT r = MakeRect(xText, yy, wFull, S(18));
        Text(dc, g_FontSmall, k_Clr_TextDim, r, Op_GetProgressText(op), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
        yy += S(18);
      }
      if (!op.Detail.IsEmpty())
      {
        RECT r = MakeRect(xText, yy, wFull, S(17));
        Text(dc, g_FontSmall, k_Clr_Disabled, r, GetLeafName(op.Detail), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
      }
    }
    else
    {
      if (op.State == k_Op_Scanning)
      {
        RECT r = MakeRect(xText, yy + S(1), wFull, S(4));
        DrawProgressBar(dc, r, op.Completed, op.Total == 0 ? 1 : op.Total, k_Clr_Accent);
        yy += S(10);
      }
      COLORREF color = k_Clr_TextDim;
      if (op.State == k_Op_Done || op.State == k_Op_ScanClean) color = k_Clr_Accent;
      else if (op.State == k_Op_Errors || op.State == k_Op_ScanThreat) color = k_Clr_Red;
      else if (op.State == k_Op_ScanWarning || op.State == k_Op_ScanUnavailable) color = k_Clr_Yellow;
      RECT r = MakeRect(xText, yy, wFull, S(20));
      Text(dc, g_FontSmall, color, r, op.Detail, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
    }
    y += cardH + S(8);
  }

  {
    const RECT r = MakeRect(pad, rc.bottom - S(k_Center_Footer_H) + S(2), rc.right - pad * 2, S(30));
    const bool hot = (g_Center_Hot_Kind == k_CHit_History);
    RoundR(dc, r, S(8), hot ? k_Clr_Hover : k_Clr_Window, hot ? k_Clr_Border : k_Clr_Window);
    Text(dc, g_Font, k_Clr_Accent, r, L"See all recent operations", DT_CENTER | DT_VCENTER);
    CHit h;
    h.r = r; h.Kind = k_CHit_History; h.Index = 0;
    g_Center_Hits.Add(h);
  }

  BitBlt(hdc, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
  SelectObject(dc, oldBmp);
  DeleteObject(bmp);
  DeleteDC(dc);
  EndPaint(hwnd, &ps);
}

static void Center_OnClick(int kind, int id)
{
  if (kind == k_CHit_History)
  {
    Hist_Show();
    return;
  }
  if (kind == k_CHit_Clear)
  {
    for (unsigned i = g_Ops.Size(); i != 0;)
      if (!g_Ops[--i].IsRunning())
        g_Ops.Delete(i);
    Center_Update();
    return;
  }
  const int index = Op_Find(id);
  if (index < 0)
    return;
  COp &op = g_Ops[(unsigned)index];
  switch (kind)
  {
    case k_CHit_Dismiss:
      if (!op.IsRunning())
        g_Ops.Delete((unsigned)index);
      Center_Update();
      break;
    case k_CHit_Pause:
      if (op.Dlg)
        PostMessageW(op.Dlg, WM_COMMAND, IDB_PAUSE, 0);
      break;
    case k_CHit_Files:
      if (op.Dlg)
        NBluntList::Wnd_Show(op.Dlg);
      break;
    case k_CHit_Cancel:
      if (op.State == k_Op_Scanning)
        ScanEngine_Cancel(op.Id);
      else if (op.Dlg)
        PostMessageW(op.Dlg, WM_COMMAND, IDCANCEL, 0);
      break;
  }
}

static LRESULT CALLBACK Center_WndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
  switch (message)
  {
    case WM_ERASEBKGND:
      return 1;
    case WM_PAINT:
      Center_Paint(hwnd);
      return 0;
    case WM_MOUSEACTIVATE:
      return MA_NOACTIVATE;
    case WM_MOUSEMOVE:
    {
      POINT pt;
      pt.x = GET_X_LPARAM(lParam);
      pt.y = GET_Y_LPARAM(lParam);
      int kind, index;
      FindHit(g_Center_Hits, pt, kind, index);
      if (kind != g_Center_Hot_Kind || index != g_Center_Hot_Index)
      {
        g_Center_Hot_Kind = kind;
        g_Center_Hot_Index = index;
        InvalidateRect(hwnd, NULL, FALSE);
      }
      if (!g_Center_Tracking)
      {
        TRACKMOUSEEVENT tme;
        tme.cbSize = sizeof(tme);
        tme.dwFlags = TME_LEAVE;
        tme.hwndTrack = hwnd;
        tme.dwHoverTime = 0;
        g_Center_Tracking = (TrackMouseEvent(&tme) != FALSE);
      }
      return 0;
    }
    case WM_MOUSELEAVE:
      g_Center_Tracking = false;
      g_Center_Hot_Kind = 0;
      g_Center_Hot_Index = -1;
      InvalidateRect(hwnd, NULL, FALSE);
      return 0;
    case WM_LBUTTONDOWN:
    {
      POINT pt;
      pt.x = GET_X_LPARAM(lParam);
      pt.y = GET_Y_LPARAM(lParam);
      int kind, index;
      if (FindHit(g_Center_Hits, pt, kind, index))
        Center_OnClick(kind, index);
      return 0;
    }
  }
  return DefWindowProcW(hwnd, message, wParam, lParam);
}


// ---------- address bar ----------

static UStringVector g_Crumb_Paths;
static RECT g_Addr_Rect;

static void GetCrumbs(const UString &path, UStringVector &names, UStringVector &paths)
{
  names.Clear();
  paths.Clear();
  if (IsHomePath(path))
    return;
  unsigned rootSize = NFile::NName::GetRootPrefixSize(path);
  if (rootSize == 0)
  {
    const int pos = path.Find(WCHAR_PATH_SEPARATOR);
    rootSize = (pos < 0) ? path.Len() : (unsigned)pos + 1;
  }
  if (rootSize > path.Len())
    rootSize = path.Len();
  UString sum = path.Left(rootSize);
  {
    UString name = sum;
    while (name.Len() > 1 && IS_PATH_SEPAR(name.Back()))
      name.DeleteBack();
    names.Add(name);
    paths.Add(sum);
  }
  unsigned pos = rootSize;
  while (pos < path.Len())
  {
    int end = path.Find(WCHAR_PATH_SEPARATOR, pos);
    if (end < 0)
      end = (int)path.Len();
    const UString name = path.Mid(pos, (unsigned)end - pos);
    pos = (unsigned)end + 1;
    if (name.IsEmpty())
      continue;
    sum += name;
    sum.Add_PathSepar();
    names.Add(name);
    paths.Add(sum);
  }
}

static void Addr_Hide()
{
  if (g_AddrEdit && g_AddrEdit_Visible)
  {
    g_AddrEdit_Visible = false;
    ShowWindow(g_AddrEdit, SW_HIDE);
    Chrome_Invalidate();
  }
}

static bool IsArcFileName(const UString &path);

static LRESULT CALLBACK AddrEdit_Proc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
  switch (message)
  {
    case WM_KEYDOWN:
      if (wParam == VK_RETURN)
      {
        PostMessageW(g_Main, k_Msg_AddrCommit, 1, 0);
        return 0;
      }
      if (wParam == VK_ESCAPE)
      {
        PostMessageW(g_Main, k_Msg_AddrCommit, 0, 0);
        return 0;
      }
      break;
    case WM_CHAR:
      if (wParam == VK_RETURN || wParam == VK_ESCAPE)
        return 0;
      break;
    case WM_KILLFOCUS:
      Addr_Hide();
      break;
  }
  return CallWindowProcW(g_AddrEdit_OrigProc, hwnd, message, wParam, lParam);
}

void FocusAddressBar()
{
  if (!g_AddrEdit)
    return;
  const int h = S(20);
  const int y = g_Addr_Rect.top + (g_Addr_Rect.bottom - g_Addr_Rect.top - h) / 2;
  MoveWindow(g_AddrEdit, g_Addr_Rect.left + S(12), y,
      g_Addr_Rect.right - g_Addr_Rect.left - S(24), h, FALSE);
  UString path = g_App.GetFocusedPanel()._currentFolderPrefix;
  SetWindowTextW(g_AddrEdit, path);
  g_AddrEdit_Visible = true;
  ShowWindow(g_AddrEdit, SW_SHOW);
  SetFocus(g_AddrEdit);
  SendMessageW(g_AddrEdit, EM_SETSEL, 0, -1);
  Chrome_Invalidate();
}

static void Addr_Commit(bool apply)
{
  UString path;
  if (apply)
  {
    wchar_t buf[2048];
    buf[0] = 0;
    GetWindowTextW(g_AddrEdit, buf, 2040);
    path = buf;
    path.Trim();
  }
  Addr_Hide();
  CPanel &panel = g_App.GetFocusedPanel();
  if (apply && !path.IsEmpty())
    panel.BindToPathAndRefresh(path);
  panel.SetFocusToList();
}


// ---------- search ----------

/* The search box of navigation bar:
     - when the user types, the list shows only the items with that text in the name.
     - Enter: search in all subfolders. The results are shown in separate window. */

bool Search_DoesMatch(const UString &filter, const wchar_t *name)
{
  if (filter.Find(L'*') >= 0 || filter.Find(L'?') >= 0)
    {
    UString f = filter, n = name;
    f.MakeLower_Ascii();
    n.MakeLower_Ascii();
    CharLowerBuffW(f.Ptr_non_const(), f.Len());
    CharLowerBuffW(n.Ptr_non_const(), n.Len());
    return DoesWildcardMatchName(f, n);
  }
  return StrStrIW(name, filter) != NULL;
}

bool ShowHiddenFiles() { return g_ShowHidden; }

static UString Search_GetText()
{
  wchar_t buf[300];
  buf[0] = 0;
  if (g_SearchEdit)
    GetWindowTextW(g_SearchEdit, buf, 290);
  UString s (buf);
  s.Trim();
  return s;
}

static void Search_SetText(const UString &s)
{
  if (!g_SearchEdit || Search_GetText() == s)
    return;
  g_Search_IgnoreChange = true;
  SetWindowTextW(g_SearchEdit, s);
  g_Search_IgnoreChange = false;
}

static void Search_ApplyFilter()
{
  KillTimer(g_Main, k_Timer_Search);
  CPanel &panel = g_App.GetFocusedPanel();
  const UString s = Search_GetText();
  if (panel._bluntFilter == s)
    return;
  panel._bluntFilter = s;
  panel._bluntFilterPath = panel._currentFolderPrefix;
  panel.RefreshListCtrl_SaveFocused(true);
  panel.Refresh_StatusBar();
  Chrome_Invalidate();
}

static void Search_Clear()
{
  Search_SetText(UString());
  Search_ApplyFilter();
}

static RECT Search_GetRect(const RECT &rc)
{
  int w = rc.right / 5;
  if (w < S(110)) w = S(110);
  if (w > S(250)) w = S(250);
  const int y = S(k_Cap_H + k_TabBar_H) + (S(k_Nav_H) - S(32)) / 2;
  return MakeRect(rc.right - S(86) - w, y, w, S(32));
}

static void Search_Layout()
{
  if (!g_SearchEdit)
    return;
  RECT rc;
  GetClientRect(g_Main, &rc);
  const RECT r = Search_GetRect(rc);
  const int h = S(20);
  MoveWindow(g_SearchEdit, r.left + S(12), r.top + (r.bottom - r.top - h) / 2,
      r.right - r.left - S(12 + 32), h, TRUE);
}

static LRESULT CALLBACK SearchEdit_Proc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
  switch (message)
  {
    case WM_KEYDOWN:
      if (wParam == VK_RETURN || wParam == VK_ESCAPE || wParam == VK_DOWN)
      {
        PostMessageW(g_Main, k_Msg_SearchKey, wParam, 0);
        return 0;
      }
      if (wParam == 'A' && GetKeyState(VK_CONTROL) < 0)
      {
        SendMessageW(hwnd, EM_SETSEL, 0, -1);
        return 0;
      }
      break;
    case WM_CHAR:
      if (wParam == VK_RETURN || wParam == VK_ESCAPE || wParam == 1)
        return 0;
      break;
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
      Chrome_Invalidate();
      break;
  }
  return CallWindowProcW(g_SearchEdit_OrigProc, hwnd, message, wParam, lParam);
}

struct CFoundItem
{
  UString Path;
  UInt64 Size;
  FILETIME Time;
  bool IsDir;
  int Icon;
};

struct CSearchJob
{
  bool IsTag;
  bool SkipHidden;
  bool SkipFolders;
  CObjectVector<CTagFile> TagFiles;
  HWND Wnd;
  LONG Id;
  UString Dir;
  UString Mask;
};

struct CSearchBatch
{
  LONG Id;
  CObjectVector<CFoundItem> Items;
  UStringVector MovedFrom, MovedTo; // tagged files
  UString Dir; // current folder
  UInt64 NumFiles;
  UInt64 NumDenied;
  bool Finished;
  bool LimitReached;
};

static const unsigned k_Find_NumItems_Max = 50000;
static const UINT k_Msg_FindBatch = WM_APP + 0x218; // lParam : (CSearchBatch *)
static volatile LONG g_Find_Id; // the thread stops, if its id is not current id
static HWND g_FindWnd, g_FindList;
static CObjectVector<CFoundItem> g_FindItems;
static UString g_Find_Status, g_Find_Dir, g_Find_Mask;
static bool g_Find_Running;
static bool g_Find_IsTag;
static UString g_Find_Title;

enum { k_FindId_List = 100, k_FindId_Open, k_FindId_Goto, k_FindId_Stop };

static CSearchBatch *Find_NewBatch(LONG id)
{
  CSearchBatch *b = new CSearchBatch;
  b->Id = id;
  b->NumFiles = 0;
  b->NumDenied = 0;
  b->Finished = false;
  b->LimitReached = false;
  return b;
}

static void Find_Send(HWND wnd, CSearchBatch *b)
{
  if (!PostMessageW(wnd, k_Msg_FindBatch, 0, (LPARAM)b))
    delete b;
}

static DWORD WINAPI Find_Thread(LPVOID param)
{
  CSearchJob *job = (CSearchJob *)param;
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
  SetThreadErrorMode_Blunt(SEM_FAILCRITICALERRORS, NULL);
  UStringVector dirs; // stack
  dirs.Add(job->Dir);
  UInt64 numFiles = 0, numDenied = 0;
  unsigned numFound = 0;
  DWORD tick = GetTickCount();
  CSearchBatch *batch = Find_NewBatch(job->Id);
  if (job->IsTag)
  {
    dirs.Clear();
    FOR_VECTOR (i, job->TagFiles)
    {
      if (g_Find_Id != job->Id)
        break;
      numFiles++;
      CTagFile f = job->TagFiles[i];
      WIN32_FILE_ATTRIBUTE_DATA a;
      if (!Tag_Resolve(f) || !GetFileAttributesExW(f.Path, GetFileExInfoStandard, &a))
        continue;
      if (!(f.Path == job->TagFiles[i].Path))
      {
        batch->MovedFrom.Add(job->TagFiles[i].Path);
        batch->MovedTo.Add(f.Path);
      }
      CFoundItem &item = batch->Items.AddNew();
      item.Path = f.Path;
      item.Size = ((UInt64)a.nFileSizeHigh << 32) | a.nFileSizeLow;
      item.Time = a.ftLastWriteTime;
      item.IsDir = (a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
      item.Icon = -2;
    }
  }
  while (!dirs.IsEmpty() && g_Find_Id == job->Id && numFound < k_Find_NumItems_Max)
  {
    const UString dir = dirs.Back();
    dirs.DeleteBack();
    UString mask = dir;
    if (dir.Len() >= MAX_PATH - 2 && !dir.IsPrefixedBy(L"\\\\"))
      mask = UString(L"\\\\?\\") + dir;
    mask += L'*';
    WIN32_FIND_DATAW fd;
    const HANDLE h = FindFirstFileExW(mask, FindExInfoBasic, &fd, FindExSearchNameMatch, NULL,
        FIND_FIRST_EX_LARGE_FETCH);
    if (h == INVALID_HANDLE_VALUE)
    {
      if (GetLastError() != ERROR_FILE_NOT_FOUND)
        numDenied++;
      continue;
    }
    do
    {
      const wchar_t *name = fd.cFileName;
      if (name[0] == '.' && (name[1] == 0 || (name[1] == '.' && name[2] == 0)))
        continue;
      if (job->SkipHidden && (fd.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) != 0)
        continue;
      numFiles++;
      const bool isDir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
      // links to folders can be recursive
      if (isDir && (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0)
      {
        UString sub = dir;
        sub += name;
        sub.Add_PathSepar();
        dirs.Add(sub);
      }
      if (!(isDir && job->SkipFolders) && Search_DoesMatch(job->Mask, name))
      {
        CFoundItem &item = batch->Items.AddNew();
        item.Path = dir + name;
        item.Size = ((UInt64)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
        item.Time = fd.ftLastWriteTime;
        item.IsDir = isDir;
        item.Icon = -2;
        if (++numFound >= k_Find_NumItems_Max)
          break;
      }
      if (GetTickCount() - tick >= 200)
      {
        tick = GetTickCount();
        batch->Dir = dir;
        batch->NumFiles = numFiles;
        batch->NumDenied = numDenied;
        Find_Send(job->Wnd, batch);
        batch = Find_NewBatch(job->Id);
      }
    }
    while (g_Find_Id == job->Id && FindNextFileW(h, &fd));
    FindClose(h);
  }
  batch->NumFiles = numFiles;
  batch->NumDenied = numDenied;
  batch->Finished = true;
  batch->LimitReached = (numFound >= k_Find_NumItems_Max);
  Find_Send(job->Wnd, batch);
  delete job;
  return 0;
}

static void Find_Layout()
{
  RECT rc;
  GetClientRect(g_FindWnd, &rc);
  const int barH = S(48), top = S(34);
  MoveWindow(g_FindList, 0, top, rc.right, rc.bottom - barH - top, TRUE);
  const int y = rc.bottom - barH + S(9);
  MoveWindow(GetDlgItem(g_FindWnd, k_FindId_Open), S(12), y, S(110), S(30), TRUE);
  MoveWindow(GetDlgItem(g_FindWnd, k_FindId_Goto), S(132), y, S(150), S(30), TRUE);
  MoveWindow(GetDlgItem(g_FindWnd, k_FindId_Stop), rc.right - S(12) - S(110), y, S(110), S(30), TRUE);
  InvalidateRect(g_FindWnd, NULL, TRUE);
}

static void Find_Start(const UString &dir, const UString &mask, UInt32 tagId = 0)
{
  g_FindItems.Clear();
  ListView_SetItemCountEx(g_FindList, 0, 0);
  g_Find_Dir = dir;
  g_Find_Mask = mask;
  CSearchJob *job = new CSearchJob;
  job->Wnd = g_FindWnd;
  job->Id = InterlockedIncrement(&g_Find_Id);
  job->Dir = dir;
  job->Mask = mask;
  job->IsTag = (tagId != 0);
  job->SkipHidden = !Set_Get(k_Set_SearchHidden);
  job->SkipFolders = !Set_Get(k_Set_SearchFolders);
  if (tagId != 0)
    Tags_GetFiles(tagId, job->TagFiles);
  g_Find_IsTag = job->IsTag;
  UString title (tagId != 0 ? L"Tag \"" : L"Search for \"");
  title += mask;
  title += L"\"";
  if (tagId == 0)
  {
    title += L" in ";
    title += dir;
  }
  SetWindowTextW(g_FindWnd, title);
  g_Find_Title = title;
  const HANDLE h = CreateThread(NULL, 0, Find_Thread, job, 0, NULL);
  g_Find_Running = (h != NULL);
  g_Find_Status = g_Find_Running ? L"Searching..." : L"The search can not be started";
  if (h)
    CloseHandle(h);
  else
    delete job;
  EnableWindow(GetDlgItem(g_FindWnd, k_FindId_Stop), g_Find_Running);
  InvalidateRect(g_FindWnd, NULL, TRUE);
}

static void Find_OnBatch(CSearchBatch *b)
{
  if (b->Id == g_Find_Id)
  {
    FOR_VECTOR (i, b->Items)
      g_FindItems.Add(b->Items[i]);
    if (!b->Items.IsEmpty())
      ListView_SetItemCountEx(g_FindList, (int)g_FindItems.Size(), LVSICF_NOINVALIDATEALL | LVSICF_NOSCROLL);
    UString s;
    s.Add_UInt32(g_FindItems.Size());
    if (g_Find_IsTag)
    {
      s += L" tagged";
      if (b->NumFiles > g_FindItems.Size())
      {
        s += L"  \x00B7  ";
        s.Add_UInt64(b->NumFiles - g_FindItems.Size());
        s += L" more were deleted, or their drive is not connected";
      }
      if (b->NumFiles == 0)
        s = L"No files have this tag. Right-click files > Tags to add it.";
      if (!b->MovedFrom.IsEmpty() && Tags_SetMoved(b->MovedFrom, b->MovedTo))
        InvalidateRect(g_App.GetFocusedPanel()._listView, NULL, TRUE);
    }
    else
    {
    s += L" found  \x00B7  ";
    s.Add_UInt64(b->NumFiles);
    s += L" checked";
    }
    s += L"  \x00B7  ";
    s += g_Find_Title;
    if (b->Finished)
    {
      g_Find_Running = false;
      if (b->LimitReached)
        s += L"  \x00B7  stopped, there are too many results";
      if (b->NumDenied != 0)
      {
        s += L"  \x00B7  ";
        s.Add_UInt64(b->NumDenied);
        s += L" folders could not be read";
      }
      EnableWindow(GetDlgItem(g_FindWnd, k_FindId_Stop), FALSE);
    }
    else
    {
      s += L"  \x00B7  ";
      s += b->Dir;
    }
    g_Find_Status = s;
    RECT rc;
    GetClientRect(g_FindWnd, &rc);
    rc.bottom = S(34);
    InvalidateRect(g_FindWnd, &rc, TRUE);
  }
  delete b;
}

void Nav_ToItem(const UString &path)
{
  const int pos = path.ReverseFind_PathSepar();
  if (pos < 0)
    return;
  const UString dir = path.Left((unsigned)pos + 1);
  const UString name = path.Ptr((unsigned)pos + 1);
  CPanel &panel = g_App.GetFocusedPanel();
  panel.BindToPathAndRefresh(dir);
  // the filter of search box was cleared already, if the folder was changed
  if (!panel._bluntFilter.IsEmpty() && !Search_DoesMatch(panel._bluntFilter, name))
    Search_Clear();
  CSelectedState st;
  st.FocusedName = name;
  st.FocusedName_Defined = true;
  st.SelectFocused = true;
  st.CalledFromTimer = true;
  st.SelectedNames.Add(name);
  panel.RefreshListCtrl(st);
  panel.SetFocusToList();
}

static void Find_OpenSelected(bool gotoFolder)
{
  const int index = ListView_GetNextItem(g_FindList, -1, LVNI_SELECTED);
  if (index < 0 || (unsigned)index >= g_FindItems.Size())
    return;
  const CFoundItem item = g_FindItems[(unsigned)index];
  if (GetFileAttributesW(item.Path) == INVALID_FILE_ATTRIBUTES)
  {
    MessageBoxW(g_FindWnd, L"This item doesn't exist anymore.", BLUNT_APP_NAME, MB_ICONINFORMATION);
    return;
  }
  if (gotoFolder || item.IsDir || IsArcFileName(item.Path))
  {
    if (gotoFolder)
      Nav_ToItem(item.Path);
    else
      NavigateTo(item.Path);
    SetForegroundWindow(g_Main);
    return;
  }
  const UString dir = item.Path.Left((unsigned)(item.Path.ReverseFind_PathSepar() + 1));
  ShellExecuteW(g_FindWnd, NULL, item.Path, NULL, dir, SW_SHOWNORMAL);
}

static LRESULT CALLBACK Find_WndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
  switch (message)
  {
    case WM_ERASEBKGND:
    {
      RECT rc;
      GetClientRect(hwnd, &rc);
      FillR((HDC)wParam, rc, k_Clr_Window);
      return 1;
    }
    case WM_PAINT:
    {
      PAINTSTRUCT ps;
      const HDC dc = BeginPaint(hwnd, &ps);
      RECT rc;
      GetClientRect(hwnd, &rc);
      RECT r = MakeRect(S(12), 0, rc.right - S(24), S(34));
      Text(dc, g_Font, g_Find_Running ? k_Clr_Accent : k_Clr_TextDim, r, g_Find_Status,
          DT_LEFT | DT_VCENTER | DT_PATH_ELLIPSIS);
      EndPaint(hwnd, &ps);
      return 0;
    }
    case WM_SIZE:
      if (g_FindWnd)
        Find_Layout();
      return 0;
    case WM_GETMINMAXINFO:
      ((MINMAXINFO *)lParam)->ptMinTrackSize.x = S(460);
      ((MINMAXINFO *)lParam)->ptMinTrackSize.y = S(240);
      return 0;
    case WM_SETFOCUS:
      SetFocus(g_FindList);
      return 0;
    case WM_COMMAND:
      if (LOWORD(wParam) == k_FindId_Open)
        Find_OpenSelected(false);
      else if (LOWORD(wParam) == k_FindId_Goto)
        Find_OpenSelected(true);
      else if (LOWORD(wParam) == k_FindId_Stop && g_Find_Running)
      {
        InterlockedIncrement(&g_Find_Id);
        g_Find_Running = false;
        UString s;
        s.Add_UInt32(g_FindItems.Size());
        s += L" found  \x00B7  the search was stopped";
        g_Find_Status = s;
        EnableWindow(GetDlgItem(hwnd, k_FindId_Stop), FALSE);
        InvalidateRect(hwnd, NULL, TRUE);
        SetFocus(g_FindList);
      }
      return 0;
    case WM_NOTIFY:
    {
      LRESULT result;
      if (ListView_OnNotify(g_FindList, lParam, result))
        return result;
      const NMHDR *hdr = (const NMHDR *)lParam;
      if (hdr->hwndFrom != g_FindList)
        break;
      if (hdr->code == LVN_GETDISPINFOW)
      {
        LVITEMW &item = ((NMLVDISPINFOW *)lParam)->item;
        if ((unsigned)item.iItem >= g_FindItems.Size())
          return 0;
        CFoundItem &f = g_FindItems[(unsigned)item.iItem];
        if (item.mask & LVIF_IMAGE)
        {
          if (f.Icon == -2)
          {
            SHFILEINFOW sfi;
            memset(&sfi, 0, sizeof(sfi));
            SHGetFileInfoW(f.Path, f.IsDir ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL, &sfi, sizeof(sfi),
                SHGFI_SYSICONINDEX | SHGFI_SMALLICON | SHGFI_USEFILEATTRIBUTES);
            f.Icon = sfi.iIcon;
          }
          item.iImage = f.Icon;
        }
        if (item.mask & LVIF_TEXT)
        {
          UString s;
          if (item.iSubItem == 0)
            s = GetLeafName(f.Path);
          else if (item.iSubItem == 1)
            s = f.Path.Left((unsigned)(f.Path.ReverseFind_PathSepar() + 1));
          else if (item.iSubItem == 2)
          {
            if (!f.IsDir)
              s = FormatSize(f.Size);
          }
          else
          {
            FILETIME lt;
            SYSTEMTIME st;
            if (FileTimeToLocalFileTime(&f.Time, &lt) && FileTimeToSystemTime(&lt, &st))
            {
              wchar_t t[40];
              swprintf_s(t, L"%04u-%02u-%02u %02u:%02u", (unsigned)st.wYear, (unsigned)st.wMonth,
                  (unsigned)st.wDay, (unsigned)st.wHour, (unsigned)st.wMinute);
              Time_FixText(t);
              s = t;
            }
          }
          lstrcpynW(item.pszText, s, item.cchTextMax);
        }
        return 0;
      }
      if (hdr->code == (UINT)NM_DBLCLK || hdr->code == (UINT)NM_RETURN)
        Find_OpenSelected(false);
      else if (hdr->code == LVN_KEYDOWN && ((const NMLVKEYDOWN *)lParam)->wVKey == VK_ESCAPE)
        PostMessageW(hwnd, WM_CLOSE, 0, 0);
      return 0;
    }
    case WM_DESTROY:
      InterlockedIncrement(&g_Find_Id);
      g_Find_Running = false;
      g_FindWnd = NULL;
      g_FindList = NULL;
      g_FindItems.Clear();
      return 0;
    default:
      if (message == k_Msg_FindBatch)
      {
        Find_OnBatch((CSearchBatch *)lParam);
        return 0;
      }
  }
  return DefWindowProcW(hwnd, message, wParam, lParam);
}

static bool Find_CreateWindow()
{
  static const wchar_t * const k_Class = L"BluntFileBrowser::Search";
  WNDCLASSW wc;
  memset(&wc, 0, sizeof(wc));
  wc.lpfnWndProc = Find_WndProc;
  wc.hInstance = g_hInstance;
  wc.hCursor = LoadCursor(NULL, IDC_ARROW);
  wc.hIcon = (HICON)GetClassLongPtrW(g_Main, GCLP_HICON);
  wc.lpszClassName = k_Class;
  RegisterClassW(&wc); // it fails, if the class was registered already

  RECT r;
  GetWindowRect(g_Main, &r);
  const int w = S(860), h = S(480);
  const HWND hwnd = CreateWindowExW(0, k_Class, L"Search", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
      r.left + (r.right - r.left - w) / 2, r.top + (r.bottom - r.top - h) / 2, w, h,
      g_Main, NULL, g_hInstance, NULL);
  if (!hwnd)
    return false;
  ApplyDarkTitleBar(hwnd);
  g_FindList = CreateWindowExW(0, WC_LISTVIEWW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP
      | LVS_REPORT | LVS_OWNERDATA | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_SHAREIMAGELISTS,
      0, 0, 10, 10, hwnd, (HMENU)(UINT_PTR)k_FindId_List, g_hInstance, NULL);
  ListView_SetExtendedListViewStyle(g_FindList, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP);
  ThemeOwnListView(g_FindList);
  if (!g_SysImageList)
    GetSysIconIndex(UString(L"C:\\"));
  ListView_SetImageList(g_FindList, g_SysImageList, LVSIL_SMALL);
  static const struct { const wchar_t *Name; int Width; } k_Cols[] =
  {
    { L"Name", 260 }, { L"Folder", 340 }, { L"Size", 90 }, { L"Modified", 130 }
  };
  for (unsigned i = 0; i < Z7_ARRAY_SIZE(k_Cols); i++)
  {
    LVCOLUMNW col;
    memset(&col, 0, sizeof(col));
    col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
    col.pszText = (LPWSTR)(void *)k_Cols[i].Name;
    col.cx = S(k_Cols[i].Width);
    col.iSubItem = (int)i;
    SendMessageW(g_FindList, LVM_INSERTCOLUMNW, i, (LPARAM)&col);
  }
  static const wchar_t * const k_Buttons[] = { L"Open", L"Go to its folder", L"Stop" };
  for (unsigned i = 0; i < 3; i++)
  {
    const HWND b = CreateWindowExW(0, L"BUTTON", k_Buttons[i],
        WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 10, 10, hwnd,
        (HMENU)(UINT_PTR)(k_FindId_Open + i), g_hInstance, NULL);
    ThemeButton(b);
    SendMessageW(b, WM_SETFONT, (WPARAM)g_Font, TRUE);
  }
  g_FindWnd = hwnd;
  Find_Layout();
  return true;
}

static void Find_ShowTag(UInt32 tagId)
{
  Tags_Refresh();
  const int index = Tags_Find(tagId);
  if (index < 0 || (!g_FindWnd && !Find_CreateWindow()))
    return;
  const UString name = Tags_Get()[(unsigned)index].Name;
  Find_Start(UString(), name, tagId);
  Win_Show(g_FindWnd);
  SetFocus(g_FindList);
}

static void Search_OnKey(WPARAM key)
{
  CPanel &panel = g_App.GetFocusedPanel();
  if (key == VK_ESCAPE)
  {
    Search_Clear();
    panel.SetFocusToList();
    return;
  }
  Search_ApplyFilter();
  if (key == VK_DOWN)
  {
    panel.SetFocusToList();
    return;
  }
  const UString mask = Search_GetText();
  if (mask.IsEmpty())
    return;
  if (!panel.IsFSFolder())
  {
    MessageBoxW(g_Main, L"Subfolders can be searched only in a folder or a drive.\n"
        L"Here the list shows the matching items of this level.", BLUNT_APP_NAME, MB_ICONINFORMATION);
    return;
  }
  if (!g_FindWnd && !Find_CreateWindow())
    return;
  Find_Start(panel.GetFsPath(), mask);
  ShowWindow(g_FindWnd, IsIconic(g_FindWnd) ? SW_RESTORE : SW_SHOW);
  SetForegroundWindow(g_FindWnd);
  SetFocus(g_FindList);
}


// ---------- painting of main window ----------

/* Title bar. The system draws black box behind the title text of blurred window.
   So we remove the system title bar (WM_NCCALCSIZE), and paint our title bar. */

static const int k_CapButton_W = 46;

static void Paint_Caption(HWND hwnd, HDC dc, const RECT &rc)
{
  const int h = S(k_Cap_H);
  FillR(dc, MakeRect(0, 0, rc.right, h), k_Clr_TabBar);
  const int iconSize = S(16);
  const HICON icon = (HICON)SendMessageW(hwnd, WM_GETICON, ICON_SMALL, 0);
  if (icon)
    DrawIconEx(dc, S(10), (h - iconSize) / 2, icon, iconSize, iconSize, 0, NULL, DI_NORMAL);

  const int w = S(k_CapButton_W);
  const int xButtons = rc.right - w * 3;
  wchar_t title[1024];
  title[0] = 0;
  GetWindowTextW(hwnd, title, Z7_ARRAY_SIZE(title));
  const int xText = S(10) + iconSize + S(8);
  if (xButtons - S(8) > xText)
  {
    const RECT rt = MakeRect(xText, 0, xButtons - S(8) - xText, h);
    Text(dc, g_Font, RGB(255, 255, 255), rt, title, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
  }
  const wchar_t glyphs[3] = { k_Gl_WinMin, IsZoomed(hwnd) ? k_Gl_WinRestore : k_Gl_WinMax, k_Gl_WinClose };
  for (int i = 0; i < 3; i++)
  {
    const RECT r = MakeRect(xButtons + w * i, 0, w, h);
    const int kind = k_Hit_WinMin + i;
    if (IsHot(kind))
      FillR(dc, r, kind == k_Hit_WinClose ? RGB(196, 43, 28) : k_Clr_Hover);
    Glyph(dc, r, glyphs[i], RGB(255, 255, 255), g_FontIconSmall);
    AddHit(r, kind);
  }
}

static LRESULT Caption_HitTest(HWND hwnd, LPARAM lParam)
{
  const LRESULT def = DefWindowProcW(hwnd, WM_NCHITTEST, 0, lParam);
  if (def != HTCLIENT)
    return def;
  POINT pt;
  pt.x = GET_X_LPARAM(lParam);
  pt.y = GET_Y_LPARAM(lParam);
  ScreenToClient(hwnd, &pt);
  if (pt.y < 0 || pt.y >= S(k_Cap_H))
    return HTCLIENT;
  RECT rc;
  GetClientRect(hwnd, &rc);
  if (!IsZoomed(hwnd) && pt.y < S(5))
  {
    if (pt.x < S(12))
      return HTTOPLEFT;
    if (pt.x >= rc.right - S(12))
      return HTTOPRIGHT;
    return HTTOP;
  }
  if (pt.x >= rc.right - S(k_CapButton_W) * 3)
    return HTCLIENT; // our buttons
  if (pt.x < S(32))
    return HTSYSMENU;
  return HTCAPTION;
}

static void Paint_Tabs(HDC dc, const RECT &rc)
{
  RECT bar = MakeRect(0, S(k_Cap_H), rc.right, S(k_TabBar_H));
  FillR(dc, bar, k_Clr_TabBar);
  const int num = (int)g_Tabs.Size();
  if (num == 0)
    return;
  const int xStart = S(8);
  const int newW = S(34);
  int tabW = S(210);
  const int avail = rc.right - xStart - newW - S(16);
  if (tabW * num > avail)
    tabW = avail / num;
  if (tabW < S(40))
    tabW = S(40);
  int x = xStart;
  const int top = S(k_Cap_H) + S(6);
  for (int i = 0; i < num; i++)
  {
    const bool active = ((unsigned)i == g_CurTab);
    RECT r = MakeRect(x, top, tabW - S(4), S(k_Cap_H + k_TabBar_H) - top);
    const bool hot = IsHot(k_Hit_Tab, i) || IsHot(k_Hit_TabClose, i);
    if (active || hot)
    {
      const COLORREF c = active ? k_Clr_Window : RGB(36, 36, 36);
      RECT r2 = r;
      r2.bottom += S(8); // only top corners are round
      const int saved = SaveDC(dc);
      IntersectClipRect(dc, r.left, r.top, r.right, r.bottom);
      RoundR(dc, r2, S(12), c, c);
      RestoreDC(dc, saved);
    }
    AddHit(r, k_Hit_Tab, i);
    const UString &path = g_Tabs[(unsigned)i].Path;
    int xText = r.left + S(10);
    const int iconSize = SysIconSize();
    if (r.right - r.left > S(70))
    {
      if (IsHomePath(path))
      {
        RECT ri = MakeRect(xText, r.top, iconSize, r.bottom - r.top);
        Glyph(dc, ri, k_Gl_Home, active ? k_Clr_Accent : k_Clr_TextDim, g_FontIconSmall);
      }
      else
        DrawSysIcon(dc, g_Icon_Folder, xText, r.top + (r.bottom - r.top - iconSize) / 2);
      xText += iconSize + S(8);
    }
    RECT rClose = MakeRect(r.right - S(28), r.top + (r.bottom - r.top - S(22)) / 2, S(22), S(22));
    RECT rt = MakeRect(xText, r.top, rClose.left - S(4) - xText, r.bottom - r.top);
    Text(dc, g_Font, active ? k_Clr_Text : k_Clr_TextDim, rt, GetTabTitle(path), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
    if (active || hot)
    {
      const bool hotClose = IsHot(k_Hit_TabClose, i);
      if (hotClose)
        RoundR(dc, rClose, S(6), k_Clr_Active, k_Clr_Active);
      Glyph(dc, rClose, k_Gl_Close, hotClose ? k_Clr_Text : k_Clr_TextDim, g_FontIconSmall);
      AddHit(rClose, k_Hit_TabClose, i);
    }
    x += tabW;
  }
  {
    RECT r = MakeRect(x + S(2), top + S(2), S(28), S(26));
    if (IsHot(k_Hit_TabNew))
      RoundR(dc, r, S(6), k_Clr_Hover, k_Clr_Hover);
    Glyph(dc, r, k_Gl_Add, k_Clr_Text, g_FontIconSmall);
    AddHit(r, k_Hit_TabNew);
  }
}

static void Paint_NavButton(HDC dc, int x, int y, wchar_t glyph, int kind, bool enabled, bool accent = false)
{
  RECT r = MakeRect(x, y, S(34), S(32));
  if (enabled && IsHot(kind))
    RoundR(dc, r, S(6), k_Clr_Hover, k_Clr_Hover);
  Glyph(dc, r, glyph, !enabled ? k_Clr_Disabled : (accent ? k_Clr_Accent : k_Clr_Text));
  if (enabled)
    AddHit(r, kind);
}

static void Paint_Nav(HDC dc, const RECT &rc)
{
  const int y0 = S(k_Cap_H + k_TabBar_H);
  RECT bar = MakeRect(0, y0, rc.right, S(k_Nav_H));
  FillR(dc, bar, k_Clr_Window);
  const int yBut = y0 + (S(k_Nav_H) - S(32)) / 2;
  int x = S(8);
  Paint_NavButton(dc, x, yBut, k_Gl_Back, k_Hit_Back, CanGoBack()); x += S(36);
  Paint_NavButton(dc, x, yBut, k_Gl_Forward, k_Hit_Forward, CanGoForward()); x += S(36);
  Paint_NavButton(dc, x, yBut, k_Gl_Up, k_Hit_Up, true); x += S(36);
  Paint_NavButton(dc, x, yBut, k_Gl_Refresh, k_Hit_Refresh, true); x += S(42);

  int xRight = rc.right - S(8);
  xRight -= S(34);
  Paint_NavButton(dc, xRight, yBut, k_Gl_More, k_Hit_Menu, true);
  xRight -= S(36);
  {
    const bool running = (Op_GetRunning() != NULL);
    RECT r = MakeRect(xRight, yBut, S(34), S(32));
    if (g_Center_Visible)
      RoundR(dc, r, S(6), k_Clr_Active, k_Clr_Active);
    Paint_NavButton(dc, xRight, yBut, k_Gl_Sync, k_Hit_Center, true, running || g_Center_Visible);
  }
  {
    const RECT sb = Search_GetRect(rc);
    RoundR(dc, sb, S(8), k_Clr_Content, GetFocus() == g_SearchEdit ? k_Clr_Accent : k_Clr_Border);
    AddHit(sb, k_Hit_SearchBox);
    RECT r = MakeRect(sb.right - S(31), sb.top + S(3), S(28), S(26));
    if (IsHot(k_Hit_SearchButton))
      RoundR(dc, r, S(6), k_Clr_Hover, k_Clr_Hover);
    Glyph(dc, r, g_App.GetFocusedPanel()._bluntFilter.IsEmpty() ? k_Gl_Search : k_Gl_Close, k_Clr_TextDim, g_FontIconSmall);
    AddHit(r, k_Hit_SearchButton);
    xRight = sb.left - S(8);
  }

  RECT box = MakeRect(x, yBut, xRight - x, S(32));
  g_Addr_Rect = box;
  RoundR(dc, box, S(8), k_Clr_Content, g_AddrEdit_Visible ? k_Clr_Accent : k_Clr_Border);
  AddHit(box, k_Hit_Addr);
  g_Crumb_Paths.Clear();
  if (g_AddrEdit_Visible)
    return;

  int cx = box.left + S(6);
  {
    RECT r = MakeRect(cx, box.top + S(3), S(28), S(26));
    if (IsHot(k_Hit_Crumb, 0))
      RoundR(dc, r, S(6), k_Clr_Hover, k_Clr_Hover);
    Glyph(dc, r, k_Gl_Home, k_Clr_Text, g_FontIconSmall);
    AddHit(r, k_Hit_Crumb, 0);
    g_Crumb_Paths.Add(HomePath());
    cx += S(30);
  }
  UStringVector names, paths;
  GetCrumbs(g_App.GetFocusedPanel()._currentFolderPrefix, names, paths);
  // we skip first parts of path, if there is no space for full path
  const int chevW = S(16);
  const int maxX = box.right - S(40);
  unsigned first = 0;
  for (;;)
  {
    int w = 0;
    for (unsigned i = first; i < names.Size(); i++)
      w += TextWidth(dc, g_Font, names[i]) + S(14) + chevW;
    if (cx + w <= maxX || first + 1 >= names.Size())
      break;
    first++;
  }
  for (unsigned i = first; i < names.Size(); i++)
  {
    {
      RECT r = MakeRect(cx, box.top, chevW, box.bottom - box.top);
      if (i == first && first != 0)
        Text(dc, g_Font, k_Clr_TextDim, r, L"\x2026", DT_CENTER | DT_VCENTER);
      else
        Glyph(dc, r, k_Gl_Chevron, k_Clr_TextDim, g_FontIconSmall);
      cx += chevW;
    }
    const int w = TextWidth(dc, g_Font, names[i]) + S(14);
    RECT r = MakeRect(cx, box.top + S(3), w, S(26));
    if (r.right > box.right - S(8))
      r.right = box.right - S(8);
    if (r.right <= r.left)
      break;
    const int crumbIndex = (int)g_Crumb_Paths.Size();
    if (IsHot(k_Hit_Crumb, crumbIndex))
      RoundR(dc, r, S(6), k_Clr_Hover, k_Clr_Hover);
    Text(dc, g_Font, k_Clr_Text, r, names[i], DT_CENTER | DT_VCENTER | DT_END_ELLIPSIS);
    AddHit(r, k_Hit_Crumb, crumbIndex);
    g_Crumb_Paths.Add(paths[i]);
    cx += w;
  }
}

static int g_Side_Scroll = 0;
static int g_Side_ScrollMax = 0;
static bool g_Side_Resizing = false;

static bool Side_IsBorder(POINT pt)
{
  const int x = S(g_SideW);
  return pt.y > S(k_Cap_H + k_TabBar_H + k_Nav_H) && pt.x >= x - S(4) && pt.x < x + S(3);
}

static void Side_SetWidth(HWND hwnd, int width)
{
  if (width < k_Side_W_Min) width = k_Side_W_Min;
  if (width > k_Side_W_Max) width = k_Side_W_Max;
  if (width == g_SideW)
    return;
  g_SideW = width;
  RECT rc;
  GetClientRect(hwnd, &rc);
  SendMessageW(hwnd, WM_SIZE, IsZoomed(hwnd) ? SIZE_MAXIMIZED : SIZE_RESTORED, MAKELPARAM(rc.right, rc.bottom));
}

static void Side_SaveWidth()
{
  const DWORD v = (DWORD)g_SideW;
  Update_SaveValue(L"SideWidth", REG_DWORD, &v, sizeof(v));
}

static void Paint_Side(HDC dc, const RECT &rc)
{
  const int top = S(k_Cap_H + k_TabBar_H + k_Nav_H);
  RECT bar = MakeRect(0, top, S(g_SideW), rc.bottom - top);
  FillR(dc, bar, k_Clr_Window);
  const UString &curPath = g_App.GetFocusedPanel()._currentFolderPrefix;
  const int iconSize = SysIconSize();
  const int xPad = S(8);
  const int w = S(g_SideW) - xPad * 2;
  const bool bars = (Set_Get(k_Set_DriveBars) != 0);

  // the tools, Recycle Bin and Settings are at the bottom
  unsigned numBottom = 0;
  FOR_VECTOR (k, g_Side)
    if (g_Side[k].IsBottom())
      numBottom++;
  const int itemH = S(32);
  const int yBottom = rc.bottom - S(6) - (int)numBottom * itemH;

  int yB = yBottom;
  {
    int total = S(4);
    FOR_VECTOR (k, g_Side)
    {
      const CSideItem &item = g_Side[k];
      if (item.IsBottom())
        continue;
      total += item.Kind == k_Side_Header ? S(30) :
          (item.Kind == k_Side_Drive && item.SizeDefined && bars) ? S(40) : itemH;
    }
    g_Side_ScrollMax = total - (yBottom - S(4) - top);
    if (g_Side_ScrollMax < 0)
      g_Side_ScrollMax = 0;
    if (g_Side_Scroll > g_Side_ScrollMax)
      g_Side_Scroll = g_Side_ScrollMax;
  }
  const RECT clip = MakeRect(0, top, S(g_SideW), yBottom - S(4) - top);
  if (g_Side_ScrollMax != 0 && clip.bottom > clip.top)
  {
    const int viewH = clip.bottom - clip.top;
    int barH = (int)((Int64)viewH * viewH / (viewH + g_Side_ScrollMax));
    if (barH < S(24))
      barH = S(24);
    const RECT rb = MakeRect(S(g_SideW) - S(4), top + (viewH - barH) * g_Side_Scroll / g_Side_ScrollMax, S(3), barH);
    FillR(dc, rb, k_Clr_Disabled);
  }
  int y = top + S(4) - g_Side_Scroll;
  const int savedDC = SaveDC(dc);
  bool clipped = true;
  IntersectClipRect(dc, clip.left, clip.top, clip.right, clip.bottom);
  FOR_VECTOR (i, g_Side)
  {
    const CSideItem &item = g_Side[i];
    const bool isBottom = item.IsBottom();
    if (item.Kind == k_Side_Header)
    {
      RECT r = MakeRect(xPad, y + S(6), w, S(24));
      RECT rh;
      if (IntersectRect(&rh, &r, &clip))
      {
        const bool hotHead = IsHot(k_Hit_SideHead, (int)i);
        AddHit(rh, k_Hit_SideHead, (int)i);
        RECT rt = MakeRect(r.left + S(8), r.top, w - S(56), S(24));
        Text(dc, g_FontSmall, hotHead ? k_Clr_Text : k_Clr_TextDim, rt, item.Text, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
        Glyph(dc, MakeRect(r.right - S(24), r.top, S(20), S(24)), item.Collapsed ? k_Gl_Chevron : k_Gl_ChevronDown,
            hotHead ? k_Clr_Text : k_Clr_TextDim, g_FontIconSmall);
        if (item.Section == L'T')
        {
          const RECT ra = MakeRect(r.right - S(48), r.top, S(22), S(24));
          const bool hotAdd = IsHot(k_Hit_SideAddTag, (int)i);
          Glyph(dc, ra, k_Gl_Add, hotAdd ? k_Clr_Accent : k_Clr_TextDim, g_FontIconSmall);
          RECT ra2;
          if (IntersectRect(&ra2, &ra, &clip))
            AddHit(ra2, k_Hit_SideAddTag, (int)i);
        }
      }
      y += S(30);
      continue;
    }
    const int h = (item.Kind == k_Side_Drive && item.SizeDefined && bars) ? S(40) : itemH;
    int yItem;
    if (isBottom)
    {
      if (clipped)
      {
        RestoreDC(dc, savedDC);
        clipped = false;
      }
      yItem = yB;
      yB += itemH;
    }
    else
    {
      yItem = y;
      y += h;
      if (yItem + h <= clip.top || yItem >= clip.bottom)
        continue;
    }
    RECT r = MakeRect(xPad, yItem, w, h - S(2));
    const bool current = !isBottom && ArePathsEqual(item.Path, curPath);
    const bool hot = IsHot(k_Hit_Side, (int)i);
    if (current || hot)
      RoundR(dc, r, S(8), current ? k_Clr_Active : k_Clr_Hover, current ? k_Clr_Active : k_Clr_Hover);
    if (current)
    {
      RECT ra = MakeRect(r.left, r.top + (r.bottom - r.top - S(16)) / 2, S(3), S(16));
      RoundR(dc, ra, S(3), k_Clr_Accent, k_Clr_Accent);
    }
    {
      RECT rh = r;
      if (!isBottom)
        IntersectRect(&rh, &r, &clip);
      AddHit(rh, k_Hit_Side, (int)i);
    }
    const int textH = (item.Kind == k_Side_Drive && item.SizeDefined && bars) ? S(26) : (r.bottom - r.top);
    if (item.GlyphChar != 0 || item.Icon < 0)
    {
      RECT ri = MakeRect(r.left + S(10), r.top, iconSize, textH);
      Glyph(dc, ri, item.GlyphChar != 0 ? item.GlyphChar : k_Gl_Folder,
          item.Kind == k_Side_Tag ? item.Color :
          (item.Kind == k_Side_Link || item.Kind == k_Side_Network || item.Kind == k_Side_Tool) ? k_Clr_Accent : k_Clr_Text,
          g_FontIconSmall);
    }
    else
      DrawSysIcon(dc, item.Icon, r.left + S(10), r.top + (textH - iconSize) / 2);
    RECT rt = MakeRect(r.left + S(10) + iconSize + S(10), r.top, 0, textH);
    rt.right = r.right - S(8);
    if (item.Ejectable)
    {
      const RECT re = MakeRect(r.right - S(28), r.top, S(26), textH);
      const COLORREF color = IsHot(k_Hit_SideEject, (int)i) ? k_Clr_Accent : k_Clr_TextDim;
      const int cx = (re.left + re.right) / 2, cy = (re.top + re.bottom) / 2, s = S(5);
      const HGDIOBJ oldB = SelectObject(dc, GetStockObject(DC_BRUSH));
      const HGDIOBJ oldP = SelectObject(dc, GetStockObject(DC_PEN));
      SetDCBrushColor(dc, color);
      SetDCPenColor(dc, color);
      const POINT pts[3] = { { cx - s, cy + 1 }, { cx, cy - s + 1 }, { cx + s, cy + 1 } };
      Polygon(dc, pts, 3);
      FillR(dc, MakeRect(cx - s, cy + S(3), s * 2 + 1, S(2)), color);
      SelectObject(dc, oldB);
      SelectObject(dc, oldP);
      RECT re2;
      if (IntersectRect(&re2, &re, &clip))
        AddHit(re2, k_Hit_SideEject, (int)i);
      rt.right = re.left - S(2);
    }
    if (item.Kind == k_Side_Tool && item.Id == 0 && Down_GetNumActive() != 0)
    {
      UString num;
      num.Add_UInt32(Down_GetNumActive());
      const int wn = TextWidth(dc, g_FontSmall, num) + S(12);
      const RECT rn = MakeRect(r.right - S(8) - wn, r.top + (textH - S(18)) / 2, wn, S(18));
      RoundR(dc, rn, S(9), k_Clr_Accent, k_Clr_Accent);
      Text(dc, g_FontSmall, RGB(0, 0, 0), rn, num, DT_CENTER | DT_VCENTER);
      rt.right = rn.left - S(4);
    }
    Text(dc, g_Font, k_Clr_Text, rt, item.Text, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
    if (item.Kind == k_Side_Drive && item.SizeDefined && bars)
    {
      RECT rb = MakeRect(rt.left, r.top + S(28), r.right - S(12) - rt.left, S(3));
      const UInt64 used = item.Total - item.Free;
      const bool full = (item.Free * 10 < item.Total);
      DrawProgressBar(dc, rb, used, item.Total, full ? k_Clr_Red : k_Clr_Accent);
    }
  }
  if (clipped)
    RestoreDC(dc, savedDC);
  // the mouse can move that line
  FillR(dc, MakeRect(S(g_SideW) - 1, top, 1, rc.bottom - top), g_Side_Resizing ? k_Clr_Accent : k_Clr_Border);
}

static void Paint_Cmd(HDC dc, const RECT &rc)
{
  const int x0 = S(g_SideW);
  const int y0 = S(k_Cap_H + k_TabBar_H + k_Nav_H);
  RECT bar = MakeRect(x0, y0, rc.right - x0, S(k_Cmd_H));
  FillR(dc, bar, k_Clr_Content);
  {
    RECT line = MakeRect(x0, y0 + S(k_Cmd_H) - 1, rc.right - x0, 1);
    FillR(dc, line, k_Clr_Border);
  }
  const int h = S(30);
  const int y = y0 + (S(k_Cmd_H) - h) / 2;
  int x = x0 + S(8);
  for (unsigned i = 0; i < Z7_ARRAY_SIZE(k_CmdButtons); i++)
  {
    const CCmdButton &b = k_CmdButtons[i];
    if (b.Cmd == k_Cmd_Sep)
    {
      RECT line = MakeRect(x + S(5), y + S(6), 1, h - S(12));
      FillR(dc, line, k_Clr_Border);
      x += S(11);
      continue;
    }
    int w = S(34);
    const bool hasMenu = (b.Cmd == k_Cmd_New || b.Cmd == k_Cmd_View);
    if (b.Text)
      w = TextWidth(dc, g_Font, b.Text) + S(20) + (b.GlyphChar ? S(22) : 0) + (hasMenu ? S(14) : 0);
    if (x + w > rc.right - S(150))
      break;
    RECT r = MakeRect(x, y, w, h);
    if (IsHot(k_Hit_Cmd, (int)i))
      RoundR(dc, r, S(6), k_Clr_Hover, k_Clr_Hover);
    int xt = r.left;
    if (b.GlyphChar)
    {
      RECT rg = MakeRect(r.left + (b.Text ? S(6) : 0), r.top, b.Text ? S(24) : w, h);
      Glyph(dc, rg, b.GlyphChar, b.Cmd == k_Cmd_New ? k_Clr_Accent : k_Clr_Text, g_FontIconSmall);
      xt += S(26);
    }
    if (b.Text)
    {
      RECT rt = MakeRect(xt, r.top, r.right - xt - (hasMenu ? S(14) : 0), h);
      Text(dc, g_Font, k_Clr_Text, rt, b.Text, DT_CENTER | DT_VCENTER);
      if (hasMenu)
      {
        RECT rc2 = MakeRect(r.right - S(20), r.top, S(16), h);
        Glyph(dc, rc2, k_Gl_ChevronDown, k_Clr_TextDim, g_FontIconSmall);
      }
    }
    AddHit(r, k_Hit_Cmd, (int)i);
    x += w + S(2);
  }
  // safety scan switch
  {
    const wchar_t *text = g_ScanEnabled ? L"Scan: On" : L"Scan: Off";
    const int w = TextWidth(dc, g_Font, text) + S(40);
    RECT r = MakeRect(rc.right - S(8) - w, y, w, h);
    if (IsHot(k_Hit_Cmd, 1000))
      RoundR(dc, r, S(6), k_Clr_Hover, k_Clr_Hover);
    RECT rg = MakeRect(r.left + S(6), r.top, S(24), h);
    Glyph(dc, rg, k_Gl_Shield, g_ScanEnabled ? k_Clr_Green : k_Clr_Disabled, g_FontIconSmall);
    RECT rt = MakeRect(r.left + S(30), r.top, r.right - r.left - S(34), h);
    Text(dc, g_Font, g_ScanEnabled ? k_Clr_Text : k_Clr_TextDim, rt, text, DT_LEFT | DT_VCENTER);
    AddHit(r, k_Hit_Cmd, 1000);
  }
}

static void Paint_Status(HDC dc, const RECT &rc)
{
  const int x0 = S(g_SideW);
  const int y0 = rc.bottom - S(k_Status_H);
  RECT bar = MakeRect(x0, y0, rc.right - x0, S(k_Status_H));
  FillR(dc, bar, k_Clr_Content);
  {
    RECT line = MakeRect(x0, y0, rc.right - x0, 1);
    FillR(dc, line, k_Clr_Border);
  }
  UString s;
  s.Add_UInt32(g_St_NumItems);
  s += (g_St_NumItems == 1) ? L" item" : L" items";
  if (g_St_NumSelected != 0)
  {
    s += L"   \x00B7   ";
    s.Add_UInt32(g_St_NumSelected);
    s += L" selected";
    if (g_St_SelectedSize != 0)
    {
      s += L"   \x00B7   ";
      s += FormatSize(g_St_SelectedSize);
    }
  }
  int xRight = rc.right - S(12);
  const COp *op = Op_GetRunning();
  if (op)
  {
    const UString prog = Op_GetProgressText(*op);
    const int wp = TextWidth(dc, g_FontSmall, prog);
    if (op->State == k_Op_Active)
    {
      RECT rp = MakeRect(xRight - wp, y0, wp, S(k_Status_H));
      Text(dc, g_FontSmall, k_Clr_TextDim, rp, prog, DT_LEFT | DT_VCENTER);
      xRight -= wp + S(12);
      RECT rb = MakeRect(xRight - S(120), y0 + S(k_Status_H) / 2 - S(2), S(120), S(4));
      DrawProgressBar(dc, rb, op->Completed, op->Total, op->Paused ? k_Clr_Yellow : k_Clr_Accent);
      xRight -= S(132);
    }
    const int wLeft = TextWidth(dc, g_Font, s) + S(40);
    RECT rt = MakeRect(x0 + wLeft, y0, xRight - (x0 + wLeft), S(k_Status_H));
    if (rt.right > rt.left)
      Text(dc, g_FontSmall, k_Clr_Text, rt, op->Title, DT_RIGHT | DT_VCENTER | DT_END_ELLIPSIS);
  }
  RECT r = MakeRect(x0 + S(14), y0, rc.right - x0, S(k_Status_H));
  Text(dc, g_Font, k_Clr_TextDim, r, s, DT_LEFT | DT_VCENTER);
}

static void Paint(HWND hwnd)
{
  PAINTSTRUCT ps;
  const HDC hdc = BeginPaint(hwnd, &ps);
  RECT rc;
  GetClientRect(hwnd, &rc);
  if (rc.right > 0 && rc.bottom > 0)
  {
    const HDC dc = CreateCompatibleDC(hdc);
    const HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
    const HGDIOBJ oldBmp = SelectObject(dc, bmp);
    g_Hits.Clear();
    FillR(dc, rc, k_Clr_Content);
    Paint_Caption(hwnd, dc, rc);
    Paint_Tabs(dc, rc);
    Paint_Nav(dc, rc);
    Paint_Side(dc, rc);
    Paint_Cmd(dc, rc);
    Paint_Status(dc, rc);
    BitBlt(hdc, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, oldBmp);
    DeleteObject(bmp);
    DeleteDC(dc);
  }
  EndPaint(hwnd, &ps);
}


// ---------- menus ----------

static void ShowMainMenu(POINT ptScreen)
{
  const HMENU mainMenu = Blunt_GetMainMenu();
  const HMENU popup = CreatePopupMenu();
  if (!popup)
    return;
  int num = 0;
  if (mainMenu)
  {
    num = GetMenuItemCount(mainMenu);
    for (int i = 0; i < num; i++)
    {
      wchar_t name[128];
      name[0] = 0;
      GetMenuStringW(mainMenu, (UINT)i, name, 120, MF_BYPOSITION);
      AppendMenuW(popup, MF_POPUP | MF_STRING, (UINT_PTR)GetSubMenu(mainMenu, i), name);
    }
  }
  AppendMenuW(popup, MF_SEPARATOR, 0, NULL);
  AppendMenuW(popup, MF_STRING, IDM_BLUNT_NEW_TAB, L"New tab\tCtrl+T");
  AppendMenuW(popup, MF_STRING, IDM_BLUNT_CLOSE_TAB, L"Close tab\tCtrl+W");
  AppendMenuW(popup, MF_STRING | (g_ClosedTabs.IsEmpty() ? MF_GRAYED : 0), IDM_BLUNT_REOPEN_TAB, L"Reopen closed tab\tCtrl+Shift+T");
  AppendMenuW(popup, MF_STRING | (g_RestoreTabs ? MF_CHECKED : 0), IDM_BLUNT_RESTORE_TABS, L"Open my last tabs at start");
  AppendMenuW(popup, MF_SEPARATOR, 0, NULL);
  AppendMenuW(popup, MF_STRING, IDM_BLUNT_SEARCH, L"Search\tCtrl+F");
  AppendMenuW(popup, MF_STRING | (g_ShowHidden ? MF_CHECKED : 0), IDM_BLUNT_SHOW_HIDDEN, L"Show hidden files\tCtrl+H");
  AppendMenuW(popup, MF_STRING, IDM_BLUNT_TERMINAL, L"Open terminal in this folder");
  AppendMenuW(popup, MF_STRING, IDM_BLUNT_PIN, L"Pin current folder to sidebar");
  AppendMenuW(popup, MF_STRING, IDM_BLUNT_DELETE_PERM, L"Delete permanently (fast)\tShift+Del");
  AppendMenuW(popup, MF_SEPARATOR, 0, NULL);
  AppendMenuW(popup, MF_STRING | (g_ScanEnabled ? MF_CHECKED : 0), IDM_BLUNT_SCAN_TOGGLE,
      L"Scan transferred files with your antivirus");
  AppendMenuW(popup, MF_STRING, IDM_BLUNT_SCAN_NOW, L"Scan selected items now");
  AppendMenuW(popup, MF_STRING | (g_Center_Visible ? MF_CHECKED : 0), IDM_BLUNT_STATUS_CENTER, L"Status Center");
  AppendMenuW(popup, MF_STRING, IDM_BLUNT_HISTORY, L"Recent operations...");
  AppendMenuW(popup, MF_STRING, IDM_BLUNT_DOWNLOADS, L"Download manager...\tCtrl+J");
  AppendMenuW(popup, MF_STRING, IDM_BLUNT_TREE, L"BluntTree: what takes up space...");
  AppendMenuW(popup, MF_STRING | (g_Transparent ? MF_CHECKED : 0), IDM_BLUNT_TRANSPARENT, L"Transparent window");
  AppendMenuW(popup, MF_SEPARATOR, 0, NULL);
  AppendMenuW(popup, MF_STRING, IDM_BLUNT_UPDATE, L"Check for updates...");
  AppendMenuW(popup, MF_STRING | (g_AutoUpdate ? MF_CHECKED : 0), IDM_BLUNT_AUTO_UPDATE, L"Check for updates once a day");
  AppendMenuW(popup, MF_STRING, IDM_BLUNT_SETTINGS, L"Settings...");
  TrackPopupMenu(popup, TPM_RIGHTALIGN | TPM_TOPALIGN, ptScreen.x, ptScreen.y, 0, g_Main, NULL);
  // the submenus are owned by main menu. So we remove them before destroying.
  for (int i = num; i != 0;)
    RemoveMenu(popup, (UINT)(--i), MF_BYPOSITION);
  DestroyMenu(popup);
}

static void ShowNewMenu(POINT ptScreen)
{
  const HMENU popup = CreatePopupMenu();
  if (!popup)
    return;
  AppendMenuW(popup, MF_STRING, IDM_CREATE_FOLDER, L"Folder\tF7");
  AppendMenuW(popup, MF_STRING, IDM_CREATE_FILE, L"File\tCtrl+N");
  AppendMenuW(popup, MF_SEPARATOR, 0, NULL);
  AppendMenuW(popup, MF_STRING, IDM_BLUNT_NEW_TAB, L"Tab\tCtrl+T");
  TrackPopupMenu(popup, TPM_LEFTALIGN | TPM_TOPALIGN, ptScreen.x, ptScreen.y, 0, g_Main, NULL);
  DestroyMenu(popup);
}

// ---------- view and size ----------

static void View_ApplyIconSize()
{
  // large icons: 32 or 48 pixels
  typedef HRESULT (WINAPI *Func_SHGetImageList)(int, REFIID, void **);
  const Func_SHGetImageList f = (Func_SHGetImageList)(void *)(void (*)())
      GetProcAddress(GetModuleHandleW(L"shell32.dll"), MAKEINTRESOURCEA(727));
  // IID_IImageList
  static const GUID k_IID = { 0x46EB5926, 0x582E, 0x4017, { 0x9F, 0xDF, 0xE8, 0x99, 0x8D, 0xAA, 0x09, 0x50 } };
  void *list = NULL;
  if (!f || FAILED(f(Set_Get(k_Set_IconSize) ? 2 : 0, k_IID, &list)) || !list)
    return;
  for (unsigned i = 0; i < kNumPanelsMax; i++)
  {
    const HWND lv = g_App.Panels[i]._listView;
    if (lv)
    {
      ListView_SetImageList(lv, (HIMAGELIST)list, LVSIL_NORMAL);
      ListView_Arrange(lv, LVA_DEFAULT);
    }
  }
}

static void View_Refresh()
{
  for (unsigned i = 0; i < g_App.NumPanels; i++)
    g_App.Panels[g_App.NumPanels == 1 ? g_App.LastFocusedPanel : i].RefreshListCtrl_SaveFocused(true);
}

static void View_ApplyZoom()
{
  // other windows can still use old fonts. So we don't delete these fonts
  g_Font = NULL;
  CreateFonts();
  for (unsigned i = 0; i < kNumPanelsMax; i++)
  {
    const HWND lv = g_App.Panels[i]._listView;
    if (lv)
      ThemeListView(lv);
  }
  SendMessageW(g_AddrEdit, WM_SETFONT, (WPARAM)g_Font, TRUE);
  SendMessageW(g_SearchEdit, WM_SETFONT, (WPARAM)g_Font, TRUE);
  RECT rc;
  GetClientRect(g_Main, &rc);
  SendMessageW(g_Main, WM_SIZE, IsZoomed(g_Main) ? SIZE_MAXIMIZED : SIZE_RESTORED, MAKELPARAM(rc.right, rc.bottom));
  Chrome_Invalidate();
}

void Set_OnChanged(unsigned id)
{
  switch (id)
  {
    case k_Set_Transparent: case k_Set_Glass: ApplyTransparencyAll(); break;
    case k_Set_Accent:
      Set_ApplyAccent();
      View_Refresh();
      break;
    case k_Set_Zoom: View_ApplyZoom(); break;
    case k_Set_IconSize: View_ApplyIconSize(); break;
    case k_Set_ShowHidden: case k_Set_SizeUnits: case k_Set_Clock24: case k_Set_NewestFirst: case k_Set_NewestMark: case k_Set_TagDots:
      View_Refresh();
      break;
    case k_Set_AppIcon: AppIcon_Apply(true); break;
    case k_Set_DlMax: case k_Set_DlConns: case k_Set_DlLimit: case k_Set_DlSlow: Down_ApplySettings(); break;
  }
  Side_Refresh();
}

static const int k_Zooms[] = { 90, 100, 110, 125, 150 };

static void ShowViewMenu(POINT ptScreen)
{
  const HMENU popup = CreatePopupMenu(), sort = CreatePopupMenu(), zoom = CreatePopupMenu();
  const UInt32 mode = g_App.GetListViewMode();
  const bool big = (Set_Get(k_Set_IconSize) != 0);
  AppendMenuW(popup, MF_STRING | (mode == 3 ? MF_CHECKED : 0), 1, L"Details\tCtrl+4");
  AppendMenuW(popup, MF_STRING | (mode == 2 ? MF_CHECKED : 0), 2, L"List\tCtrl+3");
  AppendMenuW(popup, MF_STRING | (mode == 1 ? MF_CHECKED : 0), 3, L"Small icons\tCtrl+2");
  AppendMenuW(popup, MF_STRING | (mode == 0 && !big ? MF_CHECKED : 0), 4, L"Large icons\tCtrl+1");
  AppendMenuW(popup, MF_STRING | (mode == 0 && big ? MF_CHECKED : 0), 5, L"Extra large icons");
  AppendMenuW(popup, MF_SEPARATOR, 0, NULL);
  static const struct { PROPID Id; const wchar_t *Name; } k_Sort[] =
  {
    { kpidName, L"Name" }, { kpidMTime, L"Date modified" }, { kpidCTime, L"Date added" }, { kpidExtension, L"Type" }, { kpidSize, L"Size" }
  };
  const PROPID cur = g_App.GetFocusedPanel().GetSortID();
  for (unsigned i = 0; i < Z7_ARRAY_SIZE(k_Sort); i++)
    AppendMenuW(sort, MF_STRING | (cur == k_Sort[i].Id ? MF_CHECKED : 0), 20 + i, k_Sort[i].Name);
  AppendMenuW(popup, MF_POPUP, (UINT_PTR)sort, L"Sort by");
  for (unsigned i = 0; i < Z7_ARRAY_SIZE(k_Zooms); i++)
  {
    wchar_t s[16];
    swprintf_s(s, L"%d%%", k_Zooms[i]);
    AppendMenuW(zoom, MF_STRING | (Set_Get(k_Set_Zoom) == k_Zooms[i] ? MF_CHECKED : 0), 40 + i, s);
  }
  AppendMenuW(popup, MF_POPUP, (UINT_PTR)zoom, L"Size of text and buttons");
  AppendMenuW(popup, MF_SEPARATOR, 0, NULL);
  AppendMenuW(popup, MF_STRING | (Set_Get(k_Set_SizeUnits) ? MF_CHECKED : 0), 10, L"Show sizes as KB, MB and GB");
  AppendMenuW(popup, MF_STRING | (Set_Get(k_Set_NewestFirst) ? MF_CHECKED : 0), 11, L"Newest files first in Downloads");
  AppendMenuW(popup, MF_STRING | (Set_Get(k_Set_Clock24) ? MF_CHECKED : 0), 14, L"24-hour clock");
  AppendMenuW(popup, MF_STRING | (g_ShowHidden ? MF_CHECKED : 0), 12, L"Show hidden files\tCtrl+H");
  AppendMenuW(popup, MF_STRING | (g_App.NumPanels > 1 ? MF_CHECKED : 0), 13, L"Two panels\tF9");
  const unsigned id = (unsigned)TrackPopupMenu(popup, TPM_RETURNCMD | TPM_NONOTIFY, ptScreen.x, ptScreen.y, 0, g_Main, NULL);
  DestroyMenu(popup); // it destroys submenus also
  if (id >= 1 && id <= 5)
  {
    static const Byte k_Modes[] = { 3, 2, 1, 0, 0 };
    if (id >= 4)
    {
      Set_Put(k_Set_IconSize, id == 5);
      View_ApplyIconSize();
    }
    g_App.SetListViewMode(k_Modes[id - 1]);
  }
  else if (id == 10 || id == 11 || id == 14)
  {
    const unsigned k = (id == 10) ? k_Set_SizeUnits : (id == 11) ? k_Set_NewestFirst : k_Set_Clock24;
    Set_Put(k, !Set_Get(k));
    Set_OnChanged(k);
  }
  else if (id == 12) Chrome_OnCommand(IDM_BLUNT_SHOW_HIDDEN);
  else if (id == 13) PostMessageW(g_Main, WM_COMMAND, IDM_VIEW_TWO_PANELS, 0);
  else if (id >= 20 && id < 20 + Z7_ARRAY_SIZE(k_Sort))
    g_App.GetFocusedPanel().SortItemsWithPropID(k_Sort[id - 20].Id);
  else if (id >= 40 && id < 40 + Z7_ARRAY_SIZE(k_Zooms))
  {
    Set_Put(k_Set_Zoom, k_Zooms[id - 40]);
    Set_OnChanged(k_Set_Zoom);
  }
}


// ---------- tags ----------

static bool AskText(const wchar_t *title, const wchar_t *label, UString &value)
{
  CComboDialog dlg;
  dlg.Title = title;
  dlg.Static = label;
  dlg.Value = value;
  if (dlg.Create(g_Main) != IDOK)
    return false;
  value = dlg.Value;
  value.Trim();
  return !value.IsEmpty();
}

static void Tags_ShowError()
{
  Msg(g_Main, L"The tags could not be saved.", MB_ICONERROR);
}

static void Tags_AfterChange()
{
  Side_Refresh();
  for (unsigned i = 0; i < kNumPanelsMax; i++)
    if (g_App.Panels[i]._listView)
      g_App.Panels[i]._listView.InvalidateRect(NULL, true);
}

// it returns id of new tag, or 0
static UInt32 Tag_New()
{
  UString name;
  if (!AskText(L"New tag", L"Name of the tag:", name))
    return 0;
  const unsigned num = Tags_Get().Size();
  if (!Tags_Add(name, k_Tag_Colors[num % 7]))
  {
    Tags_ShowError();
    return 0;
  }
  Tags_AfterChange();
  return Tags_Get().Back().Id;
}

static void Tag_Menu(UInt32 tagId, POINT pt)
{
  const int index = Tags_Find(tagId);
  if (index < 0)
    return;
  const CTag tag = Tags_Get()[(unsigned)index];
  const HMENU popup = CreatePopupMenu(), colors = CreatePopupMenu();
  for (unsigned i = 0; i < 7; i++)
    AppendMenuW(colors, MF_STRING | (tag.Color == k_Tag_Colors[i] ? MF_CHECKED : 0), 10 + i, k_Tag_ColorNames[i]);
  AppendMenuW(popup, MF_STRING, 1, L"Show tagged files");
  AppendMenuW(popup, MF_STRING, 2, L"Rename...");
  AppendMenuW(popup, MF_POPUP, (UINT_PTR)colors, L"Color");
  AppendMenuW(popup, MF_SEPARATOR, 0, NULL);
  AppendMenuW(popup, MF_STRING, 3, L"Delete this tag");
  const unsigned id = (unsigned)TrackPopupMenu(popup, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, g_Main, NULL);
  DestroyMenu(popup);
  bool ok = true;
  if (id == 1)
    Find_ShowTag(tagId);
  else if (id == 2)
  {
    UString name = tag.Name;
    if (!AskText(L"Rename tag", L"Name of the tag:", name))
      return;
    ok = Tags_Rename(tagId, name);
  }
  else if (id == 3)
  {
    UString m (L"Delete the tag \"");
    m += tag.Name;
    m += L"\"?\nYour files are not deleted or changed.";
    if (Msg(g_Main, m, MB_ICONQUESTION | MB_YESNO) != IDYES)
      return;
    ok = Tags_Delete(tagId);
  }
  else if (id >= 10 && id < 17)
    ok = Tags_SetColor(tagId, k_Tag_Colors[id - 10]);
  else
    return;
  if (!ok)
    Tags_ShowError();
  Tags_AfterChange();
}

bool Tags_IsEnabledFor(const CPanel *panel)
{
  return Set_Get(k_Set_TagDots) && panel->IsFSFolder();
}

static bool IsDownloadsFolder(const UString &path)
{
  static UString s_Path;
  static bool s_Loaded = false;
  if (!s_Loaded)
  {
    s_Path = GetDownloadsFolder();
    s_Loaded = true;
  }
  if (!s_Path.IsEmpty() && ArePathsEqual(path, s_Path))
    return true;
  const UString dir = Down_GetFolder();
  return !dir.IsEmpty() && ArePathsEqual(path, dir);
}

bool IsNewestFirstFolder(const UString &path) { return Set_Get(k_Set_NewestFirst) && IsDownloadsFolder(path); }
bool IsDownloadsMarked(const UString &path) { return Set_Get(k_Set_NewestMark) && IsDownloadsFolder(path); }
bool IsSizeWithUnits() { return Set_Get(k_Set_SizeUnits) != 0; }

void SizeToText(UInt64 size, wchar_t *s)
{
  lstrcpynW(s, FormatSize(size), 31);
}

static COLORREF MixColors(COLORREF a, COLORREF b, int percents)
{
  #define BLUNT_MIX(f) (BYTE)((f(a) * percents + f(b) * (100 - percents)) / 100)
  return RGB(BLUNT_MIX(GetRValue), BLUNT_MIX(GetGValue), BLUNT_MIX(GetBValue));
}

void GetNewestColors(COLORREF &text, COLORREF &back)
{
  text = RGB(255, 255, 255);
  back = MixColors(k_Clr_Accent, k_Clr_Content, 20);
}

void DrawItemMarks(HWND listView, HDC dc, int index, const UString &path, bool newest)
{
  COLORREF colors[7];
  const unsigned num = path.IsEmpty() ? 0 : Tags_GetColors(path, colors, 7);
  if (num == 0 && !newest)
    return;
  const bool report = (GetWindowLongPtrW(listView, GWL_STYLE) & LVS_TYPEMASK) == LVS_REPORT;
  RECT r;
  if (!ListView_GetItemRect(listView, index, &r, report ? LVIR_LABEL : LVIR_ICON))
    return;
  int x = r.right - S(4);
  const int cy = report ? (r.top + r.bottom) / 2 : r.top + S(8);
  if (newest)
  {
    const wchar_t * const text = L"NEWEST";
    const int w = TextWidth(dc, g_FontSmall, text) + S(12);
    const RECT rn = MakeRect(x - w, cy - S(8), w, S(16));
    RoundR(dc, rn, S(8), k_Clr_Accent, k_Clr_Accent);
    Text(dc, g_FontSmall, RGB(0, 0, 0), rn, text, DT_CENTER | DT_VCENTER);
    x -= w + S(4);
  }
  const HGDIOBJ oldB = SelectObject(dc, GetStockObject(DC_BRUSH));
  const HGDIOBJ oldP = SelectObject(dc, GetStockObject(DC_PEN));
  SetDCPenColor(dc, RGB(20, 20, 20));
  for (unsigned i = num; i != 0;)
  {
    SetDCBrushColor(dc, colors[--i]);
    const int d = S(10);
    Ellipse(dc, x - d, cy - d / 2, x, cy - d / 2 + d);
    x -= d - S(3);
  }
  SelectObject(dc, oldB);
  SelectObject(dc, oldP);
}

void Tags_OnRenamed(const UString &from, const UString &to)
{
  UStringVector a, b;
  a.Add(from);
  b.Add(to);
  Tags_SetMoved(a, b);
}


// ---------- eject ----------

static HRESULT Shell_GetPathMenu(const UString &pathSpec, CMyComPtr<IContextMenu> &ctx);
static HRESULT Shell_Invoke(IContextMenu *ctx, const char *verb, const wchar_t *verbW, const UString &dir, const POINT *pt);

static void Drive_Eject(const UString &root)
{
  // the system can't eject the drive, if its folder is open
  for (unsigned i = 0; i < g_App.NumPanels; i++)
  {
    CPanel &panel = g_App.Panels[g_App.NumPanels == 1 ? g_App.LastFocusedPanel : i];
    if (panel._currentFolderPrefix.IsPrefixedBy_NoCase(root))
      panel.BindToPathAndRefresh(HomePath());
  }
  SetCurrentDirectoryW(Env_Get(L"SystemRoot"));
  CMyComPtr<IContextMenu> ctx;
  HRESULT res = E_FAIL;
  if (Shell_GetPathMenu(root, ctx) == S_OK && ctx)
  {
    const HMENU menu = CreatePopupMenu();
    if (SUCCEEDED(ctx->QueryContextMenu(menu, 0, 1, 0x6FFF, CMF_NORMAL)))
      res = Shell_Invoke(ctx, "eject", L"eject", UString(), NULL);
    DestroyMenu(menu);
  }
  if (FAILED(res))
    Msg(g_Main, L"This drive can not be ejected now. Close the programs that use it, and try again.", MB_ICONWARNING);
  Drives_Start();
}

static void Terminal_Open(const UString &dir)
{
  // Windows Terminal, if it is installed
  UString params (L"-d \"");
  params += dir;
  if (IS_PATH_SEPAR(params.Back()))
    params += L'.'; // the backslash before quote is a problem for parser of command line
  params += L'"';
  if ((INT_PTR)ShellExecuteW(g_Main, NULL, L"wt.exe", params, dir, SW_SHOWNORMAL) > 32)
    return;
  if ((INT_PTR)ShellExecuteW(g_Main, NULL, L"powershell.exe", L"-NoExit", dir, SW_SHOWNORMAL) <= 32)
    MessageBoxW(g_Main, L"The terminal can not be started.", BLUNT_APP_NAME, MB_ICONERROR);
}

static void ScanSelectedNow()
{
  CPanel &panel = g_App.GetFocusedPanel();
  if (!panel.IsFSFolder())
    return;
  CRecordVector<UInt32> indices;
  panel.Get_ItemIndices_Operated(indices);
  UStringVector paths;
  panel.GetFilePaths(indices, paths);
  if (paths.IsEmpty())
    return;
  const bool enabled = g_ScanEnabled;
  g_ScanEnabled = true;
  Scan_Queue(paths);
  g_ScanEnabled = enabled;
  Center_Show(true);
}

bool Chrome_OnCommand(unsigned id)
{
  switch (id)
  {
    case IDM_BLUNT_NEW_TAB: Tab_New(); return true;
    case IDM_BLUNT_CLOSE_TAB: Tab_Close(g_CurTab); return true;
    case IDM_BLUNT_NEXT_TAB:
      if (g_Tabs.Size() > 1)
        Tab_Switch((g_CurTab + 1) % g_Tabs.Size());
      return true;
    case IDM_BLUNT_PREV_TAB:
      if (g_Tabs.Size() > 1)
        Tab_Switch((g_CurTab + g_Tabs.Size() - 1) % g_Tabs.Size());
      return true;
    case IDM_BLUNT_BACK: GoHistory(-1); return true;
    case IDM_BLUNT_FORWARD: GoHistory(1); return true;
    case IDM_BLUNT_ADDRESS: FocusAddressBar(); return true;
    case IDM_BLUNT_STATUS_CENTER: Center_Show(!g_Center_Visible); return true;
    case IDM_BLUNT_HISTORY: Hist_Show(); return true;
    case IDM_BLUNT_PIN: Pin_Current(); return true;
    case IDM_BLUNT_DOWNLOADS: Down_Show(); return true;
    case IDM_BLUNT_SETTINGS: SettingsWnd_Show(); return true;
    case IDM_BLUNT_TREE:
    {
      CPanel &panel = g_App.GetFocusedPanel();
      Tree_Show(panel.IsFSFolder() ? panel.GetFsPath() : UString());
      return true;
    }
    case IDM_BLUNT_SCAN_TOGGLE:
      g_ScanEnabled = !g_ScanEnabled;
      Settings_Save();
      Chrome_Invalidate();
      return true;
    case IDM_BLUNT_SCAN_NOW: ScanSelectedNow(); return true;
    case IDM_BLUNT_SEARCH:
      if (g_SearchEdit)
      {
        SetFocus(g_SearchEdit);
        SendMessageW(g_SearchEdit, EM_SETSEL, 0, -1);
      }
      return true;
    case IDM_BLUNT_REOPEN_TAB:
      if (!g_ClosedTabs.IsEmpty())
      {
        const UString path = g_ClosedTabs.Back();
        g_ClosedTabs.DeleteBack();
        Tab_OpenPath(path);
      }
      return true;
    case IDM_BLUNT_UPDATE: Update_ManualCheck(); return true;
    case IDM_BLUNT_AUTO_UPDATE:
      g_AutoUpdate = !g_AutoUpdate;
      Settings_Save();
      return true;
    case IDM_BLUNT_RESTORE_TABS:
      g_RestoreTabs = !g_RestoreTabs;
      Settings_Save();
      return true;
    case IDM_BLUNT_SHOW_HIDDEN:
      g_ShowHidden = !g_ShowHidden;
      Settings_Save();
      for (unsigned i = 0; i < g_App.NumPanels; i++)
        g_App.Panels[g_App.NumPanels == 1 ? g_App.LastFocusedPanel : i].RefreshListCtrl_SaveFocused(true);
      return true;
    case IDM_BLUNT_TERMINAL:
    {
      CPanel &panel = g_App.GetFocusedPanel();
      if (panel.IsFSFolder())
        Terminal_Open(panel.GetFsPath());
      else
        MessageBoxW(g_Main, L"Open a folder first.", BLUNT_APP_NAME, MB_ICONINFORMATION);
      return true;
    }
    case IDM_BLUNT_DELETE_PERM:
      g_App.GetFocusedPanel().DeleteItems(false); // without Recycle Bin
      return true;
    case IDM_BLUNT_TRANSPARENT:
      g_Transparent = !g_Transparent;
      Settings_Save();
      ApplyTransparencyAll();
      return true;
  }
  return false;
}

static void OnClick(HWND hwnd, int kind, int index, const RECT &hitRect)
{
  switch (kind)
  {
    case k_Hit_Tab: Tab_Switch((unsigned)index); break;
    case k_Hit_TabClose: Tab_Close((unsigned)index); break;
    case k_Hit_TabNew: Tab_New(); break;
    case k_Hit_Back: GoHistory(-1); break;
    case k_Hit_Forward: GoHistory(1); break;
    case k_Hit_Up: g_App.OpenParentFolder(); break;
    case k_Hit_Refresh:
      g_App.RefreshView();
      Drives_Start();
      Import_Start();
      Cloud_Load();
      Side_Refresh();
      break;
    case k_Hit_Addr: FocusAddressBar(); break;
    case k_Hit_Crumb:
      if ((unsigned)index < g_Crumb_Paths.Size())
      {
        const UString path = g_Crumb_Paths[(unsigned)index];
        NavigateTo(path);
      }
      break;
    case k_Hit_Center: Center_Show(!g_Center_Visible); break;
    case k_Hit_SearchButton:
      if (!g_App.GetFocusedPanel()._bluntFilter.IsEmpty())
        Search_Clear();
      Chrome_OnCommand(IDM_BLUNT_SEARCH);
      break;
    case k_Hit_SearchBox: Chrome_OnCommand(IDM_BLUNT_SEARCH); break;
    case k_Hit_Menu:
    {
      POINT pt;
      pt.x = hitRect.right;
      pt.y = hitRect.bottom + S(2);
      ClientToScreen(hwnd, &pt);
      ShowMainMenu(pt);
      break;
    }
    case k_Hit_Side:
    {
      if ((unsigned)index >= g_Side.Size())
        break;
      const CSideItem item = g_Side[(unsigned)index];
      if (item.Kind == k_Side_Recycle)
        ShellExecuteW(hwnd, L"open", L"shell:RecycleBinFolder", NULL, NULL, SW_SHOWNORMAL);
      else if (item.Kind == k_Side_Settings)
        SettingsWnd_Show();
      else if (item.Kind == k_Side_Tool)
        Chrome_OnCommand(item.Id == 0 ? IDM_BLUNT_DOWNLOADS : IDM_BLUNT_TREE);
      else if (item.Kind == k_Side_Tag)
        Find_ShowTag(item.Id);
      else
        NavigateTo(item.Path);
      break;
    }
    case k_Hit_SideHead:
      if ((unsigned)index < g_Side.Size())
        Side_ToggleSection(g_Side[(unsigned)index].Section);
      break;
    case k_Hit_SideAddTag: Tag_New(); break;
    case k_Hit_SideEject:
      if ((unsigned)index < g_Side.Size())
      {
        const UString path = g_Side[(unsigned)index].Path;
        Drive_Eject(path);
      }
      break;
    case k_Hit_Cmd:
    {
      if (index == 1000)
      {
        Chrome_OnCommand(IDM_BLUNT_SCAN_TOGGLE);
        break;
      }
      if ((unsigned)index >= Z7_ARRAY_SIZE(k_CmdButtons))
        break;
      const int cmd = k_CmdButtons[(unsigned)index].Cmd;
      switch (cmd)
      {
        case k_Cmd_New:
        {
          POINT pt;
          pt.x = hitRect.left;
          pt.y = hitRect.bottom + S(2);
          ClientToScreen(hwnd, &pt);
          ShowNewMenu(pt);
          break;
        }
        case k_Cmd_View:
        {
          POINT pt;
          pt.x = hitRect.left;
          pt.y = hitRect.bottom + S(2);
          ClientToScreen(hwnd, &pt);
          ShowViewMenu(pt);
          break;
        }
        case k_Cmd_Cut: g_App.EditCut(); break;
        case k_Cmd_Copy: g_App.EditCopy(); break;
        case k_Cmd_Paste: g_App.EditPaste(); break;
        default:
          if (cmd > 0)
            SendMessageW(hwnd, WM_COMMAND, (WPARAM)cmd, 0);
      }
      break;
    }
  }
}

// ---------- context menus (like File Explorer) ----------

static CMyComPtr<IContextMenu2> g_Ctx2;
static CMyComPtr<IContextMenu3> g_Ctx3;
static bool g_Ctx_Active = false;

enum
{
  k_Ctx_ShellFirst = 1,
  k_Ctx_ShellLast = 0x6FFF,
  k_Ctx_Open = 0x7000,
  k_Ctx_OpenTab,
  k_Ctx_Compress,
  k_Ctx_CompressFast,
  k_Ctx_Extract,
  k_Ctx_ExtractHere,
  k_Ctx_ExtractPick,
  k_Ctx_CopyTo,
  k_Ctx_MoveTo,
  k_Ctx_Scan,
  k_Ctx_CopyPath,
  k_Ctx_Paste,
  k_Ctx_Refresh,
  k_Ctx_SelectAll,
  k_Ctx_Pin,
  k_Ctx_Unpin,
  k_Ctx_ShowHidden,
  k_Ctx_Terminal,
  k_Ctx_Tree,
  k_Ctx_TagNew,
  k_Ctx_Torrent,
  k_Ctx_TagFirst = 0x7080, // + index of tag
  k_Ctx_TagLast = 0x70FF,
  k_Ctx_Cmd = 0x7100,  // + WM_COMMAND id
  k_Ctx_CmdLast = 0x7FFF
};

void Tab_OpenPath(const UString &path)
{
  CTab &tab = g_Tabs.AddNew();
  tab.Path = path;
  g_CurTab = g_Tabs.Size() - 1;
  g_InHistNav = false;
  NavigateTo(path);
  Chrome_Invalidate();
}

void OnMiddleClick(CPanel *panel, unsigned realIndex)
{
  if (!Set_Get(k_Set_MiddleClick) || realIndex == kParentIndex || !panel->IsItem_Folder(realIndex)
      || (!panel->IsFSFolder() && !panel->IsFSDrivesFolder()))
    return;
  const UString path = panel->GetItemFullPath(realIndex);
  if (panel != &g_App.GetFocusedPanel())
    panel->SetFocusToList();
  Tab_OpenPath(path);
}

static HRESULT Shell_BindFolder(const UString &pathSpec, CMyComPtr<IShellFolder> &folder)
{
  folder.Release();
  CMyComPtr<IShellFolder> desktop;
  RINOK(SHGetDesktopFolder(&desktop))
  UString path = pathSpec;
  NFile::NName::If_IsSuperPath_RemoveSuperPrefix(path);
  LPITEMIDLIST pidl = NULL;
  RINOK(desktop->ParseDisplayName(NULL, NULL, path.Ptr_non_const(), NULL, &pidl, NULL))
  const HRESULT res = desktop->BindToObject(pidl, NULL, IID_IShellFolder, (void **)&folder);
  CoTaskMemFree(pidl);
  return res;
}

// context menu for empty space of folder
static HRESULT Shell_GetBackgroundMenu(const UString &dir, CMyComPtr<IContextMenu> &ctx)
{
  ctx.Release();
  CMyComPtr<IShellFolder> folder;
  RINOK(Shell_BindFolder(dir, folder))
  return folder->CreateViewObject(g_Main, IID_IContextMenu, (void **)&ctx);
}

// context menu for item from absolute path (also for drive)
static HRESULT Shell_GetPathMenu(const UString &pathSpec, CMyComPtr<IContextMenu> &ctx)
{
  ctx.Release();
  CMyComPtr<IShellFolder> desktop;
  RINOK(SHGetDesktopFolder(&desktop))
  UString path = pathSpec;
  if (path.Len() > 3 && IS_PATH_SEPAR(path.Back()))
    path.DeleteBack();
  LPITEMIDLIST pidl = NULL;
  RINOK(desktop->ParseDisplayName(NULL, NULL, path.Ptr_non_const(), NULL, &pidl, NULL))
  CMyComPtr<IShellFolder> parent;
  LPCITEMIDLIST child = NULL;
  HRESULT res = SHBindToParent(pidl, IID_IShellFolder, (void **)&parent, &child);
  if (res == S_OK)
    res = parent->GetUIObjectOf(g_Main, 1, &child, IID_IContextMenu, NULL, (void **)&ctx);
  CoTaskMemFree(pidl);
  return res;
}

static HRESULT Shell_Invoke(IContextMenu *ctx, const char *verb, const wchar_t *verbW,
    const UString &dir, const POINT *pt)
{
  CMINVOKECOMMANDINFOEX ci;
  memset(&ci, 0, sizeof(ci));
  ci.cbSize = sizeof(ci);
  ci.fMask = CMIC_MASK_UNICODE | CMIC_MASK_ASYNCOK;
  if (pt)
  {
    ci.fMask |= CMIC_MASK_PTINVOKE;
    ci.ptInvoke = *pt;
  }
  if (GetKeyState(VK_SHIFT) < 0)
    ci.fMask |= CMIC_MASK_SHIFT_DOWN;
  if (GetKeyState(VK_CONTROL) < 0)
    ci.fMask |= CMIC_MASK_CONTROL_DOWN;
  ci.hwnd = g_Main;
  ci.lpVerb = verb;
  ci.lpVerbW = verbW;
  const AString dirA (GetAnsiString(dir));
  if (!dir.IsEmpty())
  {
    ci.lpDirectory = dirA;
    ci.lpDirectoryW = dir;
  }
  ci.nShow = SW_SHOWNORMAL;
  return ctx->InvokeCommand((LPCMINVOKECOMMANDINFO)&ci);
}

static UString Shell_GetVerb(IContextMenu *ctx, UINT offset)
{
  wchar_t buf[256];
  buf[0] = 0;
  if (ctx->GetCommandString(offset, GCS_VERBW, NULL, (LPSTR)(void *)buf, 255) == S_OK && buf[0] != 0)
    return UString(buf);
  return UString();
}

static bool Ctx_OnMenuMessage(UINT message, WPARAM wParam, LPARAM lParam, LRESULT &result)
{
  if (!g_Ctx_Active)
    return false;
  switch (message)
  {
    case WM_INITMENUPOPUP:
    case WM_DRAWITEM:
    case WM_MEASUREITEM:
    case WM_MENUCHAR:
      break;
    case WM_MENUSELECT:
    case WM_UNINITMENUPOPUP:
      return true;
    default:
      return false;
  }
  result = (message == WM_DRAWITEM || message == WM_MEASUREITEM) ? TRUE : 0;
  if (g_Ctx3)
  {
    LRESULT r = 0;
    if (g_Ctx3->HandleMenuMsg2(message, wParam, lParam, &r) == S_OK)
      result = r;
  }
  else if (g_Ctx2 && message != WM_MENUCHAR)
    g_Ctx2->HandleMenuMsg(message, wParam, lParam);
  return true;
}

static unsigned Ctx_Track(HMENU menu, IContextMenu *ctx, POINT pt)
{
  g_Ctx2.Release();
  g_Ctx3.Release();
  if (ctx)
  {
    ctx->QueryInterface(IID_IContextMenu3, (void **)&g_Ctx3);
    if (!g_Ctx3)
      ctx->QueryInterface(IID_IContextMenu2, (void **)&g_Ctx2);
  }
  g_Ctx_Active = true;
  const unsigned id = (unsigned)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, g_Main, NULL);
  g_Ctx_Active = false;
  g_Ctx2.Release();
  g_Ctx3.Release();
  return id;
}

static void Menu_Add(HMENU menu, unsigned &pos, unsigned id, const wchar_t *text, UINT flags = 0)
{
  InsertMenuW(menu, pos++, MF_BYPOSITION | MF_STRING | flags, id, text);
}

static void Menu_Sep(HMENU menu, unsigned &pos)
{
  InsertMenuW(menu, pos++, MF_BYPOSITION | MF_SEPARATOR, 0, NULL);
}

static bool Menu_IsSep(HMENU menu, int pos)
{
  const UINT state = GetMenuState(menu, (UINT)pos, MF_BYPOSITION);
  return state != (UINT)-1 && (state & MF_POPUP) == 0 && (state & MF_SEPARATOR) != 0;
}

// it removes double separators
static void Menu_CleanSeps(HMENU menu)
{
  for (int i = GetMenuItemCount(menu) - 1; i >= 0; i--)
    if (Menu_IsSep(menu, i) && (i == 0 || i == GetMenuItemCount(menu) - 1 || Menu_IsSep(menu, i - 1)))
      DeleteMenu(menu, (UINT)i, MF_BYPOSITION);
}

// "Open in BluntFileBrowser" is not required in BluntFileBrowser
static void Menu_RemoveVerb(HMENU menu, IContextMenu *ctx, const char *verb)
{
  for (int i = GetMenuItemCount(menu) - 1; i >= 0; i--)
  {
    const UINT id = GetMenuItemID(menu, i);
    if (id >= k_Ctx_ShellFirst && id <= k_Ctx_ShellLast)
      if (Shell_GetVerb(ctx, id - k_Ctx_ShellFirst).IsEqualTo_Ascii_NoCase(verb))
        DeleteMenu(menu, (UINT)i, MF_BYPOSITION);
  }
}

static bool Shell_Query(IContextMenu *ctx, HMENU menu, UINT flags)
{
  if (GetKeyState(VK_SHIFT) < 0)
    flags |= 0x100; // CMF_EXTENDEDVERBS
  return SUCCEEDED(ctx->QueryContextMenu(menu, 0, k_Ctx_ShellFirst, k_Ctx_ShellLast, flags));
}

static bool Ext_IsInList(const UString &ext, const char * const *list)
{
  for (; *list; list++)
    if (ext.IsEqualTo_Ascii_NoCase(*list))
      return true;
  return false;
}

static bool IsArcFileName(const UString &path)
{
  static const char * const k_Exts[] =
  {
    "bzip", "7z", "zip", "rar", "tar", "gz", "tgz", "bz2", "tbz2", "xz", "txz", "zst", "tzst",
    "cab", "iso", "wim", "arj", "lzh", "lzma", "z", "cpio", "rpm", "deb", "jar", "001", NULL
  };
  const UString name = GetLeafName(path);
  const int dot = name.ReverseFind_Dot();
  if (dot < 0)
    return false;
  return Ext_IsInList(name.Ptr((unsigned)dot + 1), k_Exts);
}


// ---------- clipboard ----------

static bool Clip_GetFiles(UStringVector &paths, bool &move)
{
  paths.Clear();
  move = false;
  if (!IsClipboardFormatAvailable(CF_HDROP) || !OpenClipboard(g_Main))
    return false;
  const HDROP drop = (HDROP)GetClipboardData(CF_HDROP);
  if (drop)
  {
    const UINT num = DragQueryFileW(drop, 0xFFFFFFFF, NULL, 0);
    for (UINT i = 0; i < num; i++)
    {
      const UINT len = DragQueryFileW(drop, i, NULL, 0);
      wchar_t *buf = new wchar_t[len + 2];
      buf[0] = 0;
      if (DragQueryFileW(drop, i, buf, len + 1) != 0)
        paths.Add(UString(buf));
      delete []buf;
    }
  }
  const HANDLE h = GetClipboardData(RegisterClipboardFormatW(L"Preferred DropEffect"));
  if (h)
  {
    const DWORD *p = (const DWORD *)GlobalLock(h);
    if (p)
    {
      if (GlobalSize(h) >= sizeof(DWORD))
        move = ((*p & DROPEFFECT_MOVE) != 0 && (*p & DROPEFFECT_COPY) == 0);
      GlobalUnlock(h);
    }
  }
  CloseClipboard();
  return !paths.IsEmpty();
}

bool Clip_CutCopy(CPanel *panel, bool cut)
{
  if (!panel->IsFSFolder())
    return false;
  CRecordVector<UInt32> indices;
  panel->Get_ItemIndices_Operated(indices);
  if (indices.IsEmpty())
    return true;
  CMyComPtr<IContextMenu> ctx;
  if (panel->CreateShellContextMenu(indices, ctx) != S_OK || !ctx)
    return false;
  // some shell extensions require QueryContextMenu() before InvokeCommand()
  const HMENU menu = CreatePopupMenu();
  ctx->QueryContextMenu(menu, 0, k_Ctx_ShellFirst, k_Ctx_ShellLast, CMF_NORMAL);
  Shell_Invoke(ctx, cut ? "cut" : "copy", cut ? L"cut" : L"copy", UString(), NULL);
  DestroyMenu(menu);
  return true;
}

static void Clip_PasteTo(CPanel *panel, const UString &destDirSpec)
{
  UString dest = destDirSpec;
  if (dest.IsEmpty())
    return;
  if (!IS_PATH_SEPAR(dest.Back()))
    dest.Add_PathSepar();
  UStringVector paths;
  bool move = false;
  const bool thereAreFiles = Clip_GetFiles(paths, move);
  bool sameDir = false;
  FOR_VECTOR (i, paths)
  {
    UString dir = paths[i];
    const int pos = dir.ReverseFind_PathSepar();
    if (pos >= 0)
      dir.DeleteFrom((unsigned)(pos + 1));
    if (ArePathsEqual(dir, dest))
      sameDir = true;
  }
  if (sameDir && move)
    return; // the files are already in that folder
  if (!thereAreFiles || sameDir)
  {
    /* the system can create "name - Copy" files for same folder,
       and it also supports the files that are not in file system (phone, mail, ...) */
    CMyComPtr<IContextMenu> ctx;
    if (Shell_GetBackgroundMenu(dest, ctx) == S_OK && ctx)
    {
      const HMENU menu = CreatePopupMenu();
      ctx->QueryContextMenu(menu, 0, k_Ctx_ShellFirst, k_Ctx_ShellLast, CMF_NORMAL);
      Shell_Invoke(ctx, "paste", L"paste", dest, NULL);
      DestroyMenu(menu);
    }
    return;
  }
  CCopyToOptions options;
  options.moveMode = move;
  options.folder = dest;
  options.bluntScan = true;
  options.showErrorMessages = true;
  options.NeedRegistryZone = false;
  options.ZoneIdMode = NExtract::NZoneIdMode::kNone;
  HRESULT res;
  {
    CPanel::CDisableTimerProcessing disableTimer(*panel);
    CPanel::CDisableNotify disableNotify(*panel);
    res = panel->CopyFsItems(options, paths, NULL);
  }
  if (res == S_OK && move && OpenClipboard(g_Main))
  {
    EmptyClipboard(); // the files were moved. So they can't be pasted again
    CloseClipboard();
  }
  g_App.RefreshAllPanels();
  panel->SetFocusToList();
}

void Clip_Paste(CPanel *panel)
{
  if (panel->IsFSFolder())
  {
    Clip_PasteTo(panel, panel->GetFsPath());
    return;
  }
  if (panel->IsArcFolder())
  {
    UStringVector paths;
    bool move = false;
    if (Clip_GetFiles(paths, move))
      panel->CopyFromNoAsk(false, paths); // add files to archive
  }
}


static void Ctx_RunCommand(unsigned id)
{
  SendMessageW(g_Main, WM_COMMAND, (WPARAM)(id - k_Ctx_Cmd), 0);
}

static void ShowMenu_Items(CPanel *panel, const CRecordVector<UInt32> &indices, POINT pt)
{
  UStringVector paths;
  panel->GetFilePaths(indices, paths);
  if (paths.IsEmpty())
    return;
  bool isDir = false;
  bool allArcs = true;
  FOR_VECTOR (i, paths)
  {
    const DWORD attrib = GetFileAttributesW(paths[i]);
    const bool dir = (attrib != INVALID_FILE_ATTRIBUTES && (attrib & FILE_ATTRIBUTE_DIRECTORY) != 0);
    if (i == 0)
      isDir = dir;
    if (dir || !IsArcFileName(paths[i]))
      allArcs = false;
  }
  const bool oneDir = (isDir && paths.Size() == 1);

  CMyComPtr<IContextMenu> ctx;
  const HMENU menu = CreatePopupMenu();
  if (panel->CreateShellContextMenu(indices, ctx) != S_OK)
    ctx.Release();
  if (ctx && !Shell_Query(ctx, menu, CMF_CANRENAME))
    ctx.Release();
  if (ctx)
  {
    Menu_RemoveVerb(menu, ctx, "BluntFileBrowser");
    if (oneDir)
      Menu_RemoveVerb(menu, ctx, "open"); // we add "Open" to the top of menu
  }

  unsigned pos = 0;
  if (ctx && !oneDir)
  {
    // our commands are after "Open" group
    const int num = GetMenuItemCount(menu);
    for (pos = 0; (int)pos < num; pos++)
      if (Menu_IsSep(menu, (int)pos))
        break;
    if (pos > 4)
      pos = num > 1 ? 1 : 0;
  }
  else
    Menu_Add(menu, pos, k_Ctx_Open, L"&Open");
  if (oneDir)
  {
    Menu_Add(menu, pos, k_Ctx_OpenTab, L"Open in new &tab");
    if (Set_Get(k_Set_CtxTerminal))
      Menu_Add(menu, pos, k_Ctx_Terminal, L"Open terminal here");
    Menu_Add(menu, pos, k_Ctx_Tree, L"Show what takes up space");
  }
  const bool isTorrent = (!isDir && paths.Size() == 1 && Dl_IsLink(paths[0]));
  if (isTorrent)
    Menu_Add(menu, pos, k_Ctx_Torrent, L"Download this torrent");
  Menu_Sep(menu, pos);
  if (allArcs && Set_Get(k_Set_CtxExtract))
  {
    Menu_Add(menu, pos, k_Ctx_Extract, L"E&xtract...");
    Menu_Add(menu, pos, k_Ctx_ExtractHere, L"Extract here");
    Menu_Add(menu, pos, k_Ctx_ExtractPick, L"Choose files to extract...");
  }
  UString arcName = paths.Size() == 1 ? GetLeafName(paths[0]) : GetLeafName(panel->GetFsPath());
  if (!isDir && paths.Size() == 1)
  {
    const int dot = arcName.ReverseFind_Dot();
    if (dot > 0)
      arcName.DeleteFrom((unsigned)dot);
  }
  {
    // drive root is not good name
    UString s2;
    for (unsigned i = 0; i < arcName.Len(); i++)
      if (arcName[i] != ':' && !IS_PATH_SEPAR(arcName[i]))
        s2 += arcName[i];
    arcName = s2;
    if (arcName.IsEmpty())
      arcName = L"Archive";
  }
  if (Set_Get(k_Set_CtxCompress))
  {
    Menu_Add(menu, pos, k_Ctx_Compress, L"Compress...");
    UString t (L"Compress to \"");
    UString n = arcName;
    n.Replace(UString(L"&"), UString(L"&&"));
    t += n;
    t += L".bzip\"";
    Menu_Add(menu, pos, k_Ctx_CompressFast, t);
  }
  Menu_Sep(menu, pos);
  if (Set_Get(k_Set_CtxCopyMove))
  {
    Menu_Add(menu, pos, k_Ctx_CopyTo, L"Copy to...\tF5");
    Menu_Add(menu, pos, k_Ctx_MoveTo, L"Move to...\tF6");
  }
  if (Set_Get(k_Set_CtxCopyPath))
    Menu_Add(menu, pos, k_Ctx_CopyPath, L"Copy as path");
  if (Set_Get(k_Set_CtxScan))
    Menu_Add(menu, pos, k_Ctx_Scan, L"Scan with your antivirus");
  CRecordVector<UInt32> tagIds;
  if (Set_Get(k_Set_CtxTags))
  {
    Tags_Refresh();
    const HMENU tagMenu = CreatePopupMenu();
    const CObjectVector<CTag> &tags = Tags_Get();
    for (unsigned i = 0; i < tags.Size() && i < 100; i++)
    {
      tagIds.Add(tags[i].Id);
      UString n = tags[i].Name;
      n.Replace(UString(L"&"), UString(L"&&"));
      AppendMenuW(tagMenu, MF_STRING | (Tags_HaveAll(tags[i].Id, paths) ? MF_CHECKED : 0), k_Ctx_TagFirst + i, n);
    }
    AppendMenuW(tagMenu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(tagMenu, MF_STRING, k_Ctx_TagNew, L"New tag...");
    InsertMenuW(menu, pos++, MF_BYPOSITION | MF_POPUP, (UINT_PTR)tagMenu, L"Tags");
  }
  Menu_Sep(menu, pos);
  Menu_CleanSeps(menu);

  const unsigned id = Ctx_Track(menu, ctx, pt);
  switch (id)
  {
    case 0: break;
    case k_Ctx_Open:
      if (oneDir)
        NavigateTo(paths[0]);
      else
        panel->OpenSelectedItems(true);
      break;
    case k_Ctx_OpenTab: Tab_OpenPath(paths[0]); break;
    case k_Ctx_Terminal: Terminal_Open(paths[0]); break;
    case k_Ctx_Tree: Tree_Show(paths[0]); break;
    case k_Ctx_Torrent: Down_AddLink(paths[0]); break;
    case k_Ctx_TagNew:
    {
      const UInt32 tagId = Tag_New();
      if (tagId != 0)
      {
        if (!Tags_Set(tagId, paths, true))
          Tags_ShowError();
        Tags_AfterChange();
      }
      break;
    }
    case k_Ctx_Compress: panel->AddToArchive(); break;
    case k_Ctx_CompressFast:
    {
      // we don't change existing archive
      const UString dir = panel->GetFsPath();
      UString name = arcName;
      for (unsigned i = 2; i < 1000
          && GetFileAttributesW(dir + name + L".bzip") != INVALID_FILE_ATTRIBUTES; i++)
      {
        name = arcName;
        name += L" (";
        name.Add_UInt32(i);
        name += L")";
      }
      CompressFiles(dir, name + L".bzip", UString(L"bzip"), false, paths, false, false, false);
      break;
    }
    case k_Ctx_Extract: panel->ExtractArchives(); break;
    case k_Ctx_ExtractPick:
      SetEnvironmentVariableW(L"BLUNT_PICK_FILES", L"1"); // 7zG.exe inherits it
      ::ExtractArchives(paths, panel->GetFsPath(), false, true, (UInt32)(Int32)-1);
      SetEnvironmentVariableW(L"BLUNT_PICK_FILES", NULL);
      break;
    case k_Ctx_ExtractHere:
      ::ExtractArchives(paths, panel->GetFsPath(), false, true, (UInt32)(Int32)-1);
      break;
    case k_Ctx_CopyTo: Ctx_RunCommand(k_Ctx_Cmd + IDM_COPY_TO); break;
    case k_Ctx_MoveTo: Ctx_RunCommand(k_Ctx_Cmd + IDM_MOVE_TO); break;
    case k_Ctx_Scan: Chrome_OnCommand(IDM_BLUNT_SCAN_NOW); break;
    case k_Ctx_CopyPath:
    {
      UString s;
      FOR_VECTOR (i, paths)
      {
        if (i != 0)
          s += L"\r\n";
        s += L'"';
        s += paths[i];
        s += L'"';
      }
      ClipboardSetText(g_Main, s);
      break;
    }
    default:
      if (id >= k_Ctx_TagFirst && id - k_Ctx_TagFirst < tagIds.Size())
      {
        const UInt32 tagId = tagIds[id - k_Ctx_TagFirst];
        if (!Tags_Set(tagId, paths, !Tags_HaveAll(tagId, paths)))
          Tags_ShowError();
        Tags_AfterChange();
      }
      if (ctx && id <= k_Ctx_ShellLast)
      {
        const UINT offset = id - k_Ctx_ShellFirst;
        const UString verb = Shell_GetVerb(ctx, offset);
        if (oneDir && (verb.IsEqualTo_Ascii_NoCase("open") || verb.IsEqualTo_Ascii_NoCase("explore")))
          NavigateTo(paths[0]);
        else if (verb.IsEqualTo_Ascii_NoCase("rename"))
          Ctx_RunCommand(k_Ctx_Cmd + IDM_RENAME);
        else if (verb.IsEqualTo_Ascii_NoCase("delete"))
          Ctx_RunCommand(k_Ctx_Cmd + IDM_DELETE);
        else if (oneDir && verb.IsEqualTo_Ascii_NoCase("paste"))
          Clip_PasteTo(panel, paths[0]);
        else
        {
          Shell_Invoke(ctx, MAKEINTRESOURCEA(offset), MAKEINTRESOURCEW(offset), panel->GetFsPath(), &pt);
          if (verb.IsEqualTo_Ascii_NoCase("pintohome") || verb.IsEqualTo_Ascii_NoCase("unpinfromhome"))
            Import_Start();
        }
      }
  }
  DestroyMenu(menu);
}

static void Menu_AddViewAndSort(HMENU menu, unsigned &pos)
{
  const HMENU view = CreatePopupMenu();
  const UINT cur = (UINT)g_App.GetListViewMode();
  static const wchar_t * const k_Views[] = { L"Large icons", L"Small icons", L"List", L"Details" };
  for (unsigned i = 0; i < 4; i++)
    AppendMenuW(view, MF_STRING | (i == cur ? MF_CHECKED : 0), k_Ctx_Cmd + IDM_VIEW_LARGE_ICONS + i, k_Views[i]);
  const HMENU sort = CreatePopupMenu();
  AppendMenuW(sort, MF_STRING, k_Ctx_Cmd + IDM_VIEW_ARANGE_BY_NAME, L"Name");
  AppendMenuW(sort, MF_STRING, k_Ctx_Cmd + IDM_VIEW_ARANGE_BY_DATE, L"Date modified");
  AppendMenuW(sort, MF_STRING, k_Ctx_Cmd + IDM_VIEW_ARANGE_BY_TYPE, L"Type");
  AppendMenuW(sort, MF_STRING, k_Ctx_Cmd + IDM_VIEW_ARANGE_BY_SIZE, L"Size");
  InsertMenuW(menu, pos++, MF_BYPOSITION | MF_POPUP | MF_STRING, (UINT_PTR)view, L"&View");
  InsertMenuW(menu, pos++, MF_BYPOSITION | MF_POPUP | MF_STRING, (UINT_PTR)sort, L"S&ort by");
  Menu_Add(menu, pos, k_Ctx_Refresh, L"R&efresh\tCtrl+R");
  Menu_Sep(menu, pos);
}

static void ShowMenu_Background(CPanel *panel, POINT pt)
{
  const HMENU menu = CreatePopupMenu();
  CMyComPtr<IContextMenu> ctx;
  const bool isFs = panel->IsFSFolder();
  const UString dir = isFs ? panel->GetFsPath() : UString();
  if (isFs)
  {
    if (Shell_GetBackgroundMenu(dir, ctx) != S_OK)
      ctx.Release();
    if (ctx && !Shell_Query(ctx, menu, CMF_NORMAL))
      ctx.Release();
    if (ctx)
      Menu_RemoveVerb(menu, ctx, "paste"); // we use our fast "Paste"
  }
  unsigned pos = 0;
  Menu_AddViewAndSort(menu, pos);
  if (isFs || panel->IsArcFolder())
  {
    const bool canPaste = IsClipboardFormatAvailable(CF_HDROP)
        || (isFs && IsClipboardFormatAvailable(RegisterClipboardFormatW(L"FileGroupDescriptorW")));
    Menu_Add(menu, pos, k_Ctx_Paste, L"&Paste\tCtrl+V", canPaste ? 0 : MF_GRAYED);
    Menu_Add(menu, pos, k_Ctx_SelectAll, L"Select &all\tCtrl+A");
    Menu_Sep(menu, pos);
    if (isFs)
    {
      Menu_Add(menu, pos, k_Ctx_Cmd + IDM_CREATE_FOLDER, L"New &folder\tF7");
      Menu_Add(menu, pos, k_Ctx_Pin, L"Pin this folder to sidebar");
      Menu_Add(menu, pos, k_Ctx_Terminal, L"Open terminal here");
      Menu_Sep(menu, pos);
    }
  }
  Menu_CleanSeps(menu);
  const unsigned id = Ctx_Track(menu, ctx, pt);
  switch (id)
  {
    case 0: break;
    case k_Ctx_Refresh: g_App.RefreshView(); break;
    case k_Ctx_Paste: Clip_Paste(panel); break;
    case k_Ctx_SelectAll: panel->SelectAll(true); break;
    case k_Ctx_Terminal: Terminal_Open(dir); break;
    case k_Ctx_Pin: Pin_Current(); break;
    default:
      if (id >= k_Ctx_Cmd && id <= k_Ctx_CmdLast)
        Ctx_RunCommand(id);
      else if (ctx && id <= k_Ctx_ShellLast)
      {
        const UINT offset = id - k_Ctx_ShellFirst;
        Shell_Invoke(ctx, MAKEINTRESOURCEA(offset), MAKEINTRESOURCEW(offset), dir, &pt);
        panel->OnReload();
      }
  }
  DestroyMenu(menu);
}

// the folder is not in file system: archive, list of drives
static void ShowMenu_VirtualItems(CPanel *panel, const CRecordVector<UInt32> &indices, POINT pt)
{
  const bool isDrives = panel->IsFSDrivesFolder();
  CMyComPtr<IContextMenu> ctx;
  const HMENU menu = CreatePopupMenu();
  UString path;
  if (isDrives && indices.Size() == 1)
  {
    path = panel->GetItemFullPath(indices[0]);
    if (!path.IsEmpty() && path.Back() == ':')
      path.Add_PathSepar();
    if (Shell_GetPathMenu(path, ctx) != S_OK || !ctx || !Shell_Query(ctx, menu, CMF_NORMAL))
      ctx.Release();
    else
      Menu_RemoveVerb(menu, ctx, "BluntFileBrowser");
  }
  unsigned pos = 0;
  if (!ctx)
    Menu_Add(menu, pos, k_Ctx_Open, L"&Open\tEnter");
  if (isDrives)
  {
    if (!path.IsEmpty())
      Menu_Add(menu, pos, k_Ctx_OpenTab, L"Open in new &tab");
  }
  else if (panel->IsArcFolder())
  {
    Menu_Add(menu, pos, k_Ctx_Cmd + IDM_FILE_VIEW, L"&View\tF3");
    Menu_Sep(menu, pos);
    Menu_Add(menu, pos, k_Ctx_CopyTo, L"E&xtract to...\tF5");
    Menu_Sep(menu, pos);
    Menu_Add(menu, pos, k_Ctx_Cmd + IDM_DELETE, L"&Delete\tDel");
    Menu_Add(menu, pos, k_Ctx_Cmd + IDM_RENAME, L"Rena&me\tF2");
    Menu_Sep(menu, pos);
    Menu_Add(menu, pos, k_Ctx_Cmd + IDM_PROPERTIES, L"P&roperties\tAlt+Enter");
  }
  Menu_Sep(menu, pos);
  Menu_CleanSeps(menu);
  const unsigned id = Ctx_Track(menu, ctx, pt);
  if (id == 0) {}
  else if (id == k_Ctx_Open)
    panel->OpenSelectedItems(true);
  else if (id == k_Ctx_OpenTab)
    Tab_OpenPath(path);
  else if (id == k_Ctx_CopyTo)
    Ctx_RunCommand(k_Ctx_Cmd + IDM_COPY_TO);
  else if (id >= k_Ctx_Cmd)
    Ctx_RunCommand(id);
  else if (ctx && id <= k_Ctx_ShellLast)
  {
    const UINT offset = id - k_Ctx_ShellFirst;
    if (Shell_GetVerb(ctx, offset).IsEqualTo_Ascii_NoCase("open"))
      NavigateTo(path);
    else
      Shell_Invoke(ctx, MAKEINTRESOURCEA(offset), MAKEINTRESOURCEW(offset), path, &pt);
  }
  DestroyMenu(menu);
}

void ShowPanelMenu(CPanel *panel, int x, int y)
{
  POINT pt;
  pt.x = x;
  pt.y = y;
  CRecordVector<UInt32> indices;
  panel->Get_ItemIndices_Selected(indices);
  if (indices.IsEmpty())
    ShowMenu_Background(panel, pt);
  else if (panel->IsFSFolder())
    ShowMenu_Items(panel, indices, pt);
  else
    ShowMenu_VirtualItems(panel, indices, pt);
}

static void OnRightClick(HWND hwnd, int kind, int index, POINT ptScreen)
{
  const HMENU popup = CreatePopupMenu();
  if (kind == k_Hit_Tab || kind == k_Hit_TabClose)
  {
    AppendMenuW(popup, MF_STRING, 1, L"New tab\tCtrl+T");
    AppendMenuW(popup, MF_STRING, 2, L"Duplicate tab");
    AppendMenuW(popup, MF_STRING | (g_ClosedTabs.IsEmpty() ? MF_GRAYED : 0), 5, L"Reopen closed tab\tCtrl+Shift+T");
    AppendMenuW(popup, MF_SEPARATOR, 0, NULL);
    AppendMenuW(popup, MF_STRING, 3, L"Close tab\tCtrl+W");
    AppendMenuW(popup, MF_STRING | (g_Tabs.Size() > 1 ? 0 : MF_GRAYED), 4, L"Close other tabs");
    const int cmd = (int)TrackPopupMenu(popup, TPM_RETURNCMD | TPM_NONOTIFY, ptScreen.x, ptScreen.y, 0, hwnd, NULL);
    if (cmd == 1) Tab_New();
    else if (cmd == 5) Chrome_OnCommand(IDM_BLUNT_REOPEN_TAB);
    else if (cmd == 2)
    {
      const UString path = g_Tabs[(unsigned)index].Path;
      Tab_OpenPath(path);
    }
    else if (cmd == 3) Tab_Close((unsigned)index);
    else if (cmd == 4)
    {
      Tab_Switch((unsigned)index);
      while (g_Tabs.Size() > 1)
        Tab_Close(g_CurTab == 0 ? 1 : 0);
    }
    DestroyMenu(popup);
    return;
  }
  POINT ptClient = ptScreen;
  ScreenToClient(hwnd, &ptClient);
  if (ptClient.x >= S(g_SideW) || ptClient.y < S(k_Cap_H + k_TabBar_H + k_Nav_H))
  {
    DestroyMenu(popup);
    return;
  }

  CSideItem item;
  bool isItem = false;
  if (kind == k_Hit_Side && (unsigned)index < g_Side.Size())
  {
    item = g_Side[(unsigned)index];
    isItem = true;
  }
  if (isItem && item.Kind == k_Side_Recycle)
  {
    AppendMenuW(popup, MF_STRING, 1, L"Open");
    AppendMenuW(popup, MF_STRING, 2, L"Empty Recycle Bin");
    const int cmd = (int)TrackPopupMenu(popup, TPM_RETURNCMD | TPM_NONOTIFY, ptScreen.x, ptScreen.y, 0, hwnd, NULL);
    if (cmd == 1)
      ShellExecuteW(hwnd, L"open", L"shell:RecycleBinFolder", NULL, NULL, SW_SHOWNORMAL);
    else if (cmd == 2)
      SHEmptyRecycleBinW(hwnd, NULL, 0); // the system asks user for confirmation
    DestroyMenu(popup);
    return;
  }

  if (isItem && item.Kind == k_Side_Tag)
  {
    DestroyMenu(popup);
    Tag_Menu(item.Id, ptScreen);
    return;
  }
  if (isItem && item.Kind == k_Side_Network)
  {
    AppendMenuW(popup, MF_STRING, 1, L"Open");
    AppendMenuW(popup, MF_STRING, 2, L"Open in File Explorer");
    AppendMenuW(popup, MF_SEPARATOR, 0, NULL);
    AppendMenuW(popup, MF_STRING, 3, L"Map network drive...");
    AppendMenuW(popup, MF_STRING, 4, L"Disconnect network drive...");
    const int cmd = (int)TrackPopupMenu(popup, TPM_RETURNCMD | TPM_NONOTIFY, ptScreen.x, ptScreen.y, 0, hwnd, NULL);
    DestroyMenu(popup);
    if (cmd == 1)
      NavigateTo(item.Path);
    else if (cmd == 2)
      ShellExecuteW(hwnd, L"open", L"explorer.exe", L"shell:NetworkPlacesFolder", NULL, SW_SHOWNORMAL);
    else if (cmd == 3)
      WNetConnectionDialog(hwnd, RESOURCETYPE_DISK);
    else if (cmd == 4)
      WNetDisconnectDialog(hwnd, RESOURCETYPE_DISK);
    if (cmd >= 3)
      Drives_Start();
    return;
  }
  if (isItem && (item.Kind == k_Side_Tool || item.Kind == k_Side_Settings))
  {
    DestroyMenu(popup);
    return;
  }
  if (kind == k_Hit_SideHead && (unsigned)index < g_Side.Size())
  {
    const CSideItem head = g_Side[(unsigned)index];
    const int set =
        head.Section == L'R' ? k_Set_SideRecent : head.Section == L'C' ? k_Set_SideCloud :
        head.Section == L'N' ? k_Set_SideNetwork : head.Section == L'T' ? k_Set_SideTags : -1;
    AppendMenuW(popup, MF_STRING, 1, head.Collapsed ? L"Open this section" : L"Close this section");
    if (head.Section == L'T')
      AppendMenuW(popup, MF_STRING, 3, L"New tag...");
    if (set >= 0)
      AppendMenuW(popup, MF_STRING, 2, L"Hide this section");
    if (head.Section == L'P')
    {
      AppendMenuW(popup, MF_STRING, 4, L"Pin current folder");
      AppendMenuW(popup, MF_STRING, 5, L"Refresh pins from File Explorer");
      if (!g_HiddenPins.IsEmpty())
        AppendMenuW(popup, MF_STRING, 6, L"Show removed pins again");
    }
    const int cmd = (int)TrackPopupMenu(popup, TPM_RETURNCMD | TPM_NONOTIFY, ptScreen.x, ptScreen.y, 0, hwnd, NULL);
    DestroyMenu(popup);
    if (cmd == 1)
      Side_ToggleSection(head.Section);
    else if (cmd == 2)
    {
      Set_Put((unsigned)set, 0);
      Side_Refresh();
      Msg(hwnd, L"The section is hidden. You can show it again in Settings > Appearance.", MB_ICONINFORMATION);
    }
    else if (cmd == 3) Tag_New();
    else if (cmd == 4) Pin_Current();
    else if (cmd == 5) Import_Start();
    else if (cmd == 6)
    {
      g_HiddenPins.Clear();
      Settings_Save();
      Side_Refresh();
    }
    return;
  }

  CMyComPtr<IContextMenu> ctx;
  unsigned pos = 0;
  const bool isFolder = isItem && (item.Kind == k_Side_Link || item.Kind == k_Side_Drive) && !IsHomePath(item.Path);
  const bool isSlow = isItem && item.Path.IsPrefixedBy(L"\\\\"); // Linux or network
  if (isFolder)
  {
    if (isSlow || Shell_GetPathMenu(item.Path, ctx) != S_OK || !ctx || !Shell_Query(ctx, popup, CMF_NORMAL))
      ctx.Release();
    if (ctx)
    {
      // these commands are dangerous for links in sidebar
      Menu_RemoveVerb(popup, ctx, "BluntFileBrowser");
      Menu_RemoveVerb(popup, ctx, "delete");
      Menu_RemoveVerb(popup, ctx, "cut");
      Menu_RemoveVerb(popup, ctx, "open");
    }
    Menu_Add(popup, pos, k_Ctx_Open, L"&Open");
    Menu_Add(popup, pos, k_Ctx_OpenTab, L"Open in new &tab");
    Menu_Add(popup, pos, k_Ctx_Tree, L"Show what takes up space");
    if (item.UserPin || item.Imported)
      Menu_Add(popup, pos, k_Ctx_Unpin, L"Remove from sidebar");
    Menu_Sep(popup, pos);
  }
  else
  {
    Menu_Add(popup, pos, k_Ctx_Pin, L"Pin current folder");
    Menu_Add(popup, pos, k_Ctx_Refresh, L"Refresh pins from File Explorer");
    if (!g_HiddenPins.IsEmpty())
      Menu_Add(popup, pos, k_Ctx_ShowHidden, L"Show removed pins again");
  }
  Menu_CleanSeps(popup);
  const unsigned id = Ctx_Track(popup, ctx, ptScreen);
  switch (id)
  {
    case 0: break;
    case k_Ctx_Open: NavigateTo(item.Path); break;
    case k_Ctx_OpenTab: Tab_OpenPath(item.Path); break;
    case k_Ctx_Tree: Tree_Show(item.Path); break;
    case k_Ctx_Pin: Pin_Current(); break;
    case k_Ctx_Refresh: Import_Start(); break;
    case k_Ctx_Unpin:
      // File Explorer still keeps its pin
      if (item.Imported)
      {
        g_HiddenPins.Add(item.Path);
        Settings_Save();
        Side_Build();
        Chrome_Invalidate();
      }
      else
        Pin_Remove(item.Path);
      break;
    case k_Ctx_ShowHidden:
      g_HiddenPins.Clear();
      Settings_Save();
      Side_Build();
      Chrome_Invalidate();
      break;
    default:
      if (ctx && id <= k_Ctx_ShellLast)
      {
        const UINT offset = id - k_Ctx_ShellFirst;
        const UString verb = Shell_GetVerb(ctx, offset);
        if (verb.IsEqualTo_Ascii_NoCase("explore"))
          NavigateTo(item.Path);
        else if (verb.IsEqualTo_Ascii_NoCase("paste"))
          Clip_PasteTo(&g_App.GetFocusedPanel(), item.Path);
        else
        {
          Shell_Invoke(ctx, MAKEINTRESOURCEA(offset), MAKEINTRESOURCEW(offset), item.Path, &ptScreen);
          Import_Start();
        }
      }
  }
  DestroyMenu(popup);
}


// ---------- drag and drop to sidebar, tabs and address bar ----------

void Chrome_DropLeave()
{
  if (g_Hot_Kind != k_Hit_None)
  {
    g_Hot_Kind = k_Hit_None;
    g_Hot_Index = -1;
    Chrome_Invalidate();
  }
}

bool Chrome_GetDropFolder(POINT ptScreen, UString &path)
{
  path.Empty();
  if (!g_Main || WindowFromPoint(ptScreen) != g_Main)
    return false;
  POINT pt = ptScreen;
  ScreenToClient(g_Main, &pt);
  int kind, index;
  FindHit(g_Hits, pt, kind, index);
  bool isDrive = false;
  if (kind == k_Hit_Side && (unsigned)index < g_Side.Size())
  {
    const CSideItem &item = g_Side[(unsigned)index];
    isDrive = (item.Kind == k_Side_Drive);
    if (isDrive || item.Kind == k_Side_Link)
      path = item.Path;
  }
  else if ((kind == k_Hit_Tab || kind == k_Hit_TabClose) && (unsigned)index < g_Tabs.Size())
    path = g_Tabs[(unsigned)index].Path;
  else if (kind == k_Hit_Crumb && (unsigned)index < g_Crumb_Paths.Size())
    path = g_Crumb_Paths[(unsigned)index];

  if (!path.IsEmpty() && !isDrive)
  {
    // this function is called many times for same folder, while the mouse is moving
    static UString s_Path;
    static bool s_IsDir = false;
    if (!(s_Path == path))
    {
      s_Path = path;
      s_IsDir = !IsHomePath(path) && Hist_IsDir(path);
    }
    if (!s_IsDir)
      path.Empty();
  }
  if (path.IsEmpty())
  {
    Chrome_DropLeave();
    return false;
  }
  if (!IS_PATH_SEPAR(path.Back()))
    path.Add_PathSepar();
  if (g_Hot_Kind != kind || g_Hot_Index != index)
  {
    g_Hot_Kind = kind;
    g_Hot_Index = index;
    Chrome_Invalidate();
  }
  return true;
}


// ---------- main window ----------

void Chrome_GetPanelsRect(HWND mainWindow, RECT &rect)
{
  CreateFonts();
  GetClientRect(mainWindow, &rect);
  rect.left += S(g_SideW);
  rect.top += S(k_Cap_H + k_TabBar_H + k_Nav_H + k_Cmd_H);
  rect.bottom -= S(k_Status_H);
  if (rect.right < rect.left) rect.right = rect.left;
  if (rect.bottom < rect.top) rect.bottom = rect.top;
}

void Chrome_Invalidate()
{
  if (g_Main)
    InvalidateRect(g_Main, NULL, FALSE);
}

void Chrome_Create(HWND mainWindow)
{
  g_Main = mainWindow;
  Settings_Load();
  g_Font = NULL; // the size of fonts depends from settings
  CreateFonts();
  ApplyDarkTitleBar(mainWindow);
  AppIcon_Apply(false);
  Tags_Init(GetAppDataPath(L"tags.txt"));
  Cloud_Load();
  if (g_Transparent)
    ApplyTransparency(mainWindow, true);
  Side_Build();
  g_Tabs.Clear();
  g_Tabs.AddNew();
  g_CurTab = 0;

  g_AddrEdit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL,
      0, 0, 10, 10, mainWindow, NULL, g_hInstance, NULL);
  if (g_AddrEdit)
  {
    SendMessageW(g_AddrEdit, WM_SETFONT, (WPARAM)g_Font, TRUE);
    g_AddrEdit_OrigProc = (WNDPROC)SetWindowLongPtrW(g_AddrEdit, GWLP_WNDPROC, (LONG_PTR)AddrEdit_Proc);
  }

  g_SearchEdit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
      0, 0, 10, 10, mainWindow, NULL, g_hInstance, NULL);
  if (g_SearchEdit)
  {
    SendMessageW(g_SearchEdit, WM_SETFONT, (WPARAM)g_Font, TRUE);
    SendMessageW(g_SearchEdit, EM_LIMITTEXT, 250, 0);
    SendMessageW(g_SearchEdit, 0x1501 /* EM_SETCUEBANNER */, TRUE, (LPARAM)L"Search");
    g_SearchEdit_OrigProc = (WNDPROC)SetWindowLongPtrW(g_SearchEdit, GWLP_WNDPROC, (LONG_PTR)SearchEdit_Proc);
    Search_Layout();
  }

  WNDCLASSW wc;
  memset(&wc, 0, sizeof(wc));
  wc.lpfnWndProc = Center_WndProc;
  wc.hInstance = g_hInstance;
  wc.hCursor = LoadCursor(NULL, IDC_ARROW);
  wc.lpszClassName = L"BluntFileBrowser::StatusCenter";
  RegisterClassW(&wc);
  g_Center = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, L"Status Center",
      WS_POPUP, 0, 0, 10, 10, mainWindow, NULL, g_hInstance, NULL);
  if (g_Center && g_Transparent)
    ApplyTransparency(g_Center, true);

  Hist_Trim();
  SetTimer(mainWindow, k_Timer_Drives, 20000, NULL);
  SetTimer(mainWindow, k_Timer_Update, 8000, NULL);
  Drives_Start();
  Import_Start();
}

void Chrome_Destroy()
{
  if (!g_Main)
    return;
  Session_Save();
  ShowWindow(g_Main, SW_HIDE); // the download engine needs some time to save its state
  Down_Shutdown();
  if (g_FindWnd)
    DestroyWindow(g_FindWnd);
  KillTimer(g_Main, k_Timer_Search);
  KillTimer(g_Main, k_Timer_Update);
  KillTimer(g_Main, k_Timer_Drives);
  OleFlushClipboard(); // copied files can be pasted after the program exits
  ScanEngine_Shutdown();
  if (g_Center)
  {
    DestroyWindow(g_Center);
    g_Center = NULL;
  }
  g_Main = NULL;
}

bool Chrome_WndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam, LRESULT &result)
{
  result = 0;
  if (message == WM_NCCALCSIZE)
  {
    // this message is sent before WM_CREATE also. (lParam) points to RECT in both modes of (wParam)
    RECT *r = (RECT *)lParam;
    const LONG top = r->top;
    result = DefWindowProcW(hwnd, message, wParam, lParam);
    r->top = top;
    if (IsZoomed(hwnd)) // the frame of maximized window is out of screen
      r->top += GetSystemMetrics(SM_CYSIZEFRAME) + GetSystemMetrics(92) /* SM_CXPADDEDBORDER */;
    return true;
  }
  if (hwnd != g_Main)
    return false;
  if (Ctx_OnMenuMessage(message, wParam, lParam, result))
    return true;
  switch (message)
  {
    case WM_MOUSEWHEEL:
    {
      POINT pt;
      pt.x = GET_X_LPARAM(lParam);
      pt.y = GET_Y_LPARAM(lParam);
      ScreenToClient(hwnd, &pt);
      if (pt.x < 0 || pt.x >= S(g_SideW) || g_Side_ScrollMax == 0)
        return false;
      int v = g_Side_Scroll - GET_WHEEL_DELTA_WPARAM(wParam) * S(64) / WHEEL_DELTA;
      if (v > g_Side_ScrollMax) v = g_Side_ScrollMax;
      if (v < 0) v = 0;
      if (v != g_Side_Scroll)
      {
        g_Side_Scroll = v;
        Chrome_Invalidate();
      }
      return true;
    }

    case WM_CLOSE:
      return !Down_CanClose(); // the user can cancel it

    case WM_ACTIVATE:
      // another window of the program could change the tags
      if (LOWORD(wParam) != WA_INACTIVE && Tags_Refresh())
        Tags_AfterChange();
      return false;

    case WM_NCHITTEST:
      result = Caption_HitTest(hwnd, lParam);
      return true;

    case WM_SETTEXT:
    {
      const RECT r = MakeRect(0, 0, 32000, S(k_Cap_H));
      InvalidateRect(hwnd, &r, FALSE);
      return false;
    }

    case WM_ERASEBKGND:
      result = 1;
      return true;

    case WM_PAINT:
      Paint(hwnd);
      return true;

    case WM_SIZE:
    case WM_MOVE:
      Addr_Hide();
      if (g_Center_Visible)
        Center_Layout();
      if (message == WM_SIZE)
      {
        Search_Layout();
        Chrome_Invalidate();
      }
      return false;

    case WM_COMMAND:
      if (lParam == 0 || (HWND)lParam != g_SearchEdit)
        return false;
      if (HIWORD(wParam) == EN_CHANGE && !g_Search_IgnoreChange)
        SetTimer(hwnd, k_Timer_Search, 180, NULL);
      return true;

    case WM_APPCOMMAND:
    {
      // additional buttons of mouse
      const int cmd = GET_APPCOMMAND_LPARAM(lParam);
      if (cmd != APPCOMMAND_BROWSER_BACKWARD && cmd != APPCOMMAND_BROWSER_FORWARD)
        return false;
      GoHistory(cmd == APPCOMMAND_BROWSER_BACKWARD ? -1 : 1);
      result = TRUE;
      return true;
    }

    case WM_SETCURSOR:
    {
      if ((HWND)wParam != hwnd || LOWORD(lParam) != HTCLIENT)
        return false;
      POINT pt;
      GetCursorPos(&pt);
      ScreenToClient(hwnd, &pt);
      RECT r;
      Chrome_GetPanelsRect(hwnd, r);
      const bool splitter = Side_IsBorder(pt) || (g_App.NumPanels > 1 && PtInRect(&r, pt));
      SetCursor(LoadCursor(NULL, splitter ? IDC_SIZEWE : IDC_ARROW));
      result = TRUE;
      return true;
    }

    case WM_CTLCOLOREDIT:
      if ((HWND)lParam == g_AddrEdit || (HWND)lParam == g_SearchEdit)
      {
        SetTextColor((HDC)wParam, k_Clr_Text);
        SetBkColor((HDC)wParam, k_Clr_Content);
        result = (LRESULT)g_Brush_Content;
        return true;
      }
      return false;

    case WM_TIMER:
      if (wParam == k_Timer_Drives)
      {
        Drives_Start();
        return true;
      }
      if (wParam == k_Timer_Update)
      {
        // next checks are for the window that is open for some days
        SetTimer(hwnd, k_Timer_Update, 3600 * 1000, NULL);
        Update_AutoCheck();
        return true;
      }
      if (wParam == k_Timer_Search)
      {
        Search_ApplyFilter();
        return true;
      }
      return false;

    case WM_DEVICECHANGE:
      if (wParam == DBT_DEVICEARRIVAL || wParam == DBT_DEVICEREMOVECOMPLETE)
        Drives_Start();
      return false;

    case WM_MOUSEMOVE:
    {
      POINT pt;
      pt.x = GET_X_LPARAM(lParam);
      pt.y = GET_Y_LPARAM(lParam);
      if (g_Side_Resizing)
      {
        Side_SetWidth(hwnd, MulDiv(pt.x, 96, g_Dpi));
        return true;
      }
      int kind, index;
      FindHit(g_Hits, pt, kind, index);
      if (kind == k_Hit_Addr || kind == k_Hit_SearchBox)
        kind = k_Hit_None;
      if (kind != g_Hot_Kind || index != g_Hot_Index)
      {
        g_Hot_Kind = kind;
        g_Hot_Index = index;
        Chrome_Invalidate();
      }
      if (!g_MouseTracking)
      {
        TRACKMOUSEEVENT tme;
        tme.cbSize = sizeof(tme);
        tme.dwFlags = TME_LEAVE;
        tme.hwndTrack = hwnd;
        tme.dwHoverTime = 0;
        g_MouseTracking = (TrackMouseEvent(&tme) != FALSE);
      }
      return false; // the splitter code also needs that message
    }

    case WM_MOUSELEAVE:
      g_MouseTracking = false;
      if (g_Hot_Kind != k_Hit_None)
      {
        g_Hot_Kind = k_Hit_None;
        g_Hot_Index = -1;
        Chrome_Invalidate();
      }
      return true;

    case WM_LBUTTONDOWN:
    case WM_MBUTTONDOWN:
    case WM_RBUTTONUP:
    {
      POINT pt;
      pt.x = GET_X_LPARAM(lParam);
      pt.y = GET_Y_LPARAM(lParam);
      if (message == WM_LBUTTONDOWN && Side_IsBorder(pt))
      {
        g_Side_Resizing = true;
        SetCapture(hwnd);
        Chrome_Invalidate();
        return true;
      }
      RECT r;
      Chrome_GetPanelsRect(hwnd, r);
      if (PtInRect(&r, pt))
        return false; // it's splitter between panels
      int kind, index;
      RECT hitRect;
      memset(&hitRect, 0, sizeof(hitRect));
      FindHit(g_Hits, pt, kind, index);
      for (unsigned i = g_Hits.Size(); i != 0;)
        if (PtInRect(&g_Hits[--i].r, pt))
        {
          hitRect = g_Hits[i].r;
          break;
        }
      if (message == WM_LBUTTONDOWN)
      {
        g_Cap_DownKind = (kind >= k_Hit_WinMin && kind <= k_Hit_WinClose) ? kind : (int)k_Hit_None;
        if (g_Cap_DownKind == k_Hit_None)
          OnClick(hwnd, kind, index, hitRect);
      }
      else if (message == WM_MBUTTONDOWN)
      {
        if (kind == k_Hit_Tab || kind == k_Hit_TabClose)
          Tab_Close((unsigned)index);
        else if (kind == k_Hit_Side && (unsigned)index < g_Side.Size() && g_Side[(unsigned)index].IsFolder())
        {
          const UString path = g_Side[(unsigned)index].Path;
          Tab_OpenPath(path);
        }
      }
      else
      {
        POINT ptScreen = pt;
        ClientToScreen(hwnd, &ptScreen);
        OnRightClick(hwnd, kind, index, ptScreen);
      }
      return true;
    }

    case WM_CAPTURECHANGED:
      if (g_Side_Resizing)
      {
        g_Side_Resizing = false;
        Side_SaveWidth();
        Chrome_Invalidate();
      }
      return false;

    case WM_LBUTTONDBLCLK:
    {
      POINT pt;
      pt.x = GET_X_LPARAM(lParam);
      pt.y = GET_Y_LPARAM(lParam);
      if (!Side_IsBorder(pt))
        return false;
      Side_SetWidth(hwnd, k_Side_W_Default);
      Side_SaveWidth();
      return true;
    }

    case WM_LBUTTONUP:
    {
      if (g_Side_Resizing)
      {
        ReleaseCapture();
        return true;
      }
      if (g_Cap_DownKind != k_Hit_None)
      {
        // the button of title bar works, if the mouse was pressed and released on same button
        POINT pt;
        pt.x = GET_X_LPARAM(lParam);
        pt.y = GET_Y_LPARAM(lParam);
        int kind, index;
        FindHit(g_Hits, pt, kind, index);
        const int down = g_Cap_DownKind;
        g_Cap_DownKind = k_Hit_None;
        if (kind == down)
          PostMessageW(hwnd, WM_SYSCOMMAND,
              down == k_Hit_WinMin ? SC_MINIMIZE :
              down == k_Hit_WinClose ? SC_CLOSE :
              IsZoomed(hwnd) ? SC_RESTORE : SC_MAXIMIZE, 0);
        return true;
      }
      // WM_LBUTTONUP after click in chrome area must not go to splitter code
      return GetCapture() != hwnd;
    }

    default:
      if (message == k_Msg_AddrCommit)
      {
        Addr_Commit(wParam != 0);
        return true;
      }
      if (message == k_Msg_Update)
      {
        Update_OnMessage((CUpdateJob *)lParam);
        return true;
      }
      if (message == k_Msg_SearchKey)
      {
        Search_OnKey(wParam);
        return true;
      }
      if (message == k_Msg_Drives)
      {
        CObjectVector<CSideItem> *items = (CObjectVector<CSideItem> *)lParam;
        if (!Drives_AreSame(*items, g_Drives))
        {
          g_Drives = *items;
          Side_Build();
          Chrome_Invalidate();
        }
        delete items;
        return true;
      }
      if (message == k_Msg_Import)
      {
        CImportResult *r = (CImportResult *)lParam;
        if (r->Ok)
        {
          g_Import = r->Items;
          Side_Build();
          Chrome_Invalidate();
        }
        delete r;
        return true;
      }
      if (message == k_Msg_ExtDone)
      {
        Ext_OnDone((int)wParam, (DWORD)lParam);
        return true;
      }
      if (message == k_Msg_ScanDone)
      {
        Scan_OnDone((CScanResult *)lParam);
        return true;
      }
      if (message == k_Msg_ScanProgress)
      {
        Scan_OnProgress((int)wParam, (unsigned)lParam);
        return true;
      }
  }
  return false;
}

}
