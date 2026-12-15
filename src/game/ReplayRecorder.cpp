// The replay recorder: each attempt at a level as keyframes.
#include "ReplayRecorder.h"

#include <string.h>

namespace SMB_1 {

ReplayRecorder* g_replayRecorder = nullptr;   // DAT_0070a230

// 0x004babd0
ReplayRecorder::ReplayRecorder()
{
    m_buffer = new ReplayFrame[kNumSlots * kFramesPerSlot];   // 0xfd200 bytes
    for (int i = 0; i < kNumSlots; ++i)
        m_slots[i].frames = m_buffer + i * kFramesPerSlot;
}

ReplayRecorder::~ReplayRecorder()
{
    delete[] m_buffer;
}

// 0x004bb590
void ReplayRecorder::Clear()
{
    m_slot = 0;
    m_unk1c = 0;
    m_frameIndex = 0;
    m_numAttempts = 0;
    m_lastAttempt = 0;
    for (Slot& slot : m_slots)
        slot.count = 0;
    memset(m_buffer, 0, sizeof(ReplayFrame) * kNumSlots * kFramesPerSlot);
}

// 0x004bb5e0. TODO: DAT_0070bf28 +0x60 = (recording == 1).
void ReplayRecorder::SetRecording(int recording)
{
    m_recording = recording;
    m_unk1c = 0;
}

// 0x004baf60
void ReplayRecorder::NextAttempt()
{
    if (m_recording != 1)
        return;
    ++m_slot;
    if (m_numAttempts < m_slot)
        m_numAttempts = m_slot;
    if (m_slot >= kNumSlots)
        m_slot = 0;
    else if (m_slot < 0)
        m_slot = kNumSlots - 1;
    m_frameIndex = 0;
    m_lastAttempt = m_slot - 1 > 0 ? m_slot - 1 : 0;
}

// 0x004bb610
void ReplayRecorder::ClearAttempt()
{
    if (m_recording != 1)
        return;
    m_sinceCommit = 0;
    m_frameIndex = 0;
    m_unk1c = 0;
    m_slots[m_slot].count = 0;
}

// 0x004bb640
ReplayFrame* ReplayRecorder::BeginFrame()
{
    m_frame = ReplayFrame();
    return &m_frame;
}

// 0x004bafb0
void ReplayRecorder::Commit(int clipChanged)
{
    Slot& slot = m_slots[m_slot];
    if (slot.count >= kFramesPerSlot)
        return;
    if (m_sinceCommit > 4 || (m_frame.bits & 0x780) != 0 || clipChanged == 1 ||
        (m_frame.bits & 0x40000000) != 0) {
        ReplayFrame& stored = slot.frames[m_frameIndex];
        stored = m_frame;   // 0x004badd0
        ++slot.count;
        if (clipChanged == 1)
            stored.bits = (stored.bits & 0xfebfffff) | 0xa00000;   // holds for 5
        if (m_frameIndex > 0) {
            // The keyframe before holds until this one.
            ReplayFrame& previous = slot.frames[m_frameIndex - 1];
            previous.bits ^= ((uint32_t)m_sinceCommit << 21 ^ previous.bits) & 0x1e00000;
        }
        ++m_frameIndex;
        m_sinceCommit = 0;
    }
    ++m_sinceCommit;
}

// 0x004bb210
const ReplayFrame* ReplayRecorder::Next(int slotIndex, int* time, int* index) const
{
    const Slot& slot = m_slots[slotIndex];
    // (The original reads past a full slot into the next one.)
    int hold = *index < kFramesPerSlot ? slot.frames[*index].Hold() : 0;
    if (hold <= *time) {
        *time = 0;
        ++*index;
    }
    ++*time;
    if (*index < slot.count) {
        const ReplayFrame* frame = &slot.frames[*index];
        return frame->Hold() != 0 ? frame : nullptr;
    }
    return nullptr;
}

} // namespace SMB_1
