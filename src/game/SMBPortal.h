// SMBPortal (SuperMeatBoy\Src\SMBPortal.cpp): Super Meat World, the levels
// players made, from the game's own site (PortalRequests.h). 0x80 bytes.
//
// Chapter 9 is empty until something is picked in the browser
// (SMBPortalBrowser.h), which covers its level select: a chapter of up to
// 20 levels fills the pads; a single level starts straight away.
#pragma once

#include "PortalRequests.h"
#include "SMBChapter.h"
#include "SMBChapterData.h"

#include <memory>
#include <string>

namespace SMB_1 {

class FlashLibrary;
class SMBLevelPortalInterface;

// What the browser shows (+0x00).
enum PortalMode
{
    PORTAL_FEATURED = 0,
    PORTAL_CHAPTERS = 1,
    PORTAL_RECOMMENDED = 2,
    PORTAL_LEVELS = 3,
    PORTAL_UNKNOWN = 4,   // a chapter of random levels
};

// A level of the chapter picked (0x70 bytes).
struct PortalLevel
{
    std::string  data;               // +0x00 / +0x04 its .smbl file
    int          character = 0;      // +0x08
    LevelRecord  record = { 1e8f, 0, 0 };   // +0x0c the best time, until another chapter is picked
    ChapterLevel level;              // +0x18 its name and par
    float        difficulty = 0.0f;  // +0x6c
    int          id = -1;            // the original keeps it in SMBPortal only
};

// The chapter picked (DAT_0070a3fc).
struct PortalChapter
{
    enum { MAX_LEVELS = 20 };
    std::unique_ptr<PortalLevel> levels[MAX_LEVELS];   // +0x00
    std::string name;       // +0x50
    int         music = 0;  // +0x54

    // 0x004c1950: NULL for a pad without a level.
    PortalLevel* Level(int index) const
    {
        return index >= 0 && index < MAX_LEVELS ? levels[index].get() : nullptr;
    }
};

class SMBPortal
{
public:
    // 0x0049c8f0
    SMBPortal();

    // 0x0049ffd0: the browser comes up, and the chapter picked goes.
    void Open();
    // 0x0049d760
    void Close();
    bool IsOpen() const;   // 0x004a0030
    void UpdateBrowser();
    void RenderBrowser();   // 0x004a0230

    // 0x004a0040: downloads the chapter picked in the browser (waiting for
    // it), its music, and closes the browser. False when the site did not
    // answer: the browser stays (the original has an empty chapter then).
    bool FetchChapter();
    // 0x004a00a0: downloads the single level picked; false if there was no
    // valid one.
    bool FetchLevel(std::string* data);

    // The level played: its name on the HUD, and what the player thinks of
    // it (left and right in its replay).
    void               SetLevelName(const std::string& name) { m_levelName = name; }   // 0x004a0db0
    const std::string& LevelName() const { return m_levelName; }                       // 0x0049edf0
    void ChangeRating(int step);                    // 0x0049ee60 / 0x0049d780
    bool Rated() const { return m_rated; }          // 0x0049e3d0
    float Rating() const { return m_rating; }
    void SetDeaths(int deaths) { m_deaths = deaths; }   // 0x004a0d30
    void ResetRating();                                 // 0x004a0740
    // 0x004a1140: level `index` was finished and left: its deaths and
    // rating go to the site (see g_portalSendStats) and The Kid's gifts
    // are counted.
    void FinishLevel(int index);

    PortalMode m_mode = PORTAL_RECOMMENDED;   // +0x00
    float      m_difficulty = 3.0f;           // +0x14 of the random chapter

private:
    // 0x0049e8f0
    PortalChapter* DownloadChapter(int chapterId);
    // 0x0049e400
    PortalChapter* DownloadUnknown();
    void SetChapter(PortalChapter* chapter);

    SMBLevelPortalInterface* m_browser = nullptr;   // +0x04
    float       m_rating = 0.0f;                    // +0x08 0..5
    bool        m_rated = false;                    // +0x0c
    int         m_deaths = 0;                       // +0x10
    int         m_levelIds[PortalChapter::MAX_LEVELS];   // +0x18 -1: none
    std::string m_levelName;                        // +0x68
};

extern SMBPortal*     g_portal;          // DAT_0070a400
extern FlashLibrary*  g_portalLibrary;   // DAT_0070a3f0
extern PortalChapter* g_portalChapter;   // DAT_0070a3fc

} // namespace SMB_1
