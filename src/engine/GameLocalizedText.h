// locdb.txt string table (loader at 0x00453020; GameLocalizedText.h is
// named in the exe's asserts).
//
// locdb.txt is UTF-16LE, one row per string, columns separated by tabs and
// rows by CRLF. Row 0 names the languages. Column 0 is the string key;
// the loader keeps only the column of the current language, with '"'
// removed.
#pragma once

#include <wchar.h>

// 0x00453a00: Steam language name -> locdb column. english 1, japanese 2,
// german 3, french 4, spanish 5, italian 6, korean 7, portuguese 9,
// chinese 10, polish 11, russian 12.
int LocalizedText_LanguageColumn(const char* steamLanguage);

// 0x00453020
void LocalizedText_Load(const char* path);

// 0x00453310: the "-buildloc" command line runs this instead of the game.
// TODO: reconstruct (writes the localisation build output).
void LocalizedText_BuildLoc(const char* path);

const wchar_t* LocalizedText_Get(int row);
int LocalizedText_Count();
