#include "TextConfig.h"
#include "Vfs.h"
#include <stdlib.h>

namespace smb {

static bool keyEq(const std::string& a, const char* b) { return toLower(a) == toLower(b); }

bool ConfigBlock::has(const char* key) const
{
    for (size_t k = 0; k < values.size(); ++k)
        if (keyEq(values[k].first, key)) return true;
    return false;
}

std::string ConfigBlock::str(const char* key, const char* def) const
{
    for (size_t k = 0; k < values.size(); ++k)
        if (keyEq(values[k].first, key)) return values[k].second;
    return def;
}

int ConfigBlock::i(const char* key, int def) const
{
    return has(key) ? atoi(str(key).c_str()) : def;
}

float ConfigBlock::f(const char* key, float def) const
{
    return has(key) ? (float)atof(str(key).c_str()) : def;
}

const ConfigBlock* TextConfig::find(const char* name) const
{
    for (size_t b = 0; b < m_blocks.size(); ++b)
        if (keyEq(m_blocks[b].name, name)) return &m_blocks[b];
    return NULL;
}

std::vector<const ConfigBlock*> TextConfig::findAll(const char* name) const
{
    std::vector<const ConfigBlock*> r;
    for (size_t b = 0; b < m_blocks.size(); ++b)
        if (keyEq(m_blocks[b].name, name)) r.push_back(&m_blocks[b]);
    return r;
}

namespace {

struct Lexer
{
    const char* p;
    const char* end;

    void skipWs()
    {
        for (;;) {
            while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p;
            if (p + 1 < end && p[0] == '/' && p[1] == '/') {
                while (p < end && *p != '\n') ++p;
                continue;
            }
            if (p + 1 < end && p[0] == '/' && p[1] == '*') {
                p += 2;
                while (p + 1 < end && !(p[0] == '*' && p[1] == '/')) ++p;
                p = p + 1 < end ? p + 2 : end;
                continue;
            }
            break;
        }
    }

    // identifier / bare value (stops at whitespace and punctuation)
    std::string word()
    {
        const char* s = p;
        while (p < end && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n' &&
               *p != '{' && *p != '}' && *p != '=' && *p != ';' && *p != '"')
            ++p;
        return std::string(s, p);
    }
};

} // namespace

bool TextConfig::parse(const char* text, size_t len)
{
    m_blocks.clear();
    m_error.clear();
    Lexer lx = { text, text + len };
    // UTF-8 BOM
    if (len >= 3 && (u8)text[0] == 0xEF && (u8)text[1] == 0xBB && (u8)text[2] == 0xBF) lx.p += 3;

    for (;;) {
        lx.skipWs();
        if (lx.p >= lx.end) break;
        ConfigBlock blk;
        blk.name = lx.word();
        lx.skipWs();
        if (blk.name.empty() || lx.p >= lx.end || *lx.p != '{') {
            m_error = "expected '{' after block name '" + blk.name + "'";
            return false;
        }
        ++lx.p;
        for (;;) {
            lx.skipWs();
            if (lx.p >= lx.end) { m_error = "unterminated block '" + blk.name + "'"; return false; }
            if (*lx.p == '}') { ++lx.p; break; }
            if (*lx.p == ';') { ++lx.p; continue; }
            std::string key = lx.word();
            lx.skipWs();
            if (key.empty() || lx.p >= lx.end || *lx.p != '=') {
                m_error = "expected '=' after key '" + key + "' in block '" + blk.name + "'";
                return false;
            }
            ++lx.p;
            lx.skipWs();
            std::string val;
            if (lx.p < lx.end && *lx.p == '"') {
                ++lx.p;
                const char* s = lx.p;
                while (lx.p < lx.end && *lx.p != '"') ++lx.p;
                val.assign(s, lx.p);
                if (lx.p < lx.end) ++lx.p;
            } else {
                val = lx.word();
            }
            blk.values.push_back(std::make_pair(key, val));
            lx.skipWs();
            if (lx.p < lx.end && *lx.p == ';') ++lx.p;
        }
        m_blocks.push_back(blk);
    }
    return true;
}

} // namespace smb
