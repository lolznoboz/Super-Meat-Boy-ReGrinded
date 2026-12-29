// The local achievements and leaderboards. The files go through
// PlatformFile.h, so it works on any platform. Two files, little-endian whatever the machine:
//
// UserData/achievements.dat
//   "SMBA", u32 version 1, u32 count, then for each
//   u8 length + name, s64 when (seconds since 1970)
// UserData/leaderboards.dat
//   "SMBL", u32 version 1, u32 count, then for each
//   s32 board, u8 descending, u8 length + player, s32 score,
//   u8 count + s32 details, s64 when
#include "platform/PlatformFile.h"
#include "platform/PlatformServices.h"

#include <algorithm>
#include <map>
#include <stdio.h>
#include <string.h>
#include <string>
#include <time.h>

namespace Platform {

namespace {

const char* const kAchievementFile = "UserData/achievements.dat";
const char* const kLeaderboardFile = "UserData/leaderboards.dat";
const uint32_t kVersion = 1;
const size_t kMaxRows = 50;   // kept on each board

struct Writer
{
    std::vector<uint8_t> data;
    void Int(uint64_t v, int bytes)
    {
        for (int i = 0; i < bytes; ++i)
            data.push_back((uint8_t)(v >> (8 * i)));
    }
    void Text(const std::string& s)
    {
        size_t n = std::min<size_t>(s.size(), 255);
        Int(n, 1);
        data.insert(data.end(), s.begin(), s.begin() + n);
    }
};

struct Reader
{
    std::vector<uint8_t> data;
    size_t at = 0;
    bool   good = true;
    uint64_t Int(int bytes)
    {
        if (data.size() - at < (size_t)bytes) {
            good = false;
            return 0;
        }
        uint64_t v = 0;
        for (int i = 0; i < bytes; ++i)
            v |= (uint64_t)data[at++] << (8 * i);
        return v;
    }
    std::string Text()
    {
        size_t n = (size_t)Int(1);
        if (!good || data.size() - at < n) {
            good = false;
            return std::string();
        }
        std::string s(data.begin() + at, data.begin() + at + n);
        at += n;
        return s;
    }
};

// False when there is no such file.
bool ReadFile(const char* path, Reader* out)
{
    FileStream* file = Stream_Open(path, FILE_OPEN_READ, nullptr, nullptr);
    if (!file)
        return false;
    out->data.resize(Stream_Size(file));
    out->data.resize(Stream_Read(file, out->data.data(), (uint32_t)out->data.size()));
    Stream_Close(file);
    return true;
}

// Written beside the old file and put in its place when complete.
void WriteFile(const char* path, const Writer& writer)
{
#if defined(SMB_CONSOLE)
    // This is where a level is won, and a console's disk takes several frames.
    File_ReplaceLater(path, writer.data.data(), (uint32_t)writer.data.size());
#else
    std::string temp = std::string(path) + ".tmp";
    FileStream* file = Stream_Open(temp.c_str(), FILE_OPEN_CREATE, nullptr, nullptr);
    if (!file)
        return;
    const uint32_t size = (uint32_t)writer.data.size();
    bool good = Stream_Write(file, writer.data.data(), size) == size;
    Stream_Close(file);
    if (good)
        File_Replace(temp.c_str(), path);
    else
        File_Delete(temp.c_str());
#endif
}

// A file that cannot be read is put aside, not written over.
void PutAside(const char* path)
{
    File_Replace(path, (std::string(path) + ".bad").c_str());
}

uint32_t Magic(const char* s)
{
    return (uint32_t)(uint8_t)s[0] | (uint32_t)(uint8_t)s[1] << 8 | (uint32_t)(uint8_t)s[2] << 16 |
           (uint32_t)(uint8_t)s[3] << 24;
}

// ---- Achievements ----

std::map<std::string, int64_t>& Achievements()
{
    static std::map<std::string, int64_t> s_list;
    static bool s_loaded = false;
    if (s_loaded)
        return s_list;
    s_loaded = true;
    Reader in;
    if (!ReadFile(kAchievementFile, &in))
        return s_list;
    bool good = in.Int(4) == Magic("SMBA") && in.Int(4) == kVersion;
    uint32_t count = good ? (uint32_t)in.Int(4) : 0;
    for (uint32_t i = 0; i < count && in.good; ++i) {
        std::string name = in.Text();
        int64_t when = (int64_t)in.Int(8);
        if (in.good)
            s_list[name] = when;
    }
    if (!good || !in.good)
        PutAside(kAchievementFile);
    return s_list;
}

// ---- Leaderboards ----

struct Board
{
    bool descending = false;
    std::vector<LeaderboardRow> rows;   // best first
};

std::map<int, Board>& Boards()
{
    static std::map<int, Board> s_boards;
    static bool s_loaded = false;
    if (s_loaded)
        return s_boards;
    s_loaded = true;
    Reader in;
    if (!ReadFile(kLeaderboardFile, &in))
        return s_boards;
    bool good = in.Int(4) == Magic("SMBL") && in.Int(4) == kVersion;
    uint32_t count = good ? (uint32_t)in.Int(4) : 0;
    for (uint32_t i = 0; i < count && in.good; ++i) {
        int board = (int32_t)in.Int(4);
        bool descending = in.Int(1) != 0;
        LeaderboardRow row;
        std::string name = in.Text();
        snprintf(row.name, sizeof(row.name), "%s", name.c_str());
        row.score = (int32_t)in.Int(4);
        int details = (int)in.Int(1);
        for (int d = 0; d < details; ++d) {
            int value = (int32_t)in.Int(4);
            if (d < LEADERBOARD_MAX_DETAILS)
                row.details[d] = value;
        }
        row.when = (int64_t)in.Int(8);
        if (!in.good)
            break;
        s_boards[board].descending = descending;
        s_boards[board].rows.push_back(row);   // they were written in order
    }
    if (!good || !in.good)
        PutAside(kLeaderboardFile);
    return s_boards;
}

} // namespace

bool Achievement_IsUnlocked(const char* name)
{
    return Achievements().count(name) != 0;
}

bool Achievement_Unlock(const char* name)
{
    std::map<std::string, int64_t>& list = Achievements();
    if (!list.emplace(name, (int64_t)time(nullptr)).second)
        return false;
    Writer out;
    out.Int(Magic("SMBA"), 4);
    out.Int(kVersion, 4);
    out.Int(list.size(), 4);
    for (const auto& entry : list) {
        out.Text(entry.first);
        out.Int((uint64_t)entry.second, 8);
    }
    WriteFile(kAchievementFile, out);
    return true;
}

void Leaderboard_Submit(const LeaderboardScore& score)
{
    LeaderboardRow row;
    snprintf(row.name, sizeof(row.name), "%s", User_Name());
    row.score = score.score;
    for (int i = 0; i < score.numDetails && i < LEADERBOARD_MAX_DETAILS; ++i)
        row.details[i] = score.details[i];
    row.when = score.dated ? (int64_t)time(nullptr) : 0;

    std::map<int, Board>& boards = Boards();
    Board& board = boards[score.board];
    board.descending = score.descending;
    std::vector<LeaderboardRow>& rows = board.rows;
    if (score.replace)
        rows.erase(std::remove_if(rows.begin(), rows.end(),
                                  [&](const LeaderboardRow& r) { return strcmp(r.name, row.name) == 0; }),
                   rows.end());
    // After the rows as good as it: who was first stays first.
    auto place = std::find_if(rows.begin(), rows.end(), [&](const LeaderboardRow& r) {
        return score.descending ? r.score < row.score : r.score > row.score;
    });
    if ((size_t)(place - rows.begin()) >= kMaxRows)
        return;
    rows.insert(place, row);
    if (rows.size() > kMaxRows)
        rows.resize(kMaxRows);

    Writer out;
    uint32_t count = 0;
    for (const auto& entry : boards)
        count += (uint32_t)entry.second.rows.size();
    out.Int(Magic("SMBL"), 4);
    out.Int(kVersion, 4);
    out.Int(count, 4);
    for (const auto& entry : boards) {
        for (const LeaderboardRow& r : entry.second.rows) {
            out.Int((uint32_t)entry.first, 4);
            out.Int(entry.second.descending ? 1 : 0, 1);
            out.Text(r.name);
            out.Int((uint32_t)r.score, 4);
            out.Int(LEADERBOARD_MAX_DETAILS, 1);
            for (int value : r.details)
                out.Int((uint32_t)value, 4);
            out.Int((uint64_t)r.when, 8);
        }
    }
    WriteFile(kLeaderboardFile, out);
}

std::vector<LeaderboardRow> Leaderboard_Rows(int board)
{
    auto found = Boards().find(board);
    std::vector<LeaderboardRow> rows;
    if (found != Boards().end())
        rows = found->second.rows;
    for (size_t i = 0; i < rows.size(); ++i)
        rows[i].rank = (int)i + 1;
    return rows;
}

} // namespace Platform
