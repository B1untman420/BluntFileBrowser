// BluntExtract.h
// BluntFileBrowser: list of files of current extraction:
// what was extracted, what is left, and what the user wants to skip.

#ifndef ZIP7_INC_BLUNT_EXTRACT_H
#define ZIP7_INC_BLUNT_EXTRACT_H

#include "../Common/OpenArchive.h"

namespace NBluntList {

// ---------- called from extraction thread ----------

// it reads the names and sizes of all items before extraction
void Begin(const CArc &arc, const UInt32 *indices, UInt32 numItems);
// returns false, if the item must be skipped
bool OnItemStart(UInt32 index, bool isDir, const UString &path);
// the existing file was not overwritten
void OnItemSkipped(UInt32 index);
void OnItemFinish(UInt32 index, bool isOk);
// BzG.exe : it writes the path to the list for BluntFileBrowser.exe, that scans these files later
void OnFileWritten(const UString &path);

// ---------- called from thread of progress dialog ----------

// the extraction will wait until the user selects the files and calls Start()
void SetPickMode(bool pick);
void Start();

void Reset(); // call it before the start of extraction thread
unsigned GetNumFiles();
unsigned GetNumSkipped();

// it's called from timer of progress dialog. It shows the window for long operations
void Wnd_OnTimer(HWND progressDialog);
void Wnd_Show(HWND progressDialog);
void Wnd_SetPaused(bool paused);
void Wnd_Close();

}

#endif
