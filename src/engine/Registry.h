// Settings registry stored in UserData/Reg<N>.dat (Reg0.dat holds winwidth,
// winheight, widescreen, fullscreen, PROFILESETTING0/1, oldost, ...).
// Functions at 0x00455700 (load), 0x00455a70 (get/create), 0x00455bd0
// (save). The original file name is unknown; the code sits between
// Src\Win32\File.cpp and Src\Engine.cpp.
//
// Reg<N>.dat, little-endian:
//   u32 count; u32 namesSize; char names[namesSize] (NUL separated)
//   count x { u32 type; value }   type 1 int (4 B), 3 float (4 B),
//                                 2 and 4 are 8 bytes (4 is saved with a
//                                 helper at 0x00454460; meaning unknown)
#pragma once

#include <stdint.h>

class Registry
{
public:
    enum Type : int32_t { TYPE_NONE = 0, TYPE_INT = 1, TYPE_INT64 = 2, TYPE_FLOAT = 3, TYPE_OTHER64 = 4 };

    struct Entry               // 16 bytes
    {
        const char* name;      // points into m_names
        int32_t     type;
        union { int32_t i; float f; int64_t i64; } value;
    };

    // 0x00455700: loads UserData//Reg<index>.dat if it exists.
    explicit Registry(int index);
    ~Registry();

    // 0x00455a70: finds `name`; if missing, adds it with type 0. Returns
    // true if it already existed. `*out` points at the entry either way
    // (valid until the next new name is added).
    bool Get(const char* name, Entry** out);

    // 0x00455bd0: writes the registry back to UserData//Reg<index>.dat.
    void Save();

private:
    char*    m_names;       // +0x00
    Entry*   m_entries;     // +0x04
    uint32_t m_count;       // +0x08
    int32_t  m_index;       // +0x0c
    uint32_t m_namesSize;   // +0x10
};

extern Registry* g_registry;   // DAT_0070bed0
