#include "LocDb.h"

namespace smb {

static void appendUtf8(std::string& s, u32 cp)
{
    if (cp < 0x80) s.push_back((char)cp);
    else if (cp < 0x800) { s.push_back((char)(0xC0 | (cp >> 6))); s.push_back((char)(0x80 | (cp & 0x3F))); }
    else if (cp < 0x10000) {
        s.push_back((char)(0xE0 | (cp >> 12)));
        s.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        s.push_back((char)(0x80 | (cp & 0x3F)));
    } else {
        s.push_back((char)(0xF0 | (cp >> 18)));
        s.push_back((char)(0x80 | ((cp >> 12) & 0x3F)));
        s.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        s.push_back((char)(0x80 | (cp & 0x3F)));
    }
}

bool LocDb::load(const std::vector<u8>& data, std::string* error)
{
    m_languages.clear();
    m_rows.clear();
    m_lang = 0;
    // The Xbox 360 locdb.txt is UTF-16 BIG-endian (BOM FE FF); the PC one
    // is little-endian. Accept both.
    size_t i = 0;
    int hi, lo8;
    if (data.size() >= 2 && data[0] == 0xFE && data[1] == 0xFF) { i = 2; hi = 0; lo8 = 1; }
    else if (data.size() >= 2 && data[0] == 0xFF && data[1] == 0xFE) { i = 2; hi = 1; lo8 = 0; }
    else { if (error) *error = "locdb is not UTF-16 with a BOM"; return false; }

    std::vector<std::vector<std::string> > lines;
    std::vector<std::string> row(1);
    for (; i + 1 < data.size(); i += 2) {
        u32 c = data[i + lo8] | ((u32)data[i + hi] << 8);
        if (c >= 0xD800 && c < 0xDC00 && i + 3 < data.size()) {
            u32 lo = data[i + 2 + lo8] | ((u32)data[i + 2 + hi] << 8);
            if (lo >= 0xDC00 && lo < 0xE000) { c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00); i += 2; }
        }
        if (c == '\r') continue;
        if (c == '\n') { lines.push_back(row); row.assign(1, std::string()); continue; }
        if (c == '\t') { row.push_back(std::string()); continue; }
        appendUtf8(row.back(), c);
    }
    if (row.size() > 1 || !row[0].empty()) lines.push_back(row);
    if (lines.empty()) { if (error) *error = "empty locdb"; return false; }

    // header: "ref", lang names...
    for (size_t k = 1; k < lines[0].size(); ++k) m_languages.push_back(lines[0][k]);
    for (size_t l = 1; l < lines.size(); ++l) {
        if (lines[l].empty() || lines[l][0].empty()) continue;
        std::vector<std::string> v(lines[l].begin() + 1, lines[l].end());
        m_rows[lines[l][0]] = v;
    }
    return true;
}

int LocDb::languageIndex(const std::string& name) const
{
    for (size_t k = 0; k < m_languages.size(); ++k)
        if (m_languages[k] == name) return (int)k;
    return -1;
}

std::string LocDb::get(const std::string& key) const { return get(key, m_lang); }

std::string LocDb::get(const std::string& key, int lang) const
{
    std::map<std::string, std::vector<std::string> >::const_iterator it = m_rows.find(key);
    if (it == m_rows.end()) return key;
    const std::vector<std::string>& v = it->second;
    if (lang >= 0 && (size_t)lang < v.size() && !v[lang].empty()) return v[lang];
    if (!v.empty() && !v[0].empty()) return v[0];
    return key;
}

} // namespace smb
