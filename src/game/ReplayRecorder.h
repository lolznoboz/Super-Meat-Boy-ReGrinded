// The replay recorder (0x190 bytes, DAT_0070a230, made by 0x004babd0):
// every attempt at a level, kept as keyframes so the replay after the
// level can play them all back at once as ghosts.
#pragma once

#include <stdint.h>

namespace SMB_1 {

// One keyframe (12 bytes): the character's state and where it was.
//   bits 0-1    keys: 1 special (run), 2 jump
//   bits 2-6    animation state
//   bits 7-10   effect played + 1 (0x004e07b0), bit 11 / 12 its flips
//   bit 13      flag 0x1 (facing)       bit 14  flag 0x200 (on a slope)
//   bits 15-17  flags 0x70000
//   bits 18-20  the clip's variant
//   bits 21-24  frames this keyframe holds for
//   bit 25      flag 0x2 (airborne)     bit 26  flag 0x4 (on a wall)
//   bit 30      flag 0x40 (running)
struct ReplayFrame
{
    uint32_t bits = 0;
    float    position[2] = {};

    int Anim() const    { return (bits >> 2) & 0x1f; }
    int Variant() const { return (bits >> 18) & 7; }
    int Hold() const    { return (bits >> 21) & 0xf; }
};

class ReplayRecorder
{
public:
    static const int kNumSlots = 40;          // one per attempt (0x28)
    static const int kFramesPerSlot = 0x870;  // 0x6540 bytes each

    // 0x004babd0
    ReplayRecorder();
    ~ReplayRecorder();

    // 0x004bb590: forgets every attempt.
    void Clear();
    // 0x004bb5e0: 1 records, 0 plays back.
    void SetRecording(int recording);
    bool Recording() const { return m_recording == 1; }
    // 0x004baf60: the attempt after a death goes in the next slot (the
    // 41st wraps round to the first).
    void NextAttempt();
    // 0x004bb610: empties the current attempt.
    void ClearAttempt();
    // 0x004bb640: a fresh keyframe for the character to fill this step.
    ReplayFrame* BeginFrame();
    // 0x004bb550
    void AddKeys(uint32_t keys) { m_frame.bits |= keys & 3; }
    // 0x004bafb0: stores the keyframe when something changed or every
    // fifth step (`clipChanged` 1: always).
    void Commit(int clipChanged);
    // 0x004bb210: the keyframe of attempt `slot` for playback step
    // `*time` of keyframe `*index` (both moved on); NULL at the end.
    const ReplayFrame* Next(int slot, int* time, int* index) const;

    // 0x004bb660 (with its writer 0x004bb8c0, run on a thread there):
    // every attempt to "UserData/<level>_<character>_<n>_<n>.rpl". The file:
    // the level's name (16 bytes), the number of attempts and the character
    // (a byte each), 0xffff, the last attempt, each attempt's keyframe count,
    // then the keyframes (3 values each), all little-endian.
    bool Save(const char* levelName, int character) const;

    // 0x004bb2a0 (with 0x004bb080, which reads the header): the attempts of
    // such a file, from the packages too.
    bool Load(const char* path);

    int NumAttempts() const { return m_numAttempts; }
    int LastAttempt() const { return m_lastAttempt; }

private:
    struct Slot
    {
        int          count = 0;      // +0x3c + 8 * i
        ReplayFrame* frames = nullptr;   // +0x40 + 8 * i
    };

    int          m_frameIndex = 0;   // +0x18 keyframes in the current slot
    int          m_unk1c = 0;        // +0x1c
    ReplayFrame* m_buffer = nullptr; // +0x20 0xfd200 bytes
    int          m_unk28 = 0x10;     // +0x28
    int          m_numAttempts = 0;  // +0x2c
    int          m_slot = 0;         // +0x30 the attempt being recorded
    int          m_lastAttempt = 0;  // +0x34 the one before it (the winner)
    Slot         m_slots[kNumSlots]; // +0x3c
    int          m_recording = 1;    // +0x17c
    ReplayFrame  m_frame;            // +0x180 the keyframe being built
    int          m_sinceCommit = 0;  // +0x18c steps since the last one stored
};

extern ReplayRecorder* g_replayRecorder;   // DAT_0070a230

} // namespace SMB_1
