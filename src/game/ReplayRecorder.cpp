// The replay recorder: each attempt at a level as keyframes.
#include "ReplayRecorder.h"

#include <string.h>
#include <stdio.h>
#include <string>
#include <vector>
#include "engine/Engine.h"
#include "engine/Win32/File.h"
#include "platform/PlatformFile.h"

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

// 0x004bb2a0
bool ReplayRecorder::Load(const char* path)
{
    FileDesc desc;
    desc.path = path;
    File f(desc);
    // 0x004bb080: the header.
    uint8_t name[16], attempts = 0, character = 0;
    uint16_t unk = 0;
    uint32_t last = 0;
    f.Read(name, 16);
    f.Read(&attempts, 1);
    f.Read(&character, 1);
    f.ReadU16LE(unk);
    if (!f.ReadU32LE(last))
        return false;
    // (The original trusts the counts.)
    m_numAttempts = attempts < kNumSlots ? attempts : kNumSlots;
    m_lastAttempt = (int)last;
    for (int i = 0; i < m_numAttempts; ++i) {
        uint32_t count = 0;
        f.ReadU32LE(count);
        m_slots[i].count = count < (uint32_t)kFramesPerSlot ? (int)count : kFramesPerSlot;
    }
    for (int i = 0; i < m_numAttempts; ++i) {
        for (int k = 0; k < m_slots[i].count; ++k) {
            ReplayFrame& frame = m_slots[i].frames[k];
            f.ReadU32LE(frame.bits);
            f.ReadF32LE(frame.position[0]);
            f.ReadF32LE(frame.position[1]);
        }
    }
    return true;
}

static void PutU32(std::vector<uint8_t>& out, uint32_t v)
{
    out.push_back((uint8_t)v);
    out.push_back((uint8_t)(v >> 8));
    out.push_back((uint8_t)(v >> 16));
    out.push_back((uint8_t)(v >> 24));
}

static void PutF32(std::vector<uint8_t>& out, float f)
{
    uint32_t v;
    memcpy(&v, &f, 4);
    PutU32(out, v);
}

// 0x004bb660 / 0x004bb8c0
bool ReplayRecorder::Save(const char* levelName, int character) const
{
    // The header: the name, cut to 15 characters.
    uint8_t name[16] = {};
    size_t length = levelName ? strlen(levelName) : 0;
    memcpy(name, levelName ? levelName : "", length + 1 < 16 ? length + 1 : 16);
    name[15] = 0;
    uint8_t attempts = (uint8_t)m_numAttempts;
    uint8_t icon = (uint8_t)character;

    // "%s_%i_%i_%i.rpl": the name, the character, a random number and the
    // first attempt's keyframes.
    int high = RandomInt(200000, 500000);
    int low = RandomInt(10000, 100000);
    char file[0x40];
    snprintf(file, sizeof(file), "%s_%i_%i_%i.rpl", (const char*)name, (int)icon,
             RandomInt(low, high), m_slots[0].count);
    std::string path = std::string("UserData/") + file;

    std::vector<uint8_t> out;
    out.insert(out.end(), name, name + 16);
    out.push_back(attempts);
    out.push_back(icon);
    out.push_back(0xff);
    out.push_back(0xff);
    PutU32(out, (uint32_t)m_lastAttempt);
    for (int i = 0; i < attempts; ++i)
        PutU32(out, (uint32_t)m_slots[i].count);
    for (int i = 0; i < attempts; ++i) {
        for (int k = 0; k < m_slots[i].count; ++k) {
            const ReplayFrame& frame = m_slots[i].frames[k];
            PutU32(out, frame.bits);
            PutF32(out, frame.position[0]);
            PutF32(out, frame.position[1]);
        }
    }
    Platform::File_MakeFolder("UserData");
    FileDesc desc;
    desc.path = path.c_str();
    desc.mode = "wb";
    desc.noPackage = 1;
    File f(desc);
    f.Write(out.data(), (uint32_t)out.size());
    return true;
}

} // namespace SMB_1
