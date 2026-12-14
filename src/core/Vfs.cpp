#include "Vfs.h"
#include <stdio.h>
#include <algorithm>

#if defined(_WIN32)
#include <windows.h>
#else
#include <dirent.h>
#endif

namespace smb {

std::string toLower(const std::string& s)
{
    std::string r(s);
    for (size_t i = 0; i < r.size(); ++i)
        if (r[i] >= 'A' && r[i] <= 'Z') r[i] = (char)(r[i] - 'A' + 'a');
    return r;
}

std::string pathJoin(const std::string& a, const std::string& b)
{
    if (a.empty()) return b;
    if (b.empty()) return a;
    char last = a[a.size() - 1];
    if (last == '/' || last == '\\') return a + b;
    return a + "/" + b;
}

std::string pathExt(const std::string& p)
{
    size_t slash = p.find_last_of("/\\");
    size_t dot = p.find_last_of('.');
    if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) return "";
    return toLower(p.substr(dot));
}

std::string pathStem(const std::string& p)
{
    size_t slash = p.find_last_of("/\\");
    std::string name = slash == std::string::npos ? p : p.substr(slash + 1);
    size_t dot = name.find_last_of('.');
    return dot == std::string::npos ? name : name.substr(0, dot);
}

Vfs::Vfs()
{
    // PC art lives in "pc" (high), "pc_med" and "pc_low"; the graphics
    // setting picks one. Default to high.
    m_platformDirs.push_back("pc");
}

Vfs::~Vfs()
{
    for (size_t i = 0; i < m_archives.size(); ++i) delete m_archives[i];
}

void Vfs::addRoot(const std::string& dir) { m_roots.push_back(dir); }
void Vfs::addArchive(IArchive* archive) { if (archive) m_archives.push_back(archive); }

bool Vfs::readFile(const std::string& fullPath, std::vector<u8>& out)
{
    FILE* f = fopen(fullPath.c_str(), "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (len < 0) { fclose(f); return false; }
    out.resize((size_t)len);
    size_t got = len > 0 ? fread(&out[0], 1, (size_t)len, f) : 0;
    fclose(f);
    return got == (size_t)len;
}

bool Vfs::exists(const std::string& path) const
{
    for (size_t i = 0; i < m_roots.size(); ++i) {
        FILE* f = fopen(pathJoin(m_roots[i], path).c_str(), "rb");
        if (f) { fclose(f); return true; }
    }
    for (size_t i = 0; i < m_archives.size(); ++i)
        if (m_archives[i]->exists(path)) return true;
    return false;
}

bool Vfs::read(const std::string& path, std::vector<u8>& out) const
{
    for (size_t i = 0; i < m_roots.size(); ++i)
        if (readFile(pathJoin(m_roots[i], path), out)) return true;
    for (size_t i = 0; i < m_archives.size(); ++i)
        if (m_archives[i]->read(path, out)) return true;
    return false;
}

std::string Vfs::resolvePlatform(const std::string& path) const
{
    for (size_t i = 0; i < m_platformDirs.size(); ++i) {
        std::string p = pathJoin(m_platformDirs[i], path);
        if (exists(p)) return p;
    }
    return exists(path) ? path : std::string();
}

bool Vfs::readPlatform(const std::string& path, std::vector<u8>& out, std::string* resolved) const
{
    std::string p = resolvePlatform(path);
    if (p.empty()) return false;
    if (resolved) *resolved = p;
    return read(p, out);
}

std::vector<std::string> Vfs::list(const std::string& dir, const std::string& ext) const
{
    std::vector<std::string> names;
    std::string wantExt = toLower(ext);
    for (size_t r = 0; r < m_roots.size(); ++r) {
        std::string full = pathJoin(m_roots[r], dir);
#if defined(_WIN32)
        WIN32_FIND_DATAA fd;
        HANDLE h = FindFirstFileA(pathJoin(full, "*").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            std::string n = fd.cFileName;
            if (wantExt.empty() || pathExt(n) == wantExt) names.push_back(n);
        } while (FindNextFileA(h, &fd));
        FindClose(h);
#else
        DIR* d = opendir(full.c_str());
        if (!d) continue;
        while (struct dirent* e = readdir(d)) {
            std::string n = e->d_name;
            if (n == "." || n == "..") continue;
            if (wantExt.empty() || pathExt(n) == wantExt) names.push_back(n);
        }
        closedir(d);
#endif
    }
    for (size_t a = 0; a < m_archives.size(); ++a)
        m_archives[a]->list(dir, ext, names);
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    return names;
}

} // namespace smb
