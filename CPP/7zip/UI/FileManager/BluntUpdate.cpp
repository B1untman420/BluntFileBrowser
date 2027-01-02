// BluntUpdate.cpp

#include "StdAfx.h"

#ifdef _MSC_VER
#pragma warning(disable : 5220 4365 4514 4571 4625 4626 4710 4711 4820 5026 5027 5039 5045 4061 4062 4191 4774 4668 4355)
#endif

#include "../../../Common/MyWindows.h"

#include <winhttp.h>
#include <bcrypt.h>

#include "../../../Common/StringConvert.h"

#include "BluntUpdate.h"
#include "BluntVersion.h"

namespace NBlunt {

static const wchar_t * const k_Host = L"api.github.com";
static const wchar_t * const k_Path = L"/repos/B1untman420/BluntFileBrowser/releases/latest";
static const char * const k_UrlPrefix = "https://github.com/B1untman420/BluntFileBrowser/releases/download/";
static const char * const k_AssetName = "\"name\":\"BluntFileBrowser-Setup.zip\"";
static const wchar_t * const k_ZipName = L"BluntFileBrowser-Setup.zip";
static const UInt32 k_JsonSize_Max = 1 << 20;
static const UInt32 k_ZipSize_Max = 200 << 20;

// ---------- parsing ----------

// "v1.2.3" or "1.2.3"
bool Update_ParseVersion(const char *s, UInt32 v[3])
{
  if (*s == 'v')
    s++;
  for (unsigned i = 0; i < 3; i++)
  {
    if (*s < '0' || *s > '9')
      return false;
    UInt32 n = 0;
    for (; *s >= '0' && *s <= '9'; s++)
    {
      n = n * 10 + (UInt32)(*s - '0');
      if (n > 100000)
        return false;
    }
    v[i] = n;
    if (i != 2 && *s++ != '.')
      return false;
  }
  return *s == 0;
}

// it finds ("key":"value") after (start)
static bool Json_GetString(const AString &json, unsigned start, const char *key, AString &value)
{
  AString k ("\"");
  k += key;
  k += "\":\"";
  const int pos = json.Find(k, start);
  if (pos < 0)
    return false;
  const unsigned p = (unsigned)pos + k.Len();
  const int end = json.Find('"', p);
  if (end < 0)
    return false;
  value = json.Mid(p, (unsigned)end - p);
  return value.Find('\\') < 0; // we don't need escaped strings here
}

static int HexVal(char c)
{
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

UString Update_ParseRelease(const AString &json, CUpdateInfo &info)
{
  const UString bad (L"The answer from GitHub was not understood.");
  info.IsNewer = false;
  AString tag;
  UInt32 cur[3], v[3];
  if (!Json_GetString(json, 0, "tag_name", tag)
      || !Update_ParseVersion(tag, v)
      || !Update_ParseVersion(BLUNT_VERSION, cur))
    return bad;
  info.Version = GetUnicodeString(tag[0] == 'v' ? tag.Ptr(1) : tag.Ptr());
  for (unsigned i = 0; i < 3; i++)
    if (v[i] != cur[i])
    {
      info.IsNewer = (v[i] > cur[i]);
      break;
    }
  if (!info.IsNewer)
    return UString();

  const int asset = json.Find(k_AssetName);
  AString url, digest;
  if (asset < 0
      || !Json_GetString(json, (unsigned)asset, "browser_download_url", url)
      || !Json_GetString(json, (unsigned)asset, "digest", digest))
    return UString(L"The new version has no file that can be installed automatically.");
  // we load only the files of our releases
  if (!url.IsPrefixedBy(k_UrlPrefix) || !digest.IsPrefixedBy("sha256:") || digest.Len() != 7 + 64)
    return bad;
  for (unsigned i = 0; i < 32; i++)
  {
    const int a = HexVal(digest[7 + i * 2]);
    const int b = HexVal(digest[7 + i * 2 + 1]);
    if (a < 0 || b < 0)
      return bad;
    info.Sha256[i] = (Byte)(a * 16 + b);
  }
  info.Url = GetUnicodeString(url);
  return UString();
}


// ---------- network ----------

struct CInternet
{
  HINTERNET H;
  CInternet(HINTERNET h): H(h) {}
  ~CInternet() { if (H) WinHttpCloseHandle(H); }
};

// the data is written to (file), if (file) is not NULL
static UString Http_Get(const wchar_t *host, const wchar_t *path, UInt32 maxSize, AString *text, HANDLE file)
{
  const UString noNet (L"GitHub can not be reached. Check your internet connection.");
  CInternet session(WinHttpOpen(L"BluntFileBrowser", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
      WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
  if (!session.H)
    return noNet;
  WinHttpSetTimeouts(session.H, 10000, 10000, 20000, 30000);
  CInternet connect(WinHttpConnect(session.H, host, INTERNET_DEFAULT_HTTPS_PORT, 0));
  if (!connect.H)
    return noNet;
  // the redirects from https to http are not allowed by default policy of WinHTTP
  CInternet request(WinHttpOpenRequest(connect.H, L"GET", path, NULL, WINHTTP_NO_REFERER,
      WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
  if (!request.H
      || !WinHttpSendRequest(request.H, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)
      || !WinHttpReceiveResponse(request.H, NULL))
    return noNet;
  DWORD status = 0, size = sizeof(status);
  if (!WinHttpQueryHeaders(request.H, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
      WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX))
    return noNet;
  if (status != 200)
  {
    UString s (L"GitHub returned the error ");
    s.Add_UInt32(status);
    s += L". Try again later.";
    return s;
  }
  UInt32 total = 0;
  const DWORD k_BufSize = 1 << 16;
  char *buf = new char[k_BufSize + 1];
  UString error;
  for (;;)
  {
    DWORD num = 0;
    if (!WinHttpReadData(request.H, buf, k_BufSize, &num))
    {
      error = noNet;
      break;
    }
    if (num == 0)
      break;
    total += num;
    if (total > maxSize)
    {
      error = L"The file is too big.";
      break;
    }
    if (file)
    {
      DWORD written = 0;
      if (!WriteFile(file, buf, num, &written, NULL) || written != num)
      {
        error = L"The update can not be saved. Is the disk full?";
        break;
      }
    }
    else
    {
      buf[num] = 0;
      (*text) += buf;
    }
  }
  delete []buf;
  return error;
}

UString Update_Check(CUpdateInfo &info)
{
  AString json;
  const UString error = Http_Get(k_Host, k_Path, k_JsonSize_Max, &json, NULL);
  if (!error.IsEmpty())
    return error;
  return Update_ParseRelease(json, info);
}


// ---------- download ----------

static bool GetFileSha256(const wchar_t *path, Byte *digest)
{
  const HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
  if (file == INVALID_HANDLE_VALUE)
    return false;
  bool ok = false;
  BCRYPT_ALG_HANDLE alg = NULL;
  BCRYPT_HASH_HANDLE hash = NULL;
  if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0) >= 0
      && BCryptCreateHash(alg, &hash, NULL, 0, NULL, 0, 0) >= 0)
  {
    const DWORD k_BufSize = 1 << 16;
    Byte *buf = new Byte[k_BufSize];
    for (;;)
    {
      DWORD num = 0;
      if (!ReadFile(file, buf, k_BufSize, &num, NULL))
        break;
      if (num == 0)
      {
        ok = (BCryptFinishHash(hash, digest, 32, 0) >= 0);
        break;
      }
      if (BCryptHashData(hash, buf, num, 0) < 0)
        break;
    }
    delete []buf;
  }
  if (hash)
    BCryptDestroyHash(hash);
  if (alg)
    BCryptCloseAlgorithmProvider(alg, 0);
  CloseHandle(file);
  return ok;
}

UString Update_Download(const CUpdateInfo &info, UString &dir)
{
  dir.Empty();
  wchar_t temp[MAX_PATH + 2];
  const DWORD len = GetTempPathW(MAX_PATH, temp);
  if (len == 0 || len >= MAX_PATH)
    return UString(L"The folder for temporary files was not found.");
  UString d (temp);
  d += L"BluntUpdate-";
  d.Add_UInt32(GetCurrentProcessId());
  d += L"-";
  d.Add_UInt32(GetTickCount());
  // the folder must be new
  if (!CreateDirectoryW(d, NULL))
    return UString(L"The folder for temporary files can not be created.");
  const UString zip = d + L"\\" + k_ZipName;
  const HANDLE file = CreateFileW(zip, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
  UString error;
  if (file == INVALID_HANDLE_VALUE)
    error = L"The update can not be saved.";
  else
  {
    const UString host (L"github.com");
    const UString path = info.Url.Ptr(8 + host.Len()); // without "https://github.com"
    error = Http_Get(host, path, k_ZipSize_Max, NULL, file);
    CloseHandle(file);
  }
  if (error.IsEmpty())
  {
    Byte digest[32];
    if (!GetFileSha256(zip, digest) || memcmp(digest, info.Sha256, 32) != 0)
      error = L"The downloaded file is damaged or was changed. It was not installed.";
  }
  if (!error.IsEmpty())
  {
    DeleteFileW(zip);
    RemoveDirectoryW(d);
    return error;
  }
  dir = d;
  return UString();
}


// ---------- install ----------

static void AddPsString(UString &s, const UString &path)
{
  UString t = path;
  t.Replace(UString(L"'"), UString(L"''"));
  s += L'\'';
  s += t;
  s += L'\'';
}

static UString RunHidden(const UString &exe, UString &cmd, const wchar_t *dir)
{
  STARTUPINFOW si;
  memset(&si, 0, sizeof(si));
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi;
  if (!CreateProcessW(exe, cmd.Ptr_non_const(), NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, dir, &si, &pi))
    return UString(L"The installer can not be started.");
  CloseHandle(pi.hThread);
  WaitForSingleObject(pi.hProcess, INFINITE);
  DWORD code = 1;
  GetExitCodeProcess(pi.hProcess, &code);
  CloseHandle(pi.hProcess);
  if (code != 0)
    return UString(L"The update could not be installed.");
  return UString();
}

UString Update_Install(const UString &dir)
{
  wchar_t sys[MAX_PATH + 2];
  const UINT len = GetSystemDirectoryW(sys, MAX_PATH);
  if (len == 0 || len >= MAX_PATH)
    return UString(L"Windows PowerShell was not found.");
  UString exe (sys);
  exe += L"\\WindowsPowerShell\\v1.0\\powershell.exe";

  UString cmd (L"\"");
  cmd += exe;
  cmd += L"\" -NoProfile -NonInteractive -ExecutionPolicy Bypass -Command \"$d=";
  AddPsString(cmd, dir);
  cmd += L"; $r=1; try { Expand-Archive -LiteralPath (Join-Path $d '";
  cmd += k_ZipName;
  cmd += L"') -DestinationPath (Join-Path $d 'new') -ErrorAction Stop; "
      L"& (Join-Path $d 'new\\Install.ps1') -Update | Out-Null; $r=0 } catch { } "
      L"finally { Remove-Item -LiteralPath $d -Recurse -Force -ErrorAction SilentlyContinue }; exit $r\"";

  // two windows must not install at the same time
  const HANDLE mutex = CreateMutexW(NULL, FALSE, L"Local\\BluntFileBrowser.Update");
  if (mutex)
    WaitForSingleObject(mutex, INFINITE);
  const UString error = RunHidden(exe, cmd, sys);
  if (mutex)
  {
    ReleaseMutex(mutex);
    CloseHandle(mutex);
  }
  return error;
}

bool Update_IsInstalledCopy()
{
  wchar_t path[MAX_PATH + 2], data[MAX_PATH + 2];
  DWORD len = GetModuleFileNameW(NULL, path, MAX_PATH);
  if (len == 0 || len >= MAX_PATH)
    return false;
  len = GetEnvironmentVariableW(L"LOCALAPPDATA", data, MAX_PATH);
  if (len == 0 || len >= MAX_PATH)
    return false;
  UString dir (data);
  dir += L"\\Programs\\BluntFileBrowser\\";
  return UString(path).IsPrefixedBy_NoCase(dir);
}

}
