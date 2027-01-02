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

static const int k_Top_H = 108;
static const int k_Bottom_H = 60;
static const int k_Row_H = 46;
static const unsigned k_NumBiggest = 200;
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
static bool g_BiggestMode; // the list of biggest files in current folder and its subfolders
static int g_ListPercent = 38;
static bool g_Splitting;
static HBITMAP g_MapBmp;
static int g_MapW, g_MapH;
static UInt32 g_MapNode = k_None;

enum { k_Hit_None, k_Hit_Up, k_Hit_Drives, k_Hit_Rescan, k_Hit_Item, k_Hit_Folders, k_Hit_Biggest, k_Hit_Open, k_Hit_Show, k_Hit_Delete };


// ---------- scan ----------

// 1234567 -> 1,234,567
static void AddNumber(UString &s, UInt64 v)
{
  wchar_t temp[32];
  unsigned i = Z7_ARRAY_SIZE(temp) - 1, digits = 0;
  temp[i] = 0;
  do
  {
    if (digits != 0 && digits % 3 == 0)
      temp[--i] = L',';
    temp[--i] = (wchar_t)(L'0' + (unsigned)(v % 10));
    v /= 10;
    digits++;
  }
  while (v != 0);
  s += &temp[i];
}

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
    UString s;
    AddNumber(s, numSmall);
    s += L" smaller files";
    scan.AddNode(node, numSmall == 1 ? L"1 smaller file" : s.Ptr(), smallSize, k_Kind_Small, numSmall);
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

struct CFileKind
{
  const char *Exts;
  const wchar_t *Name;   // for one file
  const wchar_t *Legend;
  wchar_t Glyph;
  COLORREF Color;
};

static const CFileKind k_Kinds[] =
{
  { "", L"Folder", L"Folders", 0xEC50, RGB(70, 105, 150) },
  { " mp4 mkv avi mov wmv webm flv m4v mpg ts ", L"Video", L"Videos", 0xE714, RGB(170, 80, 190) },
  { " mp3 flac wav ogg m4a aac wma wem bnk ", L"Music", L"Music", 0xE8D6, RGB(210, 95, 145) },
  { " jpg jpeg png gif webp bmp psd heic tif dds tga ", L"Picture", L"Pictures", 0xE91B, RGB(70, 150, 90) },
  { " bzip 7z zip rar tar gz bz2 xz zst cab iso img vhd vhdx vmdk pak rpf ", L"Archive", L"Archives", 0xE7B8, RGB(200, 125, 45) },
  { " exe dll sys msi lib pdb obj so node elf ", L"Program", L"Programs", 0xECAA, RGB(50, 145, 190) },
  { " pdf doc docx xls xlsx ppt pptx txt log csv json xml db sqlite ", L"Document", L"Documents", 0xE8A5, RGB(165, 150, 55) },
  { "", L"File", L"Other files", 0xE7C3, RGB(95, 102, 115) }
};
static const unsigned k_NumKinds = Z7_ARRAY_SIZE(k_Kinds);

static unsigned GetKind(UInt32 node)
{
  const UInt32 kind = g_Tree->Nodes[node].Kind;
  if (kind == k_Kind_Dir)
    return 0;
  if (kind == k_Kind_File)
  {
    const wchar_t *dot = wcsrchr(g_Tree->GetName(node), L'.');
    if (dot && wcslen(dot) < 12)
    {
      AString ext (" ");
      for (dot++; *dot; dot++)
        ext += (char)(*dot < 127 ? MyCharLower_Ascii((char)*dot) : '?');
      ext += ' ';
      for (unsigned i = 1; i + 1 < k_NumKinds; i++)
        if (strstr(k_Kinds[i].Exts, ext))
          return i;
    }
  }
  return k_NumKinds - 1;
}

static UString GetPercents(UInt64 size, UInt64 total)
{
  const unsigned v = total ? (unsigned)((double)size * 100 / (double)total + 0.5) : 0;
  if (v == 0)
    return UString(L"under 1%");
  UString s;
  s.Add_UInt32(v);
  s += L'%';
  return s;
}

struct CTile
{
  UInt32 Node; // k_None : group of small items
  UInt64 Size;
};

static void Map_Tile(HDC dc, const CTile &tile, const RECT &rSpec, unsigned numSmall)
{
  const RECT r = { rSpec.left + 1, rSpec.top + 1, rSpec.right - 1, rSpec.bottom - 1 };
  const int w = r.right - r.left, h = r.bottom - r.top;
  if (w <= 0 || h <= 0)
    return;
  const bool group = (tile.Node == k_None);
  const unsigned kind = group ? k_NumKinds - 1 : GetKind(tile.Node);
  const COLORREF color = group ? RGB(62, 66, 74) : k_Kinds[kind].Color;
  RoundR(dc, r, S(8), color, Shade(color, 85));
  if (!group)
    Hit_Add(g_Tiles, rSpec, 1, (int)tile.Node);
  UString name;
  if (group)
  {
    name.Add_UInt32(numSmall);
    name += L" small items";
  }
  else
    name = g_Tree->GetName(tile.Node);
  const COLORREF white = RGB(255, 255, 255);
  if (w > S(110) && h > S(84))
  {
    // icon, name and size are in the center
    const int y = r.top + (h - S(78)) / 2;
    Glyph(dc, MakeRect(r.left, y, w, S(30)), group ? (wchar_t)0xE8A9 : k_Kinds[kind].Glyph, white);
    Text(dc, g_FontBold, white, MakeRect(r.left + S(8), y + S(32), w - S(16), S(22)), name, DT_CENTER | DT_VCENTER | DT_END_ELLIPSIS);
    Text(dc, g_Font, white, MakeRect(r.left + S(8), y + S(54), w - S(16), S(22)), FormatSize(tile.Size), DT_CENTER | DT_VCENTER | DT_END_ELLIPSIS);
  }
  else if (w > S(54) && h > S(38))
  {
    const int y = r.top + (h - S(36)) / 2;
    Text(dc, g_FontSmall, white, MakeRect(r.left + S(5), y, w - S(10), S(18)), name, DT_CENTER | DT_VCENTER | DT_END_ELLIPSIS);
    Text(dc, g_FontSmall, white, MakeRect(r.left + S(5), y + S(18), w - S(10), S(18)), FormatSize(tile.Size), DT_CENTER | DT_VCENTER | DT_END_ELLIPSIS);
  }
  else if (w > S(54) && h > S(18))
    Text(dc, g_FontSmall, white, MakeRect(r.left + S(5), r.top, w - S(10), h), name, DT_CENTER | DT_VCENTER | DT_END_ELLIPSIS);
}

/* squarified treemap. It shows only one level, and small items are one tile.
   So all tiles are large enough for the text. */
static void Map_Layout(HDC dc, RECT r)
{
  CRecordVector<CTile> v;
  UInt64 total = 0, smallSum = 0;
  unsigned numSmall = 0;
  FOR_VECTOR (i, g_Items)
    total += g_Tree->Nodes[g_Items[i]].Size;
  const UInt64 minSize = total / 100;
  FOR_VECTOR (i, g_Items)
  {
    CTile tile;
    tile.Node = g_Items[i];
    tile.Size = g_Tree->Nodes[tile.Node].Size;
    if (tile.Size == 0)
      continue;
    if (i >= 24 || tile.Size < minSize)
    {
      if (g_BiggestMode) // only the biggest files are in the map
      {
        total -= tile.Size;
        continue;
      }
      smallSum += tile.Size;
      numSmall++;
    }
    else
      v.Add(tile);
  }
  if (smallSum != 0)
  {
    CTile group;
    group.Node = k_None;
    group.Size = smallSum;
    if (smallSum < total / 60)
    {
      group.Size = total / 60; // it must be visible. The text shows the exact size in the list
      total += group.Size - smallSum;
    }
    unsigned pos = v.Size();
    while (pos > 0 && v[pos - 1].Size < group.Size)
      pos--;
    v.Insert(pos, group);
  }
  double rest = (double)total;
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
      const double a = (double)v[i + num].Size * scale;
      const double sum2 = sum + a;
      const double k = side * side / (sum2 * sum2);
      const double r1 = (double)v[i].Size * scale * k, r2 = 1 / (a * k);
      const double worst = r1 > r2 ? r1 : r2;
      if (worst > best)
        break;
      best = worst;
      sum = sum2;
      num++;
    }
    int thick = (int)(sum / side + 0.5);
    const int thickMax = (w < h) ? (int)h : (int)w;
    if (i + num == v.Size() || thick > thickMax)
      thick = thickMax;
    double pos = 0;
    for (unsigned k = 0; k < num; k++)
    {
      const CTile &tile = v[i + k];
      const double a = (double)tile.Size * scale;
      const int p1 = (int)(pos / sum * side + 0.5), p2 = (int)((pos + a) / sum * side + 0.5);
      pos += a;
      rest -= (double)tile.Size;
      RECT q;
      if (w < h)
      {
        q.left = r.left + p1; q.right = r.left + p2; q.top = r.top; q.bottom = r.top + thick;
      }
      else
      {
        q.top = r.top + p1; q.bottom = r.top + p2; q.left = r.left; q.right = r.left + thick;
      }
      CTile show = tile;
      if (tile.Node == k_None)
        show.Size = smallSum;
      Map_Tile(dc, show, q, numSmall);
    }
    if (w < h) r.top += thick; else r.left += thick;
    i += num;
  }
}


// ---------- commands ----------

static void GetBiggest(UInt32 root, CRecordVector<UInt32> &v)
{
  v.Clear();
  CRecordVector<UInt32> stack;
  stack.Add(root);
  while (!stack.IsEmpty())
  {
    const UInt32 dir = stack.Back();
    stack.DeleteBack();
    for (UInt32 i = g_Tree->Nodes[dir].First; i != k_None; i = g_Tree->Nodes[i].Next)
    {
      const UInt32 kind = g_Tree->Nodes[i].Kind;
      if (kind == k_Kind_Dir)
        stack.Add(i);
      else if (kind == k_Kind_File)
        v.Add(i);
    }
  }
  v.Sort(CompareNodes, g_Tree);
  if (v.Size() > k_NumBiggest)
    v.DeleteFrom(k_NumBiggest);
}

static void Tree_Open(UInt32 node)
{
  if (!g_Tree || node == k_None || g_Tree->Nodes[node].Kind != k_Kind_Dir)
    return;
  const UInt32 prev = g_Cur;
  g_Cur = node;
  if (g_BiggestMode)
    GetBiggest(node, g_Items);
  else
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
  {
    wchar_t win[MAX_PATH + 2];
    const UINT len = GetWindowsDirectoryW(win, MAX_PATH);
    if (len != 0 && len < MAX_PATH && UString(path + L'\\').IsPrefixedBy_NoCase(UString(win) + L'\\'))
    {
      Msg(g_TreeWnd, L"Windows needs this to work, so it can not be deleted here.", MB_ICONINFORMATION);
      return;
    }
  }
  UString m (L"Move to the Recycle Bin?\n\n");
  m += path;
  m += L"\n";
  m += FormatSize(tree->Nodes[node].Size);
  if (path.Find(L":\\Program") == 1)
    m += L"\n\nA program may need this. It's better to uninstall the program in Windows Settings > Apps.";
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

static int PaintTab(HDC dc, int x, int y, const wchar_t *text, int kind, bool sel)
{
  const int w = TextWidth(dc, g_Font, text) + S(28);
  const RECT r = MakeRect(x, y, w, S(32));
  const bool hot = (g_TreeHot == kind);
  if (sel || hot)
    RoundR(dc, r, S(8), sel ? k_Clr_Active : k_Clr_Hover, sel ? k_Clr_Accent : k_Clr_Hover);
  Text(dc, g_Font, sel ? k_Clr_Text : k_Clr_TextDim, r, text, DT_CENTER | DT_VCENTER);
  Hit_Add(g_Hits, r, kind);
  return x + w + S(6);
}

static UString GetNumFilesText(UInt32 num)
{
  UString s;
  AddNumber(s, num);
  s += (num == 1) ? L" file" : L" files";
  return s;
}

static void PaintRow(HDC dc, UInt32 node, const RECT &r, UInt64 maxSize, UInt64 total)
{
  const CNode &n = g_Tree->Nodes[node];
  const bool sel = (node == g_Sel), hot = (node == g_HotNode);
  if (sel || hot)
    RoundR(dc, r, S(8), sel ? k_Clr_Active : k_Clr_Hover, sel ? k_Clr_Accent : k_Clr_Hover);
  const unsigned kind = GetKind(node);
  const COLORREF color = k_Kinds[kind].Color;
  const RECT ri = MakeRect(r.left + S(8), r.top + S(7), S(30), S(30));
  RoundR(dc, ri, S(8), color, color);
  Glyph(dc, ri, n.Kind == k_Kind_Small ? (wchar_t)0xE8A9 : k_Kinds[kind].Glyph, RGB(255, 255, 255), g_FontIconSmall);
  const int x = ri.right + S(10), wSize = S(76);
  const int w = r.right - S(10) - x;
  Text(dc, g_Font, k_Clr_Text, MakeRect(x, r.top + S(4), w - wSize - S(6), S(20)), g_Tree->GetName(node), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
  Text(dc, g_FontBold, k_Clr_Text, MakeRect(x + w - wSize, r.top + S(4), wSize, S(20)), FormatSize(n.Size), DT_RIGHT | DT_VCENTER);
  const int wBar = w - wSize - S(6);
  const RECT bar = MakeRect(x, r.top + S(30), wBar, S(5));
  FillR(dc, bar, k_Clr_Active);
  if (maxSize != 0 && wBar > 0)
  {
    int v = (int)((double)wBar * (double)n.Size / (double)maxSize);
    if (v < S(2) && n.Size != 0)
      v = S(2);
    FillR(dc, MakeRect(x, bar.top, v, S(5)), k_Clr_Accent);
  }
  Text(dc, g_FontSmall, k_Clr_TextDim, MakeRect(x + w - wSize, r.top + S(23), wSize, S(18)), GetPercents(n.Size, total), DT_RIGHT | DT_VCENTER);
}

static void Tree_Paint(HWND hwnd)
{
  CPaintBuf p(hwnd);
  const HDC dc = p.dc;
  g_Hits.Clear();
  FillR(dc, p.rc, k_Clr_Window);
  RECT list, map;
  Tree_GetRects(p.rc, list, map);

  const int y = S(12);
  const int xr = p.rc.right - S(222);
  {
    const int x2 = DrawButton(dc, g_Hits, xr, y, L"Choose drive", 0xEDA2, k_Hit_Drives, 0, g_TreeHot == k_Hit_Drives) + S(8);
    DrawButton(dc, g_Hits, x2, y, L"Rescan", 0xE72C, k_Hit_Rescan, 0, g_TreeHot == k_Hit_Rescan, g_Tree != NULL);
  }
  if (!g_Tree)
  {
    if (g_Scan)
    {
      EnterCriticalSection(&g_Scan->CS);
      const UInt64 size = g_Scan->Size, num = g_Scan->NumFiles;
      LeaveCriticalSection(&g_Scan->CS);
      const int cy = p.rc.bottom / 2;
      UString s (L"Looking at ");
      s += g_Scan->Root;
      Text(dc, g_FontTitle, k_Clr_Text, MakeRect(S(20), cy - S(40), p.rc.right - S(40), S(36)), s, DT_CENTER | DT_VCENTER | DT_PATH_ELLIPSIS);
      s = L"Found ";
      s += FormatSize(size);
      s += L" in ";
      AddNumber(s, num);
      s += L" files so far";
      Text(dc, g_Font, k_Clr_TextDim, MakeRect(0, cy, p.rc.right, S(28)), s, DT_CENTER | DT_VCENTER);
    }
    return;
  }

  // ---------- title ----------
  const CNode &cur = g_Tree->Nodes[g_Cur];
  int x = S(12);
  if (g_Cur != 0)
    x = DrawButton(dc, g_Hits, x, y, L"Back", 0xE72B, k_Hit_Up, 0, g_TreeHot == k_Hit_Up) + S(12);
  {
    UString s = (g_Cur == 0) ? GetLeafName(g_Tree->Root) : UString(g_Tree->GetName(g_Cur));
    s += L" uses ";
    s += FormatSize(cur.Size);
    Text(dc, g_FontTitle, k_Clr_Text, MakeRect(x, S(6), xr - x - S(12), S(28)), s, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
    s = GetNumFilesText(cur.NumFiles);
    s += L" in ";
    s += g_Tree->GetPath(g_Cur);
    if (g_Tree->NumErrors != 0)
    {
      s += L"  \x00B7  ";
      AddNumber(s, g_Tree->NumErrors);
      s += L" folders could not be read";
    }
    Text(dc, g_FontSmall, k_Clr_TextDim, MakeRect(x, S(34), xr - x - S(12), S(18)), s, DT_LEFT | DT_VCENTER | DT_PATH_ELLIPSIS);
  }

  // ---------- tabs and legend ----------
  const int y2 = S(66);
  x = PaintTab(dc, S(12), y2, L"Folders and files", k_Hit_Folders, !g_BiggestMode);
  x = PaintTab(dc, x, y2, L"Biggest files", k_Hit_Biggest, g_BiggestMode);
  {
    bool used[k_NumKinds];
    for (unsigned i = 0; i < k_NumKinds; i++)
      used[i] = false;
    FOR_VECTOR (i, g_Items)
      if (g_Tree->Nodes[g_Items[i]].Kind != k_Kind_Small)
        used[GetKind(g_Items[i])] = true;
    int lx = map.left > x + S(10) ? map.left : x + S(10);
    for (unsigned i = 0; i < k_NumKinds; i++)
    {
      if (!used[i])
        continue;
      const int w = TextWidth(dc, g_FontSmall, k_Kinds[i].Legend);
      if (lx + w + S(18) > p.rc.right - S(8))
        break;
      const RECT rd = MakeRect(lx, y2 + S(11), S(11), S(11));
      RoundR(dc, rd, S(4), k_Kinds[i].Color, k_Kinds[i].Color);
      p.AddSolid(rd, S(4));
      Text(dc, g_FontSmall, k_Clr_Text, MakeRect(lx + S(16), y2, w + S(2), S(32)), k_Kinds[i].Legend, DT_LEFT | DT_VCENTER);
      lx += w + S(32);
    }
  }

  // ---------- list ----------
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
      PaintRow(dc, g_Items[i], r, maxSize, cur.Size);
      RECT rh;
      if (IntersectRect(&rh, &r, &list))
        Hit_Add(g_Hits, rh, k_Hit_Item, (int)g_Items[i]);
    }
    g_TreeScroll.Draw(dc);
    RestoreDC(dc, saved);
  }

  // ---------- map ----------
  const int mw = map.right - map.left, mh = map.bottom - map.top;
  if (g_Items.IsEmpty() || cur.Size == 0)
  {
    g_Tiles.Clear();
    Text(dc, g_Font, k_Clr_TextDim, map, g_BiggestMode ? L"There are no files of 1 MB or larger here" : L"This folder is empty", DT_CENTER | DT_VCENTER);
  }
  else if (mw > 0 && mh > 0)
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
      Map_Layout(mdc, r);
      SelectObject(mdc, old);
    }
    const HGDIOBJ old = SelectObject(mdc, g_MapBmp);
    BitBlt(dc, map.left, map.top, mw, mh, mdc, 0, 0, SRCCOPY);
    SelectObject(mdc, old);
    DeleteDC(mdc);
    p.AddSolid(map);
    FOR_VECTOR (i, g_Tiles)
    {
      const UInt32 node = (UInt32)g_Tiles[i].Index;
      if (node != g_HotNode && node != g_Sel)
        continue;
      RECT r = g_Tiles[i].r;
      OffsetRect(&r, map.left, map.top);
      const HBRUSH br = CreateSolidBrush(node == g_Sel ? k_Clr_Accent : RGB(255, 255, 255));
      for (int k = 0; k < S(2); k++)
      {
        FrameRect(dc, &r, br);
        InflateRect(&r, -1, -1);
      }
      DeleteObject(br);
    }
  }

  // ---------- selected item ----------
  const int yb = list.bottom;
  if (g_Sel == k_None)
  {
    Text(dc, g_Font, k_Clr_TextDim, MakeRect(S(16), yb, p.rc.right - S(32), S(k_Bottom_H)),
        g_BiggestMode ? L"Click a file to show or delete it." : L"Click an item to show or delete it. Double-click a folder to look inside.",
        DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
    return;
  }
  const CNode &n = g_Tree->Nodes[g_Sel];
  const int by = yb + S(14);
  int bx = p.rc.right - S(n.Kind == k_Kind_Dir ? 414 : n.Kind == k_Kind_File ? 290 : 186);
  const int textRight = bx - S(16);
  if (n.Kind == k_Kind_Dir)
    bx = DrawButton(dc, g_Hits, bx, by, L"Look inside", 0xEC50, k_Hit_Open, 0, g_TreeHot == k_Hit_Open, true, true) + S(8);
  bx = DrawButton(dc, g_Hits, bx, by, L"Show in browser", 0xE838, k_Hit_Show, 0, g_TreeHot == k_Hit_Show) + S(8);
  if (n.Kind != k_Kind_Small)
    DrawButton(dc, g_Hits, bx, by, L"Delete", 0xE74D, k_Hit_Delete, 0, g_TreeHot == k_Hit_Delete);
  UString s (g_Tree->GetName(g_Sel));
  s += L"  \x00B7  ";
  s += FormatSize(n.Size);
  Text(dc, g_FontBold, k_Clr_Text, MakeRect(S(16), yb + S(10), textRight - S(16), S(22)), s, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
  if (n.Kind == k_Kind_Small)
    s = L"Files smaller than 1 MB in this folder";
  else
  {
    s = k_Kinds[GetKind(g_Sel)].Name;
    if (n.Kind == k_Kind_Dir)
    {
      s += L" with ";
      s += GetNumFilesText(n.NumFiles);
    }
    s += L"  \x00B7  ";
    s += g_Tree->GetPath(g_Sel);
  }
  Text(dc, g_FontSmall, k_Clr_TextDim, MakeRect(S(16), yb + S(31), textRight - S(16), S(18)), s, DT_LEFT | DT_VCENTER | DT_PATH_ELLIPSIS);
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
      else if ((kind == k_Hit_Folders || kind == k_Hit_Biggest) && g_Tree)
      {
        g_BiggestMode = (kind == k_Hit_Biggest);
        Tree_Open(g_Cur);
      }
      else if (g_Tree && g_Sel != k_None)
      {
        if (kind == k_Hit_Open) Tree_Open(g_Sel);
        else if (kind == k_Hit_Show) Tree_ShowInBrowser(g_Sel);
        else if (kind == k_Hit_Delete) Tree_Delete(g_Sel);
      }
      return 0;
    case WM_LBUTTONDBLCLK:
    {
      const UInt32 node = NodeAt(pt);
      if (node == k_None)
        return 0;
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
