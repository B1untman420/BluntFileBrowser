// BluntUI.h
// BluntFileBrowser: dark window chrome (tabs, navigation bar, sidebar,
// command bar, status bar), Status Center and safety scan of transferred files.

#ifndef ZIP7_INC_BLUNT_UI_H
#define ZIP7_INC_BLUNT_UI_H

#include "../../../Common/MyWindows.h"
#include "../../../Common/MyString.h"

#define BLUNT_APP_NAME L"BluntFileBrowser"

// command IDs (WM_COMMAND of main window). They must not overlap IDs from resource.h
#define IDM_BLUNT_NEW_TAB       1001
#define IDM_BLUNT_CLOSE_TAB     1002
#define IDM_BLUNT_NEXT_TAB      1003
#define IDM_BLUNT_PREV_TAB      1004
#define IDM_BLUNT_BACK          1005
#define IDM_BLUNT_FORWARD       1006
#define IDM_BLUNT_ADDRESS       1007
#define IDM_BLUNT_STATUS_CENTER 1008
#define IDM_BLUNT_PIN           1009
#define IDM_BLUNT_SCAN_TOGGLE   1010
#define IDM_BLUNT_SCAN_NOW      1011
#define IDM_BLUNT_TRANSPARENT   1012
#define IDM_BLUNT_DELETE_PERM   1013
#define IDM_BLUNT_HISTORY       1014
#define IDM_BLUNT_SEARCH        1015
#define IDM_BLUNT_REOPEN_TAB    1016
#define IDM_BLUNT_SHOW_HIDDEN   1017
#define IDM_BLUNT_TERMINAL      1018
#define IDM_BLUNT_RESTORE_TABS  1019
#define IDM_BLUNT_UPDATE        1020
#define IDM_BLUNT_AUTO_UPDATE   1021
#define IDM_BLUNT_DOWNLOADS     1022
#define IDM_BLUNT_TREE          1023
#define IDM_BLUNT_SETTINGS      1024

class CPanel;

namespace NBlunt {

// ---------- dark mode ----------
void InitDarkMode();                 // call before creation of windows
void ApplyDarkTitleBar(HWND hwnd);
void ThemeListView(HWND listView);
void ThemeOwnListView(HWND listView); // for lists that are not in CPanel
void ThemeButton(HWND button);
// returns true, if (result) must be returned from window procedure of list view
bool ListView_OnNotify(HWND listView, LPARAM lParam, LRESULT &result);

// ---------- main window ----------
void Chrome_Create(HWND mainWindow);
void Chrome_Destroy();
// rectangle (client coordinates of main window) for file panels
void Chrome_GetPanelsRect(HWND mainWindow, RECT &rect);
// returns true, if message was processed, and (result) must be returned
bool Chrome_WndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam, LRESULT &result);
bool Chrome_OnCommand(unsigned id);
void Chrome_Invalidate();
void FocusAddressBar();
// drag and drop: it returns folder (with path separator) of sidebar item, tab or address bar under cursor
bool Chrome_GetDropFolder(POINT ptScreen, UString &path);
void Chrome_DropLeave();

// ---------- notifications from panels ----------
void OnPanelPathChanged(CPanel *panel);
void OnMiddleClick(CPanel *panel, unsigned realIndex);
void OnPanelFocused();
void OnPanelStatus(CPanel *panel, unsigned numSelected, unsigned numItems, UInt64 selectedSize);

// ---------- Status Center : operations ----------
// description of operation that will be started by next progress dialog
void Op_Describe(const UString &verb, const UString &what, const UString &src, const UString &dest);
int  Op_Begin(const UString &title, HWND progressDialog);
void Op_Update(int id, UInt64 total, UInt64 completed, UInt64 elapsedMs, bool paused, const UString &curPath);
void Op_End(int id, bool cancelled, unsigned numErrors);
bool Op_HideProgressDialog();
// 7zG.exe works in own process. We show its result in Status Center and in the list of recent operations
void Ext_Describe(const wchar_t *verb, const UStringVector &paths, const UString &destDir, const UString &destName);
void Ext_BeforeStart(); // it must be called just before the process is created
void Ext_Started(HANDLE process);

// ---------- safety scan ----------
// context menu of panel: (x, y) - screen coordinates
void ShowPanelMenu(CPanel *panel, int x, int y);
// it returns false, if the operation is not supported for that folder
bool Clip_CutCopy(CPanel *panel, bool cut);
void Clip_Paste(CPanel *panel);

// ---------- search ----------
bool Search_DoesMatch(const UString &filter, const wchar_t *name);
bool ShowHiddenFiles();

// ---------- list of files ----------
bool Tags_IsEnabledFor(const CPanel *panel);
void Tags_OnRenamed(const UString &from, const UString &to);
bool IsNewestFirstFolder(const UString &path);
bool IsDownloadsMarked(const UString &path); // the newest file must be marked in that folder
bool IsSizeWithUnits();
void SizeToText(UInt64 size, wchar_t *s); // up to 31 characters
void GetNewestColors(COLORREF &text, COLORREF &back);
void DrawItemMarks(HWND listView, HDC dc, int index, const UString &path, bool newest);

// ---------- tabs of previous session ----------
// it returns the folder of selected tab, if the program was started without path
UString Session_GetStartPath();

// ---------- commands of File Explorer menu: there is no main window ----------
void Shell_Begin();
void Shell_WaitOperations();

bool Scan_IsEnabled();
void Scan_Queue(const UStringVector &paths);

}

// MyLoadMenu.cpp
HMENU Blunt_GetMainMenu();

#endif
