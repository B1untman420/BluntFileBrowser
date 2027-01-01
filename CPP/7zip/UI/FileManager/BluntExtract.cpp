// BluntExtract.cpp
// BluntFileBrowser: list of files of current extraction

#include "StdAfx.h"

#ifdef _MSC_VER
#pragma warning(disable : 5220 4365 4514 4571 4625 4626 4710 4711 4820 5026 5027 5039 5045 4061 4062 4191 4774 4668 4355)
#endif

#include <windowsx.h>
#include <CommCtrl.h>

#include "../../../Windows/Synchronization.h"

#include "BluntExtract.h"
#include "ProgressDialog2Res.h"

#include "BluntDark.h"

using namespace NWindows;

extern HINSTANCE g_hInstance;

namespace NBluntList {

enum
{
  k_State_Waiting,
  k_State_Active,
  k_State_Done,
  k_State_Skipped,
  k_State_Failed
};

struct CItem
{
  UString Path;
  UInt64 Size;
  Byte State;
  bool Skip; // the user wants to skip that item
  int Node;  // index in g_Nodes
};

/* The tree of folders and files. The nodes are stored in order of displaying:
   [index + 1, End) : all items of folder. */
struct CNode
{
  UString Name;
  int Parent;
  int Item;       // index in g_Items, or -1 for folder
  unsigned Level;
  unsigned End;
  bool Expanded;
  // counters of files in folder:
  unsigned NumFiles;
  unsigned NumSkip;     // files that will not be extracted
  unsigned NumFinished; // done, failed or skipped
  unsigned NumFailed;
  UInt64 Size;
};

static NSynchronization::CCriticalSection g_CS;

// these variables are protected with g_CS:
static CObjectVector<CItem> g_Items;  // only files
static CRecordVector<int> g_Map;      // index in current archive -> index in g_Items
static CObjectVector<CNode> g_Nodes;
static unsigned g_Nodes_Version = 0;  // it's changed after rebuilding of g_Nodes
static int g_Active = -1;
static unsigned g_NumSkipRequests = 0; // number of items with (Skip == true)
static unsigned g_Counts[5];
static unsigned g_NumSkipWaiting = 0;  // number of waiting items with (Skip == true)
static UInt64 g_WaitSize = 0;          // size of waiting items that will be extracted

static inline bool IsFinished(Byte state) { return state >= k_State_Done; }

static void SetState(unsigned i, Byte state)
{
  CItem &item = g_Items[i];
  const unsigned fin = (IsFinished(state) && !IsFinished(item.State)) ? 1 : 0;
  const unsigned fail = (state == k_State_Failed) ? 1 : 0;
  // the existing file that was not overwritten also is skipped
  const unsigned skip = (state == k_State_Skipped && !item.Skip) ? 1 : 0;
  if (fin + fail + skip != 0)
    for (int n = item.Node; n >= 0; n = g_Nodes[(unsigned)n].Parent)
    {
      CNode &node = g_Nodes[(unsigned)n];
      node.NumFinished += fin;
      node.NumFailed += fail;
      node.NumSkip += skip;
    }
  if (item.State == k_State_Waiting)
  {
    if (item.Skip)
      g_NumSkipWaiting--;
    else
      g_WaitSize -= item.Size;
  }
  g_Counts[item.State]--;
  g_Counts[state]++;
  item.State = state;
}

static int FindItem(UInt32 index)
{
  return index < g_Map.Size() ? g_Map[index] : -1;
}

void Reset()
{
  NSynchronization::CCriticalSectionLock lock(g_CS);
  g_Items.Clear();
  g_Nodes.Clear();
  g_Nodes_Version++;
  g_Map.Clear();
  g_Active = -1;
  g_NumSkipRequests = 0;
  g_NumSkipWaiting = 0;
  g_WaitSize = 0;
  memset(g_Counts, 0, sizeof(g_Counts));
}

// it compares the names as File Explorer: folders are first
static int ComparePaths(const wchar_t *a, const wchar_t *b)
{
  for (;;)
  {
    unsigned lenA = 0, lenB = 0;
    while (a[lenA] != 0 && !IS_PATH_SEPAR(a[lenA])) lenA++;
    while (b[lenB] != 0 && !IS_PATH_SEPAR(b[lenB])) lenB++;
    const bool dirA = (a[lenA] != 0);
    const bool dirB = (b[lenB] != 0);
    if (dirA != dirB)
      return dirA ? -1 : 1;
    const unsigned minLen = lenA < lenB ? lenA : lenB;
    unsigned i;
    for (i = 0; i < minLen; i++)
      if (a[i] != b[i])
      {
        const wchar_t c1 = MyCharUpper(a[i]), c2 = MyCharUpper(b[i]);
        if (c1 != c2)
          return c1 < c2 ? -1 : 1;
      }
    if (lenA != lenB)
      return lenA < lenB ? -1 : 1;
    for (i = 0; i < lenA; i++)
      if (a[i] != b[i])
        return a[i] < b[i] ? -1 : 1;
    if (!dirA)
      return 0;
    a += lenA + 1;
    b += lenB + 1;
  }
}

static int CompareItems(const unsigned *p1, const unsigned *p2, void *)
{
  const int res = ComparePaths(g_Items[*p1].Path, g_Items[*p2].Path);
  return res != 0 ? res : MyCompare(*p1, *p2);
}

static void AddNode(const UString &name, int parent, int item, unsigned level)
{
  CNode &node = g_Nodes.AddNew();
  node.Name = name;
  node.Parent = parent;
  node.Item = item;
  node.Level = level;
  node.End = g_Nodes.Size();
  node.Expanded = false;
  node.NumFiles = node.NumSkip = node.NumFinished = node.NumFailed = 0;
  node.Size = 0;
}

static void BuildNodes()
{
  g_Nodes.Clear();
  g_Nodes_Version++;
  CUIntVector sorted;
  sorted.ClearAndReserve(g_Items.Size());
  unsigned i;
  for (i = 0; i < g_Items.Size(); i++)
    sorted.AddInReserved(i);
  sorted.Sort(CompareItems, NULL);

  CUIntVector stack; // open folders
  for (i = 0; i < sorted.Size(); i++)
  {
    CItem &item = g_Items[sorted[i]];
    const wchar_t *p = item.Path;
    unsigned level = 0;
    for (;; level++)
    {
      unsigned len = 0;
      while (p[len] != 0 && !IS_PATH_SEPAR(p[len])) len++;
      UString name;
      name.SetFrom(p, len);
      const bool isDir = (p[len] != 0);
      if (isDir && level < stack.Size() && g_Nodes[stack[level]].Name == name)
      {
        p += len + 1;
        continue;
      }
      while (stack.Size() > level)
      {
        g_Nodes[stack.Back()].End = g_Nodes.Size();
        stack.DeleteBack();
      }
      const int parent = (level == 0) ? -1 : (int)stack[level - 1];
      AddNode(name, parent, isDir ? -1 : (int)sorted[i], level);
      if (!isDir)
        break;
      stack.Add(g_Nodes.Size() - 1);
      p += len + 1;
    }
    item.Node = (int)g_Nodes.Size() - 1;
    for (int n = item.Node; n >= 0; n = g_Nodes[(unsigned)n].Parent)
    {
      CNode &node = g_Nodes[(unsigned)n];
      node.NumFiles++;
      node.Size += item.Size;
      if (item.Skip || item.State == k_State_Skipped) node.NumSkip++;
      if (IsFinished(item.State)) node.NumFinished++;
      if (item.State == k_State_Failed) node.NumFailed++;
    }
  }
  while (!stack.IsEmpty())
  {
    g_Nodes[stack.Back()].End = g_Nodes.Size();
    stack.DeleteBack();
  }

  if (g_Nodes.Size() <= 60)
    for (i = 0; i < g_Nodes.Size(); i++)
      g_Nodes[i].Expanded = true;
  else
    // we open the chain of single folders
    for (i = 0; i < g_Nodes.Size() && g_Nodes[i].Item < 0; i++)
    {
      const unsigned parentEnd = (i == 0) ? g_Nodes.Size() : g_Nodes[i - 1].End;
      if (g_Nodes[i].End != parentEnd)
        break;
      g_Nodes[i].Expanded = true;
    }
}

/* "Choose files to extract" mode: the extraction thread waits for the user */
static bool g_PickMode = false;
static volatile LONG g_Waiting = 0;

void SetPickMode(bool pick) { g_PickMode = pick; }
void Start() { InterlockedExchange(&g_Waiting, 0); }

void Begin(const CArc &arc, const UInt32 *indices, UInt32 numItems)
{
  UInt32 maxIndex = 0;
  UInt32 i;
  for (i = 0; i < numItems; i++)
    if (maxIndex < indices[i])
      maxIndex = indices[i];
  {
    NSynchronization::CCriticalSectionLock lock(g_CS);
    g_Active = -1;
    g_Map.Clear();
    if (numItems == 0)
      return;
    g_Map.ClearAndReserve(maxIndex + 1);
    for (i = 0; i <= maxIndex; i++)
      g_Map.AddInReserved(-1);
  }
  CReadArcItem readItem;
  for (i = 0; i < numItems; i++)
  {
    const UInt32 index = indices[i];
    if (arc.GetItem(index, readItem) != S_OK)
      continue;
    if (readItem.IsDir)
      continue;
    #ifdef SUPPORT_ALT_STREAMS
    if (readItem.IsAltStream)
      continue;
    #endif
    CItem item;
    item.Path = readItem.Path;
    item.Size = 0;
    item.State = k_State_Waiting;
    item.Skip = false;
    item.Node = -1;
    bool defined = false;
    if (arc.GetItem_Size(index, item.Size, defined) != S_OK || !defined)
      item.Size = 0;
    NSynchronization::CCriticalSectionLock lock(g_CS);
    g_Map[index] = (int)g_Items.Add(item);
    g_Counts[k_State_Waiting]++;
    g_WaitSize += item.Size;
  }
  bool wait;
  {
    NSynchronization::CCriticalSectionLock lock(g_CS);
    BuildNodes();
    wait = (g_PickMode && g_Items.Size() > 1);
    g_PickMode = false; // we ask only once
    if (wait)
      InterlockedExchange(&g_Waiting, 1);
  }
  while (g_Waiting != 0)
    Sleep(30);
}

/* If all files of folder are skipped, we don't create that folder.
   (path) is path of folder without path separator. */
static bool AreAllFilesSkipped(const UString &path)
{
  const wchar_t *p = path;
  unsigned i = 0, end = g_Nodes.Size();
  for (;;)
  {
    unsigned len = 0;
    while (p[len] != 0 && !IS_PATH_SEPAR(p[len])) len++;
    UString name;
    name.SetFrom(p, len);
    // folders are before files
    while (i < end && g_Nodes[i].Item < 0 && !(g_Nodes[i].Name == name))
      i = g_Nodes[i].End;
    if (i >= end || g_Nodes[i].Item >= 0)
      return false;
    p += len;
    if (*p != 0)
      p++;
    if (*p == 0)
      return g_Nodes[i].NumSkip == g_Nodes[i].NumFiles;
    end = g_Nodes[i].End;
    i++;
  }
}

bool OnItemStart(UInt32 index, bool isDir, const UString &path)
{
  NSynchronization::CCriticalSectionLock lock(g_CS);
  if (isDir)
    return g_NumSkipRequests == 0 || !AreAllFilesSkipped(path);
  const int i = FindItem(index);
  if (i < 0)
    return true;
  CItem &item = g_Items[(unsigned)i];
  if (item.State != k_State_Waiting)
    return true;
  if (item.Skip)
  {
    SetState((unsigned)i, k_State_Skipped);
    return false;
  }
  SetState((unsigned)i, k_State_Active);
  g_Active = i;
  return true;
}

void OnItemSkipped(UInt32 index)
{
  NSynchronization::CCriticalSectionLock lock(g_CS);
  const int i = FindItem(index);
  if (i >= 0 && g_Items[(unsigned)i].State == k_State_Active)
    SetState((unsigned)i, k_State_Skipped);
}

void OnItemFinish(UInt32 index, bool isOk)
{
  NSynchronization::CCriticalSectionLock lock(g_CS);
  const int i = FindItem(index);
  if (i >= 0 && g_Items[(unsigned)i].State == k_State_Active)
    SetState((unsigned)i, (Byte)(isOk ? k_State_Done : k_State_Failed));
}

void OnFileWritten(const UString &path)
{
  static HANDLE file = INVALID_HANDLE_VALUE;
  static bool wasInited = false;
  NSynchronization::CCriticalSectionLock lock(g_CS);
  if (!wasInited)
  {
    wasInited = true;
    wchar_t name[MAX_PATH + 2];
    const DWORD len = GetEnvironmentVariableW(L"BLUNT_SCAN_LIST", name, MAX_PATH);
    // BluntFileBrowser.exe has created that file already
    if (len != 0 && len < MAX_PATH)
      file = CreateFileW(name, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
  }
  if (file == INVALID_HANDLE_VALUE)
    return;
  UString s = path;
  s.Add_LF();
  DWORD written;
  WriteFile(file, s.Ptr(), s.Len() * (DWORD)sizeof(wchar_t), &written, NULL);
}

unsigned GetNumFiles()
{
  NSynchronization::CCriticalSectionLock lock(g_CS);
  return g_Items.Size();
}

unsigned GetNumSkipped()
{
  NSynchronization::CCriticalSectionLock lock(g_CS);
  return g_Counts[k_State_Skipped];
}

// under g_CS
static void SetSkip(unsigned i, bool skip)
{
  CItem &item = g_Items[i];
  if (item.State != k_State_Waiting || item.Skip == skip)
    return; // it's too late to change it
  item.Skip = skip;
  for (int n = item.Node; n >= 0; n = g_Nodes[(unsigned)n].Parent)
    if (skip)
      g_Nodes[(unsigned)n].NumSkip++;
    else
      g_Nodes[(unsigned)n].NumSkip--;
  if (skip)
  {
    g_NumSkipRequests++;
    g_NumSkipWaiting++;
    g_WaitSize -= item.Size;
  }
  else
  {
    g_NumSkipRequests--;
    g_NumSkipWaiting--;
    g_WaitSize += item.Size;
  }
}


// under g_CS
static void SetSkip_Node(unsigned n, bool skip)
{
  const unsigned end = g_Nodes[n].End;
  for (; n < end; n++)
    if (g_Nodes[n].Item >= 0)
      SetSkip((unsigned)g_Nodes[n].Item, skip);
}


// ---------- window ----------

enum { k_Id_List = 100, k_Id_All, k_Id_None, k_Id_Pause };

static const UINT_PTR k_Timer = 1;
static const DWORD k_ShowDelay = 700; // the window is not shown for fast operations

static HWND g_Wnd, g_List, g_Dialog;
static HFONT g_Font, g_FontIcon;
static CUIntVector g_Rows;  // visible nodes
static unsigned g_Rows_Version;
static int g_Dpi = 96;
static bool g_Paused;
static bool g_WasShown;    // it was shown for current operation
static bool g_Follow;      // the list is scrolled to current file
static DWORD g_StartTime;
static bool g_StartTime_Defined;
static UString g_Summary;

static inline int S(int v) { return MulDiv(v, g_Dpi, 96); }

static const COLORREF k_Clr_List = RGB(25, 25, 25);
static const COLORREF k_Clr_Sel  = RGB(62, 62, 62);
static const COLORREF k_Clr_Back = RGB(32, 32, 32);
static const COLORREF k_Clr_Text = RGB(240, 240, 240);
static const COLORREF k_Clr_Dim  = RGB(140, 140, 140);
static const COLORREF k_Clr_Ok   = RGB(108, 203, 95);
static const COLORREF k_Clr_Cur  = RGB(76, 194, 255);
static const COLORREF k_Clr_Bad  = RGB(255, 110, 100);

static void AddSize(UString &s, UInt64 v)
{
  static const wchar_t * const k_Units[] = { L" B", L" KB", L" MB", L" GB", L" TB" };
  unsigned u = 0;
  UInt64 rem = 0;
  while (v >= 1024 && u + 1 < Z7_ARRAY_SIZE(k_Units))
  {
    rem = (v & 1023) * 10 >> 10;
    v >>= 10;
    u++;
  }
  s.Add_UInt64(v);
  if (u != 0 && v < 100)
  {
    s += L".";
    s.Add_UInt64(rem);
  }
  s += k_Units[u];
}

// under g_CS
static void BuildRows()
{
  g_Rows.Clear();
  g_Rows_Version = g_Nodes_Version;
  for (unsigned i = 0; i < g_Nodes.Size();)
  {
    g_Rows.Add(i);
    const CNode &node = g_Nodes[i];
    i = (node.Item < 0 && !node.Expanded) ? node.End : i + 1;
  }
}

// it returns the row of node, or the row of closed folder that contains the node
static int FindRow(unsigned node)
{
  unsigned left = 0, right = g_Rows.Size();
  while (left != right)
  {
    const unsigned mid = (left + right) / 2;
    if (g_Rows[mid] <= node)
      left = mid + 1;
    else
      right = mid;
  }
  return (int)left - 1;
}

static void UpdateSummary()
{
  UString s;
  int active;
  unsigned num;
  {
    NSynchronization::CCriticalSectionLock lock(g_CS);
    if (g_Rows_Version != g_Nodes_Version)
      BuildRows();
    num = g_Rows.Size();
    active = (g_Active >= 0 && g_Items[(unsigned)g_Active].Node >= 0) ?
        FindRow((unsigned)g_Items[(unsigned)g_Active].Node) : -1;
    s.Add_UInt32(g_Counts[k_State_Done]);
    s += L" of ";
    s.Add_UInt32(g_Items.Size());
    s += L" done   \x00B7   ";
    s.Add_UInt32(g_Counts[k_State_Waiting] - g_NumSkipWaiting + g_Counts[k_State_Active]);
    s += L" left";
    if (g_WaitSize != 0)
    {
      s += L" (";
      AddSize(s, g_WaitSize);
      s += L")";
    }
    const unsigned numSkip = g_NumSkipWaiting + g_Counts[k_State_Skipped];
    if (numSkip != 0)
    {
      s += L"   \x00B7   ";
      s.Add_UInt32(numSkip);
      s += L" skipped";
    }
    if (g_Counts[k_State_Failed] != 0)
    {
      s += L"   \x00B7   ";
      s.Add_UInt32(g_Counts[k_State_Failed]);
      s += L" failed";
    }
  }
  if (ListView_GetItemCount(g_List) != (int)num)
    ListView_SetItemCountEx(g_List, (int)num, LVSICF_NOINVALIDATEALL | LVSICF_NOSCROLL);
  if (g_Follow && active >= 0)
    ListView_EnsureVisible(g_List, active, FALSE);
  InvalidateRect(g_List, NULL, FALSE);
  if (!(s == g_Summary))
  {
    g_Summary = s;
    RECT r;
    GetClientRect(g_Wnd, &r);
    r.bottom = S(36);
    InvalidateRect(g_Wnd, &r, TRUE);
  }
}

static void SkipAll(bool skip)
{
  {
    NSynchronization::CCriticalSectionLock lock(g_CS);
    FOR_VECTOR (i, g_Items)
      SetSkip(i, skip);
  }
  UpdateSummary();
  SetFocus(g_List);
}

static void ToggleRow(int row)
{
  const bool selected = row >= 0 && (ListView_GetItemState(g_List, row, LVIS_SELECTED) & LVIS_SELECTED) != 0;
  {
    NSynchronization::CCriticalSectionLock lock(g_CS);
    if (row < 0 || (unsigned)row >= g_Rows.Size() || g_Rows_Version != g_Nodes_Version)
      return;
    const CNode &node = g_Nodes[g_Rows[(unsigned)row]];
    const bool skip = (node.NumSkip != node.NumFiles);
    if (!selected)
      SetSkip_Node(g_Rows[(unsigned)row], skip);
    else // all selected items get same state
      for (int i = -1; (i = ListView_GetNextItem(g_List, i, LVNI_SELECTED)) >= 0;)
        if ((unsigned)i < g_Rows.Size())
          SetSkip_Node(g_Rows[(unsigned)i], skip);
  }
  UpdateSummary();
}

// (mode) : 0 - close, 1 - open, 2 - toggle
static void ExpandRow(int row, int mode)
{
  {
    NSynchronization::CCriticalSectionLock lock(g_CS);
    if (row < 0 || (unsigned)row >= g_Rows.Size() || g_Rows_Version != g_Nodes_Version)
      return;
    CNode &node = g_Nodes[g_Rows[(unsigned)row]];
    if (node.Item >= 0)
      return;
    const bool expanded = (mode == 2) ? !node.Expanded : (mode == 1);
    if (node.Expanded == expanded)
      return;
    node.Expanded = expanded;
    BuildRows();
  }
  ListView_SetItemState(g_List, -1, 0, LVIS_SELECTED);
  ListView_SetItemState(g_List, row, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
  UpdateSummary();
}

// columns of first list column: indent, arrow, check box, icon, name
static int GetRowX(unsigned level) { return S(6) + (int)(level < 20 ? level : 20) * S(18); }

static void DrawGlyph(HDC dc, int x, const RECT &r, wchar_t c, COLORREF color)
{
  const HGDIOBJ old = SelectObject(dc, g_FontIcon);
  RECT r2 = r;
  r2.left = x;
  r2.right = x + S(18);
  SetTextColor(dc, color);
  DrawTextW(dc, &c, 1, &r2, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
  SelectObject(dc, old);
}

static void DrawCell(HDC dc, unsigned row, int col)
{
  RECT r;
  ListView_GetSubItemRect(g_List, (int)row, col, LVIR_BOUNDS, &r);
  if (col == 0)
    r.right = r.left + ListView_GetColumnWidth(g_List, 0);
  const bool selected = (ListView_GetItemState(g_List, (int)row, LVIS_SELECTED) & LVIS_SELECTED) != 0;
  SetBkColor(dc, selected ? k_Clr_Sel : k_Clr_List);
  ExtTextOutW(dc, 0, 0, ETO_OPAQUE, &r, NULL, 0, NULL);

  NSynchronization::CCriticalSectionLock lock(g_CS);
  if (row >= g_Rows.Size() || g_Rows_Version != g_Nodes_Version)
    return;
  const CNode &node = g_Nodes[g_Rows[row]];
  const bool isDir = (node.Item < 0);
  const Byte state = isDir ? (Byte)k_State_Waiting : g_Items[(unsigned)node.Item].State;
  const bool allSkip = (node.NumSkip == node.NumFiles);
  const bool finished = (node.NumFinished == node.NumFiles);
  COLORREF color = k_Clr_Text;
  if (node.NumFailed != 0) color = k_Clr_Bad;
  else if (allSkip) color = k_Clr_Dim;
  else if (finished) color = k_Clr_Ok;
  else if (state == k_State_Active) color = k_Clr_Cur;

  SetBkMode(dc, TRANSPARENT);
  UString s;
  UINT flags = DT_LEFT;
  if (col == 0)
  {
    int x = r.left + GetRowX(node.Level);
    if (isDir)
      DrawGlyph(dc, x, r, node.Expanded ? (wchar_t)0xE70D : (wchar_t)0xE76C, k_Clr_Dim);
    x += S(18);
    if (!allSkip && node.NumSkip != 0)
      DrawGlyph(dc, x, r, 0xE739, finished ? k_Clr_Dim : k_Clr_Cur); // border
    DrawGlyph(dc, x, r,
        allSkip ? (wchar_t)0xE739 : node.NumSkip != 0 ? (wchar_t)0xE73C : (wchar_t)0xE73A,
        // finished items can't be changed
        finished || state == k_State_Active || allSkip ? k_Clr_Dim : k_Clr_Cur);
    x += S(22);
    DrawGlyph(dc, x, r, isDir ? (wchar_t)0xE8B7 : (wchar_t)0xE7C3, isDir ? RGB(230, 170, 40) : k_Clr_Dim);
    r.left = x + S(22);
    s = node.Name;
  }
  else if (col == 1)
  {
    AddSize(s, node.Size);
    flags = DT_RIGHT;
    r.right -= S(8);
  }
  else
  {
    r.left += S(8);
    if (!isDir)
      switch (state)
      {
        case k_State_Waiting: s = allSkip ? L"Will be skipped" : L"Waiting"; break;
        case k_State_Active:  s = L"Extracting..."; break;
        case k_State_Done:    s = L"Done"; break;
        case k_State_Skipped: s = L"Skipped"; break;
        default:              s = L"Failed"; break;
      }
    else if (allSkip)
      s = finished ? L"Skipped" : L"Will be skipped";
    else if (finished && node.NumFailed == 0)
      s = L"Done";
    else
    {
      s.Add_UInt32(node.NumFinished);
      s += L" of ";
      s.Add_UInt32(node.NumFiles);
    }
  }
  const HGDIOBJ old = SelectObject(dc, g_Font);
  SetTextColor(dc, color);
  DrawTextW(dc, s, -1, &r, flags | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
  SelectObject(dc, old);
}

static void Layout()
{
  RECT rc;
  GetClientRect(g_Wnd, &rc);
  const int top = S(36), bar = S(46);
  MoveWindow(g_List, 0, top, rc.right, rc.bottom - top - bar, TRUE);
  const int y = rc.bottom - bar + S(8);
  MoveWindow(GetDlgItem(g_Wnd, k_Id_All), S(10), y, S(100), S(30), TRUE);
  MoveWindow(GetDlgItem(g_Wnd, k_Id_None), S(118), y, S(100), S(30), TRUE);
  MoveWindow(GetDlgItem(g_Wnd, k_Id_Pause), rc.right - S(110), y, S(100), S(30), TRUE);
}

static LRESULT OnListNotify(LPARAM lParam)
{
  const NMHDR *hdr = (const NMHDR *)lParam;
  if (hdr->code == (UINT)NM_CUSTOMDRAW)
  {
    const NMLVCUSTOMDRAW *cd = (const NMLVCUSTOMDRAW *)lParam;
    switch (cd->nmcd.dwDrawStage)
    {
      case CDDS_PREPAINT: return CDRF_NOTIFYITEMDRAW;
      case CDDS_ITEMPREPAINT: return CDRF_NOTIFYSUBITEMDRAW;
      case CDDS_ITEMPREPAINT | CDDS_SUBITEM:
        DrawCell(cd->nmcd.hdc, (unsigned)cd->nmcd.dwItemSpec, cd->iSubItem);
        return CDRF_SKIPDEFAULT;
    }
    return CDRF_DODEFAULT;
  }
  if (hdr->code == LVN_GETDISPINFOW)
  {
    // text for screen readers and for search by name
    LVITEMW &lv = ((NMLVDISPINFOW *)lParam)->item;
    if ((lv.mask & LVIF_TEXT) && lv.pszText && lv.cchTextMax > 0)
    {
      NSynchronization::CCriticalSectionLock lock(g_CS);
      lv.pszText[0] = 0;
      if (lv.iSubItem == 0 && (unsigned)lv.iItem < g_Rows.Size() && g_Rows_Version == g_Nodes_Version)
        lstrcpynW(lv.pszText, g_Nodes[g_Rows[(unsigned)lv.iItem]].Name, lv.cchTextMax);
    }
    return 0;
  }
  if (hdr->code == (UINT)NM_CLICK || hdr->code == (UINT)NM_DBLCLK)
  {
    g_Follow = false;
    const NMITEMACTIVATE *act = (const NMITEMACTIVATE *)lParam;
    LVHITTESTINFO info;
    memset(&info, 0, sizeof(info));
    info.pt = act->ptAction;
    const int row = ListView_SubItemHitTest(g_List, &info);
    if (row < 0)
      return 0;
    RECT r;
    ListView_GetItemRect(g_List, row, &r, LVIR_BOUNDS);
    unsigned level = 0;
    {
      NSynchronization::CCriticalSectionLock lock(g_CS);
      if ((unsigned)row < g_Rows.Size() && g_Rows_Version == g_Nodes_Version)
        level = g_Nodes[g_Rows[(unsigned)row]].Level;
    }
    const int x = act->ptAction.x - r.left - GetRowX(level);
    if (info.iSubItem == 0 && x >= 0 && x < S(18))
      ExpandRow(row, 2);
    else if (info.iSubItem == 0 && x >= S(18) && x < S(40))
      ToggleRow(row);
    else if (hdr->code == (UINT)NM_DBLCLK)
      ExpandRow(row, 2);
  }
  else if (hdr->code == LVN_KEYDOWN)
  {
    g_Follow = false;
    const int row = ListView_GetNextItem(g_List, -1, LVNI_FOCUSED);
    switch (((const NMLVKEYDOWN *)lParam)->wVKey)
    {
      case VK_SPACE: ToggleRow(row); break;
      case VK_LEFT: ExpandRow(row, 0); break;
      case VK_RIGHT: ExpandRow(row, 1); break;
    }
  }
  return 0;
}

static LRESULT CALLBACK ListProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
  // if the user scrolls the list, we don't move it back to current file
  if (message == WM_MOUSEWHEEL || message == WM_VSCROLL)
    g_Follow = false;
  return CallWindowProcW((WNDPROC)GetWindowLongPtrW(hwnd, GWLP_USERDATA), hwnd, message, wParam, lParam);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
  switch (message)
  {
    case WM_ERASEBKGND:
    {
      RECT rc;
      GetClientRect(hwnd, &rc);
      const HBRUSH brush = CreateSolidBrush(k_Clr_Back);
      FillRect((HDC)wParam, &rc, brush);
      DeleteObject(brush);
      return 1;
    }
    case WM_PAINT:
    {
      PAINTSTRUCT ps;
      const HDC dc = BeginPaint(hwnd, &ps);
      RECT r;
      GetClientRect(hwnd, &r);
      r.left = S(12);
      r.bottom = S(36);
      const HGDIOBJ old = SelectObject(dc, g_Font);
      SetBkMode(dc, TRANSPARENT);
      SetTextColor(dc, k_Clr_Text);
      DrawTextW(dc, g_Summary, -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
      SelectObject(dc, old);
      EndPaint(hwnd, &ps);
      return 0;
    }
    case WM_SIZE:
      if (g_Wnd)
        Layout();
      return 0;
    case WM_GETMINMAXINFO:
      ((MINMAXINFO *)lParam)->ptMinTrackSize.x = S(430);
      ((MINMAXINFO *)lParam)->ptMinTrackSize.y = S(220);
      return 0;
    case WM_TIMER:
      UpdateSummary();
      return 0;
    case WM_SETFOCUS:
      SetFocus(g_List);
      return 0;
    case WM_COMMAND:
      switch (LOWORD(wParam))
      {
        case k_Id_All: SkipAll(false); break;
        case k_Id_None: SkipAll(true); break;
        case k_Id_Pause:
          if (g_Waiting != 0)
          {
            Start();
            Wnd_SetPaused(g_Paused);
          }
          else
            PostMessageW(g_Dialog, WM_COMMAND, IDB_PAUSE, 0);
          break;
      }
      return 0;
    case WM_NOTIFY:
      if (((const NMHDR *)lParam)->hwndFrom == g_List)
        return OnListNotify(lParam);
      break;
    case WM_CLOSE:
      if (g_Waiting != 0)
      {
        // the user doesn't want to extract
        PostMessageW(g_Dialog, WM_COMMAND, IDCANCEL, 0);
        return 0;
      }
      break;
    case WM_DESTROY:
      g_Wnd = NULL;
      g_List = NULL;
      return 0;
  }
  return DefWindowProcW(hwnd, message, wParam, lParam);
}

void Wnd_SetPaused(bool paused)
{
  g_Paused = paused;
  if (g_Wnd)
    SetDlgItemTextW(g_Wnd, k_Id_Pause, g_Waiting != 0 ? L"Extract" : paused ? L"Continue" : L"Pause");
}

void Wnd_Close()
{
  if (g_Wnd)
    DestroyWindow(g_Wnd);
  g_WasShown = false;
  g_Paused = false;
  g_StartTime_Defined = false;
}

void Wnd_OnTimer(HWND progressDialog)
{
  if (g_WasShown || GetNumFiles() < 2)
    return;
  if (g_Waiting != 0)
  {
    Wnd_Show(progressDialog);
    return;
  }
  if (!g_StartTime_Defined)
  {
    g_StartTime_Defined = true;
    g_StartTime = GetTickCount();
  }
  if (GetTickCount() - g_StartTime >= k_ShowDelay)
    Wnd_Show(progressDialog);
}

void Wnd_Show(HWND progressDialog)
{
  g_WasShown = true;
  if (g_Wnd)
  {
    SetForegroundWindow(g_Wnd);
    return;
  }
  g_Dialog = progressDialog;
  if (!g_Font)
  {
    const HDC dc = GetDC(NULL);
    g_Dpi = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(NULL, dc);
    LOGFONTW lf;
    memset(&lf, 0, sizeof(lf));
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfHeight = -MulDiv(9, g_Dpi, 72);
    lstrcpynW(lf.lfFaceName, L"Segoe UI", LF_FACESIZE);
    g_Font = CreateFontIndirectW(&lf);
    lstrcpynW(lf.lfFaceName, L"Segoe MDL2 Assets", LF_FACESIZE);
    g_FontIcon = CreateFontIndirectW(&lf);
  }
  static const wchar_t * const k_Class = L"BluntFileBrowser::ExtractList";
  WNDCLASSW wc;
  memset(&wc, 0, sizeof(wc));
  wc.lpfnWndProc = WndProc;
  wc.hInstance = g_hInstance;
  wc.hCursor = LoadCursor(NULL, IDC_ARROW);
  wc.hIcon = LoadIconW(g_hInstance, MAKEINTRESOURCEW(1)); // IDI_ICON
  wc.lpszClassName = k_Class;
  RegisterClassW(&wc); // it fails, if the class was registered already

  const int w = S(620), h = S(380);
  HWND base = progressDialog;
  #ifdef BLUNT_FM
  // the progress dialog is hidden in that program
  if (!IsWindowVisible(base))
    base = GetWindow(progressDialog, GW_OWNER);
  #endif
  RECT r;
  GetWindowRect(base ? base : progressDialog, &r);
  int x = r.left + (r.right - r.left - w) / 2;
  int y = (base == progressDialog) ? r.bottom + S(4) : r.top + (r.bottom - r.top - h) / 2;
  {
    MONITORINFO mi;
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST), &mi))
    {
      if (base == progressDialog && y + h > mi.rcWork.bottom)
      {
        // we move the progress dialog up to show both windows
        y = mi.rcWork.bottom - h;
        int yDialog = y - S(4) - (r.bottom - r.top);
        if (yDialog < mi.rcWork.top)
          yDialog = mi.rcWork.top;
        SetWindowPos(progressDialog, NULL, r.left, yDialog, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
      }
      if (x + w > mi.rcWork.right) x = mi.rcWork.right - w;
      if (x < mi.rcWork.left) x = mi.rcWork.left;
      if (y < mi.rcWork.top) y = mi.rcWork.top;
    }
  }
  const HWND hwnd = CreateWindowExW(0, k_Class, L"Files to extract - untick what you want to skip",
      WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_CLIPCHILDREN,
      x, y, w, h, progressDialog, NULL, g_hInstance, NULL);
  if (!hwnd)
    return;
  g_List = CreateWindowExW(0, WC_LISTVIEWW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP
      | LVS_REPORT | LVS_OWNERDATA | LVS_SHOWSELALWAYS,
      0, 0, 10, 10, hwnd, (HMENU)(UINT_PTR)k_Id_List, g_hInstance, NULL);
  ListView_SetExtendedListViewStyle(g_List, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
  // empty image list sets the height of rows
  ListView_SetImageList(g_List, ImageList_Create(1, S(24), ILC_COLOR, 1, 1), LVSIL_SMALL);
  SendMessageW(g_List, WM_SETFONT, (WPARAM)g_Font, TRUE);
  NBluntDark::ApplyTitleBar(hwnd);
  NBluntDark::ApplyListView(g_List);
  SetWindowLongPtrW(g_List, GWLP_USERDATA, GetWindowLongPtrW(g_List, GWLP_WNDPROC));
  SetWindowLongPtrW(g_List, GWLP_WNDPROC, (LONG_PTR)ListProc);

  static const struct { const wchar_t *Name; int Width; int Format; } k_Cols[] =
  {
    { L"File", 380, LVCFMT_LEFT }, { L"Size", 80, LVCFMT_RIGHT }, { L"Status", 120, LVCFMT_LEFT }
  };
  for (unsigned i = 0; i < Z7_ARRAY_SIZE(k_Cols); i++)
  {
    LVCOLUMNW col;
    memset(&col, 0, sizeof(col));
    col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM | LVCF_FMT;
    col.pszText = (LPWSTR)(void *)k_Cols[i].Name;
    col.cx = S(k_Cols[i].Width);
    col.fmt = k_Cols[i].Format;
    col.iSubItem = (int)i;
    SendMessageW(g_List, LVM_INSERTCOLUMNW, i, (LPARAM)&col);
  }
  static const struct { int Id; const wchar_t *Name; } k_Buttons[] =
  {
    { k_Id_All, L"Tick all" }, { k_Id_None, L"Untick all" }, { k_Id_Pause, L"Pause" }
  };
  for (unsigned i = 0; i < Z7_ARRAY_SIZE(k_Buttons); i++)
  {
    const HWND b = CreateWindowExW(0, L"BUTTON", k_Buttons[i].Name,
        WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 10, 10, hwnd,
        (HMENU)(UINT_PTR)k_Buttons[i].Id, g_hInstance, NULL);
    SendMessageW(b, WM_SETFONT, (WPARAM)g_Font, TRUE);
    NBluntDark::ApplyButton(b);
  }
  g_Wnd = hwnd;
  g_Follow = true;
  g_Summary.Empty();
  Wnd_SetPaused(g_Paused);
  Layout();
  UpdateSummary();
  SetTimer(hwnd, k_Timer, 250, NULL);
  ShowWindow(hwnd, SW_SHOWNOACTIVATE);
}

}
