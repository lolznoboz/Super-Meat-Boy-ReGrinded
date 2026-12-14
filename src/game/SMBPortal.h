// SMBPortal (SuperMeatBoy\Src\SMBPortal.cpp): the user level portal,
// 0x80 bytes. Only its library and captions are rebuilt so far.
#pragma once

namespace SMB_1 {

class FlashLibrary;

class SMBPortal
{
public:
    // 0x0049c8f0
    SMBPortal();

    int   m_mode = 2;        // +0x00
    void* m_browser = nullptr;   // +0x04 0x3368-byte object (0x0049cb90): TODO
    float m_unk14 = 3.0f;    // +0x14
};

extern SMBPortal*    g_portal;          // DAT_0070a400
extern FlashLibrary* g_portalLibrary;   // DAT_0070a3f0

} // namespace SMB_1
