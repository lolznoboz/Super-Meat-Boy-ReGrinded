// SuperMeatBoy\Src\SMBPortal.cpp (startup part)
#include "SMBPortal.h"
#include "engine/Animation.h"
#include "engine/Engine.h"

namespace SMB_1 {

SMBPortal*    g_portal = nullptr;          // DAT_0070a400
FlashLibrary* g_portalLibrary = nullptr;   // DAT_0070a3f0

// 0x0049c8f0
SMBPortal::SMBPortal()
{
    std::string path = PlatformPath("/Menus/portal.am");
    g_portalLibrary = new FlashLibrary(path.c_str());
    // The captions are in English in the binary, not localized.
    static const char* const kText[][2] = {
        { "featured", "Featured" },
        { "featuredtitle", "Featured Chapters" },
        { "featuredtitle2", "Featured Levels" },
        { "chapter", "Tile Set" },
        { "chapterportal", "Chapters" },
        { "char", "Char" },
        { "difficulty", "Difficulty" },
        { "funfactor", "Fun Factor" },
        { "levelportal", "Levels" },
        { "name", "name" },
        { "search", "Search" },
        { "unknowntxt", "The Unknown" },
        { "num", "#" },
        { "go", "Go" },
        { "utext1", "Select your difficulty" },
        { "entertheunknown", "Enter The Unknown" },
        { "utext2", "is a randomly generated chapter created by high ranking user made levels" },
    };
    for (const auto& t : kText)
        g_portalLibrary->SetText(t[0], "%s", t[1]);   // 0x00503cd0
    // TODO: the level browser (0x0049cb90, 0x3368 bytes) and its Load
    // (vtable slot 2), which takes the portal's many clips.
    g_portal = this;
}

} // namespace SMB_1
