// loctest: loads locdb.txt with the reconstructed loader (GameLocalizedText)
// and writes every kept string as UTF-8, one per line, for comparison.
//   loctest <locdb.txt> <out.txt>
#include "engine/GameLocalizedText.h"
#include "engine/Log.h"

#include <stdio.h>
#include <windows.h>

// The window code the loader's log needs wants these two from the game.
int Game_Main(void*, const char*) { return 0; }
namespace Platform { void Mouse_AddWheel(float) {} }

int main(int argc, char** argv)
{
    if (argc < 3) { printf("usage: loctest <locdb.txt> <out.txt>\n"); return 2; }
    LocalizedText_Load(argv[1]);
    FILE* f = fopen(argv[2], "wb");
    if (!f) return 1;
    for (int i = 0; i < LocalizedText_Count(); ++i) {
        char buf[8192];
        int n = WideCharToMultiByte(CP_UTF8, 0, LocalizedText_Get(i), -1, buf, sizeof(buf), nullptr, nullptr);
        for (char* c = buf; n && *c; ++c) {   // one line per string: escape newlines
            if (*c == '\n') fputs("\\n", f);
            else if (*c != '\r') fputc(*c, f);
        }
        fputc('\n', f);
    }
    fclose(f);
    printf("%d strings\n", LocalizedText_Count());
    return 0;
}
