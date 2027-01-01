// BluntScan.cpp
// BluntFileBrowser: safety scan of transferred files.
// 1) the files are scanned by installed antivirus via AMSI (Antimalware Scan Interface).
//    AMSI is used only if there is registered and working AMSI provider (antivirus).
// 2) if AMSI doesn't work, we try Microsoft Defender (MpCmdRun.exe -Scan -ScanType 3)
// 3) the names of files are checked for the tricks that hide real file type.
// We never report "clean", if the files were not scanned by working engine.

#include "StdAfx.h"

#ifdef _MSC_VER
#pragma warning(disable : 5220 4365 4514 4571 4625 4626 4710 4711 4820 5026 5027 5039 5045 4061 4062 4191 4774 4668)
#endif

#include <objbase.h>

#include "../../../Common/StringConvert.h"

#include "../../../Windows/FileFind.h"

#include "BluntScan.h"

using namespace NWindows;

namespace NBlunt {

static volatile LONG g_Scan_Exit = 0;
static volatile LONG g_Scan_CancelId = 0;
static CRITICAL_SECTION g_Scan_CS; // only one scan works at the same time
static volatile LONG g_Scan_CS_Inited = 0;
static volatile LONG g_Scan_NumThreads = 0;

struct CScanJob
{
  HWND Notify;
  int OpId;
  UStringVector Paths;
};


// ---------- Microsoft Defender ----------

static bool DoesFileExist(const UString &path)
{
  const DWORD attrib = GetFileAttributesW(path);
  return attrib != INVALID_FILE_ATTRIBUTES && (attrib & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

static UString GetEnvVar(const wchar_t *name)
{
  wchar_t buf[MAX_PATH + 2];
  const DWORD len = GetEnvironmentVariableW(name, buf, MAX_PATH);
  if (len == 0 || len >= MAX_PATH)
    return UString();
  return UString(buf);
}

/* Windows 10 keeps the latest version of Defender in
     %ProgramData%\Microsoft\Windows Defender\Platform\<version>\
   The copy in %ProgramFiles%\Windows Defender\ is the version from Windows image. */

UString Scan_FindDefender()
{
  {
    UString dir = GetEnvVar(L"ProgramData");
    if (!dir.IsEmpty())
    {
      dir += L"\\Microsoft\\Windows Defender\\Platform\\";
      UString best;
      FILETIME bestTime;
      bestTime.dwLowDateTime = bestTime.dwHighDateTime = 0;
      WIN32_FIND_DATAW fd;
      const HANDLE h = FindFirstFileW(dir + L"*", &fd);
      if (h != INVALID_HANDLE_VALUE)
      {
        do
        {
          if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0 || fd.cFileName[0] == '.')
            continue;
          UString exe = dir;
          exe += fd.cFileName;
          exe += L"\\MpCmdRun.exe";
          if (!DoesFileExist(exe))
            continue;
          if (best.IsEmpty() || CompareFileTime(&fd.ftLastWriteTime, &bestTime) > 0)
          {
            best = exe;
            bestTime = fd.ftLastWriteTime;
          }
        }
        while (FindNextFileW(h, &fd));
        FindClose(h);
      }
      if (!best.IsEmpty())
        return best;
    }
  }
  {
    UString exe = GetEnvVar(L"ProgramW6432");
    if (exe.IsEmpty())
      exe = GetEnvVar(L"ProgramFiles");
    if (!exe.IsEmpty())
    {
      exe += L"\\Windows Defender\\MpCmdRun.exe";
      if (DoesFileExist(exe))
        return exe;
    }
  }
  return UString();
}


static void Trim(UString &s)
{
  s.Trim();
  while (!s.IsEmpty() && (s.Back() == '\r' || s.Back() == '\n'))
    s.DeleteBack();
  s.Trim();
}

/* output of MpCmdRun.exe for infected file:

Scanning C:\dir\file.com found 1 threats.

<===========================LIST OF DETECTED THREATS==========================>
----------------------------- Threat information ------------------------------
Threat                  : Virus:DOS/EICAR_Test_File
Resources               : 1 total
    file                : C:\dir\file.com
-------------------------------------------------------------------------------
*/

void Scan_ParseDefenderOutput(const UString &text, UStringVector &threats, UStringVector &files)
{
  unsigned pos = 0;
  while (pos < text.Len())
  {
    int end = text.Find(L'\n', pos);
    if (end < 0)
      end = (int)text.Len();
    UString line = text.Mid(pos, (unsigned)end - pos);
    pos = (unsigned)end + 1;
    Trim(line);
    const int colon = line.Find(L':');
    if (colon <= 0)
      continue;
    UString key = line.Left((unsigned)colon);
    UString val = line.Ptr((unsigned)colon + 1);
    Trim(key);
    Trim(val);
    if (val.IsEmpty())
      continue;
    if (key.IsEqualTo_Ascii_NoCase("Threat"))
    {
      if (threats.FindInSorted(val) < 0)
        threats.AddToUniqueSorted(val);
    }
    else if (key.IsEqualTo_Ascii_NoCase("file"))
    {
      // "file : C:\dir\a.zip->inner.exe" is possible for files in archives
      const int arrow = val.Find(L"->");
      if (arrow > 0)
        val.DeleteFrom((unsigned)arrow);
      if (files.FindInSorted(val) < 0)
        files.AddToUniqueSorted(val);
    }
  }
}


static UString BytesToString(const AString &data)
{
  // if the output is UTF-16, each second byte is zero
  const unsigned len = data.Len();
  if (len >= 4 && (len & 1) == 0)
  {
    unsigned numZeros = 0;
    for (unsigned i = 1; i < len && i < 200; i += 2)
      if (data[i] == 0)
        numZeros++;
    if (numZeros > 40 || numZeros * 4 > len)
    {
      UString s;
      for (unsigned i = 0; i + 1 < len; i += 2)
      {
        const wchar_t c = (wchar_t)((Byte)data[i] | ((unsigned)(Byte)data[i + 1] << 8));
        if (c != 0 && c != 0xFEFF)
          s += c;
      }
      return s;
    }
  }
  return MultiByteToUnicodeString(data, CP_OEMCP);
}


// returns: 0 - no threats, 2 - threats were found, -1 - scan was cancelled, another value - error
static int RunDefender(const UString &exe, const UString &pathSpec, int opId, UString &output)
{
  output.Empty();
  UString path = pathSpec;
  // tail backslash before quote symbol is escape sequence in command line
  while (path.Len() > 3 && IS_PATH_SEPAR(path.Back()))
    path.DeleteBack();

  UString cmd;
  cmd += L'"';
  cmd += exe;
  cmd += L"\" -Scan -ScanType 3 -File \"";
  cmd += path;
  cmd += L"\" -DisableRemediation";

  SECURITY_ATTRIBUTES sa;
  sa.nLength = sizeof(sa);
  sa.lpSecurityDescriptor = NULL;
  sa.bInheritHandle = TRUE;
  HANDLE hRead = NULL, hWrite = NULL;
  if (!CreatePipe(&hRead, &hWrite, &sa, 0))
    return 1;
  SetHandleInformation(hRead, HANDLE_FLAG_INHERIT, 0);

  STARTUPINFOW si;
  memset(&si, 0, sizeof(si));
  si.cb = sizeof(si);
  si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
  si.wShowWindow = SW_HIDE;
  si.hStdOutput = hWrite;
  si.hStdError = hWrite;
  si.hStdInput = NULL;
  PROCESS_INFORMATION pi;
  memset(&pi, 0, sizeof(pi));

  const BOOL created = CreateProcessW(exe, cmd.Ptr_non_const(), NULL, NULL, TRUE,
      CREATE_NO_WINDOW, NULL, NULL, &si, &pi);
  CloseHandle(hWrite);
  if (!created)
  {
    CloseHandle(hRead);
    return 1;
  }

  AString data;
  bool cancelled = false;
  for (;;)
  {
    if (g_Scan_Exit != 0 || g_Scan_CancelId == opId)
    {
      TerminateProcess(pi.hProcess, 1);
      cancelled = true;
      break;
    }
    DWORD avail = 0;
    if (!PeekNamedPipe(hRead, NULL, 0, NULL, &avail, NULL))
      break; // the process closed the pipe
    if (avail == 0)
    {
      if (WaitForSingleObject(pi.hProcess, 50) == WAIT_OBJECT_0)
      {
        // we read the tail of the output
        if (!PeekNamedPipe(hRead, NULL, 0, NULL, &avail, NULL) || avail == 0)
          break;
      }
      else
        continue;
    }
    char buf[4096];
    DWORD processed = 0;
    if (!ReadFile(hRead, buf, sizeof(buf), &processed, NULL) || processed == 0)
      break;
    if (data.Len() < (1 << 20))
      data.AddFrom(buf, processed);
  }

  WaitForSingleObject(pi.hProcess, cancelled ? 2000 : INFINITE);
  DWORD exitCode = 1;
  GetExitCodeProcess(pi.hProcess, &exitCode);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  CloseHandle(hRead);
  if (cancelled)
    return -1;
  output = BytesToString(data);
  return (int)exitCode;
}


// ---------- deceptive names ----------

static bool IsExtInList(const UString &ext, const char * const *list)
{
  for (; *list; list++)
    if (ext.IsEqualTo_Ascii_NoCase(*list))
      return true;
  return false;
}

static const char * const k_Exts_Exec[] =
{
  "exe", "scr", "com", "pif", "bat", "cmd", "vbs", "vbe", "js", "jse", "wsf", "wsh",
  "hta", "cpl", "msi", "lnk", "ps1", "jar", NULL
};

static const char * const k_Exts_Doc[] =
{
  "pdf", "doc", "docx", "xls", "xlsx", "ppt", "pptx", "rtf", "txt",
  "jpg", "jpeg", "png", "gif", "bmp", "mp3", "mp4", "avi", "mkv", "mov",
  "zip", "rar", "7z", NULL
};

/* the file name is suspicious, if:
     - it contains Unicode symbols that change the direction of text
       ("photo[RLO]gpj.exe" looks as "photoexe.jpg")
     - it contains long spaces before extension ("photo.jpg        .exe")
     - it has double extension, where last extension is executable ("invoice.pdf.exe") */

bool Scan_IsSuspiciousName(const UString &name)
{
  unsigned numSpaces = 0;
  for (unsigned i = 0; i < name.Len(); i++)
  {
    const wchar_t c = name[i];
    if (c == 0x202E || c == 0x202D || c == 0x202B || c == 0x202A
        || (c >= 0x2066 && c <= 0x2069))
      return true;
    if (c == ' ')
    {
      if (++numSpaces >= 8)
        return true;
    }
    else
      numSpaces = 0;
  }
  const int dot = name.ReverseFind_Dot();
  if (dot <= 0)
    return false;
  const UString ext = name.Ptr((unsigned)dot + 1);
  if (!IsExtInList(ext, k_Exts_Exec))
    return false;
  UString base = name.Left((unsigned)dot);
  base.TrimRight();
  const int dot2 = base.ReverseFind_Dot();
  if (dot2 <= 0)
    return false;
  UString ext2 = base.Ptr((unsigned)dot2 + 1);
  ext2.Trim();
  return IsExtInList(ext2, k_Exts_Doc);
}

static void CollectFiles(const UString &path, bool isDir, CScanResult &res, UStringVector &files, int opId)
{
  if (g_Scan_Exit != 0 || g_Scan_CancelId == opId)
    return;
  {
    const int pos = path.ReverseFind_PathSepar();
    const UString name = path.Ptr((unsigned)(pos + 1));
    if (Scan_IsSuspiciousName(name) && res.SuspiciousNames.Size() < 100)
      res.SuspiciousNames.Add(path);
  }
  if (!isDir)
  {
    files.Add(path);
    return;
  }
  NFile::NFind::CEnumerator enumerator;
  {
    FString prefix = us2fs(path);
    prefix.Add_PathSepar();
    enumerator.SetDirPrefix(prefix);
  }
  NFile::NFind::CFileInfo fi;
  while (enumerator.Next(fi))
  {
    UString sub = path;
    sub.Add_PathSepar();
    sub += fs2us(fi.Name);
    // we don't follow links
    CollectFiles(sub, fi.IsDir() && !fi.HasReparsePoint(), res, files, opId);
  }
}


// ---------- AMSI ----------

typedef HRESULT (WINAPI *Func_AmsiInitialize)(LPCWSTR appName, HANDLE *context);
typedef void (WINAPI *Func_AmsiUninitialize)(HANDLE context);
typedef HRESULT (WINAPI *Func_AmsiScanBuffer)(HANDLE context, PVOID buffer, ULONG length,
    LPCWSTR contentName, HANDLE session, int *result);

static HMODULE g_Amsi_Lib = NULL;
static Func_AmsiInitialize g_AmsiInitialize = NULL;
static Func_AmsiUninitialize g_AmsiUninitialize = NULL;
static Func_AmsiScanBuffer g_AmsiScanBuffer = NULL;

static const int k_AMSI_RESULT_DETECTED = 32768;

// it's called under g_Scan_CS
static bool Amsi_Load()
{
  if (g_AmsiScanBuffer)
    return true;
  if (!g_Amsi_Lib)
  {
    wchar_t dir[MAX_PATH + 16];
    const UINT len = GetSystemDirectoryW(dir, MAX_PATH);
    if (len == 0 || len >= MAX_PATH)
      return false;
    UString path (dir);
    path += L"\\amsi.dll";
    g_Amsi_Lib = LoadLibraryW(path);
    if (!g_Amsi_Lib)
      return false;
  }
  const Func_AmsiInitialize f1 = (Func_AmsiInitialize)(void *)(void (*)())GetProcAddress(g_Amsi_Lib, "AmsiInitialize");
  const Func_AmsiUninitialize f2 = (Func_AmsiUninitialize)(void *)(void (*)())GetProcAddress(g_Amsi_Lib, "AmsiUninitialize");
  const Func_AmsiScanBuffer f3 = (Func_AmsiScanBuffer)(void *)(void (*)())GetProcAddress(g_Amsi_Lib, "AmsiScanBuffer");
  if (!f1 || !f2 || !f3)
    return false;
  g_AmsiInitialize = f1;
  g_AmsiUninitialize = f2;
  g_AmsiScanBuffer = f3;
  return true;
}

/* The antivirus reads the mapped file. So the exception is possible, if there is disk error.
   returns:  1 : detected,  0 : clean,  -1 : error */

static int Amsi_ScanBuffer(HANDLE context, const void *data, ULONG size, const wchar_t *name)
{
  int result = 0;
  HRESULT hr;
  __try
  {
    hr = g_AmsiScanBuffer(context, (PVOID)(size_t)data, size, name, NULL, &result);
  }
  __except (EXCEPTION_EXECUTE_HANDLER)
  {
    return -1;
  }
  if (FAILED(hr))
    return -1;
  return result >= k_AMSI_RESULT_DETECTED ? 1 : 0;
}

struct CAmsiContext
{
  HANDLE Context;
  bool ComInited;

  CAmsiContext(): Context(NULL), ComInited(false) {}
  bool Create()
  {
    ComInited = SUCCEEDED(CoInitializeEx(NULL, COINIT_MULTITHREADED));
    HANDLE c = NULL;
    if (FAILED(g_AmsiInitialize(L"BluntFileBrowser", &c)) || !c)
      return false;
    Context = c;
    return true;
  }
  ~CAmsiContext()
  {
    if (Context)
      g_AmsiUninitialize(Context);
    if (ComInited)
      CoUninitialize();
  }
};

/* We must know that some antivirus really works via AMSI, before we say "no threats".
   We don't send any test virus string to antivirus for that check,
   because the antivirus shows the alert to user for such test.
   Instead we check that there is registered AMSI provider with existing dll file.
   And if it's the provider of Microsoft Defender, the service of Defender must work. */

static bool IsServiceRunning(const wchar_t *name)
{
  bool res = false;
  const SC_HANDLE scm = OpenSCManagerW(NULL, NULL, SC_MANAGER_CONNECT);
  if (scm)
  {
    const SC_HANDLE service = OpenServiceW(scm, name, SERVICE_QUERY_STATUS);
    if (service)
    {
      SERVICE_STATUS status;
      if (QueryServiceStatus(service, &status))
        res = (status.dwCurrentState == SERVICE_RUNNING);
      CloseServiceHandle(service);
    }
    CloseServiceHandle(scm);
  }
  return res;
}

static bool Amsi_IsProviderActive()
{
  static const wchar_t * const k_Defender_Clsid = L"{2781761E-28E0-4109-99FE-B9D127C57AFE}";
  HKEY key;
  if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\AMSI\\Providers", 0,
      KEY_READ | KEY_WOW64_64KEY, &key) != ERROR_SUCCESS)
    return false;
  bool found = false;
  for (DWORD i = 0; !found; i++)
  {
    wchar_t clsid[128];
    DWORD len = Z7_ARRAY_SIZE(clsid);
    if (RegEnumKeyExW(key, i, clsid, &len, NULL, NULL, NULL, NULL) != ERROR_SUCCESS)
      break;
    UString path (L"SOFTWARE\\Classes\\CLSID\\");
    path += clsid;
    path += L"\\InprocServer32";
    HKEY key2;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, path, 0, KEY_READ | KEY_WOW64_64KEY, &key2) != ERROR_SUCCESS)
      continue;
    wchar_t buf[MAX_PATH * 2 + 2];
    DWORD size = sizeof(buf) - sizeof(wchar_t) * 2, type = 0;
    if (RegQueryValueExW(key2, NULL, NULL, &type, (LPBYTE)buf, &size) == ERROR_SUCCESS
        && (type == REG_SZ || type == REG_EXPAND_SZ))
    {
      buf[size / sizeof(wchar_t)] = 0;
      UString dll (buf);
      dll.Trim();
      if (!dll.IsEmpty() && dll[0] == '"')
      {
        dll.DeleteFrontal(1);
        const int q = dll.Find(L'"');
        if (q >= 0)
          dll.DeleteFrom((unsigned)q);
      }
      wchar_t buf2[MAX_PATH * 2 + 2];
      const DWORD len2 = ExpandEnvironmentStringsW(dll, buf2, Z7_ARRAY_SIZE(buf2) - 1);
      if (len2 != 0 && len2 < Z7_ARRAY_SIZE(buf2))
        dll = buf2;
      if (DoesFileExist(dll))
      {
        if (MyStringCompareNoCase(clsid, k_Defender_Clsid) == 0)
          found = IsServiceRunning(L"WinDefend");
        else
          found = true;
      }
    }
    RegCloseKey(key2);
  }
  RegCloseKey(key);
  return found;
}

static bool Amsi_SelfTest(const CAmsiContext &c)
{
  if (!Amsi_IsProviderActive())
    return false;
  // the scan function must work for usual text
  static const char * const k_Clean = "BluntFileBrowser: text for self-test of scan engine";
  return Amsi_ScanBuffer(c.Context, k_Clean, (ULONG)strlen(k_Clean), L"selftest.txt") == 0;
}

static const UInt64 k_Amsi_WholeFile_MaxSize = (UInt64)1 << 29;
static const UInt32 k_Amsi_Chunk = (UInt32)1 << 28;   // it must be multiple of 64 KB
static const UInt32 k_Amsi_Overlap = (UInt32)1 << 20; // it must be multiple of 64 KB

// returns:  1 : detected,  0 : clean,  -1 : file was not scanned,  -2 : cancelled
static int Amsi_ScanFile(const CAmsiContext &c, const UString &path, int opId)
{
  UString path2 = path;
  if (path.Len() >= 240 && path.Len() > 2 && path[1] == ':')
    path2.Insert(0, L"\\\\?\\");
  const HANDLE h = CreateFileW(path2, GENERIC_READ,
      FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
      OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
  if (h == INVALID_HANDLE_VALUE)
    return -1;
  int res = 0;
  LARGE_INTEGER li;
  if (!GetFileSizeEx(h, &li))
    res = -1;
  else if (li.QuadPart != 0)
  {
    const UInt64 size = (UInt64)li.QuadPart;
    const HANDLE map = CreateFileMappingW(h, NULL, PAGE_READONLY, 0, 0, NULL);
    if (!map)
      res = -1;
    else
    {
      UInt64 offset = 0;
      for (;;)
      {
        if (g_Scan_Exit != 0 || g_Scan_CancelId == opId)
        {
          res = -2;
          break;
        }
        UInt64 rem = size - offset;
        if (size > k_Amsi_WholeFile_MaxSize && rem > k_Amsi_Chunk)
          rem = k_Amsi_Chunk;
        const void *view = MapViewOfFile(map, FILE_MAP_READ,
            (DWORD)(offset >> 32), (DWORD)offset, (SIZE_T)rem);
        if (!view)
        {
          res = -1;
          break;
        }
        res = Amsi_ScanBuffer(c.Context, view, (ULONG)rem, path);
        UnmapViewOfFile(view);
        if (res != 0)
          break;
        if (offset + rem >= size)
          break;
        offset += rem - k_Amsi_Overlap;
      }
      CloseHandle(map);
    }
  }
  CloseHandle(h);
  return res;
}


struct CAmsiWork
{
  const UStringVector *Files;
  int OpId;
  HWND Notify;
  volatile LONG Next;
  volatile LONG NumScanned;
  volatile LONG NumFailed;
  volatile LONG Cancelled;
  volatile LONG NumContextErrors;
  CRITICAL_SECTION CS;
  UStringVector ThreatFiles;
};

static void Amsi_WorkLoop(CAmsiWork &w, const CAmsiContext &c)
{
  const unsigned numFiles = w.Files->Size();
  for (;;)
  {
    if (w.Cancelled != 0)
      return;
    const unsigned index = (unsigned)InterlockedIncrement(&w.Next) - 1;
    if (index >= numFiles)
      return;
    const UString &path = (*w.Files)[index];
    const int res = Amsi_ScanFile(c, path, w.OpId);
    if (res == -2)
    {
      InterlockedExchange(&w.Cancelled, 1);
      return;
    }
    if (res == -1)
      InterlockedIncrement(&w.NumFailed);
    else
    {
      InterlockedIncrement(&w.NumScanned);
      if (res == 1)
      {
        EnterCriticalSection(&w.CS);
        w.ThreatFiles.Add(path);
        LeaveCriticalSection(&w.CS);
      }
    }
    if ((index & 0x1F) == 0 || index + 1 == numFiles)
      PostMessageW(w.Notify, k_Msg_ScanProgress, (WPARAM)w.OpId,
          (LPARAM)((UInt64)(index + 1) * 1000 / numFiles));
  }
}

static DWORD WINAPI Amsi_WorkerThread(LPVOID param)
{
  CAmsiWork &w = *(CAmsiWork *)param;
  {
    CAmsiContext c;
    if (c.Create())
      Amsi_WorkLoop(w, c);
    else
      InterlockedIncrement(&w.NumContextErrors);
  }
  return 0;
}

static unsigned GetNumScanThreads(unsigned numFiles)
{
  if (numFiles < 32)
    return 1;
  SYSTEM_INFO si;
  GetSystemInfo(&si);
  unsigned n = (unsigned)si.dwNumberOfProcessors / 2;
  if (n < 1) n = 1;
  if (n > 4) n = 4;
  return n;
}

// returns false, if AMSI engine is not available
static bool Amsi_ScanFiles(const UStringVector &files, CScanJob &job, CScanResult &res)
{
  if (!Amsi_Load())
    return false;
  CAmsiContext c;
  if (!c.Create() || !Amsi_SelfTest(c))
    return false;
  res.Engine = k_ScanEngine_Amsi;

  CAmsiWork w;
  w.Files = &files;
  w.OpId = job.OpId;
  w.Notify = job.Notify;
  w.Next = 0;
  w.NumScanned = 0;
  w.NumFailed = 0;
  w.Cancelled = 0;
  w.NumContextErrors = 0;
  InitializeCriticalSection(&w.CS);

  HANDLE threads[4];
  unsigned numThreads = 0;
  const unsigned numThreadsMax = GetNumScanThreads(files.Size());
  for (unsigned i = 1; i < numThreadsMax; i++)
  {
    const HANDLE h = CreateThread(NULL, 0, Amsi_WorkerThread, &w, 0, NULL);
    if (h)
      threads[numThreads++] = h;
  }
  Amsi_WorkLoop(w, c);
  for (unsigned i = 0; i < numThreads; i++)
  {
    WaitForSingleObject(threads[i], INFINITE);
    CloseHandle(threads[i]);
  }
  DeleteCriticalSection(&w.CS);

  res.NumFiles = (unsigned)w.NumScanned;
  res.NumFailed = (unsigned)w.NumFailed;
  res.ThreatFiles = w.ThreatFiles;
  if (w.Cancelled != 0)
    res.Cancelled = true;
  return true;
}


// ---------- thread ----------

static DWORD WINAPI ScanThread(LPVOID param)
{
  CScanJob *job = (CScanJob *)param;
  CScanResult *res = new CScanResult;
  res->OpId = job->OpId;
  const DWORD startTick = GetTickCount();

  EnterCriticalSection(&g_Scan_CS);

  UStringVector files;
  UStringVector topItems;
  FOR_VECTOR (i, job->Paths)
  {
    const UString &path = job->Paths[i];
    const DWORD attrib = GetFileAttributesW(path);
    if (attrib == INVALID_FILE_ATTRIBUTES)
      continue;
    res->NumItems++;
    topItems.Add(path);
    CollectFiles(path, (attrib & FILE_ATTRIBUTE_DIRECTORY) != 0
        && (attrib & FILE_ATTRIBUTE_REPARSE_POINT) == 0, *res, files, job->OpId);
  }
  res->NumFilesTotal = files.Size();

  if (g_Scan_Exit != 0 || g_Scan_CancelId == job->OpId)
    res->Cancelled = true;
  else if (!Amsi_ScanFiles(files, *job, *res))
  {
    // AMSI doesn't work. So we try Microsoft Defender
    const UString exe = Scan_FindDefender();
    bool ok = !exe.IsEmpty();
    FOR_VECTOR (i, topItems)
    {
      if (!ok)
        break;
      PostMessageW(job->Notify, k_Msg_ScanProgress, (WPARAM)job->OpId,
          (LPARAM)((UInt64)i * 1000 / topItems.Size()));
      UString output;
      const int code = RunDefender(exe, topItems[i], job->OpId, output);
      if (code == -1)
      {
        res->Cancelled = true;
        break;
      }
      if (code == 0)
        continue;
      const unsigned numPrev = res->Threats.Size() + res->ThreatFiles.Size();
      if (code == 2)
        Scan_ParseDefenderOutput(output, res->Threats, res->ThreatFiles);
      if (code != 2 || res->Threats.Size() + res->ThreatFiles.Size() == numPrev)
      {
        /* MpCmdRun.exe returns (2) also for errors. So if there is no information
           about threats, then Defender is disabled, or another antivirus is used. */
        ok = false;
        res->ErrorCode = code;
      }
    }
    if (ok && !res->Cancelled)
    {
      res->Engine = k_ScanEngine_Defender;
      res->NumFiles = files.Size();
    }
  }

  LeaveCriticalSection(&g_Scan_CS);

  res->ElapsedMs = GetTickCount() - startTick;
  const HWND notify = job->Notify;
  delete job;
  if (g_Scan_Exit != 0 || !PostMessageW(notify, k_Msg_ScanDone, 0, (LPARAM)res))
    delete res;
  InterlockedDecrement(&g_Scan_NumThreads);
  return 0;
}


void ScanEngine_Start(HWND notify, int opId, const UStringVector &paths)
{
  if (InterlockedCompareExchange(&g_Scan_CS_Inited, 1, 0) == 0)
    InitializeCriticalSection(&g_Scan_CS);
  CScanJob *job = new CScanJob;
  job->Notify = notify;
  job->OpId = opId;
  job->Paths = paths;
  InterlockedIncrement(&g_Scan_NumThreads);
  const HANDLE h = CreateThread(NULL, 0, ScanThread, job, 0, NULL);
  if (h)
    CloseHandle(h);
  else
  {
    InterlockedDecrement(&g_Scan_NumThreads);
    delete job;
  }
}

void ScanEngine_Cancel(int opId)
{
  InterlockedExchange(&g_Scan_CancelId, (LONG)opId);
}

void ScanEngine_Shutdown()
{
  InterlockedExchange(&g_Scan_Exit, 1);
  // scan threads stop and exit.
  for (unsigned i = 0; i < 100 && g_Scan_NumThreads != 0; i++)
    Sleep(30);
}

}
