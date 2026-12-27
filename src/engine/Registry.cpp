#include "Registry.h"
#include "Win32/File.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Registry* g_registry = nullptr;   // DAT_0070bed0

static void RegistryPath(char* buf, int index)
{
    sprintf(buf, "UserData//Reg%i.dat", index);
}

static bool Is64Bit(int32_t type)
{
    return type == Registry::TYPE_INT64 || type == Registry::TYPE_OTHER64;
}

static void ReadEntryValue(File& file, Registry::Entry& e)
{
    if (Is64Bit(e.type))
        file.ReadValue(e.value.i64);
    else
        file.ReadValue(e.value.i);   // a float's bits too
}

// 0x00455700
Registry::Registry(int index)
    : m_names(nullptr), m_entries(nullptr), m_count(0), m_index(index), m_namesSize(0)
{
    char path[0x44];
    RegistryPath(path, index);
    if (!File::Exists(path, 0))
        return;

    FileDesc desc;
    desc.path = path;
    File file(desc);
    file.ReadValue(m_count);
    file.ReadValue(m_namesSize);
    m_names = (char*)malloc(m_namesSize);
    file.Read(m_names, m_namesSize);

    m_entries = (Entry*)malloc(sizeof(Entry) * m_count);
    char* name = m_names;
    for (uint32_t i = 0; i < m_count; ++i) {
        Entry& e = m_entries[i];
        e.name = name;
        name += strlen(name) + 1;
        e.value.i64 = 0;
        file.ReadValue(e.type);
        if (e.type >= TYPE_INT && e.type <= TYPE_OTHER64)
            ReadEntryValue(file, e);
    }
}

Registry::~Registry()
{
    free(m_names);
    free(m_entries);
}

// 0x00455a70
bool Registry::Get(const char* name, Entry** out)
{
    if (!name) {
        *out = nullptr;
        return false;
    }
    for (uint32_t i = 0; i < m_count; ++i) {
        if (strcmp(m_entries[i].name, name) == 0) {
            *out = &m_entries[i];
            return true;
        }
    }

    // Append the name, grow the entry table, and re-point every name
    // (the names block may have moved).
    uint32_t len = (uint32_t)strlen(name) + 1;
    m_names = (char*)realloc(m_names, m_namesSize + len);
    memcpy(m_names + m_namesSize, name, len);
    m_namesSize += len;
    ++m_count;
    m_entries = (Entry*)realloc(m_entries, sizeof(Entry) * m_count);
    char* p = m_names;
    for (uint32_t i = 0; i < m_count; ++i) {
        m_entries[i].name = p;
        p += strlen(p) + 1;
    }
    Entry& e = m_entries[m_count - 1];
    e.type = TYPE_NONE;
    e.value.i64 = 0;
    *out = &e;
    return false;
}

// 0x00455bd0
void Registry::Save()
{
    if (m_index == -1 || !m_names || !m_entries)
        return;
    char path[0x44];
    RegistryPath(path, m_index);
    FileDesc desc;
    desc.path = path;
    desc.mode = "wb+";
    File file(desc);
    file.WriteU32LE(m_count);
    file.WriteU32LE(m_namesSize);
    file.Write(m_names, m_namesSize);
    for (uint32_t i = 0; i < m_count; ++i) {
        const Entry& e = m_entries[i];
        file.WriteU32LE((uint32_t)e.type);
        if (Is64Bit(e.type)) {   // TODO: type 4 goes through 0x00454460
            file.WriteU32LE((uint32_t)e.value.i64);
            file.WriteU32LE((uint32_t)((uint64_t)e.value.i64 >> 32));
        } else if (e.type >= TYPE_INT && e.type <= TYPE_OTHER64) {
            file.WriteU32LE((uint32_t)e.value.i);
        }
    }
}
