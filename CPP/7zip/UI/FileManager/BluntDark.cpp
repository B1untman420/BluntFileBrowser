// BluntDark.cpp

#include "StdAfx.h"

#include "../../../Common/MyWindows.h"

#include <uxtheme.h>
#include <dwmapi.h>

#if defined(__MINGW32__) || defined(__MINGW64__)
#include <commctrl.h>
#else
#include <CommCtrl.h>
#endif

#include "BluntDark.h"

namespace NBluntDark {

// same colors as in main window
static const COLORREF k_Clr_Title    = RGB(24, 24, 24);
static const COLORREF k_Clr_Window   = RGB(32, 32, 32);
static const COLORREF k_Clr_Content  = RGB(25, 25, 25);
static const COLORREF k_Clr_Card     = RGB(44, 44, 44);
static const COLORREF k_Clr_Border   = RGB(70, 70, 70);
static const COLORREF k_Clr_Text     = RGB(240, 240, 240);
static const COLORREF k_Clr_TextDim  = RGB(158, 158, 158);
static const COLORREF k_Clr_Disabled = RGB(110, 110, 110);
static const COLORREF k_Clr_Accent   = RGB(76, 194, 255);

static const UINT_PTR k_SubclassId = 0xB1D;
static const wchar_t * const k_Prop = L"BluntDark";

typedef BOOL (WINAPI *Func_AllowDarkModeForWindow)(HWND hwnd, BOOL allow);
typedef int (WINAPI *Func_SetPreferredAppMode)(int mode);

static Func_AllowDarkModeForWindow g_Allow;
static HBRUSH g_Brush_Window;
static HBRUSH g_Brush_Content;
static bool g_Enabled;

void Init()
{
  if (g_Enabled)
    return;
  HIGHCONTRASTW hc;
  memset(&hc, 0, sizeof(hc));
  hc.cbSize = sizeof(hc);
  if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) && (hc.dwFlags & HCF_HIGHCONTRASTON) != 0)
    return; // the user needs the colors of system
  OSVERSIONINFOW vi;
  memset(&vi, 0, sizeof(vi));
  vi.dwOSVersionInfoSize = sizeof(vi);
  #pragma warning(push)
  #pragma warning(disable : 4996 28159)
  GetVersionExW(&vi);
  #pragma warning(pop)
  // old systems have no dark versions of controls
  if (vi.dwMajorVersion < 10 || vi.dwBuildNumber < 18362)
    return;
  const HMODULE h = LoadLibraryExW(L"uxtheme.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (!h)
    return;
  g_Allow = (Func_AllowDarkModeForWindow)(void *)GetProcAddress(h, MAKEINTRESOURCEA(133));
  const Func_SetPreferredAppMode setMode = (Func_SetPreferredAppMode)(void *)GetProcAddress(h, MAKEINTRESOURCEA(135));
  if (setMode)
    setMode(2); // ForceDark
  g_Brush_Window = CreateSolidBrush(k_Clr_Window);
  g_Brush_Content = CreateSolidBrush(k_Clr_Content);
  g_Enabled = true;
  HookThread();
}

static void SetTheme(HWND hwnd, const wchar_t *name)
{
  if (g_Allow)
    g_Allow(hwnd, TRUE);
  SetWindowTheme(hwnd, name, NULL);
}

static bool IsClass(HWND hwnd, const wchar_t *name)
{
  wchar_t s[64];
  return GetClassNameW(hwnd, s, 64) != 0 && lstrcmpiW(s, name) == 0;
}

static void Fill(HDC dc, const RECT &r, COLORREF c)
{
  const COLORREF old = SetBkColor(dc, c);
  ExtTextOutW(dc, 0, 0, ETO_OPAQUE, &r, NULL, 0, NULL);
  SetBkColor(dc, old);
}

static void Frame(HDC dc, const RECT &r, COLORREF c)
{
  const HBRUSH b = CreateSolidBrush(c);
  FrameRect(dc, &r, b);
  DeleteObject(b);
}

static int GetText(HWND hwnd, wchar_t *s, int size)
{
  s[0] = 0;
  return GetWindowTextW(hwnd, s, size);
}

static HFONT GetFont(HWND hwnd)
{
  const HFONT f = (HFONT)SendMessageW(hwnd, WM_GETFONT, 0, 0);
  return f ? f : (HFONT)GetStockObject(DEFAULT_GUI_FONT);
}

void ApplyTitleBar(HWND hwnd)
{
  if (!g_Enabled)
    return;
  if (g_Allow)
    g_Allow(hwnd, TRUE);
  BOOL val = TRUE;
  if (FAILED(DwmSetWindowAttribute(hwnd, 20, &val, sizeof(val)))) // DWMWA_USE_IMMERSIVE_DARK_MODE
    DwmSetWindowAttribute(hwnd, 19, &val, sizeof(val));           // Windows 10 before 2004
  const COLORREF caption = k_Clr_Title;
  DwmSetWindowAttribute(hwnd, 35, &caption, sizeof(caption));     // DWMWA_CAPTION_COLOR (Windows 11)
}

void ApplyButton(HWND hwnd)
{
  if (g_Enabled)
    SetTheme(hwnd, L"DarkMode_Explorer");
}


// ---------- check boxes and radio buttons : the system draws black text for them ----------

static bool IsCheckStyle(HWND hwnd, bool &isRadio)
{
  const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
  if (style & BS_PUSHLIKE)
    return false;
  const LONG_PTR type = style & BS_TYPEMASK;
  isRadio = (type == BS_RADIOBUTTON || type == BS_AUTORADIOBUTTON);
  return isRadio || type == BS_CHECKBOX || type == BS_AUTOCHECKBOX || type == BS_3STATE || type == BS_AUTO3STATE;
}

static bool DrawCheck(const NMCUSTOMDRAW *cd, bool isRadio)
{
  const HWND hwnd = cd->hdr.hwndFrom;
  const HDC dc = cd->hdc;
  RECT rc;
  GetClientRect(hwnd, &rc);
  Fill(dc, rc, k_Clr_Window);

  const LRESULT check = SendMessageW(hwnd, BM_GETCHECK, 0, 0);
  const bool disabled = (cd->uItemState & CDIS_DISABLED) != 0 || !IsWindowEnabled(hwnd);
  const bool pressed = (cd->uItemState & CDIS_SELECTED) != 0;
  const bool hot = (cd->uItemState & CDIS_HOT) != 0;
  SIZE size;
  {
    int dpi = GetDeviceCaps(dc, LOGPIXELSX);
    size.cx = size.cy = MulDiv(13, dpi, 96);
  }

  const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
  wchar_t s[512];
  const int len = GetText(hwnd, s, 512);
  const HGDIOBJ oldFont = SelectObject(dc, GetFont(hwnd));
  RECT rt = rc;
  rt.left += size.cx + size.cx / 4 + 1;
  UINT flags = DT_LEFT | ((style & BS_MULTILINE) ? DT_WORDBREAK : DT_SINGLELINE);
  if (SendMessageW(hwnd, WM_QUERYUISTATE, 0, 0) & UISF_HIDEACCEL)
    flags |= DT_HIDEPREFIX;
  RECT calc = rt;
  DrawTextW(dc, s, len, &calc, flags | DT_CALCRECT);
  const int textHeight = calc.bottom - calc.top;
  const bool isTop = (style & BS_VCENTER) == BS_TOP;
  if (!isTop && textHeight < rc.bottom - rc.top)
    rt.top += (rc.bottom - rc.top - textHeight) / 2;

  RECT box;
  box.left = rc.left;
  box.right = box.left + size.cx;
  box.top = isTop ? rc.top : rc.top + (rc.bottom - rc.top - size.cy) / 2;
  box.bottom = box.top + size.cy;
  {
    // same boxes as in the list of files
    const bool on = (check == BST_CHECKED);
    const COLORREF border = disabled ? k_Clr_Border : (on || hot) ? k_Clr_Accent : k_Clr_TextDim;
    const COLORREF mark = disabled ? k_Clr_Disabled : k_Clr_Accent;
    const HPEN pen = CreatePen(PS_SOLID, 1, border);
    const HBRUSH brush = CreateSolidBrush(pressed ? k_Clr_Card : k_Clr_Content);
    const HGDIOBJ oldPen = SelectObject(dc, pen);
    const HGDIOBJ oldBrush = SelectObject(dc, brush);
    if (isRadio)
      Ellipse(dc, box.left, box.top, box.right, box.bottom);
    else
      Rectangle(dc, box.left, box.top, box.right, box.bottom);
    const int u = size.cx;
    if (isRadio ? on : (check == BST_INDETERMINATE))
    {
      const HBRUSH b2 = CreateSolidBrush(mark);
      const HPEN p2 = CreatePen(PS_SOLID, 1, mark);
      SelectObject(dc, b2);
      SelectObject(dc, p2);
      const int d = u * 4 / 13;
      if (isRadio)
        Ellipse(dc, box.left + d, box.top + d, box.right - d, box.bottom - d);
      else
        Rectangle(dc, box.left + d, box.top + d, box.right - d, box.bottom - d);
      SelectObject(dc, oldBrush);
      SelectObject(dc, oldPen);
      DeleteObject(b2);
      DeleteObject(p2);
    }
    else if (on)
    {
      const HPEN p2 = CreatePen(PS_SOLID, u >= 20 ? 3 : 2, mark);
      SelectObject(dc, p2);
      MoveToEx(dc, box.left + u * 3 / 13, box.top + u * 6 / 13, NULL);
      LineTo(dc, box.left + u * 5 / 13, box.top + u * 9 / 13);
      LineTo(dc, box.left + u * 10 / 13, box.top + u * 3 / 13);
      SelectObject(dc, oldPen);
      DeleteObject(p2);
    }
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(brush);
    DeleteObject(pen);
  }

  SetBkMode(dc, TRANSPARENT);
  SetTextColor(dc, disabled ? k_Clr_Disabled : k_Clr_Text);
  DrawTextW(dc, s, len, &rt, flags);
  if (len != 0 && (cd->uItemState & CDIS_FOCUS) != 0
      && (SendMessageW(hwnd, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS) == 0)
  {
    RECT f = { rt.left - 1, rt.top, rt.left + (calc.right - calc.left) + 1, rt.top + textHeight };
    SetTextColor(dc, k_Clr_Text);
    SetBkColor(dc, k_Clr_Window);
    DrawFocusRect(dc, &f);
  }
  SelectObject(dc, oldFont);
  return true;
}


// ---------- controls that are drawn here ----------

static void DrawGroupBox(HWND hwnd, HDC dc)
{
  RECT rc;
  GetClientRect(hwnd, &rc);
  wchar_t s[256];
  const int len = GetText(hwnd, s, 256);
  const HGDIOBJ oldFont = SelectObject(dc, GetFont(hwnd));
  RECT calc = { 0, 0, 0, 0 };
  DrawTextW(dc, len ? s : L"X", len ? len : 1, &calc, DT_SINGLELINE | DT_CALCRECT);
  RECT r = rc;
  r.top += calc.bottom / 2;
  Frame(dc, r, k_Clr_Border);
  if (len)
  {
    RECT t = { rc.left + 7, rc.top, rc.left + 7 + calc.right + 6, rc.top + calc.bottom };
    Fill(dc, t, k_Clr_Window);
    t.left += 3;
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, IsWindowEnabled(hwnd) ? k_Clr_TextDim : k_Clr_Disabled);
    DrawTextW(dc, s, len, &t, DT_SINGLELINE);
  }
  SelectObject(dc, oldFont);
}

static void DrawProgress(HWND hwnd, HDC dc)
{
  RECT rc;
  GetClientRect(hwnd, &rc);
  Fill(dc, rc, k_Clr_Card);
  PBRANGE range = { 0, 0 };
  SendMessageW(hwnd, PBM_GETRANGE, FALSE, (LPARAM)&range);
  const LONG pos = (LONG)SendMessageW(hwnd, PBM_GETPOS, 0, 0);
  const LONGLONG total = (LONGLONG)range.iHigh - range.iLow;
  if (total > 0 && pos > range.iLow)
  {
    RECT r = rc;
    LONGLONG w = (LONGLONG)(rc.right - rc.left) * ((LONGLONG)pos - range.iLow) / total;
    if (w > rc.right - rc.left)
      w = rc.right - rc.left;
    r.right = r.left + (LONG)w;
    Fill(dc, r, k_Clr_Accent);
  }
}

static void DrawTabs(HWND hwnd, HDC dc)
{
  RECT rc;
  GetClientRect(hwnd, &rc);
  Fill(dc, rc, k_Clr_Window);
  const int num = TabCtrl_GetItemCount(hwnd);
  const int cur = TabCtrl_GetCurSel(hwnd);
  const HGDIOBJ oldFont = SelectObject(dc, GetFont(hwnd));
  SetBkMode(dc, TRANSPARENT);
  for (int i = 0; i < num; i++)
  {
    RECT r;
    if (!TabCtrl_GetItemRect(hwnd, i, &r))
      continue;
    wchar_t s[128];
    s[0] = 0;
    TCITEMW item;
    memset(&item, 0, sizeof(item));
    item.mask = TCIF_TEXT;
    item.pszText = s;
    item.cchTextMax = 128;
    SendMessageW(hwnd, TCM_GETITEMW, (WPARAM)i, (LPARAM)&item);
    if (i == cur)
    {
      Fill(dc, r, k_Clr_Card);
      RECT line = r;
      line.top = line.bottom - 2;
      Fill(dc, line, k_Clr_Accent);
    }
    SetTextColor(dc, i == cur ? k_Clr_Text : k_Clr_TextDim);
    DrawTextW(dc, s, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
  }
  SelectObject(dc, oldFont);
}

typedef void (*Func_Draw)(HWND hwnd, HDC dc);

// it uses memory bitmap to avoid flicker
static void Paint(HWND hwnd, Func_Draw draw)
{
  PAINTSTRUCT ps;
  const HDC dc = BeginPaint(hwnd, &ps);
  if (!dc)
    return;
  RECT rc;
  GetClientRect(hwnd, &rc);
  const HDC mem = CreateCompatibleDC(dc);
  const HBITMAP bmp = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
  if (mem && bmp)
  {
    const HGDIOBJ old = SelectObject(mem, bmp);
    draw(hwnd, mem);
    BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
  }
  else
    draw(hwnd, dc);
  if (bmp) DeleteObject(bmp);
  if (mem) DeleteDC(mem);
  EndPaint(hwnd, &ps);
}

static LRESULT CALLBACK ControlProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR data)
{
  const Func_Draw draw = (Func_Draw)data;
  switch (message)
  {
    case WM_PAINT:
      if (draw == DrawGroupBox)
      {
        // other controls are inside of group box. So we don't fill all area
        PAINTSTRUCT ps;
        const HDC dc = BeginPaint(hwnd, &ps);
        if (dc)
          DrawGroupBox(hwnd, dc);
        EndPaint(hwnd, &ps);
      }
      else
        Paint(hwnd, draw);
      return 0;
    case WM_ERASEBKGND:
      return 1;
    case WM_ENABLE:
    case WM_SETTEXT:
    case PBM_SETPOS:
    case PBM_SETRANGE32:
    {
      const bool isProgress = (draw == DrawProgress);
      if ((message == PBM_SETPOS || message == PBM_SETRANGE32) && !isProgress)
        break;
      if (isProgress)
      {
        const LRESULT res = DefSubclassProc(hwnd, message, wParam, lParam);
        InvalidateRect(hwnd, NULL, FALSE);
        return res;
      }
      // the default code for these messages draws the control immediately
      const bool visible = (draw == DrawGroupBox && IsWindowVisible(hwnd));
      const LRESULT res = DefSubclassProc(hwnd, message, wParam, lParam);
      if (visible)
      {
        RECT r;
        GetWindowRect(hwnd, &r);
        const HWND parent = GetParent(hwnd);
        MapWindowPoints(NULL, parent, (POINT *)(void *)&r, 2);
        RedrawWindow(parent, &r, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
      }
      else
        InvalidateRect(hwnd, NULL, FALSE);
      return res;
    }
    case WM_NCDESTROY:
      RemoveWindowSubclass(hwnd, ControlProc, id);
      break;
  }
  return DefSubclassProc(hwnd, message, wParam, lParam);
}

static void SetDraw(HWND hwnd, Func_Draw draw)
{
  SetWindowSubclass(hwnd, ControlProc, k_SubclassId, (DWORD_PTR)draw);
}


// ---------- list view ----------

static LRESULT CALLBACK ListProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR)
{
  if (message == WM_NOTIFY)
  {
    const NMHDR *hdr = (const NMHDR *)lParam;
    if (hdr->code == (UINT)NM_CUSTOMDRAW && hdr->hwndFrom == ListView_GetHeader(hwnd))
    {
      const NMCUSTOMDRAW *cd = (const NMCUSTOMDRAW *)lParam;
      if (cd->dwDrawStage == CDDS_PREPAINT)
        return CDRF_NOTIFYITEMDRAW;
      if (cd->dwDrawStage == CDDS_ITEMPREPAINT)
      {
        SetTextColor(cd->hdc, k_Clr_TextDim);
        return CDRF_DODEFAULT;
      }
    }
  }
  else if (message == WM_NCDESTROY)
    RemoveWindowSubclass(hwnd, ListProc, id);
  return DefSubclassProc(hwnd, message, wParam, lParam);
}

void ApplyListView(HWND hwnd)
{
  if (!g_Enabled)
    return;
  SetTheme(hwnd, L"DarkMode_Explorer");
  ListView_SetBkColor(hwnd, k_Clr_Content);
  ListView_SetTextBkColor(hwnd, k_Clr_Content);
  ListView_SetTextColor(hwnd, k_Clr_Text);
  const HWND header = ListView_GetHeader(hwnd);
  if (header)
    SetTheme(header, L"ItemsView");
  SetWindowSubclass(hwnd, ListProc, k_SubclassId, 0);
}


// ---------- dialog ----------

static BOOL CALLBACK ApplyControl(HWND hwnd, LPARAM)
{
  wchar_t s[64];
  if (GetClassNameW(hwnd, s, 64) == 0)
    return TRUE;
  if (lstrcmpiW(s, L"Button") == 0)
  {
    SetTheme(hwnd, L"DarkMode_Explorer");
    if ((GetWindowLongPtrW(hwnd, GWL_STYLE) & BS_TYPEMASK) == BS_GROUPBOX)
      SetDraw(hwnd, DrawGroupBox);
  }
  else if (lstrcmpiW(s, L"ComboBox") == 0)
  {
    SetTheme(hwnd, L"DarkMode_CFD");
    COMBOBOXINFO info;
    memset(&info, 0, sizeof(info));
    info.cbSize = sizeof(info);
    if (GetComboBoxInfo(hwnd, &info) && info.hwndList)
      SetTheme(info.hwndList, L"DarkMode_Explorer");
  }
  else if (lstrcmpiW(s, L"Edit") == 0)
  {
    if (!IsClass(GetParent(hwnd), L"ComboBox"))
      SetTheme(hwnd, (GetWindowLongPtrW(hwnd, GWL_STYLE) & (WS_VSCROLL | WS_HSCROLL)) ?
          L"DarkMode_Explorer" : L"DarkMode_CFD");
  }
  else if (lstrcmpiW(s, WC_LISTVIEWW) == 0)
    ApplyListView(hwnd);
  else if (lstrcmpiW(s, WC_TREEVIEWW) == 0)
  {
    SetTheme(hwnd, L"DarkMode_Explorer");
    TreeView_SetBkColor(hwnd, k_Clr_Content);
    TreeView_SetTextColor(hwnd, k_Clr_Text);
  }
  else if (lstrcmpiW(s, PROGRESS_CLASSW) == 0)
  {
    SetWindowLongPtrW(hwnd, GWL_STYLE, GetWindowLongPtrW(hwnd, GWL_STYLE) & ~(LONG_PTR)WS_BORDER);
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, GetWindowLongPtrW(hwnd, GWL_EXSTYLE)
        & ~(LONG_PTR)(WS_EX_STATICEDGE | WS_EX_CLIENTEDGE));
    SetWindowPos(hwnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    SetDraw(hwnd, DrawProgress);
  }
  else if (lstrcmpiW(s, WC_TABCONTROLW) == 0)
    SetDraw(hwnd, DrawTabs);
  else if (lstrcmpiW(s, L"ListBox") == 0
      || lstrcmpiW(s, UPDOWN_CLASSW) == 0
      || lstrcmpiW(s, L"ScrollBar") == 0)
    SetTheme(hwnd, L"DarkMode_Explorer");
  return TRUE;
}

static LRESULT CALLBACK DialogProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR isMessageBox)
{
  switch (message)
  {
    case WM_ERASEBKGND:
    {
      RECT rc;
      GetClientRect(hwnd, &rc);
      Fill((HDC)wParam, rc, k_Clr_Window);
      return 1;
    }
    case WM_PAINT:
      if (isMessageBox)
      {
        // the system draws white area in message box
        PAINTSTRUCT ps;
        const HDC dc = BeginPaint(hwnd, &ps);
        if (dc)
          Fill(dc, ps.rcPaint, k_Clr_Window);
        EndPaint(hwnd, &ps);
        return 0;
      }
      break;
    case WM_CTLCOLORDLG:
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
      SetTextColor((HDC)wParam, k_Clr_Text);
      SetBkColor((HDC)wParam, k_Clr_Window);
      return (LRESULT)g_Brush_Window;
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
      SetTextColor((HDC)wParam, k_Clr_Text);
      SetBkColor((HDC)wParam, k_Clr_Content);
      return (LRESULT)g_Brush_Content;
    case WM_NOTIFY:
    {
      const NMHDR *hdr = (const NMHDR *)lParam;
      bool isRadio;
      if (hdr->code == (UINT)NM_CUSTOMDRAW && IsClass(hdr->hwndFrom, L"Button")
          && IsCheckStyle(hdr->hwndFrom, isRadio))
      {
        const NMCUSTOMDRAW *cd = (const NMCUSTOMDRAW *)lParam;
        if (cd->dwDrawStage == CDDS_PREPAINT && DrawCheck(cd, isRadio))
          return CDRF_SKIPDEFAULT;
      }
      break;
    }
    case WM_NCDESTROY:
      RemovePropW(hwnd, k_Prop);
      RemoveWindowSubclass(hwnd, DialogProc, id);
      break;
  }
  return DefSubclassProc(hwnd, message, wParam, lParam);
}

static BOOL CALLBACK FindSystemView(HWND hwnd, LPARAM param)
{
  if (!IsClass(hwnd, L"DirectUIHWND") && !IsClass(hwnd, L"DUIViewWndClassName"))
    return TRUE;
  *(bool *)param = true;
  return FALSE;
}

void ApplyDialog(HWND hwnd)
{
  if (!g_Enabled || GetPropW(hwnd, k_Prop))
    return;
  SetPropW(hwnd, k_Prop, (HANDLE)1);
  const bool isChild = (GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_CHILD) != 0;
  if (!isChild)
    ApplyTitleBar(hwnd);
  // "open file" dialogs are drawn by the system, and they are dark already
  bool isSystem = false;
  EnumChildWindows(hwnd, FindSystemView, (LPARAM)&isSystem);
  if (isSystem)
    return;
  EnableThemeDialogTexture(hwnd, ETDT_DISABLE);
  // message box has no dialog template of program, and its text has id = 0xFFFF
  const bool isMessageBox = !isChild && GetDlgItem(hwnd, 0xFFFF)
      && GetWindowLongPtrW(hwnd, GWLP_HINSTANCE) != (LONG_PTR)GetModuleHandleW(NULL);
  SetWindowSubclass(hwnd, DialogProc, k_SubclassId, isMessageBox ? 1 : 0);
  EnumChildWindows(hwnd, ApplyControl, 0);
}

static LRESULT CALLBACK HookProc(int code, WPARAM wParam, LPARAM lParam)
{
  if (code >= 0)
  {
    const CWPRETSTRUCT *m = (const CWPRETSTRUCT *)lParam;
    if (m->message == WM_INITDIALOG && IsClass(m->hwnd, L"#32770"))
      ApplyDialog(m->hwnd);
  }
  return CallNextHookEx(NULL, code, wParam, lParam);
}

static __declspec(thread) HHOOK t_Hook;

void HookThread()
{
  // the system removes the hook, when the thread is finished
  if (g_Enabled && !t_Hook)
    t_Hook = SetWindowsHookExW(WH_CALLWNDPROCRET, HookProc, NULL, GetCurrentThreadId());
}

}
