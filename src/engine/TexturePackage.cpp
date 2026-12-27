// Src\TexturePackage.cpp
#include "TexturePackage.h"
#include "Log.h"
#include "Texture.h"
#include "Win32/File.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace SMB_1 {

// 0x0051b770
TexturePackage::TexturePackage(const char* path)
{
    Log_Printf(g_engineLog, "Creating Texture Package: %s", path);
    printf("Creating Texture Package: %s\n", path);

    // FNV-1a over the path; used with each image's offset as its key.
    uint32_t hash = 0x811c9dc5;
    for (const char* p = path; *p; ++p)
        hash = (hash ^ (uint8_t)*p) * 0x1000193;
    m_pathHash = hash;

    FileDesc desc;
    desc.path = path;
    File file(desc);
    file.ReadValue(m_count);
    m_entries = (TexturePackageEntry*)malloc(sizeof(TexturePackageEntry) * m_count);
    for (uint32_t i = 0; i < m_count; ++i) {
        TexturePackageEntry& e = m_entries[i];
        memset(&e, 0, sizeof(e));
        file.ReadValue(e.offset);
        file.ReadValue(e.size);
        file.ReadValue(e.width);
        file.ReadValue(e.height);
        file.ReadValue(e.unk0c);
        file.ReadValue(e.unk10);
    }
    uint32_t rest = file.Size() - (m_count * 17) - 4;
    m_data = (uint8_t*)malloc(rest);
    file.Read(m_data, rest);
    Log_Printf(g_engineLog, "Finished Creating Texture Package: %s", path);
}

// 0x0051b9e0 (the export stops at the first free, which it takes for a
// function that does not return; the disassembly has the second free and
// the closing log line)
TexturePackage::~TexturePackage()
{
    Log_Printf(g_engineLog, "Deleting texture package");
    free(m_entries);
    free(m_data);
    Log_Printf(g_engineLog, "Finished deleting Texture Package");
}

// 0x0051ba20
Texture* TexturePackage::CreateTexture(int id)
{
    assert(id < (int)m_count && "Texture ID is greater than the number of textures");
    Log_Printf(g_engineLog, "Attempting to create texture from package using id: %i", id);
    const TexturePackageEntry& e = m_entries[id];
    TextureDesc desc;
    desc.data = m_data + e.offset - 4 - m_count * 17;   // offsets are from the start of the file
    desc.dataSize = e.size;
    desc.flags = TEX_FROM_MEMORY;
    desc.levels = 1;
    // The original also passes m_pathHash + e.offset as a twelfth field
    // of the block; nothing reads it on PC.
    return Texture_Create(desc);
}

} // namespace SMB_1
