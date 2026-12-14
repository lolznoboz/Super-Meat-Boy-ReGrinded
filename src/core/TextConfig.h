// Parser for the engine's block-style text config files:
//   .lp (level palettes), .chapter, charmenu.cfg
//
//   blockname
//   {
//       key = "string";
//       key = 12.5;
//   }
//
// Block names repeat (e.g. many "normlevel" blocks in a .chapter), so blocks
// are kept in file order. Keys are matched case-insensitively.
#pragma once

#include "Types.h"
#include <string>
#include <vector>

namespace smb {

struct ConfigBlock
{
    std::string name;
    std::vector<std::pair<std::string, std::string> > values;

    bool        has(const char* key) const;
    std::string str(const char* key, const char* def = "") const;
    int         i(const char* key, int def = 0) const;
    float       f(const char* key, float def = 0.0f) const;
};

class TextConfig
{
public:
    bool parse(const char* text, size_t len);
    bool parse(const std::vector<u8>& buf) { return parse(buf.empty() ? "" : (const char*)&buf[0], buf.size()); }

    const std::vector<ConfigBlock>& blocks() const { return m_blocks; }
    const ConfigBlock* find(const char* name) const;  // first match
    std::vector<const ConfigBlock*> findAll(const char* name) const;
    const std::string& error() const { return m_error; }

private:
    std::vector<ConfigBlock> m_blocks;
    std::string m_error;
};

} // namespace smb
