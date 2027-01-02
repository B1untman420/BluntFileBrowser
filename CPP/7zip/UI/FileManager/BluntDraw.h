// BluntDraw.h
// BluntFileBrowser: colors, drawing functions and settings that are common for all our windows.

#ifndef ZIP7_INC_BLUNT_DRAW_H
#define ZIP7_INC_BLUNT_DRAW_H

#include "../../../Common/MyWindows.h"
#include "../../../Common/MyString.h"
#include "../../../Common/MyVector.h"

namespace NBlunt {

// ---------- colors ----------

static const COLORREF k_Clr_TabBar   = RGB(24, 24, 24);
static const COLORREF k_Clr_Window   = RGB(32, 32, 32);
static const COLORREF k_Clr_Content  = RGB(25, 25, 25);
static const COLORREF k_Clr_Card     = RGB(44, 44, 44);
static const COLORREF k_Clr_Hover    = RGB(52, 52, 52);
static const COLORREF k_Clr_Active   = RGB(62, 62, 62);
static const COLORREF k_Clr_Border   = RGB(58, 58, 58);
static const COLORREF k_Clr_Text     = RGB(240, 240, 240);
static const COLORREF k_Clr_TextDim  = RGB(158, 158, 158);
static const COLORREF k_Clr_Disabled = RGB(96, 96, 96);
static const COLORREF k_Clr_Green    = RGB(108, 203, 95);
static const COLORREF k_Clr_Red      = RGB(255, 110, 100);
static const COLORREF k_Clr_Yellow   = RGB(252, 200, 60);
extern COLORREF g_Clr_Accent; // the user can change it
#define k_Clr_Accent g_Clr_Accent

// ---------- settings (HKCU\Software\BluntFileBrowser) ----------

enum
{
  k_Set_Scan,
  k_Set_Transparent,
  k_Set_ShowHidden,
  k_Set_RestoreTabs,
  k_Set_AutoUpdate,
  k_Set_Glass,        // 0: very clear, 1: clear, 2: medium, 3: dark
  k_Set_Accent,
  k_Set_AppIcon,      // index of icon, or k_AppIcon_Custom
  k_Set_NewTab,       // 0: Home, 1: Downloads, 2: same folder
  k_Set_LastTab,      // the last tab was closed: 0: close window, 1: open Home
  k_Set_MiddleClick,
  k_Set_SideRecent,
  k_Set_SideCloud,
  k_Set_SideNetwork,
  k_Set_SideTags,
  k_Set_SideTools,
  k_Set_DriveBars,
  k_Set_TagDots,
  k_Set_SizeUnits,    // 1: KB, MB, GB
  k_Set_IconSize,     // large icons: 0: 32, 1: 48
  k_Set_Zoom,         // percents
  k_Set_NewestFirst,  // for Downloads folder
  k_Set_NewestMark,
  k_Set_CtxCompress,
  k_Set_CtxExtract,
  k_Set_CtxCopyMove,
  k_Set_CtxCopyPath,
  k_Set_CtxScan,
  k_Set_CtxTerminal,
  k_Set_CtxTags,
  k_Set_SearchHidden,
  k_Set_SearchFolders,
  k_Set_KeepHistory,
  k_Set_Clock24,      // 0: 2:05 PM, 1: 14:05
  k_Set_DlMax,
  k_Set_DlConns,
  k_Set_DlLimit,      // KB/s, 0: no limit
  k_Set_DlSlow,
  k_Set_DlScan,
  k_Set_NumItems
};

const int k_AppIcon_Num = 7;
const int k_AppIcon_Custom = 100;

int  Set_Get(unsigned id);
void Set_Put(unsigned id, int val); // it saves the value
void Set_OnChanged(unsigned id);    // it shows the change in the windows
UString Set_GetStr(const wchar_t *name);
void Set_PutStr(const wchar_t *name, const UString &val);

// ---------- drawing ----------

extern HWND g_Main;
extern HFONT g_Font, g_FontBold, g_FontSmall, g_FontIcon, g_FontIconSmall, g_FontTitle;
extern HBRUSH g_Brush_Content;

int S(int v); // size for current DPI
void FillR(HDC dc, const RECT &r, COLORREF c);
void RoundR(HDC dc, const RECT &r, int radius, COLORREF fill, COLORREF border);
void Text(HDC dc, HFONT font, COLORREF color, const RECT &r, const wchar_t *s, UINT flags);
int  TextWidth(HDC dc, HFONT font, const wchar_t *s);
void Glyph(HDC dc, const RECT &r, wchar_t glyph, COLORREF color, HFONT font = NULL);
RECT MakeRect(int x, int y, int w, int h);
void DrawProgressBar(HDC dc, const RECT &r, UInt64 completed, UInt64 total, COLORREF color);
UString FormatSize(UInt64 v);
UString FormatTimeLeft(UInt64 sec);
UString GetLeafName(const UString &path);

struct CHit
{
  RECT r;
  int Kind;
  int Index;
};

void Hit_Add(CRecordVector<CHit> &hits, const RECT &r, int kind, int index = 0);
bool FindHit(const CRecordVector<CHit> &hits, POINT pt, int &kind, int &index);

// off-screen painting
struct CPaintBuf
{
  HWND Wnd;
  PAINTSTRUCT ps;
  HDC Screen, dc;
  HBITMAP Bmp;
  HGDIOBJ OldBmp;
  RECT rc;
  DWORD *Bits;
  struct CSolid { RECT r; int Radius; };
  CRecordVector<CSolid> Solid;
  CPaintBuf(HWND wnd);
  ~CPaintBuf();
  // the window is transparent, but that part must keep its exact colors
  // (diameter) is the size of round corners, as in RoundR()
  void AddSolid(const RECT &r, int diameter = 0, const RECT *clip = NULL);
};

// vertical scrolling of painted windows
struct CScroll
{
  int Pos, Content;
  RECT Area;
  bool Drag;
  int DragY, DragPos;
  CScroll(): Pos(0), Content(0), Drag(false), DragY(0), DragPos(0) { Area.left = Area.top = Area.right = Area.bottom = 0; }

  int View() const { return Area.bottom - Area.top; }
  void Fix()
  {
    if (Pos > Content - View()) Pos = Content - View();
    if (Pos < 0) Pos = 0;
  }
  void Set(const RECT &area, int content) { Area = area; Content = content; Fix(); }
  bool GetThumb(RECT &r) const
  {
    const int view = View();
    if (Content <= view || view <= 0)
      return false;
    int h = MulDiv(view, view, Content);
    if (h < S(28)) h = S(28);
    r = MakeRect(Area.right - S(9), Area.top + MulDiv(view - h, Pos, Content - view), S(6), h);
    return true;
  }
  void Draw(HDC dc) const
  {
    RECT r;
    if (GetThumb(r))
      RoundR(dc, r, S(6), Drag ? k_Clr_TextDim : k_Clr_Disabled, Drag ? k_Clr_TextDim : k_Clr_Disabled);
  }
  void Wheel(int delta) { Pos -= MulDiv(delta, S(90), WHEEL_DELTA); Fix(); }
  bool Down(HWND hwnd, POINT pt)
  {
    RECT r;
    if (!GetThumb(r) || pt.x < Area.right - S(14) || pt.x >= Area.right || pt.y < Area.top || pt.y >= Area.bottom)
      return false;
    if (pt.y < r.top || pt.y >= r.bottom)
    {
      Pos += (pt.y < r.top) ? -View() : View();
      Fix();
    }
    Drag = true;
    DragY = pt.y;
    DragPos = Pos;
    SetCapture(hwnd);
    return true;
  }
  bool Move(POINT pt)
  {
    RECT r;
    if (!Drag || !GetThumb(r))
      return false;
    const int range = View() - (r.bottom - r.top);
    if (range > 0)
      Pos = DragPos + MulDiv(pt.y - DragY, Content - View(), range);
    Fix();
    return true;
  }
  bool Up()
  {
    if (!Drag)
      return false;
    Drag = false;
    ReleaseCapture();
    return true;
  }
};

// it returns the right side of button
int DrawButton(HDC dc, CRecordVector<CHit> &hits, int x, int y, const wchar_t *text, wchar_t glyph,
    int kind, int index, bool hot, bool enabled = true, bool primary = false);
bool IsInstalledCopy(); // the program works from the folder of installer

// ---------- windows ----------

// it creates dark window over main window. The window is not visible
HWND Win_Create(const wchar_t *className, WNDPROC proc, const wchar_t *title, int w, int h);
void Win_Show(HWND hwnd);
void ApplyTransparency(HWND hwnd, bool enable);
void ApplyTransparencyAll(); // after change of settings
HWND Win_AddEdit(HWND parent, int id, const wchar_t *cue);
int  Msg(HWND owner, const wchar_t *text, UINT flags);

// ---------- main window ----------

void NavigateTo(const UString &path);
void Nav_ToItem(const UString &path); // it opens the folder and selects the item
void Tab_OpenPath(const UString &path);
bool Hist_IsDir(const UString &path);
void Side_Refresh(); // after change of settings or tags
UString GetDownloadsFolder();
bool DeleteToRecycleBin(HWND owner, const UStringVector &paths, bool silent);
UString GetAppDataPath(const wchar_t *name); // %LOCALAPPDATA%\BluntFileBrowser\name

// BluntDownWnd.cpp
void Down_Show();
UString Down_GetFolder(); // the folder for new downloads
void Down_AddLink(const UString &link); // the link, or the path to .torrent file
unsigned Down_GetNumActive();
bool Down_CanClose();  // it asks user, if there are downloads
void Down_Shutdown();
void Down_ApplySettings();
void Down_OnFinished(const UString &name, const UString &path, bool ok, const UString &detail); // BluntUI.cpp

// BluntTree.cpp
void Tree_Show(const UString &path);

// BluntSettings.cpp
void SettingsWnd_Show();
void AppIcon_Apply(bool updateLinks);

}

#endif
