// Makes textures.dat (src/platform/common/TexturePack.h), the pictures of your
// own copy of the game made ready for the video card, for all versions:
//   ps3textures [game folder] [-o file]
// Or start it with a double click, or drag the game's folder onto it. Without
// a folder it looks next to itself, in the current folder and in Steam's.
// It reads gamedata.dat, new_gamedata.dat and mods/*.dat, changes none of
// them, and leaves textures.dat next to itself. That belongs next to the
// game's .dat files. It holds the game's art, so it is yours alone, like the
// archives it is made of.
#include "platform/common/Lz.h"
#include "platform/common/Png.h"
#include "platform/common/Dxt.h"
#include "platform/common/TexturePack.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <thread>

#if defined(_WIN32)
#include <windows.h>
#else
#include <unistd.h>
#endif

using namespace Platform;
namespace fs = std::filesystem;

typedef std::vector<uint8_t> Bytes;

static uint32_t U32LE(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static bool ReadWhole(const fs::path& path, Bytes* out)
{
    std::error_code error;
    const uintmax_t size = fs::file_size(path, error);
    std::ifstream f(path, std::ios::binary);
    if (error || !f || size > 0x7fffffff)
        return false;
    out->resize((size_t)size);
    return size == 0 || (f.read((char*)out->data(), (std::streamsize)size) && f.gcount() == (std::streamsize)size);
}

// ---- Packing (LZ4's block format) ----

static void PutLength(Bytes* out, size_t length)
{
    for (; length >= 255; length -= 255)
        out->push_back(255);
    out->push_back((uint8_t)length);
}

static void PutPiece(Bytes* out, const uint8_t* literals, size_t count, size_t back, size_t length)
{
    const size_t copy = length ? length - 4 : 0;
    out->push_back((uint8_t)(std::min<size_t>(count, 15) << 4 | std::min<size_t>(copy, 15)));
    if (count >= 15)
        PutLength(out, count - 15);
    out->insert(out->end(), literals, literals + count);
    if (!length)
        return;
    out->push_back((uint8_t)back);
    out->push_back((uint8_t)(back >> 8));
    if (copy >= 15)
        PutLength(out, copy - 15);
}

static Bytes Pack(const Bytes& in)
{
    enum { BITS = 16, TRIES = 64 };
    Bytes out;
    const size_t n = in.size();
    std::vector<int> head(1 << BITS, -1), before(n, -1);
    auto hash = [&](size_t i) { return (U32LE(&in[i]) * 2654435761u) >> (32 - BITS); };
    size_t from = 0, i = 0;
    // The format wants the last 12 bytes free of a copy's start, and the
    // last 5 as they are.
    while (n > 12 && i < n - 12) {
        size_t best = 0, back = 0;
        const uint32_t h = hash(i);
        int at = head[h];
        for (int t = 0; t < TRIES && at >= 0 && i - (size_t)at <= 65535; ++t, at = before[at]) {
            size_t length = 0;
            while (i + length < n - 5 && in[at + length] == in[i + length])
                ++length;
            if (length > best) {
                best = length;
                back = i - (size_t)at;
            }
        }
        const size_t step = best >= 4 ? best : 1;
        if (best >= 4) {
            PutPiece(&out, &in[from], i - from, back, best);
            from = i + best;
        }
        for (size_t k = i; k < i + step && k < n - 12; ++k) {
            const uint32_t hk = hash(k);
            before[k] = head[hk];
            head[hk] = (int)k;
        }
        i += step;
    }
    PutPiece(&out, in.data() + from, n - from, 0, 0);
    return out;
}

// ---- Better colours than the PS3 has the time for ----

static uint16_t To565(const float* c)
{
    int v[3];
    static const int kMost[3] = { 31, 63, 31 };
    for (int i = 0; i < 3; ++i)
        v[i] = (int)floorf(std::min(255.0f, std::max(0.0f, c[i])) * kMost[i] / 255.0f + 0.5f);
    return (uint16_t)(v[0] << 11 | v[1] << 5 | v[2]);
}

static void From565(uint16_t v, float* c)
{
    const int r = v >> 11, g = v >> 5 & 63, b = v & 31;
    c[0] = (float)(r << 3 | r >> 2);
    c[1] = (float)(g << 2 | g >> 4);
    c[2] = (float)(b << 3 | b >> 2);
}

// The best code for each pixel between two colours; returns how far off
// they are. Codes 0, 2, 3, 1 are 0, 1/3, 2/3 and 1 of the way.
static float Fit(const uint8_t (*pixels)[4], uint16_t a, uint16_t b, uint32_t* bits)
{
    float ends[4][3];
    From565(a, ends[0]);
    From565(b, ends[1]);
    for (int c = 0; c < 3; ++c) {
        ends[2][c] = (ends[0][c] * 2 + ends[1][c]) / 3;
        ends[3][c] = (ends[0][c] + ends[1][c] * 2) / 3;
    }
    float all = 0;
    *bits = 0;
    for (int i = 0; i < 16; ++i) {
        if (pixels[i][3] == 0)
            continue;
        float least = 1e30f;
        uint32_t code = 0;
        for (uint32_t k = 0; k < 4; ++k) {
            float off = 0;
            for (int c = 0; c < 3; ++c)
                off += (pixels[i][c] - ends[k][c]) * (pixels[i][c] - ends[k][c]);
            if (off < least) {
                least = off;
                code = k;
            }
        }
        all += least * pixels[i][3];
        *bits |= code << (2 * i);
    }
    return all;
}

static void BetterColors(const uint8_t (*pixels)[4], uint8_t* block)
{
    uint16_t bestA = (uint16_t)(block[0] | block[1] << 8), bestB = (uint16_t)(block[2] | block[3] << 8);
    uint32_t bestBits, bits;
    float best = Fit(pixels, bestA, bestB, &bestBits);

    float middle[3] = {}, weight = 0;
    for (int i = 0; i < 16; ++i) {
        for (int c = 0; c < 3; ++c)
            middle[c] += (float)pixels[i][c] * pixels[i][3];
        weight += pixels[i][3];
    }
    if (weight == 0)
        return;
    for (float& c : middle)
        c /= weight;
    float spread[3][3] = {};
    for (int i = 0; i < 16; ++i)
        for (int c = 0; c < 3; ++c)
            for (int d = 0; d < 3; ++d)
                spread[c][d] += (pixels[i][c] - middle[c]) * (pixels[i][d] - middle[d]) * pixels[i][3];
    float axis[3] = { 1, 1, 1 };
    for (int turn = 0; turn < 12; ++turn) {
        float next[3] = {}, most = 0;
        for (int c = 0; c < 3; ++c) {
            for (int d = 0; d < 3; ++d)
                next[c] += spread[c][d] * axis[d];
            most = std::max(most, fabsf(next[c]));
        }
        if (most == 0)
            break;
        for (int c = 0; c < 3; ++c)
            axis[c] = next[c] / most;
    }
    float length = 0;
    for (float c : axis)
        length += c * c;
    float low = 1e30f, high = -1e30f;
    for (int i = 0; i < 16; ++i) {
        if (pixels[i][3] == 0)
            continue;
        float along = 0;
        for (int c = 0; c < 3; ++c)
            along += (pixels[i][c] - middle[c]) * axis[c];
        low = std::min(low, along / length);
        high = std::max(high, along / length);
    }
    float from[3], to[3];
    for (int c = 0; c < 3; ++c) {
        from[c] = middle[c] + axis[c] * high;
        to[c] = middle[c] + axis[c] * low;
    }
    for (int turn = 0; turn < 4; ++turn) {
        const uint16_t a = To565(from), b = To565(to);
        const float off = Fit(pixels, a, b, &bits);
        if (off < best) {
            best = off;
            bestA = a;
            bestB = b;
            bestBits = bits;
        }
        // The ends that suit these codes best (least squares).
        static const float kWay[4] = { 0, 1, 1.0f / 3, 2.0f / 3 };
        float aa = 0, ab = 0, bb = 0, ax[3] = {}, bx[3] = {};
        for (int i = 0; i < 16; ++i) {
            const float w = pixels[i][3], t = kWay[bits >> (2 * i) & 3], s = 1 - t;
            aa += s * s * w;
            ab += s * t * w;
            bb += t * t * w;
            for (int c = 0; c < 3; ++c) {
                ax[c] += s * w * pixels[i][c];
                bx[c] += t * w * pixels[i][c];
            }
        }
        const float d = aa * bb - ab * ab;
        if (fabsf(d) < 1e-3f)
            break;
        for (int c = 0; c < 3; ++c) {
            from[c] = (ax[c] * bb - bx[c] * ab) / d;
            to[c] = (bx[c] * aa - ax[c] * ab) / d;
        }
    }
    // The larger one first, or DXT1 takes it for three colours and a hole.
    if (bestA < bestB) {
        std::swap(bestA, bestB);
        bestBits ^= 0x55555555;
    }
    if (bestA == bestB)
        bestBits = 0;
    block[0] = (uint8_t)bestA;
    block[1] = (uint8_t)(bestA >> 8);
    block[2] = (uint8_t)bestB;
    block[3] = (uint8_t)(bestB >> 8);
    for (int i = 0; i < 4; ++i)
        block[4 + i] = (uint8_t)(bestBits >> (8 * i));
}

// ---- Pictures ----

struct Picture
{
    const uint8_t*    png;
    size_t            size;
    uint32_t          width = 0, height = 0;
    TexturePackFormat format = TEXPACK_ARGB;
    uint32_t          unpacked = 0;
    Bytes             packed;
    bool              ok = false;
};

static void Convert(Picture* p)
{
    Bytes rgba, out;
    if (!Png_Decode(p->png, p->size, &p->width, &p->height, &rgba))
        return;
    const uint32_t w = p->width, h = p->height;
    if (w > 4096 || h > 4096)
        return;
    if (w * h <= 256 * 256) {   // as PlatformGraphics_RSX.cpp: small ones stay as they are
        out.resize(rgba.size());
        for (size_t i = 0; i < rgba.size(); i += 4) {
            out[i] = rgba[i + 3];
            memcpy(&out[i + 1], &rgba[i], 3);
        }
    } else {
        bool alpha = false;
        for (size_t i = 3; i < rgba.size() && !alpha; i += 4)
            alpha = rgba[i] != 255;
        p->format = alpha ? TEXPACK_DXT5 : TEXPACK_DXT1;
        Dxt_Encode(rgba.data(), w, h, alpha, &out);
        const uint32_t across = (w + 3) / 4, size = alpha ? 16 : 8;
        uint8_t pixels[16][4];
        for (size_t block = 0; block * size < out.size(); ++block) {
            const uint32_t bx = (uint32_t)(block % across) * 4, by = (uint32_t)(block / across) * 4;
            for (uint32_t i = 0; i < 16; ++i)
                memcpy(pixels[i], &rgba[((size_t)std::min(by + i / 4, h - 1) * w + std::min(bx + i % 4, w - 1)) * 4], 4);
            BetterColors(pixels, &out[block * size + size - 8]);
        }
    }
    p->unpacked = (uint32_t)out.size();
    p->packed = Pack(out);
    Bytes check(out.size());
    p->ok = Lz_Unpack(p->packed.data(), p->packed.size(), check.data(), check.size()) && check == out;
}

// Reads the table of an archive (src/engine/FilePackage.h). False if it is
// none or a part of it is missing. `skipped` gets the parts the game never
// uses: the smaller versions of the art.
static bool ReadTable(const Bytes& d, std::vector<std::pair<size_t, size_t>>* skipped)
{
    if (d.size() < 16)
        return false;
    const uint64_t dirs = U32LE(&d[0]), files = 4 + dirs * 8;
    if (files + 4 > d.size())
        return false;
    const uint64_t count = U32LE(&d[(size_t)files]), names = files + 4 + count * 12;
    if (names + 8 > d.size())
        return false;
    uint64_t name = names + 8 + U32LE(&d[(size_t)names]);
    for (uint64_t i = 0; i < count; ++i) {
        if (name >= d.size())
            return false;
        const char* path = (const char*)&d[(size_t)name];
        const size_t length = strnlen(path, d.size() - (size_t)name);
        const uint8_t* e = &d[(size_t)(files + 4 + i * 12)];
        const uint64_t from = U32LE(e), to = from + U32LE(e + 4);
        if (to > d.size())
            return false;
        if (strncmp(path, "pc_low/", 7) == 0 || strncmp(path, "pc_med/", 7) == 0)
            skipped->push_back({ (size_t)from, (size_t)to });
        name += length + 1;
    }
    return true;
}

static void Put32(std::ofstream& f, uint32_t v)
{
    const char b[4] = { (char)(v >> 24), (char)(v >> 16), (char)(v >> 8), (char)v };
    f.write(b, 4);
}

// ---- Finding the game ----

static bool IsFile(const fs::path& path)
{
    std::error_code error;
    return fs::is_regular_file(path, error);
}

static std::string Text(const fs::path& path)
{
#if defined(_WIN32)
    // As the console shows it.
    const std::wstring w = path.wstring();
    std::string text((size_t)WideCharToMultiByte(GetConsoleOutputCP(), 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr), 0);
    WideCharToMultiByte(GetConsoleOutputCP(), 0, w.data(), (int)w.size(), &text[0], (int)text.size(), nullptr, nullptr);
    return text;
#else
    return path.string();
#endif
}

static fs::path ProgramFolder()
{
#if defined(_WIN32)
    wchar_t name[2048];
    const DWORD length = GetModuleFileNameW(nullptr, name, 2048);
    return length && length < 2048 ? fs::path(name).parent_path() : fs::path(".");
#else
    std::error_code error;
    const fs::path name = fs::read_symlink("/proc/self/exe", error);
    return error ? fs::path(".") : name.parent_path();
#endif
}

static std::vector<fs::path> SteamFolders()
{
    std::vector<fs::path> steam;
#if defined(_WIN32)
    wchar_t text[1024];
    DWORD size = sizeof(text);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ, nullptr, text, &size) == 0)
        steam.push_back(text);
    size = sizeof(text);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Valve\\Steam", L"InstallPath", RRF_RT_REG_SZ | RRF_SUBKEY_WOW6432KEY,
                     nullptr, text, &size) == 0)
        steam.push_back(text);
#else
    if (const char* home = getenv("HOME")) {
        steam.push_back(fs::path(home) / ".steam/steam");
        steam.push_back(fs::path(home) / ".local/share/Steam");
        steam.push_back(fs::path(home) / ".var/app/com.valvesoftware.Steam/.local/share/Steam");
    }
#endif
    // Its other libraries: lines of "path" "D:\\SteamLibrary", in UTF-8.
    std::vector<fs::path> all = steam;
    for (const fs::path& s : steam) {
        std::ifstream list(s / "steamapps" / "libraryfolders.vdf");
        for (std::string line; std::getline(list, line);) {
            size_t at = line.find("\"path\"");
            if (at == std::string::npos || (at = line.find('"', at + 6)) == std::string::npos)
                continue;
            std::string path;
            for (++at; at < line.size() && line[at] != '"'; ++at) {
                if (line[at] == '\\' && at + 1 < line.size())
                    ++at;
                path += line[at];
            }
            all.push_back(fs::u8path(path));
        }
    }
    for (fs::path& s : all)
        s = s / "steamapps" / "common" / "Super Meat Boy";
    return all;
}

// The folder with gamedata.dat that `path`, a folder or a file in it, means.
static fs::path GameFolder(fs::path path)
{
    if (IsFile(path))
        path = path.has_parent_path() ? path.parent_path() : fs::path(".");
    return IsFile(path / "gamedata.dat") ? path : fs::path();
}

static fs::path AskForGame()
{
    printf("The game was not found. Drag its folder (the one with gamedata.dat) into this\n"
           "window and press Enter, or just press Enter to stop:\n> ");
    fflush(stdout);
#if defined(_WIN32)
    wchar_t text[2048];
    DWORD length = 0;
    if (!ReadConsoleW(GetStdHandle(STD_INPUT_HANDLE), text, 2047, &length, nullptr))
        return fs::path();
    std::wstring line(text, length);
    const wchar_t* const around = L" \t\r\n\"'";
#else
    std::string line;
    if (!isatty(0) || !std::getline(std::cin, line))
        return fs::path();
    const char* const around = " \t\r\n\"'";
#endif
    const size_t from = line.find_first_not_of(around);
    if (from == line.npos)
        return fs::path();
    return GameFolder(line.substr(from, line.find_last_not_of(around) - from + 1));
}

// The archives the game reads, as OverridePackages.cpp finds them. This
// project's own new_gamedata.dat may also lie next to this program.
static std::vector<fs::path> Archives(const fs::path& game)
{
    std::vector<fs::path> out = { game / "gamedata.dat" };
    std::vector<fs::path> places = { game };
    std::error_code error;
    if (!fs::equivalent(game, ProgramFolder(), error))
        places.push_back(ProgramFolder());
    bool own = false;
    for (const fs::path& place : places) {
        if (IsFile(place / "new_gamedata.dat")) {
            out.push_back(place / "new_gamedata.dat");
            own = true;
        }
        std::vector<fs::path> mods;
        for (fs::directory_iterator i(place / "mods", error), end; !error && i != end; i.increment(error)) {
            std::string extension = i->path().extension().string();
            for (char& c : extension)
                c = c >= 'A' && c <= 'Z' ? (char)(c + 32) : c;
            if (extension == ".dat")
                mods.push_back(i->path());
        }
        std::sort(mods.begin(), mods.end());
        out.insert(out.end(), mods.begin(), mods.end());
    }
    if (!own)
        printf("No new_gamedata.dat: if you use one, put it next to gamedata.dat\n"
               "or this program and start again.\n");
    return out;
}

// ---- The program ----

static int Make(const fs::path& game, const fs::path& result)
{
    const std::vector<fs::path> archives = Archives(game);
    std::vector<Bytes> files(archives.size());
    std::map<uint64_t, Picture> pictures;
    for (size_t i = 0; i < archives.size(); ++i) {
        Bytes& d = files[i];
        printf("Reading %s\n", Text(archives[i]).c_str());
        std::vector<std::pair<size_t, size_t>> skipped;
        const bool read = ReadWhole(archives[i], &d);
        if (!read || !ReadTable(d, &skipped)) {
            printf("%s: %s\n", i ? "Left out" : "ERROR", read ? "this file is not complete, or not one of the game's archives"
                                                             : "this file can't be read");
            if (i == 0)
                return 1;
            d.clear();   // the game leaves it out too
            continue;
        }
        for (size_t at = 0; at + 8 < d.size(); ++at) {
            if (d[at] != 0x89 || memcmp(&d[at], "\x89PNG\r\n\x1a\n", 8) != 0)
                continue;
            bool skip = false;
            for (const auto& s : skipped)
                skip = skip || (at >= s.first && at < s.second);
            const uint64_t key = skip ? 0 : TexturePack_Key(&d[at], d.size() - at);
            if (key) {
                Picture p;
                p.png = &d[at];
                p.size = d.size() - at;
                pictures.emplace(key, p);
            }
        }
    }
    if (pictures.empty()) {
        printf("ERROR: there are no pictures in these files\n");
        return 1;
    }
    std::vector<Picture*> work;
    for (auto& p : pictures)
        work.push_back(&p.second);
    printf("Converting %u pictures ...\n", (unsigned)work.size());
    fflush(stdout);
    std::atomic<size_t> next{ 0 };
    std::vector<std::thread> threads;
    for (unsigned i = 0; i < std::max(1u, std::thread::hardware_concurrency() / 2); ++i)
        threads.emplace_back([&] {
            for (size_t k; (k = next++) < work.size();)
                Convert(work[k]);
        });
    for (std::thread& t : threads)
        t.join();
    uint32_t count = 0;
    for (const Picture* p : work)
        count += p->ok;

    // Under another name first, so that there is never half a file.
    fs::path unfinished = result;
    unfinished += ".tmp";
    std::ofstream f(unfinished, std::ios::binary);
    f.write("SMT1", 4);
    Put32(f, count);
    uint32_t offset = 8 + count * TEXPACK_ENTRY;
    for (const auto& entry : pictures) {
        const Picture& p = entry.second;
        if (!p.ok)
            continue;
        Put32(f, (uint32_t)(entry.first >> 32));
        Put32(f, (uint32_t)entry.first);
        Put32(f, p.width << 16 | p.height);
        Put32(f, p.format);
        Put32(f, offset);
        Put32(f, (uint32_t)p.packed.size());
        Put32(f, p.unpacked);
        offset += (uint32_t)p.packed.size();
    }
    for (const Picture* p : work)
        if (p->ok)
            f.write((const char*)p->packed.data(), (std::streamsize)p->packed.size());
    f.close();
    std::error_code error;
    if (f)
        fs::rename(unfinished, result, error);
    if (!f || error) {
        std::error_code ignored;
        fs::remove(unfinished, ignored);
        printf("ERROR: %s can't be written. Move this program to a folder of your own,\n"
               "or name another place with -o.\n", Text(result).c_str());
        return 1;
    }
    if (count != work.size())
        printf("%u pictures could not be converted; the game will do those itself.\n", (unsigned)(work.size() - count));
    printf("\nDone: %s (%u pictures, %.1f MB)\n"
           "Copy it to where the game has gamedata.dat: the game's folder on Windows and\n"
           "Linux, next to EBOOT.BIN on the PS3, /data/SuperMeatBoy/ on the PS4.\n"
           "It holds the game's art: please don't share it.\n", Text(result).c_str(), (unsigned)count, offset / 1e6);
    return 0;
}

static int Run(const std::vector<fs::path>& arguments)
{
    fs::path game, result = ProgramFolder() / "textures.dat";
    for (size_t i = 0; i < arguments.size(); ++i) {
        const fs::path& a = arguments[i];
        if (a == "-o" && i + 1 < arguments.size()) {
            result = arguments[++i];
        } else if (a == "-h" || a == "--help" || a == "-o" || !game.empty()) {
            printf("ps3textures [game folder] [-o file]\n");
            return 2;
        } else if ((game = GameFolder(a)).empty()) {
            printf("ERROR: there is no gamedata.dat in %s\n", Text(a).c_str());
            return 1;
        }
    }
    if (game.empty())
        game = GameFolder(ProgramFolder());
    if (game.empty())
        game = GameFolder(".");
    if (game.empty())
        for (const fs::path& folder : SteamFolders())
            if (game.empty())
                game = GameFolder(folder);
    if (game.empty())
        game = AskForGame();
    if (game.empty()) {
        printf("ERROR: no gamedata.dat found\n");
        return 1;
    }
    return Make(game, result);
}

#if defined(_WIN32)
int wmain(int argc, wchar_t** argv)
#else
int main(int argc, char** argv)
#endif
{
    const int code = Run(std::vector<fs::path>(argv + 1, argv + argc));
#if defined(_WIN32)
    // Started with a double click, the window would close with the program.
    DWORD ids[2];
    if (GetConsoleProcessList(ids, 2) == 1) {
        printf("\nPress Enter to close this window.");
        fflush(stdout);
        getchar();
    }
#endif
    return code;
}
