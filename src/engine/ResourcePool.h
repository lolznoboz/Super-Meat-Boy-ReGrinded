// Resource pool (0x4c bytes, constructor 0x005084c0, Src\Engine.cpp).
//
// Keeps a name -> resource table for resources created "tracked"
// (0x00508790 with tracked = 1), so that loading the same file twice
// returns the first copy (0x00508b50). Slots are 0x84 bytes: a 0x80-byte
// name and the resource pointer. The original starts with 100 slots,
// grows by 50, and guards the table with a lock.
#pragma once

#include "platform/PlatformThread.h"

#include <stdint.h>
#include <string.h>
#include <vector>

class ResourcePool
{
public:
    enum { INITIAL_SLOTS = 100, GROW_BY = 50, NAME_SIZE = 0x80 };

    struct Slot
    {
        char  name[NAME_SIZE];   // +0x00
        void* resource;          // +0x80
    };

    ResourcePool();     // 0x005084c0
    ~ResourcePool();    // 0x005086a0

    void  Track(void* resource);                       // part of 0x00508790
    bool  SetName(void* resource, const char* name);   // 0x005091d0
    void* Find(const char* name) const;                // 0x00508b50
    void  Untrack(void* resource);                     // 0x00509060

private:
    mutable Platform::RecursiveMutex m_lock;   // +0x00
    std::vector<Slot> m_slots;   // +0x30 count, +0x40 data
};

extern ResourcePool* g_resourcePool;  // DAT_0070c184
