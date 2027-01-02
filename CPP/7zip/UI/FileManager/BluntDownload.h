// BluntDownload.h
// BluntFileBrowser: download engine. It controls aria2c.exe (https://aria2.github.io) via local RPC.

#ifndef ZIP7_INC_BLUNT_DOWNLOAD_H
#define ZIP7_INC_BLUNT_DOWNLOAD_H

#include "../../../Common/MyWindows.h"
#include "../../../Common/MyString.h"

namespace NBlunt {

enum
{
  k_Dl_Active,
  k_Dl_Waiting,
  k_Dl_Paused,
  k_Dl_Error
};

struct CDlItem
{
  AString Gid;
  int State;
  bool IsTorrent;
  UString Name;
  UString Path;
  UString Error;
  UInt64 Total;
  UInt64 Done;
  UInt64 Speed;
  UInt64 UpSpeed;
  UInt32 Conns;
  CDlItem(): State(k_Dl_Waiting), IsTorrent(false), Total(0), Done(0), Speed(0), UpSpeed(0), Conns(0) {}
};

struct CDlFinished
{
  UString Name;
  UString Path;
  UInt64 Size;
};

// the receiver of message must delete it
struct CDlSnapshot
{
  CObjectVector<CDlItem> Items;
  CObjectVector<CDlFinished> Finished;
  UStringVector Errors;
  UInt64 Down;
  UInt64 Up;
  bool FreeDefined;
  UInt64 Free;     // free space in download folder
  bool Running;    // the engine works
  CDlSnapshot(): Down(0), Up(0), FreeDefined(false), Free(0), Running(false) {}
};

const UINT k_Msg_DlSnapshot = WM_APP + 0x21A; // lParam : (CDlSnapshot *)

struct CDlOptions
{
  UString ExePath;
  UString WorkDir;  // for session file. With path separator at the end
  UString Dir;      // the folder for files
  UInt32 MaxActive;
  UInt32 Conns;     // connections for one file
  UInt32 LimitKB;   // 0 : no limit
};

bool DlEngine_Start(HWND notify, const CDlOptions &options);
bool DlEngine_IsStarted();
void DlEngine_Stop(bool fast = false); // fast: there are no downloads. It saves the state of downloads. They can be continued later
void DlEngine_SetOptions(const CDlOptions &options);
void DlEngine_AddLink(const UString &link, const UString &dir); // URL, magnet link, or path to .torrent file
void DlEngine_Pause(const AString &gid);   // empty (gid) : all
void DlEngine_Resume(const AString &gid);  // empty (gid) : all
void DlEngine_Retry(const AString &gid);
void DlEngine_Remove(const AString &gid);  // unfinished files are moved to Recycle Bin
void DlEngine_MoveToTop(const AString &gid);

bool Dl_IsLink(const UString &s); // also .torrent file

// it's for tests
bool Dl_TestJson(const AString &s, AString &out);

}

#endif
