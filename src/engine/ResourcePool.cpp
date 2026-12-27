// Src\Engine.cpp (resource pool)
#include "ResourcePool.h"

ResourcePool* g_resourcePool = nullptr;   // DAT_0070c184

// 0x005084c0
ResourcePool::ResourcePool()
{
    m_slots.reserve(INITIAL_SLOTS);
    g_resourcePool = this;
}

// 0x005086a0
ResourcePool::~ResourcePool()
{
    if (g_resourcePool == this)
        g_resourcePool = nullptr;
}

// 0x00508790 (tracked = 1): adds a slot with an empty name.
void ResourcePool::Track(void* resource)
{
    std::lock_guard<Platform::RecursiveMutex> lock(m_lock);
    Slot slot = {};
    slot.resource = resource;
    m_slots.push_back(slot);
}

// 0x00509060
void ResourcePool::Untrack(void* resource)
{
    std::lock_guard<Platform::RecursiveMutex> lock(m_lock);
    for (size_t i = 0; i < m_slots.size(); ++i) {
        if (m_slots[i].resource == resource) {
            m_slots.erase(m_slots.begin() + i);
            return;
        }
    }
}

// 0x005091d0: copies 0x80 bytes of name into the resource's slot.
bool ResourcePool::SetName(void* resource, const char* name)
{
    std::lock_guard<Platform::RecursiveMutex> lock(m_lock);
    for (Slot& slot : m_slots) {
        if (slot.resource == resource) {
            strncpy(slot.name, name, NAME_SIZE - 1);
            slot.name[NAME_SIZE - 1] = '\0';
            return true;
        }
    }
    return false;
}

// 0x00508b50
void* ResourcePool::Find(const char* name) const
{
    std::lock_guard<Platform::RecursiveMutex> lock(m_lock);
    for (const Slot& slot : m_slots)
        if (strcmp(slot.name, name) == 0)
            return slot.resource;
    return nullptr;
}
