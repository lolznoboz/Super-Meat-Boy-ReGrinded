#include "platform/common/TexturePack.h"
#include "engine/Log.h"
#include "platform/PlatformFile.h"
#include "platform/common/Lz.h"

#include <string.h>

namespace Platform {

namespace {

uint32_t U32(const uint8_t* p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

struct Pack
{
    ReadFile*            file = nullptr;
    uint32_t             count = 0;
    std::vector<uint8_t> entries;

    Pack()
    {
        const char* name = "textures.dat";
        if (!File_Exists(name))
            name = "ps3textures.dat";
        if (File_Exists(name))
            file = File_OpenRead(name);
        uint8_t head[8];
        if (file && File_ReadAt(file, 0, head, sizeof(head)) == sizeof(head) && memcmp(head, "SMT1", 4) == 0) {
            count = U32(head + 4);
            if ((uint64_t)count * TEXPACK_ENTRY < File_Size(file)) {
                entries.resize((size_t)count * TEXPACK_ENTRY);
                if (File_ReadAt(file, sizeof(head), entries.data(), (uint32_t)entries.size()) != entries.size())
                    count = 0;
            } else {
                count = 0;
            }
        }
        if (file && !count)
            Log_Printf(g_engineLog, "ERROR: %s is not complete, or not a file of textures", name);
        if (count)
            Log_Printf(g_engineLog, "%u pictures in %s", (unsigned)count, name);
#if defined(SMB_CONSOLE)
        else
            Log_Printf(g_engineLog, "No textures.dat, loading will be slower");
#endif
    }

    const uint8_t* Find(uint64_t key) const
    {
        uint32_t from = 0, to = count;
        while (from < to) {
            const uint32_t middle = (from + to) / 2;
            const uint8_t* e = &entries[(size_t)middle * TEXPACK_ENTRY];
            const uint64_t k = (uint64_t)U32(e) << 32 | U32(e + 4);
            if (k == key)
                return e;
            if (k < key)
                from = middle + 1;
            else
                to = middle;
        }
        return nullptr;
    }
};

const Pack& ThePack()
{
    static const Pack s_pack;
    return s_pack;
}

} // namespace

bool TexturePack_Exists() { return ThePack().count != 0; }

static const uint8_t* FindEntry(const uint8_t* png, size_t size, uint32_t* width, uint32_t* height, TexturePackFormat* format)
{
    const uint64_t key = ThePack().count ? TexturePack_Key(png, size) : 0;
    const uint8_t* e = key ? ThePack().Find(key) : nullptr;
    if (e) {
        *width = U32(e + 8) >> 16;
        *height = U32(e + 8) & 0xffff;
        *format = (TexturePackFormat)U32(e + 12);
    }
    return e;
}

bool TexturePack_Find(const uint8_t* png, size_t size, uint32_t* width, uint32_t* height, TexturePackFormat* format)
{
    return FindEntry(png, size, width, height, format) != nullptr;
}

bool TexturePack_Load(const uint8_t* png, size_t size, uint32_t* width, uint32_t* height, TexturePackFormat* format,
                      std::vector<uint8_t>* pixels)
{
    const Pack& pack = ThePack();
    const uint8_t* e = FindEntry(png, size, width, height, format);
    if (!e)
        return false;
    const uint32_t offset = U32(e + 16), packedSize = U32(e + 20), unpackedSize = U32(e + 24);
    const uint32_t blocks = ((*width + 3) / 4) * ((*height + 3) / 4);
    const uint32_t expected = *format == TEXPACK_DXT1 ? blocks * 8 : *format == TEXPACK_DXT5 ? blocks * 16
                              : *format == TEXPACK_ARGB ? *width * *height * 4 : 0;
    if (!expected || unpackedSize != expected || packedSize > File_Size(pack.file))
        return false;
    std::vector<uint8_t> packed(packedSize);
    if (File_ReadAt(pack.file, offset, packed.data(), packedSize) != packedSize) {
        Log_Printf(g_engineLog, "ERROR: the file of textures is cut short");
        return false;
    }
    pixels->resize(unpackedSize);
    return Lz_Unpack(packed.data(), packedSize, pixels->data(), unpackedSize);
}

} // namespace Platform
