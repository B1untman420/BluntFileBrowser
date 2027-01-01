// BluntScan.h

#ifndef ZIP7_INC_BLUNT_SCAN_H
#define ZIP7_INC_BLUNT_SCAN_H

#include "../../../Common/MyWindows.h"
#include "../../../Common/MyString.h"

namespace NBlunt {

// messages for notify window
const UINT k_Msg_ScanDone = WM_APP + 0x211;     // lParam : (CScanResult *), receiver must delete it
const UINT k_Msg_ScanProgress = WM_APP + 0x212; // wParam : opId, lParam : progress (0 - 1000)

enum
{
  k_ScanEngine_None = 0,  // there is no working scan engine: the files were NOT scanned
  k_ScanEngine_Amsi,      // installed antivirus via Antimalware Scan Interface
  k_ScanEngine_Defender   // Microsoft Defender command line scanner
};

struct CScanResult
{
  int OpId;
  int Engine;
  unsigned NumItems;       // number of top level items
  unsigned NumFilesTotal;  // number of files in these items
  unsigned NumFiles;       // number of files that were scanned
  unsigned NumFailed;      // number of files that could not be read for scan
  bool Cancelled;
  int ErrorCode;           // exit code of MpCmdRun.exe, if it failed
  DWORD ElapsedMs;
  UStringVector Threats;         // names of threats (only Defender provides names)
  UStringVector ThreatFiles;     // paths of infected files
  UStringVector SuspiciousNames; // paths of files with deceptive names

  CScanResult(): OpId(0), Engine(k_ScanEngine_None), NumItems(0), NumFilesTotal(0), NumFiles(0),
      NumFailed(0), Cancelled(false), ErrorCode(0), ElapsedMs(0) {}
};

void ScanEngine_Start(HWND notify, int opId, const UStringVector &paths);
void ScanEngine_Cancel(int opId);
void ScanEngine_Shutdown();

// these functions are exported for tests
UString Scan_FindDefender();
void Scan_ParseDefenderOutput(const UString &text, UStringVector &threats, UStringVector &files);
bool Scan_IsSuspiciousName(const UString &name);

}

#endif
