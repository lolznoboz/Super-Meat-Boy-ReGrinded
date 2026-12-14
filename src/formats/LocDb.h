// locdb.txt - localisation table.
// UTF-16 with BOM (big-endian FE FF in the Xbox 360 data, little-endian on
// PC), tab-separated, one row per string id:
//   ref <TAB> English <TAB> Japanese <TAB> German ... (12 languages)
// Stored here as UTF-8.
#pragma once

#include "../core/Types.h"
#include <map>
#include <string>
#include <vector>

namespace smb {

class LocDb
{
public:
    bool load(const std::vector<u8>& data, std::string* error = NULL);

    const std::vector<std::string>& languages() const { return m_languages; }
    int languageIndex(const std::string& name) const;
    void setLanguage(int idx) { m_lang = idx; }

    // Falls back to English, then to the key itself.
    std::string get(const std::string& key) const;
    std::string get(const std::string& key, int lang) const;
    size_t size() const { return m_rows.size(); }

private:
    std::vector<std::string> m_languages;
    std::map<std::string, std::vector<std::string> > m_rows;
    int m_lang;
};

} // namespace smb
