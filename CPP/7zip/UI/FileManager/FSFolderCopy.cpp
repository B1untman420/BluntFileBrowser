// FSFolderCopy.cpp

#include "StdAfx.h"

#include "../../../Common/MyWindows.h"

#include <winioctl.h>

#ifdef _MSC_VER
// volatile members are used with Interlocked functions
#pragma warning(disable : 5220)
#endif

#include "../../../Common/Defs.h"
#include "../../../Common/StringConvert.h"
#include "../../../Common/Wildcard.h"

#include "../../../Windows/DLL.h"
#include "../../../Windows/ErrorMsg.h"
#include "../../../Windows/FileDir.h"
#include "../../../Windows/FileName.h"

#include "../../Common/FilePathAutoRename.h"

#include "FSFolder.h"

using namespace NWindows;
using namespace NFile;
using namespace NDir;
using namespace NName;
using namespace NFind;

#ifndef _UNICODE
extern bool g_IsNT;
#endif

namespace NFsFolder {

static const char * const k_CannotCopyDirToAltStream = "Cannot copy folder as alternate stream";


HRESULT CCopyStateIO::MyCopyFile(CFSTR inPath, CFSTR outPath, DWORD attrib)
{
  ErrorFileIndex = -1;
  ErrorMessage.Empty();
  CurrentSize = 0;

  {
    const size_t kBufSize = 1 << 16;
    CByteArr buf(kBufSize);
    
    NIO::CInFile inFile;
    NIO::COutFile outFile;
    
    if (!inFile.Open(inPath))
    {
      ErrorFileIndex = 0;
      return S_OK;
    }
    
    if (!outFile.Create_ALWAYS(outPath))
    {
      ErrorFileIndex = 1;
      return S_OK;
    }
    
    for (;;)
    {
      UInt32 num;
      if (!inFile.Read(buf, kBufSize, num))
      {
        ErrorFileIndex = 0;
        return S_OK;
      }
      if (num == 0)
        break;
      
      UInt32 written = 0;
      if (!outFile.Write(buf, num, written))
      {
        ErrorFileIndex = 1;
        return S_OK;
      }
      if (written != num)
      {
        ErrorMessage = "Write error";
        return S_OK;
      }
      CurrentSize += num;
      if (Progress)
      {
        UInt64 completed = StartPos + CurrentSize;
        RINOK(Progress->SetCompleted(&completed))
      }
    }
  }

  /* SetFileAttrib("path:alt_stream_name") sets attributes for main file "path".
     But we don't want to change attributes of main file, when we write alt stream.
     So we need INVALID_FILE_ATTRIBUTES for alt stream here */
  
  if (attrib != INVALID_FILE_ATTRIBUTES)
    SetFileAttrib(outPath, attrib);

  if (DeleteSrcFile)
  {
    if (!DeleteFileAlways(inPath))
    {
      ErrorFileIndex = 0;
      return S_OK;
    }
  }
  
  return S_OK;
}


/*
static bool IsItWindows2000orHigher()
{
  OSVERSIONINFO versionInfo;
  versionInfo.dwOSVersionInfoSize = sizeof(versionInfo);
  if (!::GetVersionEx(&versionInfo))
    return false;
  return (versionInfo.dwPlatformId == VER_PLATFORM_WIN32_NT) &&
      (versionInfo.dwMajorVersion >= 5);
}
*/

/* BluntFileBrowser fast copy:
   The bytes that were copied are counted in one shared counter (SharedDone),
   because several threads can copy files at the same time.
   Only the main copy thread (IsWalker) calls the progress callback.
   Worker threads only add bytes to the counter and look at the Abort flag. */

struct CProgressInfo
{
  UInt64 TotalSize;
  UInt64 FileSize;
  UInt64 Accounted;   // bytes of current file that are already in (*SharedDone)
  IProgress *Progress;
  HRESULT ProgressResult;
  volatile LONG64 *SharedDone;
  volatile LONG *Abort;
  bool IsWalker;

  void Init() { ProgressResult = S_OK; Accounted = 0; FileSize = 0; }
  UInt64 GetDone() const { return (UInt64)InterlockedExchangeAdd64(SharedDone, 0); }
  void AddDone(UInt64 v) { InterlockedExchangeAdd64(SharedDone, (LONG64)v); }
  // the file was copied: all bytes of file must be counted
  void FinishFile(UInt64 size)
  {
    if (size > Accounted)
      AddDone(size - Accounted);
    Accounted = 0;
  }
  // the copying of file failed: we remove bytes of that file from counter
  void RollbackFile()
  {
    if (Accounted != 0)
      InterlockedExchangeAdd64(SharedDone, -(LONG64)Accounted);
    Accounted = 0;
  }
};

#ifndef PROGRESS_CONTINUE

#define PROGRESS_CONTINUE 0
#define PROGRESS_CANCEL 1

#define COPY_FILE_FAIL_IF_EXISTS 0x00000001

typedef
DWORD
(WINAPI* LPPROGRESS_ROUTINE)(
    LARGE_INTEGER TotalFileSize,
    LARGE_INTEGER TotalBytesTransferred,
    LARGE_INTEGER StreamSize,
    LARGE_INTEGER StreamBytesTransferred,
    DWORD dwStreamNumber,
    DWORD dwCallbackReason,
    HANDLE hSourceFile,
    HANDLE hDestinationFile,
    LPVOID lpData
    );

#endif

static DWORD CALLBACK CopyProgressRoutine(
  LARGE_INTEGER TotalFileSize,          // file size
  LARGE_INTEGER TotalBytesTransferred,  // bytes transferred
  LARGE_INTEGER /* StreamSize */,             // bytes in stream
  LARGE_INTEGER /* StreamBytesTransferred */, // bytes transferred for stream
  DWORD /* dwStreamNumber */,                 // current stream
  DWORD /* dwCallbackReason */,               // callback reason
  HANDLE /* hSourceFile */,                   // handle to source file
  HANDLE /* hDestinationFile */,              // handle to destination file
  LPVOID lpData                         // from CopyFileEx
)
{
  // StreamSize = StreamSize;
  // StreamBytesTransferred = StreamBytesTransferred;
  // dwStreamNumber = dwStreamNumber;
  // dwCallbackReason = dwCallbackReason;

  CProgressInfo &pi = *(CProgressInfo *)lpData;

  {
    const UInt64 cur = (UInt64)TotalBytesTransferred.QuadPart;
    if (cur > pi.Accounted)
    {
      pi.AddDone(cur - pi.Accounted);
      pi.Accounted = cur;
    }
  }

  if (!pi.IsWalker)
    return (*pi.Abort != 0) ? PROGRESS_CANCEL : PROGRESS_CONTINUE;

  if ((UInt64)TotalFileSize.QuadPart > pi.FileSize)
  {
    pi.TotalSize += (UInt64)TotalFileSize.QuadPart - pi.FileSize;
    pi.FileSize = (UInt64)TotalFileSize.QuadPart;
    pi.ProgressResult = pi.Progress->SetTotal(pi.TotalSize);
  }
  const UInt64 completed = pi.GetDone();
  pi.ProgressResult = pi.Progress->SetCompleted(&completed);
  return (pi.ProgressResult == S_OK ? PROGRESS_CONTINUE : PROGRESS_CANCEL);
}

#if !defined(Z7_WIN32_WINNT_MIN) || Z7_WIN32_WINNT_MIN < 0x0500  // win2000
#define Z7_USE_DYN_MoveFileWithProgressW
#endif

#ifdef Z7_USE_DYN_MoveFileWithProgressW
// nt4
typedef BOOL (WINAPI * Func_CopyFileExA)(
    IN LPCSTR lpExistingFileName,
    IN LPCSTR lpNewFileName,
    IN LPPROGRESS_ROUTINE lpProgressRoutine OPTIONAL,
    IN LPVOID lpData OPTIONAL,
    IN LPBOOL pbCancel OPTIONAL,
    IN DWORD dwCopyFlags
    );

// nt4
typedef BOOL (WINAPI * Func_CopyFileExW)(
    IN LPCWSTR lpExistingFileName,
    IN LPCWSTR lpNewFileName,
    IN LPPROGRESS_ROUTINE lpProgressRoutine OPTIONAL,
    IN LPVOID lpData OPTIONAL,
    IN LPBOOL pbCancel OPTIONAL,
    IN DWORD dwCopyFlags
    );

// win2000
typedef BOOL (WINAPI * Func_MoveFileWithProgressW)(
    IN LPCWSTR lpExistingFileName,
    IN LPCWSTR lpNewFileName,
    IN LPPROGRESS_ROUTINE lpProgressRoutine OPTIONAL,
    IN LPVOID lpData OPTIONAL,
    IN DWORD dwFlags
    );
#endif

#ifndef COPY_FILE_NO_BUFFERING
#define COPY_FILE_NO_BUFFERING 0x00001000
#endif

// files that are smaller than this size are copied by worker threads
static const UInt64 k_Pool_FileSize_Max = (UInt64)32 << 20;
// files of this size (or larger) are copied without system cache
/* The system cache is faster for most files (it was tested).
   The copying without cache is useful only for very big files that
   don't fit in memory, where the cache slows down whole system. */
static UInt64 Get_NoBuffering_FileSize_Min()
{
  UInt64 size = (UInt64)4 << 30;
  MEMORYSTATUSEX st;
  st.dwLength = sizeof(st);
  if (GlobalMemoryStatusEx(&st) && st.ullTotalPhys / 2 > size)
    size = st.ullTotalPhys / 2;
  return size;
}
static const unsigned k_Pool_NumThreads_Max = 8;
static const unsigned k_Pool_QueueSize_Max = 512;

class CFastPool;

struct CCopyState
{
  CProgressInfo ProgressInfo;
  IFolderOperationsExtractCallback *Callback;
  bool MoveMode;
  bool UseReadWriteMode;
  bool IsAltStreamsDest;

  DWORD CopyFlags_Extra;
  volatile LONG64 Done;
  volatile LONG AbortFlag;
  CFastPool *Pool;
  FStringVector DirsToRemove; // source dirs that must be removed after moving (if Pool is used)

  void Init_Shared()
  {
    CopyFlags_Extra = 0;
    Done = 0;
    AbortFlag = 0;
    Pool = NULL;
    ProgressInfo.SharedDone = &Done;
    ProgressInfo.Abort = &AbortFlag;
    ProgressInfo.IsWalker = true;
    ProgressInfo.Init();
  }
  void StartPool(const FString &srcPath, const FString &destPath);
  HRESULT CheckPool();
  HRESULT Finish(HRESULT res);
  ~CCopyState();

#ifdef Z7_USE_DYN_MoveFileWithProgressW
private:
  Func_CopyFileExW my_CopyFileExW;
  #ifndef UNDER_CE
  Func_MoveFileWithProgressW my_MoveFileWithProgressW;
  #endif
  #ifndef _UNICODE
  Func_CopyFileExA my_CopyFileExA;
  #endif
public:
  CCopyState();
#endif

  bool CopyFile_NT(const wchar_t *oldFile, const wchar_t *newFile);
  bool CopyFile_Sys(CFSTR oldFile, CFSTR newFile);
  bool MoveFile_Sys(CFSTR oldFile, CFSTR newFile);

  HRESULT CallProgress();

  bool IsCallbackProgressError() { return ProgressInfo.ProgressResult != S_OK; }
};

HRESULT CCopyState::CallProgress()
{
  const UInt64 completed = ProgressInfo.GetDone();
  return ProgressInfo.Progress->SetCompleted(&completed);
}

#ifdef Z7_USE_DYN_MoveFileWithProgressW

CCopyState::CCopyState()
{
  my_CopyFileExW = NULL;
  #ifndef UNDER_CE
  my_MoveFileWithProgressW = NULL;
  #endif
  #ifndef _UNICODE
  my_CopyFileExA = NULL;
  if (!g_IsNT)
  {
      my_CopyFileExA = Z7_GET_PROC_ADDRESS(
    Func_CopyFileExA, ::GetModuleHandleA("kernel32.dll"),
        "CopyFileExA");
  }
  else
  #endif
  {
    const HMODULE module = ::GetModuleHandleW(
      #ifdef UNDER_CE
        L"coredll.dll"
      #else
        L"kernel32.dll"
      #endif
        );
      my_CopyFileExW = Z7_GET_PROC_ADDRESS(
    Func_CopyFileExW, module,
        "CopyFileExW");
    #ifndef UNDER_CE
      my_MoveFileWithProgressW = Z7_GET_PROC_ADDRESS(
    Func_MoveFileWithProgressW, module,
        "MoveFileWithProgressW");
    #endif
  }
}

#endif

/* WinXP-64:
  CopyFileW(fromFile, toFile:altStream)
    OK                       - there are NO alt streams in fromFile
    ERROR_INVALID_PARAMETER  - there are    alt streams in fromFile
*/

bool CCopyState::CopyFile_NT(const wchar_t *oldFile, const wchar_t *newFile)
{
  BOOL cancelFlag = FALSE;
#ifdef Z7_USE_DYN_MoveFileWithProgressW
  if (my_CopyFileExW)
#endif
    return BOOLToBool(
#ifdef Z7_USE_DYN_MoveFileWithProgressW
      my_CopyFileExW
#else
         CopyFileExW
#endif
      (oldFile, newFile, CopyProgressRoutine,
        &ProgressInfo, &cancelFlag, COPY_FILE_FAIL_IF_EXISTS | CopyFlags_Extra));
#ifdef Z7_USE_DYN_MoveFileWithProgressW
  return BOOLToBool(::CopyFileW(oldFile, newFile, TRUE));
#endif
}

bool CCopyState::CopyFile_Sys(CFSTR oldFile, CFSTR newFile)
{
  #ifndef _UNICODE
  if (!g_IsNT)
  {
#ifdef Z7_USE_DYN_MoveFileWithProgressW
    if (my_CopyFileExA)
#endif
    {
      BOOL cancelFlag = FALSE;
      if (
#ifdef Z7_USE_DYN_MoveFileWithProgressW
          my_CopyFileExA
#else
             CopyFileExA
#endif
          (fs2fas(oldFile), fs2fas(newFile),
          CopyProgressRoutine, &ProgressInfo, &cancelFlag, COPY_FILE_FAIL_IF_EXISTS))
        return true;
      if (::GetLastError() != ERROR_CALL_NOT_IMPLEMENTED)
        return false;
    }
    return BOOLToBool(::CopyFile(fs2fas(oldFile), fs2fas(newFile), TRUE));
  }
  else
  #endif
  {
    IF_USE_MAIN_PATH_2(oldFile, newFile)
    {
      if (CopyFile_NT(fs2us(oldFile), fs2us(newFile)))
        return true;
    }
    #ifdef Z7_LONG_PATH
    if (USE_SUPER_PATH_2)
    {
      if (IsCallbackProgressError())
        return false;
      UString superPathOld, superPathNew;
      if (!GetSuperPaths(oldFile, newFile, superPathOld, superPathNew, USE_MAIN_PATH_2))
        return false;
      if (CopyFile_NT(superPathOld, superPathNew))
        return true;
    }
    #endif
    return false;
  }
}

bool CCopyState::MoveFile_Sys(CFSTR oldFile, CFSTR newFile)
{
  #ifndef UNDER_CE
  // if (IsItWindows2000orHigher())
  // {
#ifdef Z7_USE_DYN_MoveFileWithProgressW
    if (my_MoveFileWithProgressW)
#endif
    {
      IF_USE_MAIN_PATH_2(oldFile, newFile)
      {
        if (
#ifdef Z7_USE_DYN_MoveFileWithProgressW
          my_MoveFileWithProgressW
#else
             MoveFileWithProgressW
#endif
          (fs2us(oldFile), fs2us(newFile), CopyProgressRoutine,
            &ProgressInfo, MOVEFILE_COPY_ALLOWED))
          return true;
      }
      #ifdef Z7_LONG_PATH
      if ((!(USE_MAIN_PATH_2) || ::GetLastError() != ERROR_CALL_NOT_IMPLEMENTED) && USE_SUPER_PATH_2)
      {
        if (IsCallbackProgressError())
          return false;
        UString superPathOld, superPathNew;
        if (!GetSuperPaths(oldFile, newFile, superPathOld, superPathNew, USE_MAIN_PATH_2))
          return false;
        if (
#ifdef Z7_USE_DYN_MoveFileWithProgressW
          my_MoveFileWithProgressW
#else
             MoveFileWithProgressW
#endif
            (superPathOld, superPathNew, CopyProgressRoutine,
            &ProgressInfo, MOVEFILE_COPY_ALLOWED))
          return true;
      }
      #endif
      if (::GetLastError() != ERROR_CALL_NOT_IMPLEMENTED)
        return false;
    }
  // }
  // else
  #endif
    return MyMoveFile(oldFile, newFile);
}


// ---------- BluntFileBrowser: pool of threads for small files ----------

struct CFastJob
{
  FString Src;
  FString Dst;
  UInt64 Size;
  bool Move;
};

class CFastPool
{
  CRITICAL_SECTION _cs;
  HANDLE _workSem;
  HANDLE _idleEvent;
  HANDLE _threads[k_Pool_NumThreads_Max];
  unsigned _numThreads;
  CObjectVector<CFastJob> _queue;
  unsigned _head;
  unsigned _pending;
  volatile LONG _exit;

  volatile LONG64 *_done;
  volatile LONG *_abort;

  static DWORD WINAPI ThreadFunc(LPVOID param)
  {
    ((CFastPool *)param)->WorkerLoop();
    return 0;
  }

  void WorkerLoop();

public:
  bool ErrorDefined;
  UString ErrorMessage;
  FString ErrorPath;

  CFastPool(volatile LONG64 *done, volatile LONG *abortFlag):
      _workSem(NULL), _idleEvent(NULL), _numThreads(0), _head(0), _pending(0), _exit(0),
      _done(done), _abort(abortFlag), ErrorDefined(false)
  {
    InitializeCriticalSection(&_cs);
  }

  bool Create(unsigned numThreads)
  {
    _workSem = CreateSemaphoreW(NULL, 0, 0x7fffffff, NULL);
    _idleEvent = CreateEventW(NULL, TRUE, TRUE, NULL);
    if (!_workSem || !_idleEvent)
      return false;
    if (numThreads > k_Pool_NumThreads_Max)
      numThreads = k_Pool_NumThreads_Max;
    for (unsigned i = 0; i < numThreads; i++)
    {
      const HANDLE h = CreateThread(NULL, 0, ThreadFunc, this, 0, NULL);
      if (!h)
        break;
      _threads[_numThreads++] = h;
    }
    return _numThreads != 0;
  }

  void Submit(const FString &src, const FString &dst, UInt64 size, bool move)
  {
    for (;;)
    {
      EnterCriticalSection(&_cs);
      const unsigned num = _queue.Size() - _head;
      LeaveCriticalSection(&_cs);
      if (num < k_Pool_QueueSize_Max || *_abort != 0)
        break;
      Sleep(1);
    }
    EnterCriticalSection(&_cs);
    if (_head != 0 && _head == _queue.Size())
    {
      _queue.Clear();
      _head = 0;
    }
    CFastJob &job = _queue.AddNew();
    job.Src = src;
    job.Dst = dst;
    job.Size = size;
    job.Move = move;
    _pending++;
    ResetEvent(_idleEvent);
    LeaveCriticalSection(&_cs);
    ReleaseSemaphore(_workSem, 1, NULL);
  }

  // returns true, if all submitted files were processed
  bool WaitIdle(DWORD timeoutMs)
  {
    return WaitForSingleObject(_idleEvent, timeoutMs) == WAIT_OBJECT_0;
  }

  void Stop()
  {
    if (_numThreads != 0)
    {
      WaitForSingleObject(_idleEvent, INFINITE);
      InterlockedExchange(&_exit, 1);
      ReleaseSemaphore(_workSem, (LONG)_numThreads, NULL);
      WaitForMultipleObjects(_numThreads, _threads, TRUE, INFINITE);
      for (unsigned i = 0; i < _numThreads; i++)
        CloseHandle(_threads[i]);
      _numThreads = 0;
    }
  }

  ~CFastPool()
  {
    InterlockedExchange(_abort, 1);
    Stop();
    if (_workSem) CloseHandle(_workSem);
    if (_idleEvent) CloseHandle(_idleEvent);
    DeleteCriticalSection(&_cs);
  }
};

void CFastPool::WorkerLoop()
{
  CCopyState state;
  state.Init_Shared();
  state.ProgressInfo.SharedDone = _done;
  state.ProgressInfo.Abort = _abort;
  state.ProgressInfo.IsWalker = false;
  state.ProgressInfo.Progress = NULL;
  state.ProgressInfo.TotalSize = 0;
  state.Callback = NULL;
  state.MoveMode = false;
  state.UseReadWriteMode = false;
  state.IsAltStreamsDest = false;

  for (;;)
  {
    WaitForSingleObject(_workSem, INFINITE);
    if (_exit != 0)
      return;
    FString src, dst;
    UInt64 size;
    bool move;
    {
      EnterCriticalSection(&_cs);
      const CFastJob &job = _queue[_head++];
      src = job.Src;
      dst = job.Dst;
      size = job.Size;
      move = job.Move;
      LeaveCriticalSection(&_cs);
    }
    if (*_abort == 0)
    {
      state.ProgressInfo.Init();
      state.ProgressInfo.FileSize = size;
      const bool res = move ?
          state.MoveFile_Sys(src, dst) :
          state.CopyFile_Sys(src, dst);
      if (res)
        state.ProgressInfo.FinishFile(size);
      else
      {
        const DWORD errorCode = ::GetLastError();
        state.ProgressInfo.RollbackFile();
        if (*_abort == 0)
        {
          EnterCriticalSection(&_cs);
          if (!ErrorDefined)
          {
            ErrorDefined = true;
            ErrorMessage = NError::MyFormatMessage(errorCode == 0 ? (DWORD)E_FAIL : errorCode);
            ErrorPath = dst;
          }
          LeaveCriticalSection(&_cs);
          InterlockedExchange(_abort, 1);
        }
      }
    }
    EnterCriticalSection(&_cs);
    if (--_pending == 0)
      SetEvent(_idleEvent);
    LeaveCriticalSection(&_cs);
  }
}


enum
{
  k_DriveKind_Hdd,      // seek penalty: we don't use parallel copying
  k_DriveKind_Unknown,
  k_DriveKind_Net,
  k_DriveKind_Ssd
};

static unsigned GetDriveKind(const FString &pathF)
{
  UString path = fs2us(pathF);
  if (path.IsPrefixedBy_Ascii_NoCase("\\\\?\\UNC\\"))
    return k_DriveKind_Net;
  if (path.IsPrefixedBy_Ascii_NoCase("\\\\?\\"))
    path.DeleteFrontal(4);
  if (path.Len() >= 2 && path[0] == '\\' && path[1] == '\\')
    return k_DriveKind_Net;
  if (path.Len() < 2 || path[1] != ':')
    return k_DriveKind_Unknown;
  wchar_t root[4] = { path[0], ':', '\\', 0 };
  const UINT type = GetDriveTypeW(root);
  if (type == DRIVE_REMOTE)
    return k_DriveKind_Net;
  if (type == DRIVE_RAMDISK)
    return k_DriveKind_Ssd;
  if (type != DRIVE_FIXED)
    return k_DriveKind_Hdd; // removable / cd : we don't use threads
  wchar_t vol[8] = { '\\', '\\', '.', '\\', path[0], ':', 0 };
  const HANDLE h = CreateFileW(vol, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
  if (h == INVALID_HANDLE_VALUE)
    return k_DriveKind_Unknown;
  STORAGE_PROPERTY_QUERY query;
  memset(&query, 0, sizeof(query));
  query.PropertyId = StorageDeviceSeekPenaltyProperty;
  query.QueryType = PropertyStandardQuery;
  DEVICE_SEEK_PENALTY_DESCRIPTOR desc;
  memset(&desc, 0, sizeof(desc));
  DWORD returned = 0;
  const BOOL ok = DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY,
      &query, sizeof(query), &desc, sizeof(desc), &returned, NULL);
  CloseHandle(h);
  if (!ok || returned < sizeof(desc))
    return k_DriveKind_Unknown;
  return desc.IncursSeekPenalty ? k_DriveKind_Hdd : k_DriveKind_Ssd;
}

static unsigned GetNumCopyThreads(const FString &srcPath, const FString &destPath)
{
  const unsigned k1 = GetDriveKind(srcPath);
  const unsigned k2 = GetDriveKind(destPath);
  const unsigned k = (k1 < k2) ? k1 : k2;
  if (k == k_DriveKind_Hdd)
    return 1;
  if (k == k_DriveKind_Unknown)
    return 2;
  if (k == k_DriveKind_Net)
    return 4;
  SYSTEM_INFO si;
  GetSystemInfo(&si);
  unsigned n = (unsigned)si.dwNumberOfProcessors;
  if (n < 2) n = 2;
  if (n > k_Pool_NumThreads_Max) n = k_Pool_NumThreads_Max;
  return n;
}

void CCopyState::StartPool(const FString &srcPath, const FString &destPath)
{
  if (UseReadWriteMode)
    return;
  const unsigned numThreads = GetNumCopyThreads(srcPath, destPath);
  if (numThreads < 2)
    return;
  Pool = new CFastPool(&Done, &AbortFlag);
  if (!Pool->Create(numThreads))
  {
    delete Pool;
    Pool = NULL;
  }
}

CCopyState::~CCopyState()
{
  delete Pool;
}

HRESULT CCopyState::CheckPool()
{
  if (Pool && AbortFlag != 0)
    return E_ABORT;
  return S_OK;
}

static HRESULT SendMessageError(IFolderOperationsExtractCallback *callback,
    const wchar_t *message, const FString &fileName)
{
  UString s = message;
  s += " : ";
  s += fs2us(fileName);
  return callback->ShowMessage(s);
}

static HRESULT SendMessageError(IFolderOperationsExtractCallback *callback,
    const char *message, const FString &fileName)
{
  return SendMessageError(callback, MultiByteToUnicodeString(message), fileName);
}

static DWORD Return_LastError_or_FAIL()
{
  DWORD errorCode = GetLastError();
  if (errorCode == 0)
    errorCode = (DWORD)E_FAIL;
  return errorCode;
}

static UString GetLastErrorMessage()
{
  return NError::MyFormatMessage(Return_LastError_or_FAIL());
}

HRESULT SendLastErrorMessage(IFolderOperationsExtractCallback *callback, const FString &fileName)
{
  return SendMessageError(callback, GetLastErrorMessage(), fileName);
}

HRESULT CCopyState::Finish(HRESULT res)
{
  if (Pool)
  {
    if (res != S_OK)
      InterlockedExchange(&AbortFlag, 1);
    while (!Pool->WaitIdle(30))
    {
      if (res == S_OK && AbortFlag == 0)
      {
        const HRESULT res2 = CallProgress();
        if (res2 != S_OK)
        {
          res = res2;
          InterlockedExchange(&AbortFlag, 1);
        }
      }
    }
    Pool->Stop();
    if (Pool->ErrorDefined)
    {
      SendMessageError(Callback, Pool->ErrorMessage, Pool->ErrorPath);
      res = E_ABORT;
    }
    else if (res == S_OK && AbortFlag != 0)
      res = E_ABORT;
    delete Pool;
    Pool = NULL;
  }
  if (res == S_OK)
  {
    FOR_VECTOR (i, DirsToRemove)
      if (!RemoveDir(DirsToRemove[i]))
      {
        SendMessageError(Callback, "Cannot remove folder", DirsToRemove[i]);
        return E_ABORT;
      }
    res = CallProgress();
  }
  return res;
}


static HRESULT CopyFile_Ask(
    CCopyState &state,
    const FString &srcPath,
    const CFileInfo &srcFileInfo,
    const FString &destPath)
{
  RINOK(state.CheckPool())
  if (AreEqual_FilePaths_FString(destPath, srcPath))
  {
    RINOK(SendMessageError(state.Callback,
        state.MoveMode ?
          "Cannot move file onto itself" :
          "Cannot copy file onto itself"
        , destPath))
    return E_ABORT;
  }

  Int32 writeAskResult;
  CMyComBSTR destPathResult;
  RINOK(state.Callback->AskWrite(
      fs2us(srcPath),
      BoolToInt(false),
      &srcFileInfo.MTime, &srcFileInfo.Size,
      fs2us(destPath),
      &destPathResult,
      &writeAskResult))
  
  if (IntToBool(writeAskResult))
  {
    FString destPathNew = us2fs((LPCOLESTR)destPathResult);
    RINOK(state.Callback->SetCurrentFilePath(fs2us(srcPath)))

    if (state.UseReadWriteMode)
    {
      NFsFolder::CCopyStateIO state2;
      state2.Progress = state.Callback;
      state2.DeleteSrcFile = state.MoveMode;
      state2.TotalSize = state.ProgressInfo.TotalSize;
      state2.StartPos = state.ProgressInfo.GetDone();

      RINOK(state2.MyCopyFile(srcPath, destPathNew,
          state.IsAltStreamsDest ? INVALID_FILE_ATTRIBUTES: srcFileInfo.Attrib))
      
      if (state2.ErrorFileIndex >= 0)
      {
        if (state2.ErrorMessage.IsEmpty())
          state2.ErrorMessage = GetLastErrorMessage();
        FString errorName;
        if (state2.ErrorFileIndex == 0)
          errorName = srcPath;
        else
          errorName = destPathNew;
        RINOK(SendMessageError(state.Callback, state2.ErrorMessage, errorName))
        return E_ABORT;
      }
      state.ProgressInfo.AddDone(state2.CurrentSize);
    }
    else if (state.Pool && srcFileInfo.Size < k_Pool_FileSize_Max)
    {
      // small file: one of worker threads will copy it
      state.Pool->Submit(srcPath, destPathNew, srcFileInfo.Size, state.MoveMode);
    }
    else
    {
      state.ProgressInfo.FileSize = srcFileInfo.Size;
      state.ProgressInfo.Accounted = 0;
      bool res;
      if (state.MoveMode)
        res = state.MoveFile_Sys(srcPath, destPathNew);
      else
      {
        state.CopyFlags_Extra = (srcFileInfo.Size >= Get_NoBuffering_FileSize_Min()) ?
            (DWORD)COPY_FILE_NO_BUFFERING : 0;
        res = state.CopyFile_Sys(srcPath, destPathNew);
        if (!res && state.CopyFlags_Extra != 0
            && state.ProgressInfo.ProgressResult == S_OK)
        {
          const DWORD e = GetLastError();
          if (e == ERROR_INVALID_PARAMETER || e == ERROR_NOT_SUPPORTED || e == ERROR_INVALID_FUNCTION)
          {
            // the target doesn't support unbuffered copying
            state.ProgressInfo.RollbackFile();
            state.CopyFlags_Extra = 0;
            res = state.CopyFile_Sys(srcPath, destPathNew);
          }
        }
        state.CopyFlags_Extra = 0;
      }
      if (!res)
      {
        const DWORD e = GetLastError();
        state.ProgressInfo.RollbackFile();
        SetLastError(e);
      }
      RINOK(state.ProgressInfo.ProgressResult)
      if (!res)
      {
        const DWORD errorCode = GetLastError();
        UString errorMessage = NError::MyFormatMessage(Return_LastError_or_FAIL());
        if (errorCode == ERROR_INVALID_PARAMETER)
        {
          NFind::CFileInfo fi;
          if (fi.Find(srcPath) &&
              fi.Size > (UInt32)(Int32)-1)
          {
            // bool isFsDetected = false;
            // if (NSystem::Is_File_LimitedBy_4GB(destPathNew, isFsDetected) || !isFsDetected)
              errorMessage += " File size exceeds 4 GB";
          }
        }

        // GetLastError() is ERROR_REQUEST_ABORTED in case of PROGRESS_CANCEL.
        RINOK(SendMessageError(state.Callback, errorMessage, destPathNew))
        return E_ABORT;
      }
      state.ProgressInfo.FinishFile(state.ProgressInfo.FileSize);
    }
  }
  else
  {
    if (state.ProgressInfo.TotalSize >= srcFileInfo.Size)
    {
      state.ProgressInfo.TotalSize -= srcFileInfo.Size;
      RINOK(state.ProgressInfo.Progress->SetTotal(state.ProgressInfo.TotalSize))
    }
  }
  return state.CallProgress();
}

static FString CombinePath(const FString &folderPath, const FString &fileName)
{
  FString s (folderPath);
  s.Add_PathSepar(); // FCHAR_PATH_SEPARATOR
  s += fileName;
  return s;
}

static bool IsDestChild(const FString &src, const FString &dest)
{
  unsigned len = src.Len();
  if (dest.Len() < len)
    return false;
  if (dest.Len() != len && dest[len] != FCHAR_PATH_SEPARATOR)
    return false;
  return AreEqual_FilePaths_FString(dest.Left(len), src);
}

static HRESULT CopyFolder(
    CCopyState &state,
    const FString &srcPath,   // without TAIL separator
    const FString &destPath)  // without TAIL separator
{
  RINOK(state.CallProgress())

  if (IsDestChild(srcPath, destPath))
  {
    RINOK(SendMessageError(state.Callback,
        state.MoveMode ?
          "Cannot copy folder onto itself" :
          "Cannot move folder onto itself"
        , destPath))
    return E_ABORT;
  }

  if (state.MoveMode)
  {
    if (state.MoveFile_Sys(srcPath, destPath))
      return S_OK;

    // MSDN: MoveFile() fails for dirs on different volumes.
  }

  if (!CreateComplexDir(destPath))
  {
    RINOK(SendMessageError(state.Callback, "Cannot create folder", destPath))
    return E_ABORT;
  }

  CEnumerator enumerator;
  enumerator.SetDirPrefix(CombinePath(srcPath, FString()));
  
  for (;;)
  {
    NFind::CFileInfo fi;
    bool found;
    if (!enumerator.Next(fi, found))
    {
      SendLastErrorMessage(state.Callback, srcPath);
      return S_OK;
    }
    if (!found)
      break;
    const FString srcPath2 = CombinePath(srcPath, fi.Name);
    const FString destPath2 = CombinePath(destPath, fi.Name);
    if (fi.IsDir())
    {
      RINOK(CopyFolder(state, srcPath2, destPath2))
    }
    else
    {
      RINOK(CopyFile_Ask(state, srcPath2, fi, destPath2))
    }
  }

  if (state.MoveMode)
  {
    if (state.Pool)
    {
      // worker threads still can move files from that folder. So we remove folder later.
      state.DirsToRemove.Add(srcPath);
    }
    else if (!RemoveDir(srcPath))
    {
      RINOK(SendMessageError(state.Callback, "Cannot remove folder", srcPath))
      return E_ABORT;
    }
  }
  
  return S_OK;
}

Z7_COM7F_IMF(CFSFolder::CopyTo(Int32 moveMode, const UInt32 *indices, UInt32 numItems,
    Int32 /* includeAltStreams */, Int32 /* replaceAltStreamColon */,
    const wchar_t *path, IFolderOperationsExtractCallback *callback))
{
  if (numItems == 0)
    return S_OK;

  const FString destPath = us2fs(path);
  if (destPath.IsEmpty())
    return E_INVALIDARG;

  const bool isAltDest = NName::IsAltPathPrefix(destPath);
  const bool isDirectPath = (!isAltDest && !IsPathSepar(destPath.Back()));

  if (isDirectPath)
    if (numItems > 1)
      return E_INVALIDARG;

  CFsFolderStat stat;
  stat.Progress = callback;

  UInt32 i;
  for (i = 0; i < numItems; i++)
  {
    const UInt32 index = indices[i];
    /*
    if (index >= Files.Size())
    {
      size += Streams[index - Files.Size()].Size;
      // numFiles++;
      continue;
    }
    */
    const CDirItem &fi = Files[index];
    if (fi.IsDir())
    {
      if (!isAltDest)
      {
        stat.Path = _path;
        stat.Path += GetRelPath(fi);
        RINOK(stat.Enumerate())
      }
      stat.NumFolders++;
    }
    else
    {
      stat.NumFiles++;
      stat.Size += fi.Size;
    }
  }

  /*
  if (stat.NumFolders != 0 && isAltDest)
    return E_NOTIMPL;
  */

  RINOK(callback->SetTotal(stat.Size))
  RINOK(callback->SetNumFiles(stat.NumFiles))

  UInt64 completedSize = 0;
  RINOK(callback->SetCompleted(&completedSize))

  CCopyState state;
  state.Init_Shared();
  state.ProgressInfo.TotalSize = stat.Size;
  state.ProgressInfo.Progress = callback;
  state.Callback = callback;
  state.MoveMode = IntToBool(moveMode);
  state.IsAltStreamsDest = isAltDest;
  /* CopyFileW(fromFile, toFile:altStream) returns ERROR_INVALID_PARAMETER,
       if there are alt streams in fromFile.
     So we don't use CopyFileW() for alt Streams. */
  state.UseReadWriteMode = isAltDest;
  if (stat.NumFiles > 1)
    state.StartPool(_path, destPath);

  HRESULT res = S_OK;

  for (i = 0; i < numItems && res == S_OK; i++)
  {
    const UInt32 index = indices[i];
    if (index >= (UInt32)Files.Size())
      continue;
    const CDirItem &fi = Files[index];
    FString destPath2 = destPath;
    if (!isDirectPath)
      destPath2 += fi.Name;
    FString srcPath;
    GetFullPath(fi, srcPath);
  
    if (fi.IsDir())
    {
      if (isAltDest)
        res = SendMessageError(callback, k_CannotCopyDirToAltStream, srcPath);
      else
        res = CopyFolder(state, srcPath, destPath2);
    }
    else
      res = CopyFile_Ask(state, srcPath, fi, destPath2);
  }
  return state.Finish(res);
}



/* we can call CopyFileSystemItems() from CDropTarget::Drop() */

HRESULT CopyFileSystemItems(
    const UStringVector &itemsPaths,
    const FString &destDirPrefix,
    bool moveMode,
    IFolderOperationsExtractCallback *callback)
{
  if (itemsPaths.IsEmpty())
    return S_OK;

  if (destDirPrefix.IsEmpty())
    return E_INVALIDARG;

  const bool isAltDest = NName::IsAltPathPrefix(destDirPrefix);

  CFsFolderStat stat;
  stat.Progress = callback;

 {
  FOR_VECTOR (i, itemsPaths)
  {
    const UString &path = itemsPaths[i];
    CFileInfo fi;
    if (!fi.Find(us2fs(path)))
      continue;
    if (fi.IsDir())
    {
      if (!isAltDest)
      {
        stat.Path = us2fs(path);
        RINOK(stat.Enumerate())
      }
      stat.NumFolders++;
    }
    else
    {
      stat.NumFiles++;
      stat.Size += fi.Size;
    }
  }
 }

  /*
  if (stat.NumFolders != 0 && isAltDest)
    return E_NOTIMPL;
  */

  RINOK(callback->SetTotal(stat.Size))
  // RINOK(progress->SetNumFiles(stat.NumFiles));

  UInt64 completedSize = 0;
  RINOK(callback->SetCompleted(&completedSize))

  CCopyState state;
  state.Init_Shared();
  state.ProgressInfo.TotalSize = stat.Size;
  state.ProgressInfo.Progress = callback;
  state.Callback = callback;
  state.MoveMode = moveMode;
  state.IsAltStreamsDest = isAltDest;
  /* CopyFileW(fromFile, toFile:altStream) returns ERROR_INVALID_PARAMETER,
       if there are alt streams in fromFile.
     So we don't use CopyFileW() for alt Streams. */
  state.UseReadWriteMode = isAltDest;
  if (stat.NumFiles > 1)
    state.StartPool(us2fs(itemsPaths[0]), destDirPrefix);

  HRESULT res = S_OK;

  for (unsigned i = 0; i < itemsPaths.Size() && res == S_OK; i++)
  {
    const UString path = itemsPaths[i];
    CFileInfo fi;
  
    if (!fi.Find(us2fs(path)))
    {
      res = SendMessageError(callback, "Cannot find the file", us2fs(path));
      continue;
    }

    FString destPath = destDirPrefix;
    destPath += fi.Name;
  
    if (fi.IsDir())
    {
      if (isAltDest)
        res = SendMessageError(callback, k_CannotCopyDirToAltStream, us2fs(path));
      else
        res = CopyFolder(state, us2fs(path), destPath);
    }
    else
      res = CopyFile_Ask(state, us2fs(path), fi, destPath);
  }
  return state.Finish(res);
}


/* we don't use CFSFolder::CopyFrom() because the caller of CopyFrom()
   is optimized for IFolderArchiveUpdateCallback interface,
   but we want to use IFolderOperationsExtractCallback interface instead */

Z7_COM7F_IMF(CFSFolder::CopyFrom(Int32 /* moveMode */, const wchar_t * /* fromFolderPath */,
    const wchar_t * const * /* itemsPaths */, UInt32 /* numItems */, IProgress * /* progress */))
{
  /*
  Z7_DECL_CMyComPtr_QI_FROM(
      IFolderOperationsExtractCallback,
      callback, progress)
  if (!callback)
    return E_NOTIMPL;
  return CopyFileSystemItems(_path,
      moveMode, fromDirPrefix,
      itemsPaths, numItems, callback);
  */
  return E_NOTIMPL;
}

Z7_COM7F_IMF(CFSFolder::CopyFromFile(UInt32 /* index */, const wchar_t * /* fullFilePath */, IProgress * /* progress */))
{
  return E_NOTIMPL;
}

}
