// BluntDark.h : dark theme for all dialogs and message boxes

#ifndef ZIP7_INC_BLUNT_DARK_H
#define ZIP7_INC_BLUNT_DARK_H

#include "../../../Common/MyWindows.h"

namespace NBluntDark {

void Init();                  // call it once at program start
void HookThread();            // all new dialogs of current thread will be dark
void ApplyDialog(HWND hwnd);  // dialog and all its controls
void ApplyTitleBar(HWND hwnd);
void ApplyButton(HWND hwnd);
void ApplyListView(HWND hwnd);

}

#endif
