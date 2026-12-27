#include "GameLocalizedText.h"
#include "Win32/File.h"

#include <stdlib.h>
#include <string.h>
#include <vector>

static wchar_t*  g_locText = nullptr;    // DAT_00711794: all kept strings, back to back
static wchar_t** g_locRows = nullptr;    // DAT_00711798: one pointer per row
static int       g_locCount = 0;         // DAT_0071179c

// 0x00453a00
int LocalizedText_LanguageColumn(const char* lang)
{
    static const struct { const char* name; int column; } kLanguages[] = {
        { "english", 1 }, { "japanese", 2 }, { "german", 3 }, { "french", 4 },
        { "spanish", 5 }, { "italian", 6 }, { "korean", 7 }, { "chinese", 10 },
        { "portuguese", 9 }, { "russian", 12 }, { "polish", 11 },
    };
    for (size_t i = 0; i < sizeof(kLanguages) / sizeof(kLanguages[0]); ++i)
        if (strcmp(lang, kLanguages[i].name) == 0)
            return kLanguages[i].column;
    return 1;   // TODO: confirm the fall-through value (export cut off)
}

// 0x00453020
void LocalizedText_Load(const char* path)
{
    if (!File::Exists(path, 0))
        return;
    FileDesc desc;
    desc.path = path;
    File file(desc);
    uint32_t bytes = file.Size();
    // UTF-16, little-endian; a wchar_t can be larger than that.
    wchar_t* text = (wchar_t*)malloc((bytes / 2) * sizeof(wchar_t));
    std::vector<uint8_t> raw(bytes);
    file.Read(raw.data(), bytes);
    for (uint32_t i = 0; i < bytes / 2; ++i)
        text[i] = (wchar_t)(raw[i * 2] | raw[i * 2 + 1] << 8);

    // The original asks Steam for the game language here
    // (ISteamApps::GetCurrentGameLanguage). No Steam yet: English.
    int column = LocalizedText_LanguageColumn("english");

    // Two passes: the first sizes the buffers, the second copies.
    int chars = (int)(bytes / 2);
    int textSize = 0;
    for (int pass = 0; pass < 2; ++pass) {
        int col = 0, row = 0, written = 0;
        int cellStart = 1;   // skips the BOM
        for (int i = 0; i < chars; ++i) {
            wchar_t c = text[i];
            bool endOfRow = (c == L'\n' && i > 0 && text[i - 1] == L'\r');
            if (c != L'\t' && !endOfRow)
                continue;
            if (col == column) {
                int len = i - cellStart;          // for CRLF this includes the '\r'
                if (c == L'\t')
                    len += 1;                     // room for the terminator
                if (pass == 1) {
                    g_locRows[row] = g_locText + written;
                    int n = 0;
                    for (int k = 0; k < len - 1; ++k)
                        if (text[cellStart + k] != L'"')
                            g_locRows[row][n++] = text[cellStart + k];
                    g_locRows[row][n] = 0;
                    written += len;
                    ++g_locCount;
                } else {
                    textSize += len + 1;
                }
            }
            ++col;
            if (endOfRow) {
                col = 0;
                ++row;
            }
            cellStart = i + 1;
        }
        if (pass == 0) {
            g_locText = (wchar_t*)malloc(textSize * sizeof(wchar_t));
            g_locRows = (wchar_t**)malloc((row + 1) * sizeof(wchar_t*));
            g_locRows[0] = g_locText;
        }
    }
    free(text);
}

void LocalizedText_BuildLoc(const char* /*path*/)
{
}

const wchar_t* LocalizedText_Get(int row)
{
    return (row >= 0 && row < g_locCount) ? g_locRows[row] : L"";
}

int LocalizedText_Count()
{
    return g_locCount;
}
