// BluntTags.cpp

#include "StdAfx.h"

#ifdef _MSC_VER
#pragma warning(disable : 5220 4365 4514 4571 4625 4626 4710 4711 4820 5026 5027 5039 5045 4061 4062 4191 4774 4668 4355)
#endif

#include "../../../Common/StringConvert.h"
#include "../../../Common/UTFConvert.h"

#include "BluntTags.h"

namespace NBlunt {

const COLORREF k_Tag_Colors[7] =
{
  RGB(255, 92, 92), RGB(255, 159, 64), RGB(255, 214, 64), RGB(92, 214, 100),
  RGB(80, 156, 255), RGB(186, 110, 255), RGB(160, 160, 160)
};

const wchar_t * const k_Tag_ColorNames[7] = { L"Red", L"Orange", L"Yellow", L"Green", L"Blue", L"Purple", L"Gray" };

static UString g_File;
static FILETIME g_FileTime;
static CObjectVector<CTag> g_Tags2;
static CObjectVector<CTagFile> g_Files;
static CRecordVector<unsigned> g_Sorted; // indexes in g_Files, sorted by path

const CObjectVector<CTag> &Tags_Get() { return g_Tags2; }

static void RemoveSepar(UString &s)
{
  // the path "C:\" is allowed
  while (s.Len() > 3 && IS_PATH_SEPAR(s.Back()))
    s.DeleteBack();
}

static int CompareSorted(const unsigned *a, const unsigned *b, void *)
{
  const int res = MyStringCompareNoCase(g_Files[*a].Path, g_Files[*b].Path);
  if (res != 0)
    return res;
  return *a < *b ? -1 : (*a == *b ? 0 : 1);
}

static void MakeIndex()
{
  g_Sorted.Clear();
  FOR_VECTOR (i, g_Files)
    g_Sorted.Add(i);
  g_Sorted.Sort(CompareSorted, NULL);
}

static void SetDefaultTags()
{
  g_Tags2.Clear();
  for (unsigned i = 0; i < 7; i++)
  {
    CTag &t = g_Tags2.AddNew();
    t.Id = i + 1;
    t.Color = k_Tag_Colors[i];
    t.Name = k_Tag_ColorNames[i];
  }
}

static bool GetTime(FILETIME &ft)
{
  WIN32_FILE_ATTRIBUTE_DATA a;
  if (!GetFileAttributesExW(g_File, GetFileExInfoStandard, &a))
  {
    ft.dwHighDateTime = ft.dwLowDateTime = 0;
    return false;
  }
  ft = a.ftLastWriteTime;
  return true;
}

static UInt64 ParseHex(const wchar_t *s)
{
  UInt64 v = 0;
  for (; *s; s++)
  {
    unsigned d;
    if (*s >= '0' && *s <= '9') d = (unsigned)(*s - '0');
    else if (*s >= 'a' && *s <= 'f') d = (unsigned)(*s - 'a' + 10);
    else break;
    v = (v << 4) | d;
  }
  return v;
}

static void AddHex(UString &s, UInt64 v)
{
  wchar_t t[20];
  unsigned i = 19;
  t[i] = 0;
  do
  {
    t[--i] = (wchar_t)("0123456789abcdef"[(unsigned)v & 15]);
    v >>= 4;
  }
  while (v != 0);
  s += t + i;
}

// it returns false, if the file exists, but it can not be read. Then we must not overwrite it
static bool Load()
{
  g_Files.Clear();
  g_Sorted.Clear();
  GetTime(g_FileTime);
  const HANDLE h = CreateFileW(g_File, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
  if (h == INVALID_HANDLE_VALUE)
  {
    const DWORD error = GetLastError();
    SetDefaultTags();
    return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
  }
  AString a;
  bool ok = true;
  {
    char buf[1 << 12];
    for (;;)
    {
      DWORD num = 0;
      if (!ReadFile(h, buf, sizeof(buf) - 1, &num, NULL))
      {
        ok = false;
        break;
      }
      if (num == 0)
        break;
      buf[num] = 0;
      a += buf;
      if (a.Len() > (64 << 20))
      {
        ok = false;
        break;
      }
    }
  }
  CloseHandle(h);
  UString u;
  if (!ok || !ConvertUTF8ToUnicode(a, u))
  {
    SetDefaultTags();
    return false;
  }
  g_Tags2.Clear();
  for (unsigned pos = 0; pos < u.Len();)
  {
    int end = u.Find(L'\n', pos);
    if (end < 0)
      end = (int)u.Len();
    UStringVector f;
    for (unsigned p = pos; p <= (unsigned)end;)
    {
      int e = u.Find(L'\t', p);
      if (e < 0 || e > end || f.Size() == 4)
        e = end;
      f.Add(u.Mid(p, (unsigned)e - p));
      p = (unsigned)e + 1;
    }
    pos = (unsigned)end + 1;
    if (f.Size() == 4 && f[0].IsEqualTo("T"))
    {
      CTag &t = g_Tags2.AddNew();
      t.Id = (UInt32)ParseHex(f[1]);
      t.Color = (COLORREF)(ParseHex(f[2]) & 0xFFFFFF);
      t.Name = f[3];
    }
    else if (f.Size() == 5 && f[0].IsEqualTo("F") && !f[4].IsEmpty())
    {
      CTagFile &t = g_Files.AddNew();
      t.TagId = (UInt32)ParseHex(f[1]);
      t.Volume = (UInt32)ParseHex(f[2]);
      t.FileId = ParseHex(f[3]);
      t.Path = f[4];
    }
  }
  MakeIndex();
  return true;
}

static bool Save()
{
  UString u;
  FOR_VECTOR (i, g_Tags2)
  {
    const CTag &t = g_Tags2[i];
    u += L"T\t"; AddHex(u, t.Id);
    u += L"\t"; AddHex(u, t.Color);
    u += L"\t"; u += t.Name; u += L"\n";
  }
  FOR_VECTOR (i, g_Files)
  {
    const CTagFile &t = g_Files[i];
    u += L"F\t"; AddHex(u, t.TagId);
    u += L"\t"; AddHex(u, t.Volume);
    u += L"\t"; AddHex(u, t.FileId);
    u += L"\t"; u += t.Path; u += L"\n";
  }
  AString a;
  ConvertUnicodeToUTF8(u, a);
  // the old file is replaced only after the new file was written
  UString temp = g_File;
  temp += L".tmp";
  const HANDLE h = CreateFileW(temp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
  if (h == INVALID_HANDLE_VALUE)
    return false;
  DWORD written = 0;
  const bool ok = WriteFile(h, a.Ptr(), a.Len(), &written, NULL) && written == a.Len();
  CloseHandle(h);
  if (!ok || !MoveFileExW(temp, g_File, MOVEFILE_REPLACE_EXISTING))
  {
    DeleteFileW(temp);
    return false;
  }
  GetTime(g_FileTime);
  MakeIndex();
  return true;
}

// several windows can change the file
struct CLock
{
  HANDLE Mutex;
  bool Ok;
  CLock(): Ok(false)
  {
    Mutex = CreateMutexW(NULL, FALSE, L"Local\\BluntFileBrowser.Tags");
    if (Mutex)
    {
      const DWORD res = WaitForSingleObject(Mutex, 3000);
      if (res == WAIT_OBJECT_0 || res == WAIT_ABANDONED)
        Ok = Load();
      if (res == WAIT_TIMEOUT)
      {
        CloseHandle(Mutex);
        Mutex = NULL;
      }
    }
  }
  ~CLock()
  {
    if (Mutex)
    {
      ReleaseMutex(Mutex);
      CloseHandle(Mutex);
    }
  }
};

void Tags_Init(const UString &filePath)
{
  g_File = filePath;
  Load();
}

bool Tags_Refresh()
{
  FILETIME ft;
  GetTime(ft);
  if (CompareFileTime(&ft, &g_FileTime) == 0)
    return false;
  Load();
  return true;
}

int Tags_Find(UInt32 id)
{
  FOR_VECTOR (i, g_Tags2)
    if (g_Tags2[i].Id == id)
      return (int)i;
  return -1;
}

static UString CleanName(const UString &s)
{
  UString r;
  for (unsigned i = 0; i < s.Len() && r.Len() < 60; i++)
    r += (s[i] < 32) ? L' ' : s[i];
  r.Trim();
  return r;
}

bool Tags_Add(const UString &nameSpec, COLORREF color)
{
  const UString name = CleanName(nameSpec);
  if (name.IsEmpty())
    return false;
  CLock lock;
  if (!lock.Ok)
    return false;
  UInt32 id = 1;
  FOR_VECTOR (i, g_Tags2)
    if (g_Tags2[i].Id >= id)
      id = g_Tags2[i].Id + 1;
  CTag &t = g_Tags2.AddNew();
  t.Id = id;
  t.Color = color;
  t.Name = name;
  return Save();
}

bool Tags_Rename(UInt32 id, const UString &nameSpec)
{
  const UString name = CleanName(nameSpec);
  if (name.IsEmpty())
    return false;
  CLock lock;
  const int i = Tags_Find(id);
  if (!lock.Ok || i < 0)
    return false;
  g_Tags2[(unsigned)i].Name = name;
  return Save();
}

bool Tags_SetColor(UInt32 id, COLORREF color)
{
  CLock lock;
  const int i = Tags_Find(id);
  if (!lock.Ok || i < 0)
    return false;
  g_Tags2[(unsigned)i].Color = color;
  return Save();
}

bool Tags_Delete(UInt32 id)
{
  CLock lock;
  const int index = Tags_Find(id);
  if (!lock.Ok || index < 0)
    return false;
  g_Tags2.Delete((unsigned)index);
  for (unsigned i = g_Files.Size(); i != 0;)
    if (g_Files[--i].TagId == id)
      g_Files.Delete(i);
  return Save();
}

// index of first item in g_Sorted, whose path is not smaller
static unsigned LowerBound(const UString &path)
{
  unsigned left = 0, right = g_Sorted.Size();
  while (left != right)
  {
    const unsigned mid = (left + right) / 2;
    if (MyStringCompareNoCase(g_Files[g_Sorted[mid]].Path, path) < 0)
      left = mid + 1;
    else
      right = mid;
  }
  return left;
}

static int FindFile(UInt32 id, const UString &path)
{
  for (unsigned i = LowerBound(path); i < g_Sorted.Size(); i++)
  {
    const CTagFile &f = g_Files[g_Sorted[i]];
    if (MyStringCompareNoCase(f.Path, path) != 0)
      break;
    if (f.TagId == id)
      return (int)g_Sorted[i];
  }
  return -1;
}

static UString LongPath(const UString &path)
{
  if (path.Len() < MAX_PATH - 2 || path.IsPrefixedBy(L"\\\\"))
    return path;
  return UString(L"\\\\?\\") + path;
}

static void GetFileId(CTagFile &f)
{
  f.Volume = 0;
  f.FileId = 0;
  const HANDLE h = CreateFileW(LongPath(f.Path), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
      OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
  if (h == INVALID_HANDLE_VALUE)
    return;
  BY_HANDLE_FILE_INFORMATION bi;
  if (GetFileInformationByHandle(h, &bi))
  {
    f.Volume = bi.dwVolumeSerialNumber;
    f.FileId = ((UInt64)bi.nFileIndexHigh << 32) | bi.nFileIndexLow;
  }
  CloseHandle(h);
}

bool Tags_Set(UInt32 id, const UStringVector &paths, bool tagged)
{
  CLock lock;
  if (!lock.Ok || Tags_Find(id) < 0)
    return false;
  CRecordVector<unsigned> del;
  CObjectVector<CTagFile> add;
  FOR_VECTOR (i, paths)
  {
    CTagFile f;
    f.Path = paths[i];
    RemoveSepar(f.Path);
    f.TagId = id;
    const int index = FindFile(id, f.Path);
    if (!tagged)
    {
      if (index >= 0)
        del.AddToUniqueSorted((unsigned)index);
      continue;
    }
    if (index >= 0)
      continue;
    GetFileId(f);
    add.Add(f);
  }
  for (unsigned i = del.Size(); i != 0;)
    g_Files.Delete(del[--i]);
  FOR_VECTOR (i, add)
    g_Files.Add(add[i]);
  return Save();
}

bool Tags_HaveAll(UInt32 id, const UStringVector &paths)
{
  FOR_VECTOR (i, paths)
  {
    UString s = paths[i];
    RemoveSepar(s);
    if (FindFile(id, s) < 0)
      return false;
  }
  return !paths.IsEmpty();
}

unsigned Tags_GetNumFiles(UInt32 id)
{
  unsigned num = 0;
  FOR_VECTOR (i, g_Files)
    if (g_Files[i].TagId == id)
      num++;
  return num;
}

unsigned Tags_GetColors(const UString &pathSpec, COLORREF *colors, unsigned numMax)
{
  if (g_Sorted.IsEmpty())
    return 0;
  UString path = pathSpec;
  RemoveSepar(path);
  unsigned num = 0;
  for (unsigned i = LowerBound(path); i < g_Sorted.Size() && num < numMax; i++)
  {
    const CTagFile &f = g_Files[g_Sorted[i]];
    if (MyStringCompareNoCase(f.Path, path) != 0)
      break;
    const int t = Tags_Find(f.TagId);
    if (t >= 0)
      colors[num++] = g_Tags2[(unsigned)t].Color;
  }
  return num;
}

void Tags_GetFiles(UInt32 id, CObjectVector<CTagFile> &files)
{
  files.Clear();
  FOR_VECTOR (i, g_Files)
    if (id == 0 || g_Files[i].TagId == id) // id == 0 : all tags
      files.Add(g_Files[i]);
}

bool Tags_SetMoved(const UStringVector &from, const UStringVector &to)
{
  if (from.IsEmpty() || g_Files.IsEmpty())
    return false;
  CLock lock;
  if (!lock.Ok)
    return false;
  bool changed = false;
  FOR_VECTOR (k, from)
  {
    UString a = from[k], b = to[k];
    RemoveSepar(a);
    RemoveSepar(b);
    FOR_VECTOR (i, g_Files)
    {
      CTagFile &f = g_Files[i];
      // the items in renamed folder are also moved
      if (!f.Path.IsPrefixedBy_NoCase(a))
        continue;
      if (f.Path.Len() != a.Len() && !IS_PATH_SEPAR(f.Path[a.Len()]))
        continue;
      const UString tail = f.Path.Ptr(a.Len());
      f.Path = b + tail;
      changed = true;
    }
  }
  return changed && Save();
}

bool Tag_Resolve(CTagFile &f)
{
  if (GetFileAttributesW(LongPath(f.Path)) != INVALID_FILE_ATTRIBUTES)
    return true;
  if (f.FileId == 0 || f.Path.Len() < 3 || f.Path[1] != ':')
    return false;
  const wchar_t root[4] = { f.Path[0], L':', L'\\', 0 };
  DWORD serial = 0;
  if (!GetVolumeInformationW(root, NULL, 0, &serial, NULL, NULL, NULL, 0) || serial != f.Volume)
    return false;
  const HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
  struct CIdDescriptor { DWORD Size; int Type; union { LARGE_INTEGER FileId; Byte Guid[16]; } u; };
  typedef HANDLE (WINAPI *Func_OpenFileById)(HANDLE, CIdDescriptor *, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD);
  typedef DWORD (WINAPI *Func_GetFinalPath)(HANDLE, LPWSTR, DWORD, DWORD);
  const Func_OpenFileById openById = (Func_OpenFileById)(void *)(void (*)())GetProcAddress(k32, "OpenFileById");
  const Func_GetFinalPath getPath = (Func_GetFinalPath)(void *)(void (*)())GetProcAddress(k32, "GetFinalPathNameByHandleW");
  if (!openById || !getPath)
    return false;
  const HANDLE vol = CreateFileW(root, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
      OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
  if (vol == INVALID_HANDLE_VALUE)
    return false;
  CIdDescriptor d;
  memset(&d, 0, sizeof(d));
  d.Size = sizeof(d);
  d.u.FileId.QuadPart = (LONGLONG)f.FileId;
  const HANDLE h = openById(vol, &d, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
      FILE_FLAG_BACKUP_SEMANTICS);
  CloseHandle(vol);
  if (h == INVALID_HANDLE_VALUE)
    return false;
  bool ok = false;
  {
    const DWORD size = 1 << 15;
    wchar_t *buf = new wchar_t[size + 1];
    const DWORD len = getPath(h, buf, size, 0);
    if (len != 0 && len < size)
    {
      UString s (buf);
      if (s.IsPrefixedBy(L"\\\\?\\") && !s.IsPrefixedBy(L"\\\\?\\UNC"))
        s.DeleteFrontal(4);
      // the file in Recycle Bin is deleted for the user
      ok = s.Len() > 3 && s[1] == ':' && !UString(s.Ptr(2)).IsPrefixedBy_NoCase(L"\\$RECYCLE.BIN\\");
      if (ok)
        f.Path = s;
    }
    delete []buf;
  }
  CloseHandle(h);
  return ok;
}

}
