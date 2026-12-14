// Resource pool (0x4c bytes, constructor 0x005084c0, Src\Engine.cpp).
//
// Tracks engine resources (textures, vertex buffers, ...) allocated with
// "tracked" set (0x00508790). The original keeps two locks (0x00452f40),
// a ResizeableArray of 100 slots of 0x84 bytes and a 100-entry u16 index
// table filled with 0xffff. Only the storage is reconstructed so far.
#pragma once

#include <stdint.h>
#include <vector>

class ResourcePool
{
public:
    enum { INITIAL_SLOTS = 100, GROW_BY = 50 };

    struct Slot { uint8_t data[0x84]; };

    ResourcePool();     // 0x005084c0
    ~ResourcePool();    // 0x005086a0

private:
    std::vector<Slot>     m_slots;    // +0x40
    std::vector<uint16_t> m_index;    // +0x44, 0xffff = free
};

extern ResourcePool* g_resourcePool;  // DAT_0070c184
