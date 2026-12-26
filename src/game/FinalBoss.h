// FinalBoss (SuperMeatBoy\Src\FinalBoss.cpp): Dr. Fetus. First the chase
// after him through chapter 6's boss level: he is a second player's
// character playing a recorded run, /Bosses/drfetus.rpl, and fires missiles
// back. Once he is caught, Bandage Girl's way out of the collapsing
// laboratory (boss62.smbl, or boss62x.smbl in the dark world), his end and
// the credits.
#pragma once

#include "SMBBoss.h"
#include "engine/Audio.h"

namespace SMB_1 {

class DrFetus;
class FlashLibraryInstance;
class ReplayRecorder;
class SMBCreditRoll;

class FinalBoss : public SMBBoss   // 0x124 bytes, vtable 0x0068732c
{
public:
    FinalBoss();              // 0x004ecba0
    ~FinalBoss() override;    // 0x004ecd50

    // Render (0x004ed000) and Die (0x004ecf90) do nothing.
    void Update() override;                                 // 0x004ed410
    bool HitTest(const Bounds2D& box) override;             // 0x004ecf60
    void Reset() override;                                  // 0x004ed010
    void CameraTarget(float out[2]) const override;         // 0x004ecee0
    void Position(float out[2]) const override;             // 0x004ecf30

private:
    // The markers of the chase (boss6.smbl) and the way out (boss62.smbl).
    enum
    {
        MARKER_START = 0,       // the chase: where he starts
        MARKER_CAUGHT_X = 8,    //   right of this he only falls
        MARKER_CAUGHT_Y = 9,    //   and under this he is caught
        MARKER_EXIT_Y = 4,      // the way out: over this
        MARKER_EXIT_X = 5,      //   and left of this it is won
    };

    static void OnCaught(void* arg, int skipped, int forced);       // 0x004ed0f0
    static void OnEndDone(void* arg, int skipped, int forced);      // 0x004ed170
    static void OnCreditsDone(void* arg, int skipped, int forced);  // 0x004ed0a0
    void StartEscape();   // 0x004ed210

    bool m_cutScene = false;                  // +0x10c bit 31: waits for a cutscene
    bool m_chase = true;                      // +0x10c bit 30
    DrFetus*        m_fetus = nullptr;        // +0x110
    ReplayRecorder* m_run = nullptr;          // +0x114
    FlashLibrary*   m_endLibrary = nullptr;   // +0x118 the last cutscene
    FlashLibraryInstance* m_endClip = nullptr;   // +0x11c
    SMBCreditRoll*  m_credits = nullptr;      // +0x120
};

} // namespace SMB_1
