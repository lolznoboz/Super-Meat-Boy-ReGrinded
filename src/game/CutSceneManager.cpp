// SuperMeatBoy\Src\SMBCutSceneManager.cpp
#include "CutSceneManager.h"
#include "engine/Animation.h"
#include "engine/Engine.h"
#include "engine/FontEmitter.h"
#include "engine/GameLocalizedText.h"

#include <stdio.h>

namespace SMB_1 {

GSMBCutSceneManager* g_cutSceneManager = nullptr;   // DAT_0070999c

// 0x00503c90: formats a localized string into the shared buffer
// (DAT_00711384) and puts it in the text field.
static void SetTextFieldString(FlashTextField* field, const wchar_t* text)
{
    static wchar_t buffer[0x400];
    if (!text) {
        field->m_emitter->SetText(L"");   // the original passes NULL here
        return;
    }
    _snwprintf(buffer, 0x400, L"%s", text);   // the original uses `text` as the format
    buffer[0x3ff] = L'\0';
    field->m_emitter->SetText(buffer);
}

// 0x004637f0
GSMBCutSceneManager::GSMBCutSceneManager(int loadingScreen)
{
    if (loadingScreen == 1) {
        std::string path = PlatformPath("/Menus/loading.am");
        m_loadingLibrary = new FlashLibrary(path.c_str());
        m_loadingText = m_loadingLibrary->FindTextField("loading");
        m_loading2 = m_loadingLibrary->FindMovieClip("loading2");
        m_loading1 = m_loadingLibrary->FindMovieClip("loading1");
        if (m_loadingText)
            SetTextFieldString(m_loadingText, LocalizedText_Get(0xca));
    }
    // TODO: creates a UILabel (0x00507330, DAT_00709994) sized from the
    // window height, then calls 0x00507860(0) and the label's slot 7.
}

} // namespace SMB_1
