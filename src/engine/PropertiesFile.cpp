// Src\PropertiesFile.cpp
#include "PropertiesFile.h"
#include "Win32/File.h"

#include <string.h>

namespace SMB_1 {

// 0x005129f0: removes every `c` from `s`.
static void RemoveChar(std::string& s, char c)
{
    std::string out;
    out.reserve(s.size());
    for (char ch : s)
        if (ch != c)
            out += ch;
    s = out;
}

static void CopyTruncated(char* dst, size_t dstSize, const std::string& src)
{
    size_t n = src.size() < dstSize ? src.size() : dstSize;
    memcpy(dst, src.data(), n);
    if (n < dstSize)
        dst[n] = '\0';
    // As in the original, a name that fills the field is left without a
    // terminator; the next field follows it in memory.
}

// 0x00511620
void PropertiesFile::Load(const char* source, int fromMemory)
{
    m_blocks.clear();

    std::string text;
    if (fromMemory == 0) {
        FileDesc desc;
        desc.path = source;
        File file(desc);
        text.resize(file.Size());
        if (!text.empty())
            file.Read(&text[0], file.Size());
        text = text.c_str();   // stop at an embedded NUL, as the original's strlen does
    }
    else {
        text = source;
    }

    RemoveChar(text, '\n');
    RemoveChar(text, '\t');
    RemoveChar(text, '\r');
    RemoveChar(text, '"');

    size_t pos = 0;
    while (ParseBlock(text, &pos)) {
    }
}

// 0x00512480
bool PropertiesFile::ParseBlock(const std::string& text, size_t* pos)
{
    size_t open = text.find('{', *pos);
    if (open == std::string::npos)
        return false;
    size_t close = text.find('}', open);
    if (close == std::string::npos)
        return false;

    m_blocks.emplace_back();
    PropertiesBlock& block = m_blocks.back();
    memset(block.name, 0, sizeof(block.name));

    std::string name = text.substr(*pos, open - *pos);
    RemoveChar(name, ' ');
    CopyTruncated(block.name, sizeof(block.name), name);
    *pos = open;

    for (;;) {
        size_t eq = text.find('=', *pos);
        size_t semi = (eq == std::string::npos) ? std::string::npos : text.find(';', eq);
        bool more = (eq != std::string::npos && semi != std::string::npos && eq < semi);
        if (more) {
            block.values.emplace_back();
            PropertiesValue& v = block.values.back();
            memset(&v, 0, sizeof(v));

            std::string key = text.substr(*pos + 1, eq - *pos - 1);
            RemoveChar(key, ' ');
            CopyTruncated(v.key, sizeof(v.key), key);

            std::string value = text.substr(eq + 1, semi - eq - 1);
            if (!value.empty()) {
                size_t first = (value[0] == ' ') ? 1 : 0;
                size_t last = (value[value.size() - 1] == ' ') ? 1 : 0;
                value = (value.size() > first + last) ? value.substr(first, value.size() - first - last)
                                                       : std::string();
            }
            CopyTruncated(v.value, sizeof(v.value), value);
            *pos = semi;
        }
        if (*pos + 1 == close) {
            *pos = close + 1;
            break;
        }
        if (!more)
            break;
    }
    return true;
}

// 0x00511f50
int PropertiesFile::FindBlock(const PropertiesBlock** out, const char* name, unsigned start) const
{
    *out = nullptr;
    for (unsigned i = start; i < m_blocks.size(); ++i) {
        if (strcmp(m_blocks[i].name, name) == 0) {
            *out = &m_blocks[i];
            return (int)i + 1;
        }
    }
    return -1;
}

// 0x00512020
const PropertiesValue* PropertiesFile::FindValue(const PropertiesBlock* block, const char* key)
{
    if (!block)
        return nullptr;
    for (const PropertiesValue& v : block->values)
        if (strcmp(v.key, key) == 0)
            return &v;
    return nullptr;
}

} // namespace SMB_1
