// BluntShell.cpp

#include "StdAfx.h"

#include "../../../Common/MyWindows.h"

#include <shellapi.h>

#include "../../../Common/MyString.h"

#include "../Common/ArchiveName.h"
#include "../Common/CompressCall.h"

#include "BluntShell.h"
#include "BluntUI.h"

extern HINSTANCE g_hInstance;

namespace NBlunt {

/* Windows starts a separate process for each selected item.
   The first process collects the paths from all other processes,
   and then it creates one archive for all items. */

static const wchar_t * const k_Class = L"BluntFileBrowser::MakeBzip";
static const UINT k_Collect_Ms = 700;
static const ULONG_PTR k_CopyData_Path = 0x425A4950;

static UStringVector g_Paths;
static HANDLE g_Mutex;

static LRESULT CALLBACK Collect_WndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
  switch (message)
  {
    case WM_COPYDATA:
    {
      const COPYDATASTRUCT *cd = (const COPYDATASTRUCT *)lParam;
      if (!cd || cd->dwData != k_CopyData_Path || !cd->lpData || cd->cbData < sizeof(wchar_t)
          || cd->cbData % sizeof(wchar_t) != 0)
        return FALSE;
      const wchar_t *p = (const wchar_t *)cd->lpData;
      if (p[cd->cbData / sizeof(wchar_t) - 1] != 0)
        return FALSE;
      g_Paths.Add(UString(p));
      SetTimer(hwnd, 1, k_Collect_Ms, NULL);
      return TRUE;
    }
    case WM_TIMER:
      // another process can hold the mutex, while it sends new path to us
      if (WaitForSingleObject(g_Mutex, 0) == WAIT_TIMEOUT)
      {
        SetTimer(hwnd, 1, 50, NULL);
        return 0;
      }
      KillTimer(hwnd, 1);
      DestroyWindow(hwnd);
      ReleaseMutex(g_Mutex);
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProcW(hwnd, message, wParam, lParam);
}

static bool SendPaths(HWND hwnd)
{
  FOR_VECTOR (i, g_Paths)
  {
    COPYDATASTRUCT cd;
    cd.dwData = k_CopyData_Path;
    cd.cbData = (DWORD)((g_Paths[i].Len() + 1) * sizeof(wchar_t));
    cd.lpData = (void *)g_Paths[i].Ptr_non_const();
    DWORD_PTR res = 0;
    if (!SendMessageTimeoutW(hwnd, WM_COPYDATA, 0, (LPARAM)&cd, SMTO_ABORTIFHUNG, 5000, &res) || !res)
    {
      g_Paths.DeleteFrontal(i); // these paths were sent already
      return false;
    }
  }
  return true;
}

// returns false, if another process will do the work
static bool CollectPaths()
{
  g_Mutex = CreateMutexW(NULL, FALSE, L"Local\\BluntFileBrowser.MakeBzip");
  if (!g_Mutex)
    return true;
  WaitForSingleObject(g_Mutex, 10000);
  const HWND other = FindWindowExW(HWND_MESSAGE, NULL, k_Class, NULL);
  if (other && SendPaths(other))
  {
    ReleaseMutex(g_Mutex);
    return false;
  }
  WNDCLASSW wc;
  memset(&wc, 0, sizeof(wc));
  wc.lpfnWndProc = Collect_WndProc;
  wc.hInstance = g_hInstance;
  wc.lpszClassName = k_Class;
  RegisterClassW(&wc);
  const HWND hwnd = CreateWindowExW(0, k_Class, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, g_hInstance, NULL);
  if (hwnd)
    SetTimer(hwnd, 1, k_Collect_Ms, NULL);
  ReleaseMutex(g_Mutex);
  if (hwnd)
  {
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0)
      DispatchMessageW(&msg);
  }
  return true;
}

bool Shell_ProcessCommand()
{
  int num = 0;
  LPWSTR *args = CommandLineToArgvW(GetCommandLineW(), &num);
  if (!args)
    return false;
  const bool isBzip = (num >= 2 && lstrcmpW(args[1], L"--bzip") == 0);
  const bool isHere = (num >= 2 && lstrcmpW(args[1], L"--extract-here") == 0);
  const bool isTo = (num >= 2 && lstrcmpW(args[1], L"--extract-to") == 0);
  const bool isCommand = isBzip || isHere || isTo;
  if (isCommand)
    for (int i = 2; i < num; i++)
      if (GetFileAttributesW(args[i]) != INVALID_FILE_ATTRIBUTES)
        g_Paths.Add(UString(args[i]));
  LocalFree(args);
  if (!isCommand)
    return false;
  if (!isBzip)
  {
    if (g_Paths.IsEmpty())
      return true;
    Shell_Begin();
    FOR_VECTOR (i, g_Paths)
    {
      UStringVector one;
      one.Add(g_Paths[i]);
      UString dir = g_Paths[i].Left((unsigned)(g_Paths[i].ReverseFind_PathSepar() + 1));
      if (isTo)
        dir += L"*\\"; // "*" will be replaced with the name of archive
      ExtractArchives(one, dir, false, isTo, (UInt32)(Int32)-1);
    }
    Shell_WaitOperations();
    return true;
  }
  if (g_Paths.IsEmpty() || !CollectPaths())
    return true;

  const UString dir = g_Paths[0].Left((unsigned)(g_Paths[0].ReverseFind_PathSepar() + 1));
  UString baseName;
  const UString arcName = CreateArchiveName(g_Paths, false, NULL, baseName);
  UString name = arcName;
  // we don't change existing archive
  for (unsigned i = 2; i < 1000
      && GetFileAttributesW(dir + name + L".bzip") != INVALID_FILE_ATTRIBUTES; i++)
  {
    name = arcName;
    name += L" (";
    name.Add_UInt32(i);
    name += L")";
  }
  Shell_Begin();
  CompressFiles(dir, name + L".bzip", UString(L"bzip"), false, g_Paths, false, false, false);
  Shell_WaitOperations();
  return true;
}

}
