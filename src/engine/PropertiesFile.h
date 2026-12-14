// Block-style text config files (Src\PropertiesFile.cpp), such as
// buttonmap.cfg:
//
//   keyboard
//   {
//       up="up";
//       jump="space";
//   }
//
// Before parsing, every '\n', '\t', '\r' and '"' is removed from the text.
// Block and key names also lose their spaces; a value loses one leading
// and one trailing space. Names are cut to 31 characters, values to 63.
#pragma once

#include <stdint.h>
#include <string>
#include <vector>

namespace SMB_1 {

struct PropertiesValue    // 0x60 bytes
{
    char key[0x20];       // +0x00
    char value[0x40];     // +0x20
};

struct PropertiesBlock    // 0x54 bytes
{
    char name[0x20];                     // +0x00
    std::vector<PropertiesValue> values; // ResizeableArray at +0x38 (count) / +0x48 (data)
};

class PropertiesFile
{
public:
    // 0x00511620: parses `source`. With fromMemory == 0 it is a file
    // path (read through File, which logs "Loading file:"); otherwise it
    // is the text itself.
    void Load(const char* source, int fromMemory);

    // 0x00511f50: finds the first block called `name` at or after index
    // `start`. Returns the index after it (to continue a search) or -1.
    int FindBlock(const PropertiesBlock** out, const char* name, unsigned start = 0) const;

    // 0x00512020: finds `key` in `block` (NULL-safe).
    static const PropertiesValue* FindValue(const PropertiesBlock* block, const char* key);

    // 0x00511960
    void Clear() { m_blocks.clear(); }

private:
    // 0x00512480: parses the block starting at or after `*pos`. Returns
    // true if one was found.
    bool ParseBlock(const std::string& text, size_t* pos);

    std::vector<PropertiesBlock> m_blocks;   // ResizeableArray at +0x18 (count) / +0x28 (data)
};

} // namespace SMB_1
