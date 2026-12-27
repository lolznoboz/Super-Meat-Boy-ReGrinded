#include "platform/ps3/TexturePack.h"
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
        file = File_OpenRead("ps3textures.dat");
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
        Log_Printf(g_engineLog, count ? "PS3: %u pictures in ps3textures.dat"
                                      : "PS3: no ps3textures.dat (%u pictures), loading will be slow", (unsigned)count);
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

} // namespace

bool TexturePack_Load(const uint8_t* png, size_t size, uint32_t* width, uint32_t* height, TexturePackFormat* format,
                      std::vector<uint8_t>* pixels)
{
    static const Pack s_pack;
    const uint64_t key = s_pack.count ? TexturePack_Key(png, size) : 0;
    const uint8_t* e = key ? s_pack.Find(key) : nullptr;
    if (!e)
        return false;
    *width = U32(e + 8) >> 16;
    *height = U32(e + 8) & 0xffff;
    *format = (TexturePackFormat)U32(e + 12);
    const uint32_t offset = U32(e + 16), packedSize = U32(e + 20), unpackedSize = U32(e + 24);
    const uint32_t blocks = ((*width + 3) / 4) * ((*height + 3) / 4);
    const uint32_t expected = *format == TEXPACK_DXT1 ? blocks * 8 : *format == TEXPACK_DXT5 ? blocks * 16
                              : *format == TEXPACK_ARGB ? *width * *height * 4 : 0;
    if (!expected || unpackedSize != expected || packedSize > File_Size(s_pack.file))
        return false;
    std::vector<uint8_t> packed(packedSize);
    if (File_ReadAt(s_pack.file, offset, packed.data(), packedSize) != packedSize) {
        Log_Printf(g_engineLog, "ERROR: ps3textures.dat is cut short");
        return false;
    }
    pixels->resize(unpackedSize);
    return Lz_Unpack(packed.data(), packedSize, pixels->data(), unpackedSize);
}

} // namespace Platform
