// Src\Engine.cpp (resource pool)
#include "ResourcePool.h"

ResourcePool* g_resourcePool = nullptr;   // DAT_0070c184

// 0x005084c0
ResourcePool::ResourcePool()
    : m_slots(INITIAL_SLOTS), m_index(INITIAL_SLOTS, 0xffff)
{
    g_resourcePool = this;
}

// 0x005086a0
ResourcePool::~ResourcePool()
{
    if (g_resourcePool == this)
        g_resourcePool = nullptr;
}
