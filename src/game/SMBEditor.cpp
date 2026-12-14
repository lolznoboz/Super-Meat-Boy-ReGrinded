// SuperMeatBoy\Src\SMBEditor.cpp (startup part)
#include "SMBEditor.h"
#include "engine/Animation.h"
#include "engine/Engine.h"
#include "engine/TexturePackage.h"

namespace SMB_1 {

SMBEditor*    g_editor = nullptr;          // DAT_0070a46c
FlashLibrary* g_editorLibrary = nullptr;   // DAT_0070a494

// 0x004a2d30
SMBEditor::SMBEditor()
{
    g_editor = this;
    // TODO: the editor's render layer (SMBEditorRenderLayer, DAT_0070a51c),
    // the tile callbacks (DAT_0070c18c ...), 0x004b5120 and the 32 x 32
    // grid (0x004b0e60).
    CreateDeviceResources();
    std::string path = PlatformPath("/Menus/editor.am");
    g_editorLibrary = new FlashLibrary(path.c_str());
    // TODO: the editor's clips ("startpoint", "editor", the tile and tool
    // palettes ...), forms and text; 0x004f3570 registers
    // CreateDeviceResources for device resets.
}

// 0x004a74d0
void SMBEditor::CreateDeviceResources()
{
    // TODO: the three vertex buffers (DAT_0070a4c0 / DAT_0070a4c8 /
    // DAT_0070a4c4: 0x40, 0x20 and 0x640 bytes) for the grid and cursor.
    TexturePackage icons("resources/Textures/editoricons.tp");   // 0x0051b770
    m_icons[0] = icons.CreateTexture(0);   // +0x98
    m_icons[2] = icons.CreateTexture(2);   // +0xa0
    m_icons[1] = icons.CreateTexture(1);   // +0x9c
    m_icons[3] = icons.CreateTexture(3);   // +0xa4
}

} // namespace SMB_1
