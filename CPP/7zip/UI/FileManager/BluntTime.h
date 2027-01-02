// BluntTime.h
// BluntFileBrowser: 12-hour or 24-hour clock in all windows.

#ifndef ZIP7_INC_BLUNT_TIME_H
#define ZIP7_INC_BLUNT_TIME_H

#include "../../../Common/MyWindows.h"

namespace NBlunt {

// The user selects it in settings. Default is 12-hour clock. It's read from registry, because BzG.exe also uses it.
inline bool Time_Is12Hour()
{
  static DWORD s_Tick = 0;
  static bool s_Loaded = false;
  static bool s_Val = true;
  const DWORD tick = GetTickCount();
  if (!s_Loaded || tick - s_Tick > 200)
  {
    s_Loaded = true;
    s_Tick = tick;
    s_Val = true;
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\BluntFileBrowser", 0, KEY_READ, &key) == ERROR_SUCCESS)
    {
      DWORD v = 0, size = sizeof(v), type = 0;
      if (RegQueryValueExW(key, L"Clock24", NULL, &type, (LPBYTE)&v, &size) == ERROR_SUCCESS && type == REG_DWORD)
        s_Val = (v == 0);
      RegCloseKey(key);
    }
  }
  return s_Val;
}

// "2027-01-02 14:05:09" -> "2027-01-02 2:05:09 PM". The buffer must have space for 3 additional characters
template <class T> void Time_FixText(T *s)
{
  unsigned len = 0;
  while (s[len] != 0)
    len++;
  if (len < 16 || s[4] != '-' || s[7] != '-' || s[10] != ' ' || s[13] != ':'
      || s[11] < '0' || s[11] > '2' || s[12] < '0' || s[12] > '9' || !Time_Is12Hour())
    return;
  const unsigned h24 = (unsigned)(s[11] - '0') * 10 + (unsigned)(s[12] - '0');
  if (h24 > 23)
    return;
  const unsigned h = (h24 % 12 == 0) ? 12 : h24 % 12;
  unsigned end = 13;
  while ((s[end] >= '0' && s[end] <= '9') || s[end] == ':' || s[end] == '.')
    end++;
  const unsigned numDigits = (h >= 10) ? 2 : 1;
  // the tail is moved for " PM" : it goes from the end, because the new text is longer
  const unsigned shift = 3 - (2 - numDigits);
  for (unsigned i = len + 1; i > end;)
  {
    i--;
    s[i + shift] = s[i];
  }
  if (numDigits == 1)
    for (unsigned i = 12; i + 1 < end; i++)
      s[i] = s[i + 1];
  if (numDigits == 2)
    s[11] = (T)('0' + h / 10);
  s[11 + numDigits - 1] = (T)('0' + h % 10);
  const unsigned p = end - (2 - numDigits);
  s[p] = ' ';
  s[p + 1] = (T)(h24 >= 12 ? 'P' : 'A');
  s[p + 2] = 'M';
}

}

#endif
