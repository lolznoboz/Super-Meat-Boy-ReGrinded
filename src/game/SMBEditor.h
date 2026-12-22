// SMBEditor (SuperMeatBoy\Src\SMBEditor.cpp): the level editor, 0xcc
// bytes, created at startup. Only its asset loading is rebuilt so far.
#pragma once

#include <string>

namespace SMB_1 {

class Texture;

class FlashLibrary;
class FlashLibraryInstance;

class SMBEditor
{
public:
    // 0x004a2d30
    SMBEditor();

    // 0x004a74d0 (also the device-created callback): the editor's vertex
    // buffers and the four icon textures.
    void CreateDeviceResources();

    Texture* m_icons[4] = {};   // +0x98 icons 0, 1, 2, 3
    std::string m_levelName;    // +0xac the level last loaded (LoadSMBLevel), named in saved replays
    int      m_unkC8 = 0;       // +0xc8 set by Init (dev mode and DAT_0070a208)
};

extern SMBEditor*    g_editor;          // DAT_0070a46c
extern FlashLibrary* g_editorLibrary;   // DAT_0070a494

} // namespace SMB_1
