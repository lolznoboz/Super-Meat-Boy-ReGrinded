#include "DatArchive.h"
#include "ByteReader.h"

namespace smb {

DatArchive::DatArchive() : m_file(NULL) {}
DatArchive::~DatArchive() { close(); }

void DatArchive::close()
{
    if (m_file) { fclose(m_file); m_file = NULL; }
    m_entries.clear();
    m_dirs.clear();
    m_index.clear();
}

std::string DatArchive::key(const std::string& path)
{
    std::string k = toLower(path);
    for (size_t i = 0; i < k.size(); ++i)
        if (k[i] == '\\') k[i] = '/';
    while (!k.empty() && k[0] == '/') k.erase(0, 1);
    return k;
}

static bool readExact(FILE* f, std::vector<u8>& buf, size_t n)
{
    buf.resize(n);
    return n == 0 || fread(&buf[0], 1, n, f) == n;
}

static void splitNames(const std::vector<u8>& block, std::vector<std::string>& out)
{
    size_t start = 0;
    for (size_t i = 0; i < block.size(); ++i) {
        if (block[i] == 0) {
            out.push_back(std::string((const char*)&block[start], i - start));
            start = i + 1;
        }
    }
}

bool DatArchive::open(const std::string& path, std::string* error)
{
    close();
    m_file = fopen(path.c_str(), "rb");
    if (!m_file) { if (error) *error = "cannot open " + path; return false; }

    fseek(m_file, 0, SEEK_END);
    long fileSize = ftell(m_file);
    fseek(m_file, 0, SEEK_SET);

    std::vector<u8> buf;
    // dirs
    if (!readExact(m_file, buf, 4)) { if (error) *error = "truncated"; close(); return false; }
    u32 dirCount = ByteReader(buf).u32_();
    if (dirCount > 4096) { if (error) *error = "bad dir count"; close(); return false; }
    if (!readExact(m_file, buf, (size_t)dirCount * 8 + 4)) { if (error) *error = "truncated"; close(); return false; }
    ByteReader rd(buf);
    rd.skip((size_t)dirCount * 8);           // {index, firstFile}: not needed
    u32 fileCount = rd.u32_();
    if (fileCount > 1000000) { if (error) *error = "bad file count"; close(); return false; }

    // file table + name sizes
    if (!readExact(m_file, buf, (size_t)fileCount * 12 + 8)) { if (error) *error = "truncated"; close(); return false; }
    ByteReader rf(buf);
    m_entries.resize(fileCount);
    for (u32 i = 0; i < fileCount; ++i) {
        m_entries[i].offset = rf.u32_();
        m_entries[i].size = rf.u32_();
        m_entries[i].dir = rf.u32_();
        if ((u64)m_entries[i].offset + m_entries[i].size > (u64)fileSize) {
            if (error) *error = "file entry out of range";
            close();
            return false;
        }
    }
    u32 dirNamesSize = rf.u32_();
    u32 fileNamesSize = rf.u32_();
    if ((u64)dirNamesSize + fileNamesSize > (u64)fileSize) { if (error) *error = "bad name sizes"; close(); return false; }

    std::vector<u8> names;
    if (!readExact(m_file, names, dirNamesSize)) { if (error) *error = "truncated"; close(); return false; }
    splitNames(names, m_dirs);
    if (!readExact(m_file, names, fileNamesSize)) { if (error) *error = "truncated"; close(); return false; }
    std::vector<std::string> fileNames;
    splitNames(names, fileNames);
    if (fileNames.size() < fileCount) { if (error) *error = "missing file names"; close(); return false; }

    for (u32 i = 0; i < fileCount; ++i) {
        m_entries[i].name = fileNames[i];
        m_index[key(fileNames[i])] = i;
    }
    return true;
}

const DatArchive::Entry* DatArchive::find(const std::string& path) const
{
    std::map<std::string, size_t>::const_iterator it = m_index.find(key(path));
    return it == m_index.end() ? NULL : &m_entries[it->second];
}

bool DatArchive::exists(const std::string& path) const { return find(path) != NULL; }

bool DatArchive::read(const std::string& path, std::vector<u8>& out) const
{
    const Entry* e = find(path);
    if (!e || !m_file) return false;
    if (fseek(m_file, (long)e->offset, SEEK_SET) != 0) return false;
    return readExact(m_file, out, e->size);
}

void DatArchive::list(const std::string& dir, const std::string& ext, std::vector<std::string>& names) const
{
    std::string prefix = key(dir);
    if (!prefix.empty() && prefix[prefix.size() - 1] != '/') prefix += '/';
    std::string wantExt = toLower(ext);
    for (std::map<std::string, size_t>::const_iterator it = m_index.lower_bound(prefix);
         it != m_index.end() && it->first.compare(0, prefix.size(), prefix) == 0; ++it) {
        std::string rest = it->first.substr(prefix.size());
        if (rest.find('/') != std::string::npos) continue;          // subfolder
        if (!wantExt.empty() && pathExt(rest) != wantExt) continue;
        // return the stored spelling of the file name
        const std::string& stored = m_entries[it->second].name;
        size_t slash = stored.find_last_of("/\\");
        names.push_back(slash == std::string::npos ? stored : stored.substr(slash + 1));
    }
}

} // namespace smb
