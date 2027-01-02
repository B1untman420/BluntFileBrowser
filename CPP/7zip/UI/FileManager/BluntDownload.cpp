// BluntDownload.cpp

#include "StdAfx.h"

#ifdef _MSC_VER
#pragma warning(disable : 5220 4365 4514 4571 4625 4626 4710 4711 4820 5026 5027 5039 5045 4061 4062 4191 4774 4668 4355)
#endif

#include "../../../Common/MyWindows.h"

#include <winhttp.h>
#include <bcrypt.h>
#include <shellapi.h>

#include "../../../Common/StringConvert.h"
#include "../../../Common/StringToInt.h"
#include "../../../Common/UTFConvert.h"

#include "BluntDownload.h"

namespace NBlunt {

// ---------- JSON ----------

enum { k_Js_Null, k_Js_Value /* number, true, false */, k_Js_String, k_Js_Array, k_Js_Object };

struct CJsNode
{
  int Type;
  AString Key;
  AString Str;
  int First; // first child
  int Next;
};

class CJson
{
  CObjectVector<CJsNode> _n;
  const char *_p;

  void Skip() { while (*_p == ' ' || *_p == '\t' || *_p == '\r' || *_p == '\n') _p++; }

  static void AddUtf8(AString &s, UInt32 c)
  {
    if (c == 0)
      return;
    if (c < 0x80)
      s += (char)c;
    else if (c < 0x800)
    {
      s += (char)(Byte)(0xC0 | (c >> 6));
      s += (char)(Byte)(0x80 | (c & 63));
    }
    else if (c < 0x10000)
    {
      s += (char)(Byte)(0xE0 | (c >> 12));
      s += (char)(Byte)(0x80 | ((c >> 6) & 63));
      s += (char)(Byte)(0x80 | (c & 63));
    }
    else
    {
      s += (char)(Byte)(0xF0 | (c >> 18));
      s += (char)(Byte)(0x80 | ((c >> 12) & 63));
      s += (char)(Byte)(0x80 | ((c >> 6) & 63));
      s += (char)(Byte)(0x80 | (c & 63));
    }
  }

  bool Hex4(UInt32 &v)
  {
    v = 0;
    for (unsigned i = 0; i < 4; i++, _p++)
    {
      const char c = *_p;
      UInt32 d;
      if (c >= '0' && c <= '9') d = (UInt32)(c - '0');
      else if (c >= 'a' && c <= 'f') d = (UInt32)(c - 'a' + 10);
      else if (c >= 'A' && c <= 'F') d = (UInt32)(c - 'A' + 10);
      else return false;
      v = (v << 4) | d;
    }
    return true;
  }

  bool String(AString &s)
  {
    if (*_p != '"')
      return false;
    _p++;
    for (;;)
    {
      const char c = *_p;
      if (c == 0)
        return false;
      _p++;
      if (c == '"')
        return true;
      if (c != '\\')
      {
        s += c;
        continue;
      }
      const char e = *_p;
      if (e == 0)
        return false;
      _p++;
      switch (e)
      {
        case 'n': s += '\n'; break;
        case 't': s += '\t'; break;
        case 'r': s += '\r'; break;
        case 'b': case 'f': s += ' '; break;
        case 'u':
        {
          UInt32 v;
          if (!Hex4(v))
            return false;
          if (v >= 0xD800 && v < 0xDC00 && _p[0] == '\\' && _p[1] == 'u')
          {
            _p += 2;
            UInt32 v2;
            if (!Hex4(v2) || v2 < 0xDC00 || v2 >= 0xE000)
              return false;
            v = 0x10000 + ((v - 0xD800) << 10) + (v2 - 0xDC00);
          }
          AddUtf8(s, v);
          break;
        }
        default: s += e;
      }
    }
  }

  int Value(unsigned level)
  {
    if (level > 32)
      return -1;
    Skip();
    const int index = (int)_n.Size();
    {
      CJsNode &n = _n.AddNew();
      n.Type = k_Js_Null;
      n.First = -1;
      n.Next = -1;
    }
    CJsNode &n = _n[(unsigned)index]; // the address of item is not changed, if the vector grows
    const char c = *_p;
    if (c == '"')
    {
      n.Type = k_Js_String;
      return String(n.Str) ? index : -1;
    }
    if (c == '{' || c == '[')
    {
      const bool isObject = (c == '{');
      const char close = isObject ? '}' : ']';
      n.Type = isObject ? k_Js_Object : k_Js_Array;
      _p++;
      Skip();
      if (*_p == close)
      {
        _p++;
        return index;
      }
      int prev = -1;
      for (;;)
      {
        AString key;
        if (isObject)
        {
          Skip();
          if (!String(key))
            return -1;
          Skip();
          if (*_p != ':')
            return -1;
          _p++;
        }
        const int child = Value(level + 1);
        if (child < 0)
          return -1;
        _n[(unsigned)child].Key = key;
        if (prev < 0)
          n.First = child;
        else
          _n[(unsigned)prev].Next = child;
        prev = child;
        Skip();
        if (*_p == ',')
        {
          _p++;
          continue;
        }
        if (*_p != close)
          return -1;
        _p++;
        return index;
      }
    }
    while ((*_p >= '0' && *_p <= '9') || (*_p >= 'a' && *_p <= 'z') || (*_p >= 'A' && *_p <= 'Z')
        || *_p == '-' || *_p == '+' || *_p == '.')
      n.Str += *_p++;
    if (n.Str.IsEmpty())
      return -1;
    n.Type = n.Str.IsEqualTo("null") ? k_Js_Null : k_Js_Value;
    return index;
  }

public:
  bool Parse(const AString &s)
  {
    _n.Clear();
    _p = s;
    if (Value(0) != 0)
      return false;
    Skip();
    return *_p == 0;
  }
  // all functions allow (node == -1)
  int Get(int node, const char *key) const
  {
    if (node < 0 || _n[(unsigned)node].Type != k_Js_Object)
      return -1;
    for (int i = _n[(unsigned)node].First; i >= 0; i = _n[(unsigned)i].Next)
      if (_n[(unsigned)i].Key.IsEqualTo(key))
        return i;
    return -1;
  }
  int First(int node) const { return node < 0 ? -1 : _n[(unsigned)node].First; }
  int Next(int node) const { return node < 0 ? -1 : _n[(unsigned)node].Next; }
  AString Str(int node) const { return node < 0 ? AString() : _n[(unsigned)node].Str; }
  AString Str(int node, const char *key) const { return Str(Get(node, key)); }
  UString UStr(int node, const char *key) const
  {
    UString u;
    ConvertUTF8ToUnicode(Str(node, key), u);
    return u;
  }
  UInt64 Num(int node, const char *key) const
  {
    const AString s = Str(node, key);
    const char *end;
    return ConvertStringToUInt64(s, &end);
  }
};

bool Dl_TestJson(const AString &s, AString &out)
{
  CJson j;
  if (!j.Parse(s))
    return false;
  for (int i = j.First(j.Get(0, "a")); i >= 0; i = j.Next(i))
  {
    out += j.Str(i);
    out += '|';
  }
  return true;
}

static void JsonAddString(AString &s, const AString &v)
{
  s += '"';
  for (unsigned i = 0; i < v.Len(); i++)
  {
    const char c = v[i];
    if (c == '"' || c == '\\')
    {
      s += '\\';
      s += c;
    }
    else if ((Byte)c < 32)
      s += ' ';
    else
      s += c;
  }
  s += '"';
}

static void JsonAddString(AString &s, const UString &v)
{
  AString a;
  ConvertUnicodeToUTF8(v, a);
  JsonAddString(s, a);
}


// ---------- state ----------

enum { k_Cmd_Add, k_Cmd_Pause, k_Cmd_Resume, k_Cmd_Retry, k_Cmd_Remove, k_Cmd_Top, k_Cmd_Options };

struct CDlCmd
{
  int Kind;
  AString Gid;
  UString Link;
  UString Dir;
  CDlOptions Options;
};

static HANDLE g_Thread, g_Event_Stop, g_Event_Wake;
static CRITICAL_SECTION g_CS;
static CObjectVector<CDlCmd> g_Queue;
static HWND g_Notify;
static bool g_FastStop;
static CDlOptions g_Options; // the thread owns it

// information that is not changed often
struct CDlInfo
{
  AString Gid;
  UString Path;
};

class CEngine
{
  PROCESS_INFORMATION _pi;
  AString _secret;
  unsigned _port;
  HINTERNET _session, _connect;
  CObjectVector<CDlInfo> _infos;
  UStringVector _errors;
  CObjectVector<CDlFinished> _finished;
  DWORD _freeTick;
  bool _freeDefined;
  UInt64 _free;

  bool Http(const AString &body, AString &answer);
  bool Call(const char *method, const AString &params, CJson &json); // (params) without token: ",..."
  bool CallCheck(const char *method, const AString &params);
  bool Launch(unsigned port);
  void CloseProcess();
  UString GetPath(const AString &gid, CRecordVector<UInt64> *sizes, UStringVector *files, UString *uri);
  void OnComplete(const CJson &json, int node);
  void ParseItem(const CJson &json, int node, CDlSnapshot &s);
  void AddLink(const UString &link, const UString &dir);
  void Remove(const AString &gid);
  void Retry(const AString &gid);
  void SaveSession() { CallCheck("aria2.saveSession", AString()); }
  void CleanTorrents();
public:
  CEngine();
  ~CEngine();
  bool Start(UString &error);
  bool IsAlive() const { return _pi.hProcess && WaitForSingleObject(_pi.hProcess, 0) == WAIT_TIMEOUT; }
  void Shutdown();
  void Run(const CDlCmd &cmd);
  void Poll(CDlSnapshot &s);
};

CEngine::CEngine(): _port(0), _session(NULL), _connect(NULL), _freeTick(0), _freeDefined(false), _free(0)
{
  memset(&_pi, 0, sizeof(_pi));
}

CEngine::~CEngine()
{
  CloseProcess();
}

void CEngine::CloseProcess()
{
  if (_connect) WinHttpCloseHandle(_connect);
  if (_session) WinHttpCloseHandle(_session);
  _connect = _session = NULL;
  if (_pi.hProcess)
  {
    if (WaitForSingleObject(_pi.hProcess, 0) == WAIT_TIMEOUT)
      TerminateProcess(_pi.hProcess, 1);
    CloseHandle(_pi.hProcess);
  }
  if (_pi.hThread)
    CloseHandle(_pi.hThread);
  memset(&_pi, 0, sizeof(_pi));
}

bool CEngine::Http(const AString &body, AString &answer)
{
  answer.Empty();
  const HINTERNET req = WinHttpOpenRequest(_connect, L"POST", L"/jsonrpc", NULL, WINHTTP_NO_REFERER,
      WINHTTP_DEFAULT_ACCEPT_TYPES, 0);
  if (!req)
    return false;
  bool ok = false;
  if (WinHttpSendRequest(req, L"Content-Type: application/json\r\n", (DWORD)-1,
        (LPVOID)(void *)(char *)(size_t)body.Ptr(), body.Len(), body.Len(), 0)
      && WinHttpReceiveResponse(req, NULL))
  {
    const DWORD k_BufSize = 1 << 15;
    char *buf = new char[k_BufSize + 1];
    for (;;)
    {
      DWORD num = 0;
      if (!WinHttpReadData(req, buf, k_BufSize, &num) || answer.Len() > (64 << 20))
        break;
      if (num == 0)
      {
        ok = true;
        break;
      }
      buf[num] = 0;
      answer += buf;
    }
    delete []buf;
  }
  WinHttpCloseHandle(req);
  return ok;
}

bool CEngine::Call(const char *method, const AString &params, CJson &json)
{
  AString body ("{\"jsonrpc\":\"2.0\",\"id\":\"1\",\"method\":\"");
  body += method;
  body += "\",\"params\":[";
  if (strcmp(method, "system.multicall") == 0)
    body += params;
  else
  {
    body += "\"token:";
    body += _secret;
    body += "\"";
    body += params;
  }
  body += "]}";
  AString answer;
  return Http(body, answer) && json.Parse(answer);
}

static UString GetNiceError(const UString &s)
{
  // the messages of aria2 contain long technical text
  UString r = s;
  const int pos = r.Find(L" URI=");
  if (pos > 0)
    r.DeleteFrom((unsigned)pos);
  r.Trim();
  return r;
}

bool CEngine::CallCheck(const char *method, const AString &params)
{
  CJson json;
  if (!Call(method, params, json))
    return false;
  const int error = json.Get(0, "error");
  if (error < 0)
    return true;
  _errors.Add(GetNiceError(json.UStr(error, "message")));
  return false;
}

static void AddOption(AString &s, const char *name, const AString &val)
{
  s += name;
  s += '=';
  s += val;
  s += '\n';
}

static void AddOption(AString &s, const char *name, UInt32 val)
{
  AString a;
  a.Add_UInt32(val);
  AddOption(s, name, a);
}

static AString Utf8(const UString &u)
{
  AString a;
  ConvertUnicodeToUTF8(u, a);
  return a;
}

static AString GetLimit(UInt32 kb)
{
  AString s;
  s.Add_UInt32(kb);
  if (kb != 0)
    s += 'K';
  return s;
}

bool CEngine::Launch(unsigned port)
{
  CloseProcess();
  _port = port;
  const UString session = g_Options.WorkDir + L"downloads.session";
  const UString confPath = g_Options.WorkDir + L"downloads.conf";

  AString c;
  AddOption(c, "enable-rpc", AString("true"));
  AddOption(c, "rpc-listen-all", AString("false")); // only programs of this computer
  AddOption(c, "rpc-listen-port", port);
  AddOption(c, "rpc-secret", _secret);
  AddOption(c, "rpc-max-request-size", AString("32M"));
  AddOption(c, "stop-with-process", (UInt32)GetCurrentProcessId());
  AddOption(c, "dir", Utf8(g_Options.Dir));
  if (GetFileAttributesW(session) != INVALID_FILE_ATTRIBUTES)
    AddOption(c, "input-file", Utf8(session));
  AddOption(c, "save-session", Utf8(session));
  AddOption(c, "save-session-interval", 15);
  AddOption(c, "auto-save-interval", 15);
  AddOption(c, "max-concurrent-downloads", g_Options.MaxActive);
  AddOption(c, "max-connection-per-server", g_Options.Conns);
  AddOption(c, "split", g_Options.Conns);
  AddOption(c, "min-split-size", AString("1M"));
  AddOption(c, "max-overall-download-limit", GetLimit(g_Options.LimitKB));
  AddOption(c, "file-allocation", AString("none"));
  AddOption(c, "auto-file-renaming", AString("true"));
  AddOption(c, "allow-overwrite", AString("false"));
  AddOption(c, "follow-torrent", AString("mem"));
  AddOption(c, "follow-metalink", AString("false"));
  AddOption(c, "bt-save-metadata", AString("false"));
  AddOption(c, "seed-time", 0); // the upload stops, when the download is finished
  AddOption(c, "dht-file-path", Utf8(g_Options.WorkDir + L"dht.dat"));
  AddOption(c, "dht-file-path6", Utf8(g_Options.WorkDir + L"dht6.dat"));
  AddOption(c, "max-tries", 5);
  AddOption(c, "retry-wait", 3);
  AddOption(c, "connect-timeout", 20);
  AddOption(c, "check-certificate", AString("true"));
  AddOption(c, "no-netrc", AString("true"));
  AddOption(c, "disk-cache", AString("32M"));
  AddOption(c, "quiet", AString("true"));
  {
    const HANDLE h = CreateFileW(confPath, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
      return false;
    DWORD written = 0;
    const bool ok = WriteFile(h, c.Ptr(), c.Len(), &written, NULL) && written == c.Len();
    CloseHandle(h);
    if (!ok)
      return false;
  }

  UString cmd (L"\"");
  cmd += g_Options.ExePath;
  cmd += L"\" --conf-path=\"";
  cmd += confPath;
  cmd += L"\"";
  STARTUPINFOW si;
  memset(&si, 0, sizeof(si));
  si.cb = sizeof(si);
  bool ok = false;
  if (CreateProcessW(g_Options.ExePath, cmd.Ptr_non_const(), NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL,
      g_Options.WorkDir, &si, &_pi))
  {
    _session = WinHttpOpen(L"BluntFileBrowser", WINHTTP_ACCESS_TYPE_NO_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (_session)
    {
      WinHttpSetTimeouts(_session, 3000, 3000, 10000, 10000);
      _connect = WinHttpConnect(_session, L"127.0.0.1", (INTERNET_PORT)port, 0);
    }
    if (_connect)
      for (unsigned i = 0; i < 50 && IsAlive(); i++)
      {
        CJson json;
        if (Call("aria2.getVersion", AString(), json) && json.Get(0, "result") >= 0)
        {
          ok = true;
          break;
        }
        if (WaitForSingleObject(g_Event_Stop, 100) == WAIT_OBJECT_0)
          break;
      }
  }
  DeleteFileW(confPath); // it contains the secret
  if (!ok)
    CloseProcess();
  return ok;
}

bool CEngine::Start(UString &error)
{
  if (GetFileAttributesW(g_Options.ExePath) == INVALID_FILE_ATTRIBUTES)
  {
    error = L"The download engine (aria2c.exe) is missing. Run Install.cmd again. "
        L"If it's missing again, your antivirus may have removed it.";
    return false;
  }
  for (unsigned i = 0; i < 6; i++)
  {
    Byte r[18];
    if (BCryptGenRandom(NULL, r, sizeof(r), BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0)
      break;
    _secret.Empty();
    for (unsigned k = 0; k < 16; k++)
    {
      _secret += "0123456789abcdef"[r[k] >> 4];
      _secret += "0123456789abcdef"[r[k] & 15];
    }
    // another program can use that port. Then we try another one
    if (Launch(20000 + (((unsigned)r[16] << 8) | r[17]) % 25000))
      return true;
    if (WaitForSingleObject(g_Event_Stop, 0) == WAIT_OBJECT_0)
      return false;
  }
  error = L"The download engine can not be started.";
  return false;
}

void CEngine::Shutdown()
{
  if (!IsAlive())
    return;
  SaveSession();
  if (g_FastStop)
  {
    TerminateProcess(_pi.hProcess, 0); // there are no downloads
    return;
  }
  CallCheck("aria2.forceShutdown", AString());
  WaitForSingleObject(_pi.hProcess, 4000);
}

static AString GidParam(const AString &gid)
{
  AString s (",");
  JsonAddString(s, gid);
  return s;
}

UString CEngine::GetPath(const AString &gid, CRecordVector<UInt64> *sizes, UStringVector *files, UString *uri)
{
  UString path;
  CJson json;
  if (!Call("aria2.getFiles", GidParam(gid), json))
    return path;
  for (int i = json.First(json.Get(0, "result")); i >= 0; i = json.Next(i))
  {
    if (json.Str(i, "selected").IsEqualTo("false"))
      continue;
    UString p = json.UStr(i, "path");
    p.Replace(L'/', L'\\');
    if (path.IsEmpty())
    {
      path = p;
      if (uri)
        *uri = json.UStr(json.First(json.Get(i, "uris")), "uri");
    }
    if (!files)
      break;
    files->Add(p);
    if (sizes)
      sizes->Add(json.Num(i, "length"));
  }
  return path;
}

static UString LongPath(const UString &path)
{
  if (path.Len() < MAX_PATH - 40 || path.IsPrefixedBy(L"\\\\"))
    return path;
  return UString(L"\\\\?\\") + path;
}

/* Windows and other programs must know that the file is from internet.
   Then SmartScreen and Office check such files. */
static void SetMarkOfWeb(const UString &path)
{
  const HANDLE h = CreateFileW(LongPath(path) + L":Zone.Identifier", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
  if (h == INVALID_HANDLE_VALUE)
    return; // for example, FAT has no streams
  static const char k_Text[] = "[ZoneTransfer]\r\nZoneId=3\r\n";
  DWORD written;
  WriteFile(h, k_Text, sizeof(k_Text) - 1, &written, NULL);
  CloseHandle(h);
}

static UString GetTorrentPath(const CJson &json, int node, UString &name)
{
  name = json.UStr(json.Get(json.Get(node, "bittorrent"), "info"), "name");
  UString path = json.UStr(node, "dir");
  path.Replace(L'/', L'\\');
  if (name.IsEmpty() || path.IsEmpty())
    return UString();
  if (!IS_PATH_SEPAR(path.Back()))
    path.Add_PathSepar();
  // the name is from internet
  UString n = name;
  for (unsigned i = 0; i < n.Len(); i++)
    if (wcschr(L"\\/:*?\"<>|", n[i]) || n[i] < 32)
      n.ReplaceOneCharAtPos(i, L'_');
  return path + n;
}

static UString LeafName(const UString &path)
{
  return UString(path.Ptr((unsigned)(path.ReverseFind_PathSepar() + 1)));
}

void CEngine::OnComplete(const CJson &json, int node)
{
  const AString gid = json.Str(node, "gid");
  const bool isInfoOnly = (json.First(json.Get(node, "followedBy")) >= 0); // the details of torrent
  if (!isInfoOnly)
  {
    UStringVector files;
    CDlFinished f;
    f.Path = GetPath(gid, NULL, &files, NULL);
    f.Size = json.Num(node, "totalLength");
    FOR_VECTOR (i, files)
      if (!files[i].IsPrefixedBy(L"["))
        SetMarkOfWeb(files[i]);
    if (json.Get(node, "bittorrent") >= 0)
    {
      UString name;
      const UString p = GetTorrentPath(json, node, name);
      if (files.Size() > 1 && !p.IsEmpty() && GetFileAttributesW(LongPath(p)) != INVALID_FILE_ATTRIBUTES)
        f.Path = p;
    }
    f.Name = LeafName(f.Path);
    if (!f.Path.IsEmpty() && !f.Path.IsPrefixedBy(L"["))
      _finished.Add(f);
  }
  CallCheck("aria2.removeDownloadResult", GidParam(gid));
  SaveSession();
  CleanTorrents();
}

// "My%20file.zip" -> "My file.zip". It's only for display
static UString DecodeUrlName(const wchar_t *s)
{
  const UString src (s);
  AString a;
  for (unsigned i = 0; i < src.Len(); i++)
  {
    wchar_t c = src[i];
    if (c == L'%' && i + 2 < src.Len())
    {
      unsigned v = 0;
      unsigned k;
      for (k = 1; k <= 2; k++)
      {
        const wchar_t h = src[i + k];
        v <<= 4;
        if (h >= L'0' && h <= L'9') v |= (unsigned)(h - L'0');
        else if (h >= L'a' && h <= L'f') v |= (unsigned)(h - L'a' + 10);
        else if (h >= L'A' && h <= L'F') v |= (unsigned)(h - L'A' + 10);
        else break;
      }
      if (k > 2 && v >= 32)
      {
        a += (char)(Byte)v;
        i += 2;
        continue;
      }
    }
    if (c >= 128)
      return src;
    a += (char)c;
  }
  UString res;
  return ConvertUTF8ToUnicode(a, res) ? res : src;
}

void CEngine::ParseItem(const CJson &json, int node, CDlSnapshot &s)
{
  const AString status = json.Str(node, "status");
  if (status.IsEqualTo("complete"))
  {
    OnComplete(json, node);
    return;
  }
  if (status.IsEqualTo("removed"))
    return;
  CDlItem &d = s.Items.AddNew();
  d.Gid = json.Str(node, "gid");
  d.State =
      status.IsEqualTo("active") ? k_Dl_Active :
      status.IsEqualTo("paused") ? k_Dl_Paused :
      status.IsEqualTo("error") ? k_Dl_Error : k_Dl_Waiting;
  d.Total = json.Num(node, "totalLength");
  d.Done = json.Num(node, "completedLength");
  d.Speed = json.Num(node, "downloadSpeed");
  d.UpSpeed = json.Num(node, "uploadSpeed");
  d.Conns = (UInt32)json.Num(node, "connections");
  d.IsTorrent = (json.Get(node, "bittorrent") >= 0);
  if (d.State == k_Dl_Error)
  {
    d.Error = GetNiceError(json.UStr(node, "errorMessage"));
    if (d.Error.IsEmpty())
      d.Error = L"The download failed";
  }
  if (d.IsTorrent)
  {
    d.Path = GetTorrentPath(json, node, d.Name);
    if (d.Name.IsEmpty())
      d.Name = L"Getting the torrent details...";
    return;
  }
  // the name of file can be changed after the start of download
  int index = -1;
  FOR_VECTOR (i, _infos)
    if (_infos[i].Gid == d.Gid)
    {
      index = (int)i;
      break;
    }
  if (index < 0 || (d.State == k_Dl_Active && d.Done < (1 << 20)))
  {
    UString uri;
    UString path = GetPath(d.Gid, NULL, NULL, &uri);
    if (path.IsEmpty())
      path = uri;
    if (index < 0)
    {
      index = (int)_infos.Size();
      _infos.AddNew().Gid = d.Gid;
    }
    _infos[(unsigned)index].Path = path;
  }
  const UString &p = _infos[(unsigned)index].Path;
  if (p.Find(L"://") >= 0 || p.IsPrefixedBy(L"magnet:"))
  {
    // there is no file still
    UString t = p;
    const int q = t.Find(L'?');
    if (q > 0 && !t.IsPrefixedBy(L"magnet:"))
      t.DeleteFrom((unsigned)q);
    const int slash = t.ReverseFind(L'/');
    d.Name = (slash > 8 && (unsigned)slash + 1 < t.Len()) ? DecodeUrlName(t.Ptr((unsigned)slash + 1)) : t;
  }
  else
  {
    d.Path = p;
    d.Name = LeafName(p);
  }
}

void CEngine::Poll(CDlSnapshot &s)
{
  static const char * const k_Keys =
      "[\"gid\",\"status\",\"totalLength\",\"completedLength\",\"downloadSpeed\",\"uploadSpeed\",\"connections\","
      "\"errorMessage\",\"followedBy\",\"dir\",\"bittorrent\"]";
  AString token ("\"token:");
  token += _secret;
  token += "\"";
  AString p ("[");
  static const char * const k_Methods[] = { "tellActive", "tellWaiting", "tellStopped", "getGlobalStat" };
  for (unsigned i = 0; i < 4; i++)
  {
    if (i != 0)
      p += ',';
    p += "{\"methodName\":\"aria2.";
    p += k_Methods[i];
    p += "\",\"params\":[";
    p += token;
    if (i == 1 || i == 2)
      p += ",0,1000";
    if (i != 3)
    {
      p += ',';
      p += k_Keys;
    }
    p += "]}";
  }
  p += "]";
  CJson json;
  s.Running = Call("system.multicall", p, json);
  if (s.Running)
  {
    int r = json.First(json.Get(0, "result"));
    for (unsigned i = 0; i < 4 && r >= 0; i++, r = json.Next(r))
    {
      const int v = json.First(r);
      if (i == 3)
      {
        s.Down = json.Num(v, "downloadSpeed");
        s.Up = json.Num(v, "uploadSpeed");
      }
      else
        for (int k = json.First(v); k >= 0; k = json.Next(k))
          ParseItem(json, k, s);
    }
  }
  if (!_freeDefined || GetTickCount() - _freeTick > 10000)
  {
    _freeTick = GetTickCount();
    ULARGE_INTEGER avail;
    _freeDefined = (GetDiskFreeSpaceExW(g_Options.Dir, &avail, NULL, NULL) != FALSE);
    if (_freeDefined)
      _free = avail.QuadPart;
  }
  s.FreeDefined = _freeDefined;
  s.Free = _free;
  s.Finished = _finished;
  _finished.Clear();
  s.Errors = _errors;
  _errors.Clear();
}

static bool ReadSmallFile(const UString &path, CByteBuffer &buf)
{
  const HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
  if (h == INVALID_HANDLE_VALUE)
    return false;
  LARGE_INTEGER size;
  bool ok = false;
  if (GetFileSizeEx(h, &size) && size.QuadPart > 0 && size.QuadPart < (20 << 20))
  {
    buf.Alloc((size_t)size.QuadPart);
    DWORD num = 0;
    ok = ReadFile(h, buf, (DWORD)size.QuadPart, &num, NULL) && num == (DWORD)size.QuadPart;
  }
  CloseHandle(h);
  return ok;
}

static const wchar_t * const k_TorrentList = L"torrents.txt";

static void WriteSmallFile(const UString &path, const AString &s)
{
  const HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
  if (h == INVALID_HANDLE_VALUE)
    return;
  DWORD num = 0;
  WriteFile(h, s.Ptr(), s.Len(), &num, NULL);
  CloseHandle(h);
}

static AString GetSha1(const Byte *p, size_t size)
{
  AString s;
  BCRYPT_ALG_HANDLE alg = NULL;
  if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA1_ALGORITHM, NULL, 0) < 0)
    return s;
  BCRYPT_HASH_HANDLE hash = NULL;
  Byte d[20];
  if (BCryptCreateHash(alg, &hash, NULL, 0, NULL, 0, 0) >= 0)
  {
    if (BCryptHashData(hash, (PUCHAR)p, (ULONG)size, 0) >= 0
        && BCryptFinishHash(hash, d, sizeof(d), 0) >= 0)
      for (unsigned i = 0; i < 20; i++)
      {
        s += "0123456789abcdef"[d[i] >> 4];
        s += "0123456789abcdef"[d[i] & 15];
      }
    BCryptDestroyHash(hash);
  }
  BCryptCloseAlgorithmProvider(alg, 0);
  return s;
}

static void AddBase64(AString &s, const Byte *p, size_t size)
{
  static const char k[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  for (; size != 0;)
  {
    const unsigned n = size >= 3 ? 3 : (unsigned)size;
    const UInt32 v = ((UInt32)p[0] << 16) | (n > 1 ? (UInt32)p[1] << 8 : 0) | (n > 2 ? p[2] : 0u);
    s += k[v >> 18];
    s += k[(v >> 12) & 63];
    s += n > 1 ? k[(v >> 6) & 63] : '=';
    s += n > 2 ? k[v & 63] : '=';
    p += n;
    size -= n;
  }
}

static bool IsUrl(const UString &s)
{
  return s.IsPrefixedBy_Ascii_NoCase("http://")
      || s.IsPrefixedBy_Ascii_NoCase("https://")
      || s.IsPrefixedBy_Ascii_NoCase("ftp://")
      || s.IsPrefixedBy_Ascii_NoCase("magnet:?");
}

static bool IsTorrentFile(const UString &s)
{
  return s.Len() > 11 && s[1] == ':' && StringsAreEqualNoCase_Ascii(s.RightPtr(8), ".torrent");
}

bool Dl_IsLink(const UString &s)
{
  for (unsigned i = 0; i < s.Len(); i++)
    if (s[i] < 32)
      return false;
  return (IsUrl(s) && s.Len() > 10 && s.Find(L' ') < 0) || IsTorrentFile(s);
}

static void AddDirOption(AString &p, const UString &dir)
{
  p += ",{\"dir\":";
  JsonAddString(p, dir);
  p += "}";
}

void CEngine::AddLink(const UString &link, const UString &dir)
{
  AString p;
  if (IsUrl(link))
  {
    p = ",[";
    JsonAddString(p, link);
    p += "]";
    AddDirOption(p, dir);
    CallCheck("aria2.addUri", p);
  }
  else
  {
    CByteBuffer buf;
    if (!ReadSmallFile(link, buf))
    {
      _errors.Add(UString(L"The torrent file can not be read: ") + LeafName(link));
      return;
    }
    p = ",\"";
    AddBase64(p, buf, buf.Size());
    p += "\",[]";
    AddDirOption(p, dir);
    /* the engine writes the copy of torrent to the folder of download: SHA1.torrent.
       It's required to continue the download later. We remember that name to delete the copy. */
    UString copy = dir;
    if (!copy.IsEmpty() && !IS_PATH_SEPAR(copy.Back()))
      copy.Add_PathSepar();
    const AString hash = GetSha1(buf, buf.Size());
    copy += hash.Ptr();
    copy += L".torrent";
    const bool existed = (GetFileAttributesW(copy) != INVALID_FILE_ATTRIBUTES); // it's the file of user
    if (CallCheck("aria2.addTorrent", p) && !existed && !hash.IsEmpty())
    {
      AString list;
      CByteBuffer old;
      if (ReadSmallFile(g_Options.WorkDir + k_TorrentList, old))
        list.SetFrom((const char *)(const void *)(const Byte *)old, (unsigned)old.Size());
      list += Utf8(copy);
      list.Add_LF();
      WriteSmallFile(g_Options.WorkDir + k_TorrentList, list);
    }
  }
  SaveSession();
}

void CEngine::CleanTorrents()
{
  const UString listPath = g_Options.WorkDir + k_TorrentList;
  CByteBuffer buf, buf2;
  if (!ReadSmallFile(listPath, buf))
    return;
  AString list, session, rest;
  list.SetFrom((const char *)(const void *)(const Byte *)buf, (unsigned)buf.Size());
  // the session is empty, if there are no downloads
  if (ReadSmallFile(g_Options.WorkDir + L"downloads.session", buf2))
    session.SetFrom((const char *)(const void *)(const Byte *)buf2, (unsigned)buf2.Size());
  for (unsigned pos = 0; pos < list.Len();)
  {
    int end = list.Find('\n', pos);
    if (end < 0)
      end = (int)list.Len();
    const AString line = list.Mid(pos, (unsigned)end - pos);
    pos = (unsigned)end + 1;
    const unsigned k_NameLen = 40 + 8; // SHA1.torrent
    if (line.Len() <= k_NameLen)
      continue;
    if (session.Find(line.Ptr(line.Len() - k_NameLen)) >= 0)
    {
      rest += line;
      rest.Add_LF();
      continue;
    }
    UString path;
    if (ConvertUTF8ToUnicode(line, path))
      DeleteFileW(LongPath(path));
  }
  if (rest.IsEmpty())
    DeleteFileW(listPath);
  else
    WriteSmallFile(listPath, rest);
}

static void RecycleFiles(const UStringVector &files)
{
  // double null at the end
  size_t size = 1;
  FOR_VECTOR (i, files)
    size += files[i].Len() + 1;
  wchar_t *buf = new wchar_t[size];
  wchar_t *p = buf;
  FOR_VECTOR (i, files)
  {
    memcpy(p, files[i].Ptr(), (files[i].Len() + 1) * sizeof(wchar_t));
    p += files[i].Len() + 1;
  }
  *p = 0;
  SHFILEOPSTRUCTW op;
  memset(&op, 0, sizeof(op));
  op.wFunc = FO_DELETE;
  op.pFrom = buf;
  op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
  if (!files.IsEmpty())
    SHFileOperationW(&op);
  delete []buf;
}

void CEngine::Remove(const AString &gid)
{
  CJson json;
  if (!Call("aria2.tellStatus", GidParam(gid), json))
    return;
  const int node = json.Get(0, "result");
  if (node < 0)
    return;
  UStringVector files;
  const UString path = GetPath(gid, NULL, &files, NULL);
  UString name;
  UString dir = json.UStr(node, "dir");
  dir.Replace(L'/', L'\\');
  const bool isTorrent = (json.Get(node, "bittorrent") >= 0);
  UString control = (isTorrent && files.Size() > 1) ? GetTorrentPath(json, node, name) : path;
  control += L".aria2";

  const AString status = json.Str(node, "status");
  if (!status.IsEqualTo("error") && !status.IsEqualTo("complete"))
  {
    CallCheck("aria2.forceRemove", GidParam(gid));
    for (unsigned i = 0; i < 30; i++)
    {
      CJson j;
      if (!Call("aria2.tellStatus", GidParam(gid), j))
        break;
      const AString st = j.Str(j.Get(0, "result"), "status");
      if (!st.IsEqualTo("active") && !st.IsEqualTo("waiting") && !st.IsEqualTo("paused"))
        break;
      Sleep(100);
    }
  }
  CallCheck("aria2.removeDownloadResult", GidParam(gid));

  /* The control file exists only for unfinished files that were created by the engine.
     So we never delete another file with same name. */
  if (control.Len() > 10 && GetFileAttributesW(LongPath(control)) != INVALID_FILE_ATTRIBUTES)
  {
    UStringVector del;
    FOR_VECTOR (i, files)
      if (GetFileAttributesW(files[i]) != INVALID_FILE_ATTRIBUTES)
        del.Add(files[i]);
    RecycleFiles(del);
    DeleteFileW(LongPath(control));
    // empty folders of torrent
    if (isTorrent && dir.Len() > 3)
      FOR_VECTOR (i, files)
      {
        UString d = files[i];
        for (;;)
        {
          const int pos = d.ReverseFind_PathSepar();
          if (pos <= (int)dir.Len())
            break;
          d.DeleteFrom((unsigned)pos);
          if (!RemoveDirectoryW(LongPath(d))) // it works only for empty folder
            break;
        }
      }
  }
  SaveSession();
  CleanTorrents();
}

void CEngine::Retry(const AString &gid)
{
  CJson json;
  if (!Call("aria2.tellStatus", GidParam(gid), json))
    return;
  const int node = json.Get(0, "result");
  if (node < 0)
    return;
  UString uri;
  GetPath(gid, NULL, NULL, &uri);
  const AString hash = json.Str(node, "infoHash");
  if (!hash.IsEmpty())
  {
    uri = L"magnet:?xt=urn:btih:";
    uri += GetUnicodeString(hash);
    for (int i = json.First(json.Get(json.Get(node, "bittorrent"), "announceList")); i >= 0; i = json.Next(i))
    {
      const AString t = json.Str(json.First(i));
      uri += L"&tr=";
      // all special characters are escaped
      for (unsigned k = 0; k < t.Len(); k++)
      {
        const Byte c = (Byte)t[k];
        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' || c == '-')
          uri += (wchar_t)c;
        else
        {
          uri += L'%';
          uri += (wchar_t)"0123456789ABCDEF"[c >> 4];
          uri += (wchar_t)"0123456789ABCDEF"[c & 15];
        }
      }
    }
  }
  if (uri.IsEmpty())
  {
    _errors.Add(UString(L"The link of this download is not known. Add it again."));
    return;
  }
  const UString dir = json.UStr(node, "dir");
  CallCheck("aria2.removeDownloadResult", GidParam(gid));
  AddLink(uri, dir);
}

void CEngine::Run(const CDlCmd &cmd)
{
  switch (cmd.Kind)
  {
    case k_Cmd_Add: AddLink(cmd.Link, cmd.Dir); break;
    case k_Cmd_Pause:
      if (cmd.Gid.IsEmpty())
        CallCheck("aria2.forcePauseAll", AString());
      else
        CallCheck("aria2.forcePause", GidParam(cmd.Gid));
      SaveSession();
      break;
    case k_Cmd_Resume:
      if (cmd.Gid.IsEmpty())
        CallCheck("aria2.unpauseAll", AString());
      else
        CallCheck("aria2.unpause", GidParam(cmd.Gid));
      SaveSession();
      break;
    case k_Cmd_Retry: Retry(cmd.Gid); break;
    case k_Cmd_Remove: Remove(cmd.Gid); break;
    case k_Cmd_Top: CallCheck("aria2.changePosition", GidParam(cmd.Gid) + ",0,\"POS_SET\""); break;
    case k_Cmd_Options:
    {
      g_Options = cmd.Options;
      AString p (",{\"max-concurrent-downloads\":\"");
      p.Add_UInt32(g_Options.MaxActive);
      p += "\",\"max-connection-per-server\":\"";
      p.Add_UInt32(g_Options.Conns);
      p += "\",\"split\":\"";
      p.Add_UInt32(g_Options.Conns);
      p += "\",\"max-overall-download-limit\":\"";
      p += GetLimit(g_Options.LimitKB);
      p += "\"}";
      CallCheck("aria2.changeGlobalOption", p);
      _freeDefined = false;
      break;
    }
  }
}


// ---------- thread ----------

static DWORD WINAPI Engine_Thread(LPVOID)
{
  // all windows of the program use same session file. So only one process can work with it
  const HANDLE mutex = CreateMutexW(NULL, FALSE, L"Local\\BluntFileBrowser.Downloads");
  const DWORD wait = mutex ? WaitForSingleObject(mutex, 6000) : WAIT_FAILED;
  const bool owner = (wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED);
  const HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED); // for Recycle Bin
  {
    CEngine engine;
    UString error;
    if (!owner)
      error = L"Downloads are open in another window of BluntFileBrowser.";
    else
      engine.Start(error);
    unsigned numRestarts = 0;
    bool idle = false;
    while (WaitForSingleObject(g_Event_Stop, 0) != WAIT_OBJECT_0)
    {
      CDlSnapshot *s = new CDlSnapshot;
      if (error.IsEmpty())
      {
        for (;;)
        {
          CDlCmd cmd;
          EnterCriticalSection(&g_CS);
          const bool there = !g_Queue.IsEmpty();
          if (there)
          {
            cmd = g_Queue[0];
            g_Queue.Delete(0);
          }
          LeaveCriticalSection(&g_CS);
          if (!there)
            break;
          engine.Run(cmd);
        }
        engine.Poll(*s);
        if (!engine.IsAlive())
        {
          if (++numRestarts > 3)
            error = L"The download engine has stopped.";
          else
            engine.Start(error);
        }
      }
      if (!error.IsEmpty())
        s->Errors.Add(error);
      idle = (s->Down == 0 && s->Up == 0);
      FOR_VECTOR (i, s->Items)
        if (s->Items[i].State == k_Dl_Active)
          idle = false;
      if (!PostMessageW(g_Notify, k_Msg_DlSnapshot, 0, (LPARAM)s))
        delete s;
      if (!error.IsEmpty())
        break;
      const HANDLE events[2] = { g_Event_Stop, g_Event_Wake };
      WaitForMultipleObjects(2, events, FALSE, idle ? 3000 : 1000);
    }
    if (error.IsEmpty())
      engine.Shutdown();
  }
  if (SUCCEEDED(hr))
    CoUninitialize();
  if (owner)
    ReleaseMutex(mutex);
  if (mutex)
    CloseHandle(mutex);
  return 0;
}

bool DlEngine_IsStarted()
{
  return g_Thread && WaitForSingleObject(g_Thread, 0) == WAIT_TIMEOUT;
}

bool DlEngine_Start(HWND notify, const CDlOptions &options)
{
  if (DlEngine_IsStarted())
    return true;
  if (!g_Event_Stop)
  {
    InitializeCriticalSection(&g_CS);
    g_Event_Stop = CreateEventW(NULL, TRUE, FALSE, NULL);
    g_Event_Wake = CreateEventW(NULL, FALSE, FALSE, NULL);
  }
  if (g_Thread)
    CloseHandle(g_Thread);
  ResetEvent(g_Event_Stop);
  g_Notify = notify;
  g_Options = options;
  g_Thread = CreateThread(NULL, 0, Engine_Thread, NULL, 0, NULL);
  return g_Thread != NULL;
}

void DlEngine_Stop(bool fast)
{
  g_FastStop = fast;
  if (!g_Thread)
    return;
  SetEvent(g_Event_Stop);
  WaitForSingleObject(g_Thread, 12000);
  CloseHandle(g_Thread);
  g_Thread = NULL;
}

static void Engine_Post(const CDlCmd &cmd)
{
  if (!g_Event_Stop)
    return;
  EnterCriticalSection(&g_CS);
  g_Queue.Add(cmd);
  LeaveCriticalSection(&g_CS);
  SetEvent(g_Event_Wake);
}

static void Engine_Post(int kind, const AString &gid)
{
  CDlCmd cmd;
  cmd.Kind = kind;
  cmd.Gid = gid;
  Engine_Post(cmd);
}

void DlEngine_SetOptions(const CDlOptions &options)
{
  CDlCmd cmd;
  cmd.Kind = k_Cmd_Options;
  cmd.Options = options;
  Engine_Post(cmd);
}

void DlEngine_AddLink(const UString &link, const UString &dir)
{
  CDlCmd cmd;
  cmd.Kind = k_Cmd_Add;
  cmd.Link = link;
  cmd.Dir = dir;
  Engine_Post(cmd);
}

void DlEngine_Pause(const AString &gid) { Engine_Post(k_Cmd_Pause, gid); }
void DlEngine_Resume(const AString &gid) { Engine_Post(k_Cmd_Resume, gid); }
void DlEngine_Retry(const AString &gid) { Engine_Post(k_Cmd_Retry, gid); }
void DlEngine_Remove(const AString &gid) { Engine_Post(k_Cmd_Remove, gid); }
void DlEngine_MoveToTop(const AString &gid) { Engine_Post(k_Cmd_Top, gid); }

}
