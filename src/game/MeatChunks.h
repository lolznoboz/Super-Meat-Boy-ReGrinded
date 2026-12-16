// The meat chunks Meat Boy bursts into when he dies (0x670 bytes,
// SuperMeatBoy\Src\DefaultMeatBoy.cpp). Only DefaultMeatBoy has them (at
// +0xa48); its clones share them but never update or draw them.
#pragma once

#include <stdint.h>

struct VertexBuffer;
struct VertexStream;

namespace SMB_1 {

class MeatBoyCharactor;

class MeatChunks
{
public:
    enum { NUM_CHUNKS = 100 };

    // 0x004d8ee0
    MeatChunks();
    ~MeatChunks();

    // 0x004d92f0: a burst from `origin`, outside the online modes.
    void Spawn(const float* origin);
    // 0x004d9420: moves the chunks for five seconds. A chunk that reaches a
    // tile stops there and bloodies its face; a big one that reaches a
    // hazard stops too.
    void Update(MeatBoyCharactor* owner);
    // 0x004d90a0: the chunks as dark red squares.
    void Render();

private:
    // 0x004d91d0 / 0x004d92b0: the two vertex buffers (one written while
    // the other is drawn) and the stream, made with the device.
    void CreateBuffers();
    void ReleaseBuffers();

    struct Chunk
    {
        float velocity[2];   // +0x00 units per second
        int   alive;         // +0x08
        float size;          // +0x0c half the side of its square
    };

    VertexBuffer* m_drawBuffer = nullptr;    // +0x000
    VertexBuffer* m_writeBuffer = nullptr;   // +0x004
    VertexStream* m_stream = nullptr;        // +0x008
    Chunk         m_chunks[NUM_CHUNKS] = {}; // +0x00c
    float         m_origin[2] = {};          // +0x64c
    float         m_time = 5.0f;             // +0x654 seconds since the burst
    // +0x658 a lock (the original updates and draws on two threads)
};

} // namespace SMB_1
