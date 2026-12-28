// SuperMeatBoy\Src\SMBPalette.cpp (0x0048d580 and the functions around it)
#include "PalettePreload.h"
#include "SMBPalette.h"
#include "SuperMeatBoy.h"
#include "platform/PlatformThread.h"

#include <string>

namespace SMB_1 {

namespace {

std::string g_name;                 // +0x0c
SMBPalette* g_preloaded = nullptr;  // +0x08 written by the thread, read after it is joined
Platform::Thread& g_thread = *new Platform::Thread;   // +0x24 (and the event at +0x00); never destroyed

void Wait()
{
    if (g_thread.joinable())
        g_thread.join();
}

} // namespace

// The original keeps the palettes it makes with `async` 0 in a list by
// name (DAT_0070a3bc) that nothing empties; here they are made anew.
void PalettePreload_Start(const char* name, int async)
{
    if (g_game->m_devMode == 1 || g_name == name)
        return;
    const SMBPalette* current = SMBPalette_Current();
    if (current && current->Name() == name)
        return;
    PalettePreload_Drop();
    g_name = name;
    if (async == 1)
        g_thread = Platform::Thread_ForLoading([] { g_preloaded = new SMBPalette(g_name.c_str()); });   // 0x00493fa0
    else
        g_preloaded = new SMBPalette(name);
}

SMBPalette* PalettePreload_Take(const char* name)
{
    if (g_name.empty() || g_name != name)
        return nullptr;
    Wait();
    SMBPalette* palette = g_preloaded;
    g_preloaded = nullptr;
    g_name.clear();
    return palette;
}

// The original forgets the palette without freeing it.
void PalettePreload_Drop()
{
    Wait();
    delete g_preloaded;
    g_preloaded = nullptr;
    g_name.clear();
}

} // namespace SMB_1
