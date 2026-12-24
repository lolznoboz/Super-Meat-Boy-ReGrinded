// SMB_1::SMBLevelPortalInterface (SuperMeatBoy\Src\SMBPortal.cpp, vtable
// 0x00681768, 0x3368 bytes): Super Meat World's browser, "portal.am". Three
// pages worked with the mouse: the featured chapters and levels, the lists,
// and "Enter the Unknown". B or escape goes back to the world map.
#pragma once

#include "EditorButton.h"
#include "PortalRequests.h"
#include "SMBSelectionMenu.h"

#include <memory>

namespace SMB_1 {

class SMBLevelPortalInterface : public SMBSelectionMenu
{
public:
    SMBLevelPortalInterface();   // 0x0049cb90

    void Init() override;     // 0x0049ee90 on
    void Open() override;     // 0x0049d4c0
    void Close() override;    // 0x0049d760
    void Update() override;   // 0x004a0ee0
    void Render() override;   // 0x004a0240

    bool IsShown() const { return (m_flags & 0x3ff) != 0; }
    // The chapter or level clicked.
    int SelectedId() const { return m_selected ? m_selected->id : -1; }

private:
    // A line of a list, or a bar of the featured page (0x280 bytes).
    struct Row
    {
        int                   id = -1;       // +0x00
        std::unique_ptr<FlashLibraryInstance> tileSet;      // +0x08 "icon2", lists only
        std::unique_ptr<FlashLibraryInstance> character;    // +0xa0 "icon1"
        std::unique_ptr<FlashLibraryInstance> fun;          // +0x138
        std::unique_ptr<FlashLibraryInstance> difficulty;   // +0x1d0 "difficultybar"
        int                   palette = 0;   // +0x268
        int                   characterId = 0;   // +0x26c
        float                 difficultyValue = 0.0f;   // +0x270
        float                 funValue = 0.0f;          // +0x274
        bool                  isLevel = false;          // +0x278
        EditorButton          button;
        SMBLevelPortalInterface* owner = nullptr;
    };
    // The three tabs, on each page.
    struct Tabs
    {
        EditorButton featured, levels, unknown;
    };

    void InitRow(Row& row, FlashLibraryInstance* page, const char* name, bool tileSet);
    void InitTabs(Tabs& tabs, FlashLibraryInstance* page);
    void UpdateTabs(Tabs& tabs);
    // 0x0049e770: asks the site for what the page shows.
    void Request();
    // 0x0049d890
    void ShowResults();
    void FillRow(Row& row, const XmlElement& element, bool isLevel, int nameField, int authorField);   // 0x0049dd10
    void ClearRows();
    // The lists, from the start in the order they were uploaded.
    void ShowList(int mode);
    void SortBy(int order);          // 0x004a0760
    void MovePage(int entries);      // 0x004a0a50 / 0x004a0a70
    void ShowFeatured();             // 0x004a0920
    void ShowUnknown();              // 0x004a0b60
    void ClickRow(Row& row);         // 0x004a0a00
    // 0x004a0540: `clip` filled up to `value` of 5.
    void DrawBar(FlashLibraryInstance* clip, float value);

    static SMBLevelPortalInterface* Self(void* arg) { return static_cast<SMBLevelPortalInterface*>(arg); }

    enum { LIST_ROWS = 10, FEATURED_ROWS = 5, DIFFICULTIES = 5 };

    FlashLibraryInstance* m_portalPage = nullptr;     // +0x3340 "portal"
    FlashLibraryInstance* m_featuredPage = nullptr;   // +0x3344 "featured"
    FlashLibraryInstance* m_unknownPage = nullptr;    // +0x3348 "unknown"
    FlashLibraryInstance* m_loadingClip = nullptr;    // +0x334c "loading"
    FlashLibraryInstance* m_cursor = nullptr;         // +0x3350 "cursor"
    std::unique_ptr<FlashLibraryInstance> m_icons;    // +0x3354 a picture of the featured page
    Row  m_lines[LIST_ROWS];               // +0xc0
    Row  m_chapterBars[FEATURED_ROWS];     // +0x19c8
    Row  m_levelBars[FEATURED_ROWS];       // +0x2648
    Row* m_selected = nullptr;             // +0x19c0
    Tabs m_portalTabs, m_featuredTabs, m_unknownTabs;
    EditorButton m_levelPortal, m_chapterPortal, m_recommended, m_num, m_name, m_difficultyHead, m_funFactor,
        m_tileSetHead, m_charHead, m_arrowLeft, m_arrowRight, m_go, m_search, m_web;
    struct DifficultyBar
    {
        EditorButton button;
        float        difficulty = 0.0f;
    } m_difficultyBars[DIFFICULTIES];
    int  m_start = 0;        // +0x3320
    int  m_reversed = 0;     // +0x3324
    int  m_order = 0;        // +0x3328
    bool m_loading = false;  // +0x3330
    PortalRequest::Ref m_levelRequest, m_chapterRequest;   // +0x3334 on
};

} // namespace SMB_1
