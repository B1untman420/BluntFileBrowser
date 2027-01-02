// BluntTags.h
// BluntFileBrowser: color tags for files and folders. The list is stored in our folder,
// so the files are not changed.

#ifndef ZIP7_INC_BLUNT_TAGS_H
#define ZIP7_INC_BLUNT_TAGS_H

#include "../../../Common/MyWindows.h"
#include "../../../Common/MyString.h"

namespace NBlunt {

struct CTag
{
  UInt32 Id;
  COLORREF Color;
  UString Name;
};

struct CTagFile
{
  UInt32 TagId;
  UInt32 Volume;   // serial number of volume
  UInt64 FileId;   // it allows to find renamed file
  UString Path;    // without path separator at the end
};

extern const COLORREF k_Tag_Colors[7];
extern const wchar_t * const k_Tag_ColorNames[7];

// these functions are for the thread of window
void Tags_Init(const UString &filePath);
bool Tags_Refresh();  // it reads the file, if another window has changed it. It returns true, if it was changed
const CObjectVector<CTag> &Tags_Get();
int  Tags_Find(UInt32 id);
bool Tags_Add(const UString &name, COLORREF color);
bool Tags_Rename(UInt32 id, const UString &name);
bool Tags_SetColor(UInt32 id, COLORREF color);
bool Tags_Delete(UInt32 id);
bool Tags_Set(UInt32 id, const UStringVector &paths, bool tagged);
bool Tags_HaveAll(UInt32 id, const UStringVector &paths);
unsigned Tags_GetNumFiles(UInt32 id);
unsigned Tags_GetColors(const UString &path, COLORREF *colors, unsigned numMax); // it's fast
void Tags_GetFiles(UInt32 id, CObjectVector<CTagFile> &files);
// the files that were moved: pairs (old path, new path)
bool Tags_SetMoved(const UStringVector &from, const UStringVector &to);

// it's slow: call it from another thread.
// It returns false, if there is no such file. It changes (f.Path), if the file was renamed or moved in same volume
bool Tag_Resolve(CTagFile &f);

}

#endif
