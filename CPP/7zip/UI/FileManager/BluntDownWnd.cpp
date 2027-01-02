// BluntDownWnd.cpp
// BluntFileBrowser: the window of download manager.

#include "StdAfx.h"

#ifdef _MSC_VER
#pragma warning(disable : 5220 4365 4514 4571 4625 4626 4710 4711 4820 5026 5027 5039 5045 4061 4062 4191 4774 4668 4355)
#endif

#include <windowsx.h>
#include <shellapi.h>
#include <commctrl.h>
#include <stdio.h>

#include "../../../Common/StringConvert.h"
#include "../../../Common/UTFConvert.h"


#include "BrowseDialog.h"
#include "BluntDownload.h"
#include "BluntDraw.h"
#include "BluntUI.h"

extern HINSTANCE g_hInstance;

namespace NBlunt {

static const wchar_t * const k_ClassDown = BLUNT_APP_NAME L"::Downloads";
static const wchar_t * const k_ClassAdd = BLUNT_APP_NAME L"::AddDownload";

static const int k_Top_H = 56;
static const int k_Left_W = 168;
static const int k_Bottom_H = 40;
static const int k_Row_H = 62;
static const UInt32 k_SlowKB = 256;
static const ULONG_PTR k_CopyData_Show = 0xB10D0001; // lpData : link, or nothing

enum { k_Cat_All, k_Cat_Active, k_Cat_Finished, k_Cat_Video, k_Cat_Music, k_Cat_Pictures, k_Cat_Archives, k_Cat_Programs, k_Cat_Docs, k_Cat_Other, k_Cat_Num };

static const wchar_t * const k_CatNames[k_Cat_Num] =
  { L"All", L"Downloading", L"Finished", L"Videos", L"Music", L"Pictures", L"Archives", L"Programs", L"Documents", L"Other" };
static const wchar_t k_CatGlyphs[k_Cat_Num] =
  { 0xE8FD, 0xE896, 0xE73E, 0xE714, 0xE8D6, 0xE91B, 0xE7B8, 0xECAA, 0xE8A5, 0xE8B7 };
static const char * const k_CatExts[] =
{
  " mp4 mkv avi mov wmv webm flv m4v mpg mpeg ts ",
  " mp3 flac wav ogg m4a aac wma opus ",
  " jpg jpeg png gif webp bmp svg heic tif tiff psd ico ",
  " bzip 7z zip rar tar gz tgz bz2 xz zst cab iso img ",
  " exe msi msix appx bat cmd ps1 apk jar ",
  " pdf doc docx xls xlsx ppt pptx txt md csv epub rtf odt "
};

enum
{
  k_Hit_None,
  k_Hit_Add, k_Hit_PauseAll, k_Hit_ResumeAll, k_Hit_Folder,
  k_Hit_Cat, k_Hit_Row, k_Hit_RowMain, k_Hit_RowRemove,
  k_Hit_Slow, k_Hit_Limit
};

struct CDownRow
{
  bool Finished;
  unsigned Index;
};

static HWND g_DownWnd, g_DownSearch;
static CDlSnapshot g_Snap;
static CObjectVector<CDlFinished> g_Finished; // the last one is first
static UString g_DownError;
static CRecordVector<CDownRow> g_Rows;
static CRecordVector<CHit> g_DownHits;
static CScroll g_DownScroll;
static int g_Cat, g_HotKind, g_HotIndex, g_SelRow = -1;
static UString g_DownFilter;

static HWND g_AddWnd, g_AddLinks, g_AddDir;
static CRecordVector<CHit> g_AddHits;
static int g_AddHot;


// ---------- list of finished files ----------

static UString Fin_Path() { return GetAppDataPath(L"downloads.txt"); }

static void Fin_Load()
{
  g_Finished.Clear();
  const HANDLE h = CreateFileW(Fin_Path(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
  if (h == INVALID_HANDLE_VALUE)
    return;
  const DWORD size = GetFileSize(h, NULL);
  AString a;
  if (size < (1 << 22))
  {
    char *p = a.GetBuf(size);
    DWORD num = 0;
    if (!ReadFile(h, p, size, &num, NULL))
      num = 0;
    a.ReleaseBuf_CalcLen(num);
  }
  CloseHandle(h);
  UString text;
  ConvertUTF8ToUnicode(a, text);
  // name \t path \t size \n
  for (unsigned pos = 0; pos < text.Len() && g_Finished.Size() < 1000;)
  {
    int end = text.Find(L'\n', pos);
    if (end < 0)
      end = (int)text.Len();
    const UString line = text.Mid(pos, (unsigned)end - pos);
    pos = (unsigned)end + 1;
    const int t1 = line.Find(L'\t');
    const int t2 = t1 < 0 ? -1 : line.Find(L'\t', (unsigned)t1 + 1);
    if (t2 < 0)
      continue;
    CDlFinished &f = g_Finished.AddNew();
    f.Name = line.Left((unsigned)t1);
    f.Path = line.Mid((unsigned)t1 + 1, (unsigned)(t2 - t1) - 1);
    f.Size = _wcstoui64(line.Ptr((unsigned)t2 + 1), NULL, 10);
  }
}

static void Fin_Save()
{
  UString text;
  for (unsigned i = 0; i < g_Finished.Size() && i < 500; i++)
  {
    const CDlFinished &f = g_Finished[i];
    text += f.Name;
    text += L'\t';
    text += f.Path;
    text += L'\t';
    text.Add_UInt64(f.Size);
    text.Add_LF();
  }
  AString a;
  ConvertUnicodeToUTF8(text, a);
  const UString path = Fin_Path(), temp = path + L".tmp";
  const HANDLE h = CreateFileW(temp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
  if (h == INVALID_HANDLE_VALUE)
    return;
  DWORD num = 0;
  const bool ok = WriteFile(h, a.Ptr(), a.Len(), &num, NULL) && num == a.Len();
  CloseHandle(h);
  if (!ok || !MoveFileExW(temp, path, MOVEFILE_REPLACE_EXISTING))
    DeleteFileW(temp);
}


// ---------- data ----------

static int GetCategory(const UString &name)
{
  const int dot = name.ReverseFind_Dot();
  if (dot < 0)
    return k_Cat_Other;
  AString ext (" ");
  for (unsigned i = (unsigned)dot + 1; i < name.Len(); i++)
  {
    const wchar_t c = name[i];
    if (c <= ' ' || c >= 127)
      return k_Cat_Other;
    ext += (char)MyCharLower_Ascii((char)c);
  }
  ext += ' ';
  for (int i = 0; i < k_Cat_Other - k_Cat_Video; i++)
    if (AString(k_CatExts[i]).Find(ext) >= 0)
      return k_Cat_Video + i;
  return k_Cat_Other;
}

UString Down_GetFolder()
{
  const UString s = Set_GetStr(L"DlFolder");
  return s.IsEmpty() ? GetDownloadsFolder() : s;
}

static void GetOptions(CDlOptions &o)
{
  wchar_t path[MAX_PATH * 2];
  path[0] = 0;
  GetModuleFileNameW(NULL, path, MAX_PATH * 2 - 1);
  o.ExePath = path;
  o.ExePath.DeleteFrom((unsigned)(o.ExePath.ReverseFind_PathSepar() + 1));
  o.ExePath += L"aria2c.exe";
  o.WorkDir = GetAppDataPath(L"");
  o.Dir = Down_GetFolder();
  const int num = Set_Get(k_Set_DlMax), conns = Set_Get(k_Set_DlConns), limit = Set_Get(k_Set_DlLimit);
  o.MaxActive = (num < 1 || num > 20) ? 3 : (UInt32)num;
  o.Conns = (conns < 1 || conns > 16) ? 8 : (UInt32)conns;
  o.LimitKB = (limit < 0) ? 0 : (UInt32)limit;
  if (Set_Get(k_Set_DlSlow) && (o.LimitKB == 0 || o.LimitKB > k_SlowKB))
    o.LimitKB = k_SlowKB;
}

static void Engine_Ensure()
{
  if (DlEngine_IsStarted())
    return;
  CDlOptions o;
  GetOptions(o);
  g_DownError.Empty();
  DlEngine_Start(g_DownWnd, o);
}

void Down_ApplySettings()
{
  if (DlEngine_IsStarted())
  {
    CDlOptions o;
    GetOptions(o);
    DlEngine_SetOptions(o);
  }
  if (g_DownWnd)
    InvalidateRect(g_DownWnd, NULL, FALSE);
}

static bool IsInCategory(int cat, bool finished, const UString &name)
{
  if (cat == k_Cat_All) return true;
  if (cat == k_Cat_Active) return !finished;
  if (cat == k_Cat_Finished) return finished;
  return GetCategory(name) == cat;
}

static void Rows_Build()
{
  g_Rows.Clear();
  for (unsigned pass = 0; pass < 2; pass++)
  {
    const unsigned num = pass == 0 ? g_Snap.Items.Size() : g_Finished.Size();
    for (unsigned i = 0; i < num; i++)
    {
      const UString &name = pass == 0 ? g_Snap.Items[i].Name : g_Finished[i].Name;
      if (!IsInCategory(g_Cat, pass != 0, name) || (!g_DownFilter.IsEmpty() && !Search_DoesMatch(g_DownFilter, name)))
        continue;
      CDownRow r;
      r.Finished = (pass != 0);
      r.Index = i;
      g_Rows.Add(r);
    }
  }
  if (g_SelRow >= (int)g_Rows.Size())
    g_SelRow = -1;
}

static void Down_Refresh()
{
  Rows_Build();
  if (g_DownWnd)
    InvalidateRect(g_DownWnd, NULL, FALSE);
}

unsigned Down_GetNumActive()
{
  unsigned num = 0;
  FOR_VECTOR (i, g_Snap.Items)
    if (g_Snap.Items[i].State == k_Dl_Active || g_Snap.Items[i].State == k_Dl_Waiting)
      num++;
  return num;
}

static void OnSnapshot(CDlSnapshot *s)
{
  const unsigned numOld = Down_GetNumActive();
  // the rows are changed, if the selected download was finished
  AString selGid;
  if (g_SelRow >= 0 && !g_Rows[(unsigned)g_SelRow].Finished)
    selGid = g_Snap.Items[g_Rows[(unsigned)g_SelRow].Index].Gid;
  if (!s->Finished.IsEmpty())
  {
    FOR_VECTOR (i, s->Finished)
    {
      const CDlFinished &f = s->Finished[i];
      g_Finished.Insert(0, f);
      UString detail = FormatSize(f.Size);
      detail += L" downloaded";
      Down_OnFinished(f.Name, f.Path, true, detail);
    }
    Fin_Save();
  }
  if (!s->Errors.IsEmpty())
    g_DownError = s->Errors.Back();
  g_Snap = *s;
  delete s;
  Rows_Build();
  if (!selGid.IsEmpty())
  {
    g_SelRow = -1;
    FOR_VECTOR (i, g_Rows)
      if (!g_Rows[i].Finished && g_Snap.Items[g_Rows[i].Index].Gid == selGid)
        g_SelRow = (int)i;
  }
  if (IsWindowVisible(g_DownWnd))
    InvalidateRect(g_DownWnd, NULL, FALSE);
  if (numOld != Down_GetNumActive())
    Chrome_Invalidate();
}


// ---------- window for new downloads ----------

static void SplitLinks(const UString &text, UStringVector &links, unsigned &numBad)
{
  numBad = 0;
  UString s;
  for (unsigned i = 0; i <= text.Len(); i++)
  {
    const wchar_t c = i < text.Len() ? text[i] : L'\n';
    if (c != L'\n' && c != L'\r')
    {
      s += c;
      continue;
    }
    s.Trim();
    if (s.Len() > 2 && s[0] == L'"' && s.Back() == L'"')
      s = s.Mid(1, s.Len() - 2);
    if (!s.IsEmpty())
    {
      if (Dl_IsLink(s))
        links.Add(s);
      else
        numBad++;
    }
    s.Empty();
  }
}

static UString GetWndText(HWND hwnd)
{
  const int len = GetWindowTextLengthW(hwnd);
  UString s;
  GetWindowTextW(hwnd, s.GetBuf((unsigned)len + 1), len + 1);
  s.ReleaseBuf_CalcLen((unsigned)len + 1);
  return s;
}

static void Add_Start()
{
  UStringVector links;
  unsigned numBad = 0;
  SplitLinks(GetWndText(g_AddLinks), links, numBad);
  if (links.IsEmpty() || numBad != 0)
  {
    Msg(g_AddWnd, links.IsEmpty() ?
        L"Paste a link that starts with http://, https://, ftp:// or magnet:, or the path of a .torrent file." :
        L"Some lines are not links. Each link must be in its own line.", MB_ICONINFORMATION);
    SetFocus(g_AddLinks);
    return;
  }
  UString dir = GetWndText(g_AddDir);
  dir.Trim();
  if (!Hist_IsDir(dir))
  {
    Msg(g_AddWnd, L"The folder for the files doesn't exist.", MB_ICONWARNING);
    SetFocus(g_AddDir);
    return;
  }
  Engine_Ensure();
  FOR_VECTOR (i, links)
    DlEngine_AddLink(links[i], dir);
  g_DownError.Empty();
  SetWindowTextW(g_AddLinks, L"");
  ShowWindow(g_AddWnd, SW_HIDE);
  g_Cat = k_Cat_All;
  Down_Refresh();
  Win_Show(g_DownWnd);
}

static void Add_Browse()
{
  UString res;
  if (MyBrowseForFolder(g_AddWnd, L"Folder for downloads", GetWndText(g_AddDir), res))
    SetWindowTextW(g_AddDir, res);
}

static LRESULT CALLBACK AddEdit_Proc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR)
{
  if (message == WM_KEYDOWN)
  {
    const bool ctrl = GetKeyState(VK_CONTROL) < 0;
    if (wParam == VK_ESCAPE) { ShowWindow(g_AddWnd, SW_HIDE); Win_Show(g_DownWnd); return 0; }
    if (wParam == VK_RETURN && (ctrl || hwnd == g_AddDir)) { Add_Start(); return 0; }
    if (wParam == VK_TAB) { SetFocus(hwnd == g_AddDir ? g_AddLinks : g_AddDir); return 0; }
    if (wParam == 'A' && ctrl) { SendMessageW(hwnd, EM_SETSEL, 0, -1); return 0; }
  }
  if (message == WM_CHAR && (wParam == 27 || wParam == 1 || wParam == 10 || wParam == 9 || (wParam == 13 && hwnd == g_AddDir)))
    return 0; // without sound
  return DefSubclassProc(hwnd, message, wParam, lParam);
}

static void Add_Layout()
{
  RECT rc;
  GetClientRect(g_AddWnd, &rc);
  const int x = S(20), w = rc.right - S(40);
  MoveWindow(g_AddLinks, x + S(8), S(48), w - S(16), rc.bottom - S(48 + 150), TRUE);
  MoveWindow(g_AddDir, x + S(8), rc.bottom - S(95), w - S(110) - S(16), S(20), TRUE);
  InvalidateRect(g_AddWnd, NULL, FALSE);
}

static LRESULT CALLBACK Add_WndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
  switch (message)
  {
    case WM_ERASEBKGND: return 1;
    case WM_CLOSE: ShowWindow(hwnd, SW_HIDE); return 0;
    case WM_SETFOCUS: SetFocus(g_AddLinks); return 0;
    case WM_SIZE: if (g_AddWnd) Add_Layout(); return 0;
    case WM_GETMINMAXINFO:
      ((MINMAXINFO *)lParam)->ptMinTrackSize.x = S(440);
      ((MINMAXINFO *)lParam)->ptMinTrackSize.y = S(320);
      return 0;
    case WM_CTLCOLOREDIT:
      SetTextColor((HDC)wParam, k_Clr_Text);
      SetBkColor((HDC)wParam, k_Clr_Content);
      return (LRESULT)g_Brush_Content;
    case WM_PAINT:
    {
      CPaintBuf p(hwnd);
      FillR(p.dc, p.rc, k_Clr_Window);
      g_AddHits.Clear();
      const int x = S(20), w = p.rc.right - S(40);
      Text(p.dc, g_Font, k_Clr_Text, MakeRect(x, S(12), w, S(24)), L"Links, magnet links or .torrent files (one in each line):", DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
      RoundR(p.dc, MakeRect(x, S(42), w, p.rc.bottom - S(48 + 138)), S(8), k_Clr_Content, k_Clr_Border);
      Text(p.dc, g_Font, k_Clr_Text, MakeRect(x, p.rc.bottom - S(132), w, S(24)), L"Save to:", DT_LEFT | DT_VCENTER);
      RoundR(p.dc, MakeRect(x, p.rc.bottom - S(102), w - S(110), S(34)), S(8), k_Clr_Content, k_Clr_Border);
      DrawButton(p.dc, g_AddHits, x + w - S(100), p.rc.bottom - S(101), L"Browse...", 0, 1, 0, g_AddHot == 1);
      const int b = DrawButton(p.dc, g_AddHits, x, p.rc.bottom - S(48), L"Download", 0xE896, 2, 0, g_AddHot == 2, true, true);
      p.AddSolid(MakeRect(x, p.rc.bottom - S(48), b - x, S(32)), S(8));
      DrawButton(p.dc, g_AddHits, b + S(8), p.rc.bottom - S(48), L"Cancel", 0, 3, 0, g_AddHot == 3);
      return 0;
    }
    case WM_MOUSEMOVE:
    {
      const POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
      int kind, index;
      FindHit(g_AddHits, pt, kind, index);
      if (kind != g_AddHot)
      {
        g_AddHot = kind;
        InvalidateRect(hwnd, NULL, FALSE);
      }
      return 0;
    }
    case WM_LBUTTONUP:
    {
      const POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
      int kind, index;
      FindHit(g_AddHits, pt, kind, index);
      if (kind == 1) Add_Browse();
      else if (kind == 2) Add_Start();
      else if (kind == 3) { ShowWindow(hwnd, SW_HIDE); Win_Show(g_DownWnd); }
      return 0;
    }
  }
  return DefWindowProcW(hwnd, message, wParam, lParam);
}

static void Add_Show(const UString &links)
{
  if (!g_AddWnd)
  {
    const HWND w = Win_Create(k_ClassAdd, Add_WndProc, L"New download", 600, 380);
    if (!w)
      return;
    g_AddLinks = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_WANTRETURN,
        0, 0, 10, 10, w, (HMENU)1, g_hInstance, NULL);
    SendMessageW(g_AddLinks, WM_SETFONT, (WPARAM)g_Font, TRUE);
    SendMessageW(g_AddLinks, EM_LIMITTEXT, 1 << 20, 0);
    g_AddDir = Win_AddEdit(w, 2, L"");
    SetWindowSubclass(g_AddLinks, AddEdit_Proc, 1, 0);
    SetWindowSubclass(g_AddDir, AddEdit_Proc, 1, 0);
    g_AddWnd = w;
  }
  UString text = links;
  if (text.IsEmpty())
  {
    // the link can be in clipboard already
    UString clip;
    if (OpenClipboard(g_AddWnd))
    {
      const HANDLE h = GetClipboardData(CF_UNICODETEXT);
      const wchar_t *p = h ? (const wchar_t *)GlobalLock(h) : NULL;
      if (p)
      {
        const size_t len = wcsnlen(p, GlobalSize(h) / 2);
        if (len < (1 << 18))
          clip.SetFrom(p, (unsigned)len);
        GlobalUnlock(h);
      }
      CloseClipboard();
    }
    UStringVector v;
    unsigned numBad = 0;
    SplitLinks(clip, v, numBad);
    if (!v.IsEmpty() && numBad == 0)
      text = clip;
  }
  if (!text.IsEmpty())
  {
    UString s = GetWndText(g_AddLinks);
    s.Trim();
    if (s.Find(text) < 0)
    {
      if (!s.IsEmpty())
        s += L"\r\n";
      s += text;
    }
    SetWindowTextW(g_AddLinks, s);
  }
  SetWindowTextW(g_AddDir, Down_GetFolder());
  Add_Layout();
  Win_Show(g_AddWnd);
  SetFocus(g_AddLinks);
}


// ---------- commands ----------

static void Row_Main(unsigned row) // the button of row
{
  const CDownRow r = g_Rows[row];
  if (r.Finished)
  {
    Nav_ToItem(g_Finished[r.Index].Path);
    Win_Show(g_Main);
    return;
  }
  const CDlItem &item = g_Snap.Items[r.Index];
  if (item.State == k_Dl_Paused) DlEngine_Resume(item.Gid);
  else if (item.State == k_Dl_Error) DlEngine_Retry(item.Gid);
  else DlEngine_Pause(item.Gid);
}

static void Row_Open(unsigned row)
{
  const CDownRow r = g_Rows[row];
  if (!r.Finished)
    return;
  const UString path = g_Finished[r.Index].Path;
  if (Hist_IsDir(path))
  {
    Nav_ToItem(path);
    Win_Show(g_Main);
  }
  else if ((INT_PTR)ShellExecuteW(g_DownWnd, NULL, path, NULL, NULL, SW_SHOWNORMAL) <= 32)
  {
    const DWORD error = GetLastError();
    if (error != ERROR_CANCELLED)
      Msg(g_DownWnd, GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES ?
          L"The file was moved or deleted." : L"The file can not be opened.", MB_ICONWARNING);
  }
}

static void Row_Remove(unsigned row, bool deleteFile)
{
  const CDownRow r = g_Rows[row];
  if (r.Finished)
  {
    if (deleteFile)
    {
      UStringVector v;
      v.Add(g_Finished[r.Index].Path);
      if (!DeleteToRecycleBin(g_DownWnd, v, false))
        return;
    }
    g_Finished.Delete(r.Index);
    Fin_Save();
    Down_Refresh();
    return;
  }
  const CDlItem item = g_Snap.Items[r.Index];
  UString m (L"Stop and remove this download?\n\n");
  m += item.Name;
  if (item.Done != 0)
    m += L"\n\nThe part that was downloaded is moved to the Recycle Bin.";
  if (Msg(g_DownWnd, m, MB_ICONQUESTION | MB_YESNO) == IDYES)
    DlEngine_Remove(item.Gid);
}

static void Row_Menu(unsigned row, POINT pt)
{
  const CDownRow r = g_Rows[row];
  const HMENU menu = CreatePopupMenu();
  AString gid;
  if (r.Finished)
  {
    AppendMenuW(menu, MF_STRING, 1, L"Open");
    AppendMenuW(menu, MF_STRING, 2, L"Show in folder");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, 3, L"Remove from this list");
    AppendMenuW(menu, MF_STRING, 4, L"Delete the file");
  }
  else
  {
    const CDlItem &item = g_Snap.Items[r.Index];
    gid = item.Gid;
    AppendMenuW(menu, MF_STRING, 2, item.State == k_Dl_Paused ? L"Resume" : item.State == k_Dl_Error ? L"Try again" : L"Pause");
    if (item.State == k_Dl_Waiting || item.State == k_Dl_Paused)
      AppendMenuW(menu, MF_STRING, 5, L"Move to top");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, 3, L"Remove...");
  }
  const int id = (int)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, g_DownWnd, NULL);
  DestroyMenu(menu);
  // the list could be changed, when the menu was open
  if (id == 0 || row >= g_Rows.Size() || g_Rows[row].Finished != r.Finished)
    return;
  if (r.Finished ? (g_Rows[row].Index != r.Index) : !(g_Snap.Items[g_Rows[row].Index].Gid == gid))
    return;
  switch (id)
  {
    case 1: Row_Open(row); break;
    case 2: Row_Main(row); break;
    case 3: Row_Remove(row, false); break;
    case 4: Row_Remove(row, true); break;
    case 5: DlEngine_MoveToTop(gid); break;
  }
}

static void Limit_Menu(POINT pt)
{
  static const int k_KB[] = { 0, 512, 1024, 2048, 5120, 10240, 25600, 51200 };
  const HMENU menu = CreatePopupMenu();
  for (unsigned i = 0; i < Z7_ARRAY_SIZE(k_KB); i++)
  {
    const UString s = k_KB[i] == 0 ? UString(L"No limit") : FormatSize((UInt64)k_KB[i] << 10) + L"/s";
    AppendMenuW(menu, MF_STRING | (Set_Get(k_Set_DlLimit) == k_KB[i] ? MF_CHECKED : 0), i + 1, s);
  }
  const int id = (int)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_BOTTOMALIGN, pt.x, pt.y, 0, g_DownWnd, NULL);
  DestroyMenu(menu);
  if (id > 0)
  {
    Set_Put(k_Set_DlLimit, k_KB[id - 1]);
    Set_OnChanged(k_Set_DlLimit);
  }
}


// ---------- painting ----------

static bool IsHot(int kind, int index = 0) { return g_HotKind == kind && g_HotIndex == index; }

static UString GetStateText(const CDlItem &item)
{
  if (item.State == k_Dl_Error)
    return item.Error.IsEmpty() ? UString(L"The download failed") : item.Error;
  UString s = FormatSize(item.Done);
  if (item.Total != 0)
  {
    s += L" of ";
    s += FormatSize(item.Total);
  }
  if (item.State == k_Dl_Paused) s += L"  \x00B7  Paused";
  else if (item.State == k_Dl_Waiting) s += L"  \x00B7  Waiting";
  else
  {
    s += L"  \x00B7  ";
    s += FormatSize(item.Speed);
    s += L"/s";
    if (item.Speed != 0 && item.Total > item.Done)
    {
      s += L"  \x00B7  ";
      s += FormatTimeLeft((item.Total - item.Done) / item.Speed);
    }
    if (item.IsTorrent && item.UpSpeed != 0)
    {
      s += L"  \x00B7  sending ";
      s += FormatSize(item.UpSpeed);
      s += L"/s";
    }
  }
  return s;
}

static void PaintRow(HDC dc, unsigned row, const RECT &r, const RECT &clip)
{
  const CDownRow dr = g_Rows[row];
  const bool sel = (g_SelRow == (int)row);
  const bool hot = (g_HotIndex == (int)row && (g_HotKind == k_Hit_Row || g_HotKind == k_Hit_RowMain || g_HotKind == k_Hit_RowRemove));
  RoundR(dc, r, S(8), sel ? k_Clr_Active : hot ? k_Clr_Hover : k_Clr_Card, sel ? k_Clr_Accent : k_Clr_Border);
  RECT rh;
  if (IntersectRect(&rh, &r, &clip))
    Hit_Add(g_DownHits, rh, k_Hit_Row, (int)row);
  const UString &name = dr.Finished ? g_Finished[dr.Index].Name : g_Snap.Items[dr.Index].Name;
  const int h = r.bottom - r.top;
  Glyph(dc, MakeRect(r.left + S(8), r.top, S(36), h), k_CatGlyphs[GetCategory(name)], k_Clr_Accent, g_FontIcon);
  const int bx = r.right - S(76);
  const int x = r.left + S(52), w = bx - x - S(10);
  Text(dc, g_Font, k_Clr_Text, MakeRect(x, r.top + S(6), w, S(22)), name, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
  wchar_t glyph = 0xE838; // folder
  if (dr.Finished)
  {
    UString s = FormatSize(g_Finished[dr.Index].Size);
    s += L"  \x00B7  ";
    s += g_Finished[dr.Index].Path;
    Text(dc, g_FontSmall, k_Clr_TextDim, MakeRect(x, r.top + S(30), w, S(20)), s, DT_LEFT | DT_VCENTER | DT_PATH_ELLIPSIS);
  }
  else
  {
    const CDlItem &item = g_Snap.Items[dr.Index];
    const bool error = (item.State == k_Dl_Error);
    Text(dc, g_FontSmall, error ? k_Clr_Red : k_Clr_TextDim, MakeRect(x, r.top + S(27), w, S(18)), GetStateText(item), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
    DrawProgressBar(dc, MakeRect(x, r.bottom - S(13), w, S(5)), item.Done, item.Total,
        error ? k_Clr_Red : item.State == k_Dl_Active ? k_Clr_Accent : k_Clr_Disabled);
    glyph = item.State == k_Dl_Paused ? (wchar_t)0xE768 : error ? (wchar_t)0xE72C : (wchar_t)0xE769;
  }
  for (unsigned i = 0; i < 2; i++)
  {
    const RECT rb = MakeRect(bx + (int)i * S(34), r.top + (h - S(30)) / 2, S(30), S(30));
    const int kind = i == 0 ? k_Hit_RowMain : k_Hit_RowRemove;
    if (IsHot(kind, (int)row))
      RoundR(dc, rb, S(6), k_Clr_Active, k_Clr_Active);
    Glyph(dc, rb, i == 0 ? glyph : (wchar_t)0xE711, k_Clr_Text, g_FontIconSmall);
    if (IntersectRect(&rh, &rb, &clip))
      Hit_Add(g_DownHits, rh, kind, (int)row);
  }
}

static void Down_Paint(HWND hwnd)
{
  CPaintBuf p(hwnd);
  const HDC dc = p.dc;
  const RECT &rc = p.rc;
  g_DownHits.Clear();
  FillR(dc, rc, k_Clr_Window);
  const int left = S(k_Left_W), top = S(k_Top_H), bottom = rc.bottom - S(k_Bottom_H);

  int x = S(12);
  const int y = S(12);
  const bool any = !g_Snap.Items.IsEmpty();
  x = DrawButton(dc, g_DownHits, x, y, L"Add", 0xE710, k_Hit_Add, 0, IsHot(k_Hit_Add), true, true);
  p.AddSolid(MakeRect(S(12), y, x - S(12), S(32)), S(8));
  x += S(8);
  x = DrawButton(dc, g_DownHits, x, y, L"Pause all", 0xE769, k_Hit_PauseAll, 0, IsHot(k_Hit_PauseAll), any) + S(8);
  x = DrawButton(dc, g_DownHits, x, y, L"Resume all", 0xE768, k_Hit_ResumeAll, 0, IsHot(k_Hit_ResumeAll), any) + S(8);
  DrawButton(dc, g_DownHits, x, y, L"Open folder", 0xE838, k_Hit_Folder, 0, IsHot(k_Hit_Folder));
  {
    const RECT r = MakeRect(rc.right - S(212), y, S(200), S(32));
    RoundR(dc, r, S(8), k_Clr_Content, k_Clr_Border);
  }

  for (int i = 0; i < k_Cat_Num; i++)
  {
    const RECT r = MakeRect(S(8), top + S(4) + i * S(34) + (i > k_Cat_Finished ? S(10) : 0), left - S(16), S(32));
    const bool sel = (i == g_Cat);
    if (sel || IsHot(k_Hit_Cat, i))
      RoundR(dc, r, S(8), sel ? k_Clr_Active : k_Clr_Hover, sel ? k_Clr_Active : k_Clr_Hover);
    Glyph(dc, MakeRect(r.left + S(6), r.top, S(24), S(32)), k_CatGlyphs[i], sel ? k_Clr_Accent : k_Clr_TextDim, g_FontIconSmall);
    Text(dc, g_Font, k_Clr_Text, MakeRect(r.left + S(36), r.top, S(90), S(32)), k_CatNames[i], DT_LEFT | DT_VCENTER);
    unsigned num = 0;
    FOR_VECTOR (k, g_Snap.Items) if (IsInCategory(i, false, g_Snap.Items[k].Name)) num++;
    FOR_VECTOR (k, g_Finished) if (IsInCategory(i, true, g_Finished[k].Name)) num++;
    if (num != 0)
    {
      UString s;
      s.Add_UInt32(num);
      Text(dc, g_FontSmall, k_Clr_TextDim, MakeRect(r.right - S(40), r.top, S(32), S(32)), s, DT_RIGHT | DT_VCENTER);
    }
    Hit_Add(g_DownHits, r, k_Hit_Cat, i);
  }

  int listTop = top;
  if (!g_DownError.IsEmpty())
  {
    Text(dc, g_Font, k_Clr_Yellow, MakeRect(left + S(4), top, rc.right - left - S(16), S(28)), g_DownError, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
    listTop += S(32);
  }
  const RECT area = { left, listTop, rc.right, bottom };
  FillR(dc, area, k_Clr_Content);
  const int step = S(k_Row_H + 6);
  g_DownScroll.Set(area, (int)g_Rows.Size() * step + S(8));
  if (g_Rows.IsEmpty())
  {
    const int cy = (area.top + area.bottom) / 2;
    Glyph(dc, MakeRect(area.left, cy - S(56), area.right - area.left, S(40)), 0xE896, k_Clr_Disabled);
    const bool empty = (g_Snap.Items.IsEmpty() && g_Finished.IsEmpty());
    Text(dc, g_FontBold, k_Clr_Text, MakeRect(area.left, cy - S(14), area.right - area.left, S(26)),
        empty ? L"No downloads yet" : L"Nothing here", DT_CENTER | DT_VCENTER);
    if (empty)
      Text(dc, g_Font, k_Clr_TextDim, MakeRect(area.left, cy + S(12), area.right - area.left, S(26)),
          L"Press Ctrl+V to add a copied link, or drop a .torrent file here", DT_CENTER | DT_VCENTER | DT_END_ELLIPSIS);
  }
  {
    const int saved = SaveDC(dc);
    IntersectClipRect(dc, area.left, area.top, area.right, area.bottom);
    FOR_VECTOR (i, g_Rows)
    {
      const RECT r = MakeRect(area.left + S(8), area.top + S(8) + (int)i * step - g_DownScroll.Pos, area.right - area.left - S(24), S(k_Row_H));
      if (r.bottom > area.top && r.top < area.bottom)
        PaintRow(dc, i, r, area);
    }
    g_DownScroll.Draw(dc);
    RestoreDC(dc, saved);
  }

  UString s (L"\x2193 ");
  s += FormatSize(g_Snap.Down);
  s += L"/s     \x2191 ";
  s += FormatSize(g_Snap.Up);
  s += L"/s";
  if (g_Snap.FreeDefined)
  {
    s += L"     ";
    s += FormatSize(g_Snap.Free);
    s += L" free";
  }
  Text(dc, g_Font, k_Clr_Text, MakeRect(S(16), bottom, rc.right - S(320), S(k_Bottom_H)), s, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
  const bool slow = (Set_Get(k_Set_DlSlow) != 0);
  const RECT rSlow = MakeRect(rc.right - S(290), bottom + S(4), S(110), S(32));
  if (slow || IsHot(k_Hit_Slow))
    RoundR(dc, rSlow, S(8), slow ? k_Clr_Active : k_Clr_Hover, slow ? k_Clr_Accent : k_Clr_Hover);
  Text(dc, g_Font, slow ? k_Clr_Accent : k_Clr_Text, rSlow, slow ? L"Slow mode: on" : L"Slow mode: off", DT_CENTER | DT_VCENTER);
  Hit_Add(g_DownHits, rSlow, k_Hit_Slow);
  const RECT rLimit = MakeRect(rc.right - S(172), bottom + S(4), S(160), S(32));
  if (IsHot(k_Hit_Limit))
    RoundR(dc, rLimit, S(8), k_Clr_Hover, k_Clr_Hover);
  s = L"Limit: ";
  if (Set_Get(k_Set_DlLimit) <= 0) s += L"none";
  else { s += FormatSize((UInt64)Set_Get(k_Set_DlLimit) << 10); s += L"/s"; }
  Text(dc, g_Font, k_Clr_Text, rLimit, s, DT_CENTER | DT_VCENTER);
  Hit_Add(g_DownHits, rLimit, k_Hit_Limit);
}


// ---------- window ----------

static void Down_OnKey(WPARAM key)
{
  const bool ctrl = GetKeyState(VK_CONTROL) < 0;
  const int num = (int)g_Rows.Size();
  if (key == VK_ESCAPE) ShowWindow(g_DownWnd, SW_HIDE);
  else if (ctrl && (key == 'V' || key == 'N')) Add_Show(UString());
  else if (ctrl && key == 'F') SetFocus(g_DownSearch);
  else if ((key == VK_DOWN || key == VK_UP) && num != 0)
  {
    g_SelRow += (key == VK_DOWN) ? 1 : -1;
    if (g_SelRow < 0) g_SelRow = 0;
    if (g_SelRow >= num) g_SelRow = num - 1;
    const int step = S(k_Row_H + 6), y = g_SelRow * step;
    if (y < g_DownScroll.Pos) g_DownScroll.Pos = y;
    if (y + step + S(8) > g_DownScroll.Pos + g_DownScroll.View()) g_DownScroll.Pos = y + step + S(8) - g_DownScroll.View();
  }
  else if (g_SelRow >= 0 && g_SelRow < num)
  {
    if (key == VK_DELETE) Row_Remove((unsigned)g_SelRow, false);
    else if (key == VK_SPACE) Row_Main((unsigned)g_SelRow);
    else if (key == VK_RETURN) Row_Open((unsigned)g_SelRow);
  }
  InvalidateRect(g_DownWnd, NULL, FALSE);
}

static LRESULT CALLBACK DownSearch_Proc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR)
{
  if (message == WM_KEYDOWN && wParam == VK_ESCAPE)
  {
    SetWindowTextW(hwnd, L"");
    SetFocus(g_DownWnd);
    return 0;
  }
  if (message == WM_CHAR && (wParam == 27 || wParam == 13))
    return 0;
  return DefSubclassProc(hwnd, message, wParam, lParam);
}

static void Down_Click(int kind, int index)
{
  switch (kind)
  {
    case k_Hit_Add: Add_Show(UString()); break;
    case k_Hit_PauseAll: DlEngine_Pause(AString()); break;
    case k_Hit_ResumeAll: DlEngine_Resume(AString()); break;
    case k_Hit_Folder:
      Tab_OpenPath(Down_GetFolder());
      Win_Show(g_Main);
      break;
    case k_Hit_Cat:
      g_Cat = index;
      g_DownScroll.Pos = 0;
      g_SelRow = -1;
      Down_Refresh();
      break;
    case k_Hit_RowMain: if ((unsigned)index < g_Rows.Size()) Row_Main((unsigned)index); break;
    case k_Hit_RowRemove: if ((unsigned)index < g_Rows.Size()) Row_Remove((unsigned)index, false); break;
    case k_Hit_Slow:
      Set_Put(k_Set_DlSlow, !Set_Get(k_Set_DlSlow));
      Set_OnChanged(k_Set_DlSlow);
      break;
    case k_Hit_Limit:
    {
      POINT pt;
      GetCursorPos(&pt);
      Limit_Menu(pt);
      break;
    }
  }
}

static LRESULT CALLBACK Down_WndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
  const POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
  int kind, index;
  switch (message)
  {
    case k_Msg_DlSnapshot: OnSnapshot((CDlSnapshot *)lParam); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: Down_Paint(hwnd); return 0;
    case WM_CLOSE: ShowWindow(hwnd, SW_HIDE); return 0; // the downloads continue
    case WM_GETMINMAXINFO:
      ((MINMAXINFO *)lParam)->ptMinTrackSize.x = S(720);
      ((MINMAXINFO *)lParam)->ptMinTrackSize.y = S(480);
      return 0;
    case WM_SIZE:
      if (g_DownSearch)
        MoveWindow(g_DownSearch, LOWORD(lParam) - S(202), S(19), S(180), S(19), TRUE);
      InvalidateRect(hwnd, NULL, FALSE);
      return 0;
    case WM_CTLCOLOREDIT:
      SetTextColor((HDC)wParam, k_Clr_Text);
      SetBkColor((HDC)wParam, k_Clr_Content);
      return (LRESULT)g_Brush_Content;
    case WM_COMMAND:
      if (HIWORD(wParam) == EN_CHANGE && (HWND)lParam == g_DownSearch)
      {
        g_DownFilter = GetWndText(g_DownSearch);
        g_SelRow = -1;
        Down_Refresh();
      }
      return 0;
    case WM_KEYDOWN: Down_OnKey(wParam); return 0;
    case WM_MOUSEWHEEL:
      g_DownScroll.Wheel(GET_WHEEL_DELTA_WPARAM(wParam));
      InvalidateRect(hwnd, NULL, FALSE);
      return 0;
    case WM_MOUSEMOVE:
      if (g_DownScroll.Move(pt))
        InvalidateRect(hwnd, NULL, FALSE);
      else
      {
        FindHit(g_DownHits, pt, kind, index);
        if (kind != g_HotKind || index != g_HotIndex)
        {
          g_HotKind = kind;
          g_HotIndex = index;
          InvalidateRect(hwnd, NULL, FALSE);
          TRACKMOUSEEVENT t = { sizeof(t), TME_LEAVE, hwnd, 0 };
          TrackMouseEvent(&t);
        }
      }
      return 0;
    case WM_MOUSELEAVE:
      g_HotKind = g_HotIndex = 0;
      InvalidateRect(hwnd, NULL, FALSE);
      return 0;
    case WM_LBUTTONDOWN:
      SetFocus(hwnd);
      if (g_DownScroll.Down(hwnd, pt))
        return 0;
      FindHit(g_DownHits, pt, kind, index);
      if (kind == k_Hit_Row)
        g_SelRow = index;
      InvalidateRect(hwnd, NULL, FALSE);
      return 0;
    case WM_LBUTTONUP:
      if (!g_DownScroll.Up())
      {
        FindHit(g_DownHits, pt, kind, index);
        Down_Click(kind, index);
      }
      InvalidateRect(hwnd, NULL, FALSE);
      return 0;
    case WM_LBUTTONDBLCLK:
      FindHit(g_DownHits, pt, kind, index);
      if (kind == k_Hit_Row && (unsigned)index < g_Rows.Size())
        Row_Open((unsigned)index);
      return 0;
    case WM_RBUTTONUP:
      FindHit(g_DownHits, pt, kind, index);
      if ((kind == k_Hit_Row || kind == k_Hit_RowMain || kind == k_Hit_RowRemove) && (unsigned)index < g_Rows.Size())
      {
        g_SelRow = index;
        InvalidateRect(hwnd, NULL, FALSE);
        POINT ps = pt;
        ClientToScreen(hwnd, &ps);
        Row_Menu((unsigned)index, ps);
      }
      return 0;
    case WM_DROPFILES:
    {
      const HDROP drop = (HDROP)wParam;
      UString links;
      const UINT num = DragQueryFileW(drop, 0xFFFFFFFF, NULL, 0);
      for (UINT i = 0; i < num; i++)
      {
        wchar_t path[MAX_PATH * 2];
        if (DragQueryFileW(drop, i, path, MAX_PATH * 2) != 0 && Dl_IsLink(UString(path)))
        {
          if (!links.IsEmpty())
            links += L"\r\n";
          links += path;
        }
      }
      DragFinish(drop);
      if (links.IsEmpty())
        Msg(hwnd, L"Only .torrent files can be dropped here.", MB_ICONINFORMATION);
      else
        Add_Show(links);
      return 0;
    }
    case WM_COPYDATA:
    {
      // from another window of the program. The user must confirm the link
      const COPYDATASTRUCT *cd = (const COPYDATASTRUCT *)lParam;
      if (!cd || cd->dwData != k_CopyData_Show)
        return FALSE;
      UString link;
      if (cd->lpData && cd->cbData < (1 << 16))
        link.SetFrom((const wchar_t *)cd->lpData, cd->cbData / 2);
      ReplyMessage(TRUE);
      Down_Show();
      if (!link.IsEmpty() && Dl_IsLink(link))
        Add_Show(link);
      return TRUE;
    }
  }
  return DefWindowProcW(hwnd, message, wParam, lParam);
}

// the downloads can be open in another process of the program
static bool Forward(const UString &link)
{
  if (DlEngine_IsStarted())
    return false;
  HWND w = NULL;
  while ((w = FindWindowExW(NULL, w, k_ClassDown, NULL)) != NULL)
  {
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    if (pid == GetCurrentProcessId())
      continue;
    AllowSetForegroundWindow(pid);
    COPYDATASTRUCT cd;
    cd.dwData = k_CopyData_Show;
    cd.cbData = link.Len() * 2;
    cd.lpData = link.IsEmpty() ? NULL : (void *)link.Ptr_non_const();
    DWORD_PTR res = 0;
    if (SendMessageTimeoutW(w, WM_COPYDATA, (WPARAM)g_Main, (LPARAM)&cd, SMTO_ABORTIFHUNG, 3000, &res) && res)
      return true;
  }
  return false;
}

void Down_Show()
{
  if (Forward(UString()))
    return;
  if (!g_DownWnd)
  {
    Fin_Load();
    const HWND w = Win_Create(k_ClassDown, Down_WndProc, L"Download manager", 940, 580);
    if (!w)
      return;
    g_DownWnd = w;
    g_DownSearch = Win_AddEdit(w, 1, L"Search downloads");
    SetWindowSubclass(g_DownSearch, DownSearch_Proc, 1, 0);
    DragAcceptFiles(w, TRUE);
    RECT rc;
    GetClientRect(w, &rc);
    SendMessageW(w, WM_SIZE, 0, MAKELPARAM(rc.right, rc.bottom));
  }
  Engine_Ensure();
  Down_Refresh();
  Win_Show(g_DownWnd);
  SetFocus(g_DownWnd);
}

void Down_AddLink(const UString &link)
{
  if (Forward(link))
    return;
  Down_Show();
  if (g_DownWnd)
    Add_Show(link);
}

bool Down_CanClose()
{
  const unsigned num = Down_GetNumActive();
  if (num == 0)
    return true;
  UString s;
  s.Add_UInt32(num);
  s += num == 1 ? L" download is" : L" downloads are";
  s += L" not finished. Close BluntFileBrowser?\n\nYou can continue later: open the download manager again.";
  return Msg(g_Main, s, MB_ICONQUESTION | MB_YESNO) == IDYES;
}

void Down_Shutdown()
{
  if (!g_DownWnd)
    return;
  if (g_AddWnd)
    ShowWindow(g_AddWnd, SW_HIDE);
  ShowWindow(g_DownWnd, SW_HIDE);
  DlEngine_Stop(g_Snap.Running && g_Snap.Items.IsEmpty());
  // the last messages of engine contain finished files
  MSG msg;
  while (PeekMessageW(&msg, g_DownWnd, k_Msg_DlSnapshot, k_Msg_DlSnapshot, PM_REMOVE))
    OnSnapshot((CDlSnapshot *)msg.lParam);
  if (g_AddWnd)
    DestroyWindow(g_AddWnd);
  DestroyWindow(g_DownWnd);
  g_AddWnd = g_DownWnd = NULL;
}

}
