// Texture packages (Src\TexturePackage.cpp): several PNG images in one
// .tp file, read into memory so that textures can be created from them
// by index.
//
// .tp layout (little-endian):
//   u32 count
//   count x { u32 offset; u32 size; u16 width; u16 height; u8 unk; u32 unk; }
//   image data; `offset` is from the start of the file
#pragma once

#include <stdint.h>

namespace SMB_1 {

class Texture;

struct TexturePackageEntry   // 0x14 bytes in memory, 17 in the file
{
    uint32_t offset;   // +0x00
    uint32_t size;     // +0x04
    uint16_t width;    // +0x08
    uint16_t height;   // +0x0a
    uint8_t  unk0c;    // +0x0c
    uint32_t unk10;    // +0x10
};

class TexturePackage
{
public:
    // 0x0051b770: logs "Creating Texture Package: %s", reads the whole file.
    explicit TexturePackage(const char* path);
    // 0x0051b9e0: logs "Deleting texture package".
    ~TexturePackage();

    // 0x0051ba20: logs "Attempting to create texture from package using
    // id: %i" and creates texture `id` from memory.
    Texture* CreateTexture(int id);

    int Count() const { return (int)m_count; }

private:
    uint32_t             m_count = 0;        // +0x00
    TexturePackageEntry* m_entries = nullptr;// +0x04
    uint8_t*             m_data = nullptr;   // +0x08 everything after the entry table
    uint32_t             m_pathHash = 0;     // +0x0c FNV-1a of the path
};

} // namespace SMB_1
