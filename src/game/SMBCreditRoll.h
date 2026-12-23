// The credits after the final boss (SuperMeatBoy\Src\SMBCreditRoll.cpp).
#pragma once

namespace SMB_1 {

class FlashLibrary;
class FlashLibraryInstance;

class SMBCreditRoll   // 8 bytes
{
public:
    // 0x004bbd50: `light` 1 the light world's credits, 0 the dark world's.
    explicit SMBCreditRoll(int light);
    ~SMBCreditRoll();   // 0x004bbeb0

    // 0x004bc1c0: plays them as a cutscene.
    void Play(void (*onFinished)(void* arg, int skipped, int forced));

private:
    FlashLibrary*         m_library = nullptr;   // +0x00
    FlashLibraryInstance* m_clip = nullptr;      // +0x04 "intro"
    bool                  m_skipArmed = false;   // not in the original: no key is held since they started
};

} // namespace SMB_1
