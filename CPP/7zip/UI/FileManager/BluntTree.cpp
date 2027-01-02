// BluntTree.cpp
// BluntFileBrowser: BluntTree shows what takes up the space: list of folders and map of tiles.

#include "StdAfx.h"

#ifdef _MSC_VER
#pragma warning(disable : 5220 4365 4514 4571 4625 4626 4710 4711 4820 5026 5027 5039 5045 4061 4062 4191 4774 4668 4355)
#endif

#include <windowsx.h>
#include <shellapi.h>
#include <stdio.h>

#include "BrowseDialog.h"
#include "BluntDraw.h"
#include "BluntUI.h"

namespace NBlunt {

static const int k_Top_H = 56;
static const int k_Bottom_H = 32;
static const int k_Row_H = 30;
static const unsigned k_NumThreads = 4;
static const UInt64 k_MinFileSize = 1 << 20; // smaller files are shown as one item for each folder
static const UInt32 k_None = 0xFFFFFFFF;

static const UINT k_Msg_TreeDone = WM_APP + 0x21B; // wParam : id of scan

enum { k_Kind_Dir, k_Kind_File, k_Kind_Small };

struct CNode
{
  UInt64 Size;
  UInt32 Parent;
  UInt32 First; // child
  UInt32 Next;
  UInt32 Name;  // offset in Names
  UInt32 NumFiles;
  UInt32 Kind;
};

struct CScan
{
  LONG Id;
  UString Root; // with path separator
  CRecordVector<CNode> Nodes;
  CRecordVector<wchar_t> Names;
  CRecordVector<UInt32> Queue; // folders
  unsigned NumBusy;
  UInt64 Size;
  UInt64 NumFiles;
  UInt64 NumErrors;
  LONG NumThreads;
  CRITICAL_SECTION CS;
  CScan(): NumBusy(0), Size(0), NumFiles(0), NumErrors(0), NumThreads(0) { InitializeCriticalSection(&CS); }
  ~CScan() { DeleteCriticalSection(&CS); }

  UInt32 AddNode(UInt32 parent, const wchar_t *name, UInt64 size, UInt32 kind, UInt32 numFiles)
  {
    CNode n;
    n.Size = size;
    n.Parent = parent;
    n.First = n.Next = k_None;
    n.Name = Names.Size();
    n.NumFiles = numFiles;
    n.Kind = kind;
    for (; *name; name++)
      Names.Add(*name);
    Names.Add(0);
    const UInt32 index = Nodes.Add(n);
    if (parent != k_None)
    {
      Nodes[index].Next = Nodes[parent].First;
      Nodes[parent].First = index;
    }
    return index;
  }
  const wchar_t *GetName(UInt32 i) const { return &Names[Nodes[i].Name]; }
  UString GetPath(UInt32 i) const
  {
    if (i == 0)
      return Root;
    const CNode &n = Nodes[i];
    UString s = GetPath(n.Parent);
    if (n.Kind == k_Kind_Small)
      return s;
    if (!IS_PATH_SEPAR(s.Back()))
      s.Add_PathSepar();
    s += GetName(i);
    return s;
  }
};

static volatile LONG g_ScanId;
static CScan *g_Scan;     // the scan that is running
static CScan *g_Tree;     // the result
static HWND g_TreeWnd;
static UInt32 g_Cur;      // current folder
static UInt32 g_Sel = k_None, g_HotNode = k_None;
static CRecordVector<UInt32> g_Items; // the list for current folder
static CRecordVector<CHit> g_Hits, g_Tiles;
static CScroll g_TreeScroll;
static int g_TreeHot;
static int g_ListPercent = 38;
static bool g_Splitting;
static HBITMAP g_MapBmp;
static int g_MapW, g_MapH;
static UInt32 g_MapNode = k_None;

enum { k_Hit_None, k_Hit_Up, k_Hit_Drives, k_Hit_Rescan, k_Hit_Show, k_Hit_Item };


// ---------- scan ----------

struct CFoundEntry
{
  UInt64 Size;
  UInt32 Name;
  bool IsDir;
};

static void ScanDir(CScan &scan, UInt32 node)
{
  UString path;
  EnterCriticalSection(&scan.CS);
  path = scan.GetPath(node);
  LeaveCriticalSection(&scan.CS);
  if (!IS_PATH_SEPAR(path.Back()))
    path.Add_PathSepar();
  UString mask;
  if (!path.IsPrefixedBy(L"\\\\"))
    mask = L"\\\\?\\";
  mask += path;
  mask += L'*';

  CRecordVector<CFoundEntry> entries;
  CRecordVector<wchar_t> names;
  UInt64 smallSize = 0, size = 0;
  UInt32 numSmall = 0, numFiles = 0;
  WIN32_FIND_DATAW fd;
  const HANDLE h = FindFirstFileExW(mask, FindExInfoBasic, &fd, FindExSearchNameMatch, NULL, FIND_FIRST_EX_LARGE_FETCH);
  if (h != INVALID_HANDLE_VALUE)
  {
    do
    {
      if (fd.cFileName[0] == L'.' && (fd.cFileName[1] == 0 || (fd.cFileName[1] == L'.' && fd.cFileName[2] == 0)))
        continue;
      const bool isDir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
      // links to other folders. The folders of cloud programs also can be reparse points, but they are not links
      if (isDir && (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)
          && (fd.dwReserved0 == IO_REPARSE_TAG_MOUNT_POINT || fd.dwReserved0 == IO_REPARSE_TAG_SYMLINK))
        continue;
      CFoundEntry e;
      e.IsDir = isDir;
      e.Size = 0;
      if (!isDir)
      {
        // online-only files don't use the disk
        if ((fd.dwFileAttributes & (FILE_ATTRIBUTE_OFFLINE | 0x400000)) == 0)
          e.Size = ((UInt64)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
        numFiles++;
        size += e.Size;
        if (e.Size < k_MinFileSize)
        {
          numSmall++;
          smallSize += e.Size;
          continue;
        }
      }
      e.Name = names.Size();
      for (const wchar_t *s = fd.cFileName; *s; s++)
        names.Add(*s);
      names.Add(0);
      entries.Add(e);
    }
    while (g_ScanId == scan.Id && FindNextFileW(h, &fd));
    FindClose(h);
  }

  EnterCriticalSection(&scan.CS);
  if (h == INVALID_HANDLE_VALUE)
    scan.NumErrors++;
  scan.Size += size;
  scan.NumFiles += numFiles;
  FOR_VECTOR (i, entries)
  {
    const CFoundEntry &e = entries[i];
    const UInt32 index = scan.AddNode(node, &names[e.Name], e.Size, e.IsDir ? k_Kind_Dir : k_Kind_File, e.IsDir ? 0 : 1);
    if (e.IsDir)
      scan.Queue.Add(index);
  }
  if (numSmall != 0)
  {
    wchar_t s[64];
    swprintf_s(s, L"%u smaller files", (unsigned)numSmall);
    scan.AddNode(node, numSmall == 1 ? L"1 smaller file" : s, smallSize, k_Kind_Small, numSmall);
  }
  LeaveCriticalSection(&scan.CS);
}

static DWORD WINAPI Scan_Thread(LPVOID param)
{
  CScan &scan = *(CScan *)param;
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
  for (;;)
  {
    UInt32 node = k_None;
    EnterCriticalSection(&scan.CS);
    if (!scan.Queue.IsEmpty())
    {
      node = scan.Queue.Back();
      scan.Queue.DeleteBack();
      scan.NumBusy++;
    }
    const bool finished = (node == k_None && scan.NumBusy == 0);
    LeaveCriticalSection(&scan.CS);
    if (finished || g_ScanId != scan.Id)
    {
      if (node != k_None)
      {
        EnterCriticalSection(&scan.CS);
        scan.NumBusy--;
        LeaveCriticalSection(&scan.CS);
      }
      break;
    }
    if (node == k_None)
    {
      Sleep(2);
      continue;
    }
    ScanDir(scan, node);
    EnterCriticalSection(&scan.CS);
    scan.NumBusy--;
    LeaveCriticalSection(&scan.CS);
  }
  // the last thread sends the result. The window deletes it
  if (InterlockedDecrement(&scan.NumThreads) == 0)
  {
    if (g_ScanId == scan.Id)
      for (unsigned i = scan.Nodes.Size(); i > 1;) // children are always after parents
      {
        const CNode &n = scan.Nodes[--i];
        CNode &parent = scan.Nodes[n.Parent];
        parent.Size += n.Size;
        parent.NumFiles += n.NumFiles;
      }
    if (!PostMessageW(g_TreeWnd, k_Msg_TreeDone, 0, (LPARAM)&scan))
      delete &scan;
  }
  return 0;
}

static void Map_Free()
{
  if (g_MapBmp)
    DeleteObject(g_MapBmp);
  g_MapBmp = NULL;
  g_MapNode = k_None;
}

static void Tree_Clear()
{
  delete g_Tree;
  g_Tree = NULL;
  g_Items.Clear();
  g_Tiles.Clear();
  g_Cur = 0;
  g_Sel = g_HotNode = k_None;
  Map_Free();
}

static void Scan_Begin(const UString &path)
{
  const LONG id = InterlockedIncrement(&g_ScanId); // it stops previous scan
  Tree_Clear();
  CScan *scan = new CScan;
  scan->Id = id;
  scan->Root = path;
  if (!IS_PATH_SEPAR(scan->Root.Back()))
    scan->Root.Add_PathSepar();
  scan->AddNode(k_None, L"", 0, k_Kind_Dir, 0);
  scan->Queue.Add(0);
  scan->NumThreads = (LONG)k_NumThreads;
  g_Scan = scan;
  for (unsigned i = 0; i < k_NumThreads; i++)
  {
    const HANDLE h = CreateThread(NULL, 0, Scan_Thread, scan, 0, NULL);
    if (h)
      CloseHandle(h);
    else if (InterlockedDecrement(&scan->NumThreads) == 0)
    {
      g_Scan = NULL;
      delete scan;
      break;
    }
  }
  SetTimer(g_TreeWnd, 1, 250, NULL);
  InvalidateRect(g_TreeWnd, NULL, FALSE);
}


// ---------- map ----------

static int CompareNodes(const UInt32 *a, const UInt32 *b, void *param)
{
  const CScan &t = *(const CScan *)param;
  const UInt64 s1 = t.Nodes[*a].Size, s2 = t.Nodes[*b].Size;
  return s1 > s2 ? -1 : s1 < s2 ? 1 : 0;
}

static void GetChildren(UInt32 node, CRecordVector<UInt32> &v)
{
  v.Clear();
  for (UInt32 i = g_Tree->Nodes[node].First; i != k_None; i = g_Tree->Nodes[i].Next)
    v.Add(i);
  v.Sort(CompareNodes, g_Tree);
}

static COLORREF Shade(COLORREF c, int percents)
{
  return RGB(GetRValue(c) * percents / 100, GetGValue(c) * percents / 100, GetBValue(c) * percents / 100);
}

static COLORREF GetFileColor(const wchar_t *name)
{
  static const struct { const char *Exts; COLORREF Color; } k_Types[] =
  {
    { " mp4 mkv avi mov wmv webm flv m4v mpg ts ", RGB(190, 90, 210) },
    { " mp3 flac wav ogg m4a aac wma wem bnk ", RGB(230, 120, 170) },
    { " jpg jpeg png gif webp bmp psd heic tif dds tga ", RGB(90, 180, 110) },
    { " bzip 7z zip rar tar gz bz2 xz zst cab iso img vhd vhdx vmdk pak rpf ", RGB(225, 150, 60) },
    { " exe dll sys msi lib pdb obj so node ", RGB(80, 145, 230) },
    { " pdf doc docx xls xlsx ppt pptx txt log csv json xml db sqlite ", RGB(210, 190, 80) }
  };
  const wchar_t *dot = wcsrchr(name, L'.');
  if (dot && wcslen(dot) < 12)
  {
    AString ext (" ");
    for (dot++; *dot; dot++)
      ext += (char)(*dot < 127 ? MyCharLower_Ascii((char)*dot) : '?');
    ext += ' ';
    for (unsigned i = 0; i < Z7_ARRAY_SIZE(k_Types); i++)
      if (strstr(k_Types[i].Exts, ext))
        return k_Types[i].Color;
  }
  return RGB(110, 120, 135);
}

static void Map_Layout(HDC dc, UInt32 parent, RECT r, unsigned depth);

static void Map_Tile(HDC dc, UInt32 node, const RECT &r, unsigned depth)
{
  const int w = r.right - r.left, h = r.bottom - r.top;
  if (w <= 0 || h <= 0)
    return;
  const CNode &n = g_Tree->Nodes[node];
  const bool isDir = (n.Kind == k_Kind_Dir);
  Hit_Add(g_Tiles, r, 1, (int)node); // the smallest tile is last
  const COLORREF color = isDir ? RGB(38 + depth * 8, 44 + depth * 8, 54 + depth * 8) :
      n.Kind == k_Kind_Small ? RGB(74, 78, 86) : GetFileColor(g_Tree->GetName(node));
  FillR(dc, r, Shade(color, 55));
  const RECT r2 = { r.left, r.top, r.right - 1, r.bottom - 1 };
  FillR(dc, r2, isDir ? color : Shade(color, 78));
  const bool text = (w > S(44) && h > S(18));
  if (text)
  {
    const RECT rt = MakeRect(r.left + S(5), r.top + S(1), w - S(10), S(17));
    Text(dc, g_FontSmall, RGB(255, 255, 255), rt, g_Tree->GetName(node), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
    if (!isDir && h > S(38))
      Text(dc, g_FontSmall, RGB(225, 225, 225), MakeRect(r.left + S(5), r.top + S(18), w - S(10), S(17)), FormatSize(n.Size), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
  }
  if (isDir && w > S(14) && h > S(14) && depth < 12)
  {
    RECT in = { r.left + S(2), r.top + (text ? S(18) : S(2)), r.right - S(2) - 1, r.bottom - S(2) - 1 };
    Map_Layout(dc, node, in, depth + 1);
  }
}

// squarified treemap
static void Map_Layout(HDC dc, UInt32 parent, RECT r, unsigned depth)
{
  CRecordVector<UInt32> v;
  GetChildren(parent, v);
  double rest = (double)g_Tree->Nodes[parent].Size;
  unsigned i = 0;
  while (i < v.Size())
  {
    const double w = r.right - r.left, h = r.bottom - r.top;
    if (w < 3 || h < 3 || rest <= 0)
      return;
    const double scale = w * h / rest;
    const double side = w < h ? w : h;
    double sum = 0, best = 1e300;
    unsigned num = 0;
    while (i + num < v.Size())
    {
      const double a = (double)g_Tree->Nodes[v[i + num]].Size * scale;
      if (a <= 0)
        break;
      const double sum2 = sum + a;
      const double first = (double)g_Tree->Nodes[v[i]].Size * scale;
      const double k = side * side / (sum2 * sum2);
      const double r1 = first * k, r2 = 1 / (a * k);
      const double worst = r1 > r2 ? r1 : r2;
      if (worst > best)
        break;
      best = worst;
      sum = sum2;
      num++;
    }
    if (num == 0)
      return;
    int thick = (int)(sum / side + 0.5);
    const bool isLast = (i + num == v.Size());
    const int thickMax = (w < h) ? (int)h : (int)w;
    if (isLast || thick > thickMax)
      thick = thickMax;
    double pos = 0;
    for (unsigned k = 0; k < num; k++)
    {
      const double a = (double)g_Tree->Nodes[v[i + k]].Size * scale;
      const int p1 = (int)(pos / sum * side + 0.5), p2 = (int)((pos + a) / sum * side + 0.5);
      pos += a;
      RECT t;
      if (w < h)
      {
        t.left = r.left + p1; t.right = r.left + p2; t.top = r.top; t.bottom = r.top + thick;
      }
      else
      {
        t.top = r.top + p1; t.bottom = r.top + p2; t.left = r.left; t.right = r.left + thick;
      }
      Map_Tile(dc, v[i + k], t, depth);
    }
    for (unsigned k = 0; k < num; k++)
      rest -= (double)g_Tree->Nodes[v[i + k]].Size;
    if (w < h) r.top += thick; else r.left += thick;
    i += num;
  }
}


// ---------- commands ----------

static void Tree_Open(UInt32 node)
{
  if (!g_Tree || node == k_None || g_Tree->Nodes[node].Kind != k_Kind_Dir)
    return;
  const UInt32 prev = g_Cur;
  g_Cur = node;
  GetChildren(node, g_Items);
  g_Sel = (g_Tree->Nodes[prev].Parent == node && prev != node) ? prev : k_None;
  g_HotNode = k_None;
  g_TreeScroll.Pos = 0;
  Map_Free();
  InvalidateRect(g_TreeWnd, NULL, FALSE);
}

static void Tree_ShowInBrowser(UInt32 node)
{
  const UString path = g_Tree->GetPath(node);
  if (g_Tree->Nodes[node].Kind == k_Kind_File)
    Nav_ToItem(path);
  else
    Tab_OpenPath(path);
  Win_Show(g_Main);
}

static void Tree_Delete(UInt32 node)
{
  if (node == 0 || g_Tree->Nodes[node].Kind == k_Kind_Small)
    return;
  CScan * const tree = g_Tree;
  const UString path = tree->GetPath(node);
  UString m (L"Move to the Recycle Bin?\n\n");
  m += path;
  m += L"\n";
  m += FormatSize(tree->Nodes[node].Size);
  m += L"\n\nThe space is free after you empty the Recycle Bin.";
  if (Msg(g_TreeWnd, m, MB_ICONQUESTION | MB_YESNO) != IDYES || g_Tree != tree)
    return;
  UStringVector v;
  v.Add(path);
  const bool ok = DeleteToRecycleBin(g_TreeWnd, v, true);
  if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES)
  {
    if (ok || GetLastError() != ERROR_CANCELLED)
      Msg(g_TreeWnd, L"It was not deleted, or only a part of it was deleted. Press Rescan to see the current state.", MB_ICONWARNING);
    return;
  }
  if (g_Tree != tree)
    return;
  const CNode n = tree->Nodes[node];
  UInt32 *link = &tree->Nodes[n.Parent].First;
  while (*link != node)
    link = &tree->Nodes[*link].Next;
  *link = n.Next;
  for (UInt32 p = n.Parent; p != k_None; p = tree->Nodes[p].Parent)
  {
    tree->Nodes[p].Size -= n.Size;
    tree->Nodes[p].NumFiles -= n.NumFiles;
  }
  Tree_Open(g_Cur);
  g_Sel = k_None;
}

static void Tree_Menu(UInt32 node, POINT pt)
{
  CScan * const tree = g_Tree;
  const UInt32 kind = tree->Nodes[node].Kind;
  const HMENU menu = CreatePopupMenu();
  if (kind == k_Kind_Dir)
    AppendMenuW(menu, MF_STRING, 1, L"Look inside");
  AppendMenuW(menu, MF_STRING, 2, L"Show in BluntFileBrowser");
  if (kind == k_Kind_File)
    AppendMenuW(menu, MF_STRING, 3, L"Open");
  if (kind != k_Kind_Small && node != 0)
  {
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, 4, L"Move to Recycle Bin...");
  }
  const int id = (int)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, g_TreeWnd, NULL);
  DestroyMenu(menu);
  if (g_Tree != tree)
    return;
  if (id == 1) Tree_Open(node);
  else if (id == 2) Tree_ShowInBrowser(node);
  else if (id == 3) ShellExecuteW(g_TreeWnd, NULL, tree->GetPath(node), NULL, NULL, SW_SHOWNORMAL);
  else if (id == 4) Tree_Delete(node);
}

static void Drives_Menu()
{
  const HMENU menu = CreatePopupMenu();
  const DWORD mask = GetLogicalDrives();
  for (unsigned i = 0; i < 26; i++)
    if (mask & ((DWORD)1 << i))
    {
      const wchar_t root[] = { (wchar_t)(L'A' + i), L':', L'\\', 0 };
      const UINT type = GetDriveTypeW(root);
      if (type != DRIVE_FIXED && type != DRIVE_REMOVABLE)
        continue;
      UString s (L"Drive ");
      s += root;
      AppendMenuW(menu, MF_STRING, i + 1, s);
    }
  AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
  AppendMenuW(menu, MF_STRING, 100, L"Choose folder...");
  POINT pt;
  GetCursorPos(&pt);
  const int id = (int)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, g_TreeWnd, NULL);
  DestroyMenu(menu);
  if (id >= 1 && id <= 26)
  {
    const wchar_t root[] = { (wchar_t)(L'A' + id - 1), L':', L'\\', 0 };
    Scan_Begin(UString(root));
  }
  else if (id == 100)
  {
    UString res;
    if (MyBrowseForFolder(g_TreeWnd, L"Folder", g_Tree ? g_Tree->GetPath(g_Cur) : UString(), res) && !res.IsEmpty())
      Scan_Begin(res);
  }
}


// ---------- window ----------

static void Tree_GetRects(const RECT &rc, RECT &list, RECT &map)
{
  const int top = S(k_Top_H), bottom = rc.bottom - S(k_Bottom_H);
  const int x = MulDiv(rc.right, g_ListPercent, 100);
  list.left = 0; list.top = top; list.right = x; list.bottom = bottom;
  map.left = x + S(6); map.top = top; map.right = rc.right - S(8); map.bottom = bottom;
}

static void Tree_Paint(HWND hwnd)
{
  CPaintBuf p(hwnd);
  const HDC dc = p.dc;
  g_Hits.Clear();
  FillR(dc, p.rc, k_Clr_Window);
  RECT list, map;
  Tree_GetRects(p.rc, list, map);

  int x = S(12);
  const int y = S(12);
  x = DrawButton(dc, g_Hits, x, y, L"Up", 0xE74A, k_Hit_Up, 0, g_TreeHot == k_Hit_Up, g_Tree && g_Cur != 0) + S(8);
  x = DrawButton(dc, g_Hits, x, y, L"Drive or folder", 0xEDA2, k_Hit_Drives, 0, g_TreeHot == k_Hit_Drives) + S(8);
  x = DrawButton(dc, g_Hits, x, y, L"Rescan", 0xE72C, k_Hit_Rescan, 0, g_TreeHot == k_Hit_Rescan, g_Tree != NULL) + S(8);
  x = DrawButton(dc, g_Hits, x, y, L"Show in browser", 0xE838, k_Hit_Show, 0, g_TreeHot == k_Hit_Show, g_Tree != NULL) + S(16);
  UString status;
  if (!g_Tree)
  {
    if (g_Scan)
    {
      EnterCriticalSection(&g_Scan->CS);
      const UInt64 size = g_Scan->Size, num = g_Scan->NumFiles;
      LeaveCriticalSection(&g_Scan->CS);
      const int cy = p.rc.bottom / 2;
      UString s (L"Scanning ");
      s += g_Scan->Root;
      Text(dc, g_FontBold, k_Clr_Text, MakeRect(0, cy - S(30), p.rc.right, S(28)), s, DT_CENTER | DT_VCENTER | DT_PATH_ELLIPSIS);
      s = FormatSize(size);
      s += L" in ";
      s.Add_UInt64(num);
      s += L" files";
      Text(dc, g_Font, k_Clr_TextDim, MakeRect(0, cy, p.rc.right, S(28)), s, DT_CENTER | DT_VCENTER);
    }
    return;
  }

  const CNode &cur = g_Tree->Nodes[g_Cur];
  Text(dc, g_FontBold, k_Clr_Text, MakeRect(x, y, p.rc.right - x - S(12), S(32)), g_Tree->GetPath(g_Cur), DT_LEFT | DT_VCENTER | DT_PATH_ELLIPSIS);

  FillR(dc, list, k_Clr_Content);
  const int step = S(k_Row_H);
  g_TreeScroll.Set(list, (int)g_Items.Size() * step + S(8));
  {
    const int saved = SaveDC(dc);
    IntersectClipRect(dc, list.left, list.top, list.right, list.bottom);
    const UInt64 maxSize = g_Items.IsEmpty() ? 0 : g_Tree->Nodes[g_Items[0]].Size;
    for (unsigned i = (unsigned)(g_TreeScroll.Pos / step); i < g_Items.Size(); i++)
    {
      const RECT r = MakeRect(list.left + S(6), list.top + S(4) + (int)i * step - g_TreeScroll.Pos, list.right - list.left - S(20), step - S(2));
      if (r.top >= list.bottom)
        break;
      const UInt32 node = g_Items[i];
      const CNode &n = g_Tree->Nodes[node];
      const bool sel = (node == g_Sel), hot = (node == g_HotNode);
      if (sel || hot)
        RoundR(dc, r, S(6), sel ? k_Clr_Active : k_Clr_Hover, sel ? k_Clr_Accent : k_Clr_Hover);
      if (maxSize != 0)
      {
        const int w = (int)((double)(r.right - r.left - S(12)) * (double)n.Size / (double)maxSize);
        if (w > 0)
          FillR(dc, MakeRect(r.left + S(6), r.bottom - S(4), w, S(2)), n.Kind == k_Kind_Dir ? k_Clr_Accent : k_Clr_Disabled);
      }
      Glyph(dc, MakeRect(r.left + S(4), r.top, S(24), r.bottom - r.top), n.Kind == k_Kind_Dir ? (wchar_t)0xE8B7 : n.Kind == k_Kind_File ? (wchar_t)0xE7C3 : (wchar_t)0xE8A9,
          n.Kind == k_Kind_Dir ? k_Clr_Accent : k_Clr_TextDim, g_FontIconSmall);
      const int wSize = S(74), wPerc = S(48);
      Text(dc, g_Font, k_Clr_Text, MakeRect(r.left + S(32), r.top, r.right - r.left - S(40) - wSize - wPerc, r.bottom - r.top), g_Tree->GetName(node), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
      wchar_t s[32];
      swprintf_s(s, L"%.1f%%", cur.Size ? 100.0 * (double)n.Size / (double)cur.Size : 0.0);
      Text(dc, g_FontSmall, k_Clr_TextDim, MakeRect(r.right - wSize - wPerc - S(6), r.top, wPerc, r.bottom - r.top), s, DT_RIGHT | DT_VCENTER);
      Text(dc, g_Font, k_Clr_Text, MakeRect(r.right - wSize - S(4), r.top, wSize, r.bottom - r.top), FormatSize(n.Size), DT_RIGHT | DT_VCENTER);
      RECT rh;
      if (IntersectRect(&rh, &r, &list))
        Hit_Add(g_Hits, rh, k_Hit_Item, (int)node);
    }
    g_TreeScroll.Draw(dc);
    RestoreDC(dc, saved);
  }

  const int mw = map.right - map.left, mh = map.bottom - map.top;
  if (mw > 0 && mh > 0)
  {
    const HDC mdc = CreateCompatibleDC(dc);
    if (!g_MapBmp || g_MapW != mw || g_MapH != mh || g_MapNode != g_Cur)
    {
      Map_Free();
      g_MapBmp = CreateCompatibleBitmap(p.Screen, mw, mh);
      g_MapW = mw;
      g_MapH = mh;
      g_MapNode = g_Cur;
      const HGDIOBJ old = SelectObject(mdc, g_MapBmp);
      const RECT r = { 0, 0, mw, mh };
      FillR(mdc, r, k_Clr_Content);
      g_Tiles.Clear();
      Map_Layout(mdc, g_Cur, r, 0);
      SelectObject(mdc, old);
    }
    const HGDIOBJ old = SelectObject(mdc, g_MapBmp);
    BitBlt(dc, map.left, map.top, mw, mh, mdc, 0, 0, SRCCOPY);
    p.AddSolid(map);
    SelectObject(mdc, old);
    DeleteDC(mdc);
    FOR_VECTOR (i, g_Tiles)
    {
      const UInt32 node = (UInt32)g_Tiles[i].Index;
      if (node != g_HotNode && node != g_Sel)
        continue;
      RECT r = g_Tiles[i].r;
      OffsetRect(&r, map.left, map.top);
      const HBRUSH br = CreateSolidBrush(node == g_HotNode ? RGB(255, 255, 255) : k_Clr_Accent);
      FrameRect(dc, &r, br);
      InflateRect(&r, -1, -1);
      FrameRect(dc, &r, br);
      DeleteObject(br);
    }
  }
  const UInt32 node = g_HotNode != k_None ? g_HotNode : g_Sel != k_None ? g_Sel : g_Cur;
  const CNode &n = g_Tree->Nodes[node];
  status = FormatSize(n.Size);
  status += L"  \x00B7  ";
  status.Add_UInt32(n.NumFiles);
  status += n.NumFiles == 1 ? L" file  \x00B7  " : L" files  \x00B7  ";
  status += g_Tree->GetPath(node);
  if (node == g_Cur && g_Tree->NumErrors != 0)
  {
    status += L"  \x00B7  ";
    status.Add_UInt64(g_Tree->NumErrors);
    status += L" folders could not be read";
  }
  Text(dc, g_FontSmall, k_Clr_Text, MakeRect(S(14), list.bottom, p.rc.right - S(28), S(k_Bottom_H)), status, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
}

static UInt32 NodeAt(POINT pt)
{
  if (!g_Tree)
    return k_None;
  int kind, index;
  if (FindHit(g_Hits, pt, kind, index) && kind == k_Hit_Item)
    return (UInt32)index;
  RECT rc, list, map;
  GetClientRect(g_TreeWnd, &rc);
  Tree_GetRects(rc, list, map);
  if (!PtInRect(&map, pt))
    return k_None;
  pt.x -= map.left;
  pt.y -= map.top;
  for (unsigned i = g_Tiles.Size(); i != 0;)
    if (PtInRect(&g_Tiles[--i].r, pt))
      return (UInt32)g_Tiles[i].Index;
  return k_None;
}

static bool IsSplitter(HWND hwnd, int x, int y)
{
  RECT rc, list, map;
  GetClientRect(hwnd, &rc);
  Tree_GetRects(rc, list, map);
  return g_Tree && y >= list.top && y < list.bottom && x >= list.right - S(1) && x <= map.left;
}

static LRESULT CALLBACK Tree_WndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
  const POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
  int kind, index;
  switch (message)
  {
    case k_Msg_TreeDone:
    {
      CScan *scan = (CScan *)lParam;
      if (scan->Id != g_ScanId)
      {
        delete scan;
        return 0;
      }
      KillTimer(hwnd, 1);
      g_Scan = NULL;
      g_Tree = scan;
      g_Cur = 0;
      Tree_Open(0);
      return 0;
    }
    case WM_TIMER: InvalidateRect(hwnd, NULL, FALSE); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: Tree_Paint(hwnd); return 0;
    case WM_SIZE: InvalidateRect(hwnd, NULL, FALSE); return 0;
    case WM_CLOSE:
      InterlockedIncrement(&g_ScanId);
      g_Scan = NULL;
      KillTimer(hwnd, 1);
      Tree_Clear();
      ShowWindow(hwnd, SW_HIDE);
      return 0;
    case WM_GETMINMAXINFO:
      ((MINMAXINFO *)lParam)->ptMinTrackSize.x = S(760);
      ((MINMAXINFO *)lParam)->ptMinTrackSize.y = S(440);
      return 0;
    case WM_MOUSEWHEEL:
      g_TreeScroll.Wheel(GET_WHEEL_DELTA_WPARAM(wParam));
      InvalidateRect(hwnd, NULL, FALSE);
      return 0;
    case WM_SETCURSOR:
    {
      POINT c;
      GetCursorPos(&c);
      ScreenToClient(hwnd, &c);
      if (LOWORD(lParam) == HTCLIENT && IsSplitter(hwnd, c.x, c.y))
      {
        SetCursor(LoadCursor(NULL, IDC_SIZEWE));
        return TRUE;
      }
      break;
    }
    case WM_MOUSEMOVE:
    {
      if (g_Splitting)
      {
        RECT rc;
        GetClientRect(hwnd, &rc);
        int v = rc.right ? MulDiv(pt.x, 100, rc.right) : 38;
        g_ListPercent = v < 20 ? 20 : v > 75 ? 75 : v;
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
      }
      if (g_TreeScroll.Move(pt))
      {
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
      }
      FindHit(g_Hits, pt, kind, index);
      const UInt32 node = NodeAt(pt);
      if (kind != g_TreeHot || node != g_HotNode)
      {
        g_TreeHot = kind;
        g_HotNode = node;
        InvalidateRect(hwnd, NULL, FALSE);
        TRACKMOUSEEVENT t = { sizeof(t), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&t);
      }
      return 0;
    }
    case WM_MOUSELEAVE:
      g_TreeHot = 0;
      g_HotNode = k_None;
      InvalidateRect(hwnd, NULL, FALSE);
      return 0;
    case WM_LBUTTONDOWN:
      if (IsSplitter(hwnd, pt.x, pt.y))
      {
        g_Splitting = true;
        SetCapture(hwnd);
        return 0;
      }
      if (g_TreeScroll.Down(hwnd, pt))
        return 0;
      if (NodeAt(pt) != k_None)
        g_Sel = NodeAt(pt);
      InvalidateRect(hwnd, NULL, FALSE);
      return 0;
    case WM_CAPTURECHANGED:
      g_Splitting = false;
      return 0;
    case WM_LBUTTONUP:
      if (g_Splitting)
      {
        ReleaseCapture();
        return 0;
      }
      if (g_TreeScroll.Up())
        return 0;
      FindHit(g_Hits, pt, kind, index);
      if (kind == k_Hit_Up && g_Tree) Tree_Open(g_Tree->Nodes[g_Cur].Parent);
      else if (kind == k_Hit_Drives) Drives_Menu();
      else if (kind == k_Hit_Rescan && g_Tree) { const UString path = g_Tree->Root; Scan_Begin(path); }
      else if (kind == k_Hit_Show && g_Tree) Tree_ShowInBrowser(g_Cur);
      return 0;
    case WM_LBUTTONDBLCLK:
    {
      UInt32 node = NodeAt(pt);
      if (node == k_None)
        return 0;
      FindHit(g_Hits, pt, kind, index);
      if (kind != k_Hit_Item) // one level down in the map
        while (node != 0 && g_Tree->Nodes[node].Parent != g_Cur)
          node = g_Tree->Nodes[node].Parent;
      if (g_Tree->Nodes[node].Kind == k_Kind_Dir)
        Tree_Open(node);
      else
        Tree_ShowInBrowser(node);
      return 0;
    }
    case WM_RBUTTONUP:
    {
      const UInt32 node = NodeAt(pt);
      if (node == k_None)
        return 0;
      g_Sel = node;
      InvalidateRect(hwnd, NULL, FALSE);
      POINT ps = pt;
      ClientToScreen(hwnd, &ps);
      Tree_Menu(node, ps);
      return 0;
    }
    case WM_KEYDOWN:
      if (wParam == VK_ESCAPE)
        PostMessageW(hwnd, WM_CLOSE, 0, 0);
      else if (!g_Tree)
        return 0;
      else if (wParam == VK_BACK && g_Cur != 0)
        Tree_Open(g_Tree->Nodes[g_Cur].Parent);
      else if (wParam == VK_F5)
      {
        const UString path = g_Tree->Root;
        Scan_Begin(path);
      }
      else if ((wParam == VK_DOWN || wParam == VK_UP) && !g_Items.IsEmpty())
      {
        int i = -1;
        FOR_VECTOR (k, g_Items)
          if (g_Items[k] == g_Sel)
            i = (int)k;
        i += (wParam == VK_DOWN) ? 1 : -1;
        if (i < 0) i = 0;
        if (i >= (int)g_Items.Size()) i = (int)g_Items.Size() - 1;
        g_Sel = g_Items[(unsigned)i];
        const int y = i * S(k_Row_H);
        if (y < g_TreeScroll.Pos) g_TreeScroll.Pos = y;
        if (y + S(k_Row_H + 8) > g_TreeScroll.Pos + g_TreeScroll.View()) g_TreeScroll.Pos = y + S(k_Row_H + 8) - g_TreeScroll.View();
        InvalidateRect(hwnd, NULL, FALSE);
      }
      else if (wParam == VK_RETURN && g_Sel != k_None)
        Tree_Open(g_Sel);
      else if (wParam == VK_DELETE && g_Sel != k_None)
        Tree_Delete(g_Sel);
      return 0;
  }
  return DefWindowProcW(hwnd, message, wParam, lParam);
}

void Tree_Show(const UString &pathSpec)
{
  UString path = pathSpec;
  if (path.IsEmpty())
  {
    wchar_t s[MAX_PATH];
    const UINT len = GetWindowsDirectoryW(s, MAX_PATH);
    path = (len > 3 && len < MAX_PATH) ? s : L"C:\\";
    path.DeleteFrom(3);
  }
  if (!g_TreeWnd)
    g_TreeWnd = Win_Create(BLUNT_APP_NAME L"::Tree", Tree_WndProc, L"BluntTree", 1100, 680);
  if (!g_TreeWnd)
    return;
  Scan_Begin(path);
  Win_Show(g_TreeWnd);
  SetFocus(g_TreeWnd);
}

}
