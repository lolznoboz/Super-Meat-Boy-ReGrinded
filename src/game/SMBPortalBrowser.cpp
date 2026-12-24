#include "SMBPortalBrowser.h"
#include "SMBMenu.h"
#include "SMBPortal.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/Camera.h"
#include "engine/Engine.h"
#include "engine/Graphics.h"
#include "engine/Joystick.h"
#include "engine/Keyboard.h"
#include "engine/Mouse.h"
#include "engine/UITextField.h"
#include "engine/VertexBuffer.h"
#include "engine/Window.h"

#include <algorithm>
#include <chrono>
#include <math.h>
#include <stdio.h>
#include <thread>

namespace SMB_1 {

// 0x0049cb90
SMBLevelPortalInterface::SMBLevelPortalInterface()
{
    m_upDownKeys = 0;
    m_flags &= 0xfff003ff;   // escape is the level select's
}

// ---------------------------------------------------------------------------
// The clips

// The element of `clip` placed from clip `name`, drawn by hand from now on:
// a copy of it, moved to where `place` puts the clip, and the element gone.
static std::unique_ptr<FlashLibraryInstance> TakeElement(FlashLibrary* library, FlashMovieClip* clip, const char* name,
                                                         const FlashElement* place)
{
    int entry = library->FindClipIndex(name);
    FlashElement* element = entry >= 0 ? clip->FindElement(entry) : nullptr;
    if (!element)
        return nullptr;
    std::unique_ptr<FlashLibraryInstance> copy(library->CreateInstance(entry));
    for (int i = 0; i < 3; ++i)
        copy->m_position[i] = element->m_position[i] + (place ? place->m_position[i] : 0.0f);
    for (int i = 0; i < 2; ++i) {
        copy->m_scale[i] = element->m_scale[i];
        copy->m_skew[i] = element->m_skew[i];
        copy->m_pivot[i] = element->m_pivot[i];
    }
    for (int i = 0; i < 4; ++i) {
        copy->m_colorOffset[i] = element->m_colorOffset[i];
        copy->m_colorMult[i] = element->m_colorMult[i];
    }
    for (int i = 0; FlashElement* e = clip->FindElement(entry, 0); ++i)
        e->m_entry = -1;
    return copy;
}

void SMBLevelPortalInterface::InitRow(Row& row, FlashLibraryInstance* page, const char* name, bool tileSet)
{
    row.owner = this;
    row.button.Bind(m_library, page, name);
    row.button.OnClick([](void* arg) { static_cast<Row*>(arg)->owner->ClickRow(*static_cast<Row*>(arg)); }, &row);
    int entry = m_library->FindClipIndex(name);
    if (entry < 0 || !row.button.Element())
        return;
    FlashMovieClip* clip = (FlashMovieClip*)m_library->Entry(entry);
    const FlashElement* place = row.button.Element();
    if (tileSet)
        row.tileSet = TakeElement(m_library, clip, "icon2", place);
    row.character = TakeElement(m_library, clip, "icon1", place);
    row.fun = TakeElement(m_library, clip, "fun", place);
    row.difficulty = TakeElement(m_library, clip, "difficultybar", place);
}

void SMBLevelPortalInterface::InitTabs(Tabs& tabs, FlashLibraryInstance* page)
{
    tabs.featured.Bind(m_library, page, "featuredbutton");
    tabs.featured.OnClick([](void* arg) { Self(arg)->ShowFeatured(); }, this);
    tabs.levels.Bind(m_library, page, "levelbutton");
    tabs.levels.OnClick([](void* arg) { Self(arg)->ShowList(PORTAL_RECOMMENDED); }, this);   // 0x004a0800
    tabs.unknown.Bind(m_library, page, "unknownbutton");
    tabs.unknown.OnClick([](void* arg) { Self(arg)->ShowUnknown(); }, this);
}

void SMBLevelPortalInterface::Init()
{
    m_library = g_portalLibrary;
    m_library->m_ignorePause = 1;
    m_portalPage = m_library->FindMovieClip("portal");
    m_featuredPage = m_library->FindMovieClip("featured");
    m_unknownPage = m_library->FindMovieClip("unknown");
    m_loop = m_library->FindMovieClip("loadchapterload");
    m_in = m_library->FindMovieClip("loadin");
    m_out = m_library->FindMovieClip("loadout");
    m_loadingClip = m_library->FindMovieClip("loading");
    m_cursor = m_library->FindMovieClip("cursor");
    if (m_featuredPage)
        m_icons = TakeElement(m_library, (FlashMovieClip*)m_library->Entry(m_featuredPage->m_entry), "icons", nullptr);
    if (m_icons)
        m_icons->SetFrame(RandomInt(1, 10));

    char name[32];
    for (int i = 0; i < LIST_ROWS; ++i) {
        snprintf(name, sizeof(name), "line%i", i + 1);
        InitRow(m_lines[i], m_portalPage, name, true);
    }
    for (int i = 0; i < FEATURED_ROWS; ++i) {
        snprintf(name, sizeof(name), "chapterbar%i", i + 1);
        InitRow(m_chapterBars[i], m_featuredPage, name, false);
        snprintf(name, sizeof(name), "levelbar%i", i + 1);
        InitRow(m_levelBars[i], m_featuredPage, name, false);
    }
    InitTabs(m_portalTabs, m_portalPage);
    InitTabs(m_featuredTabs, m_featuredPage);
    InitTabs(m_unknownTabs, m_unknownPage);

    struct { EditorButton& button; const char* name; EditorButton::Callback click; } buttons[] = {
        { m_levelPortal, "levelportal", [](void* arg) { Self(arg)->ShowList(PORTAL_LEVELS); } },          // 0x004a0970
        { m_chapterPortal, "chapterportal", [](void* arg) { Self(arg)->ShowList(PORTAL_CHAPTERS); } },    // 0x004a0890
        { m_recommended, "recommended", [](void* arg) { Self(arg)->ShowList(PORTAL_RECOMMENDED); } },     // 0x004a0a90
        { m_num, "num", nullptr },
        { m_name, "name", [](void* arg) { Self(arg)->SortBy(1); } },
        { m_difficultyHead, "difficulty", [](void* arg) { Self(arg)->SortBy(3); } },
        { m_funFactor, "funfactor", [](void* arg) { Self(arg)->SortBy(2); } },
        { m_tileSetHead, "tileset", nullptr },
        { m_charHead, "char", nullptr },
        { m_arrowLeft, "arrowleft", [](void* arg) { Self(arg)->MovePage(-10); } },
        { m_arrowRight, "arrowright", [](void* arg) { Self(arg)->MovePage(10); } },
        { m_go, "go", [](void* arg) { Self(arg)->Request(); } },   // 0x004a0b20
    };
    for (auto& b : buttons) {
        b.button.Bind(m_library, m_portalPage, b.name);
        b.button.OnClick(b.click, this);
    }
    m_search.Bind(m_library, m_portalPage, "textfield1", true);
    m_web.Bind(m_library, m_featuredPage, "webbutton");

    static const float kDifficulties[DIFFICULTIES] = { 1.0f, 2.0f, 3.0f, 4.0f, 5.0f };   // 0x00681740
    static const char* const kNames[DIFFICULTIES] = { "I'm Too young to die", "Hey, not too rough", "Hurt me plenty",
                                                      "Ultra-Violence", "Nightmare!" };
    for (int i = 0; i < DIFFICULTIES; ++i) {
        DifficultyBar& bar = m_difficultyBars[i];
        bar.difficulty = kDifficulties[i];
        snprintf(name, sizeof(name), "difbar%i", i + 1);
        bar.button.Bind(m_library, m_unknownPage, name);
        bar.button.OnClick([](void* arg) {   // 0x004a0b30
            g_portal->m_difficulty = static_cast<DifficultyBar*>(arg)->difficulty;
            g_menu->OpenPortalChapter();
        }, &bar);
        snprintf(name, sizeof(name), "difficulty%i", i + 1);
        m_library->SetText(name, "%s", kNames[i]);
    }
    m_library->SetText("recommendedtxt", "%s", "Recommended");
    m_library->SetText("next", "%s", "Next");
    m_library->SetText("previous", "%s", "Previous");
    ClearRows();
    m_idle = m_featuredPage;
}

// ---------------------------------------------------------------------------
// The pad (not in the original)

// As the other menus: held, after 240 ms and then every 120 ms.
enum { PAD_FIRST_REPEAT = 240, PAD_REPEAT = 120 };

template <int DIR>
static void OnPadMove(KeyState* key, void* arg)
{
    static_cast<SMBLevelPortalInterface*>(arg)->PadMove(DIR, key);
}
static void OnPadAccept(KeyState* key, void* arg)
{
    if (key->state == KEYSTATE_PRESSED)
        static_cast<SMBLevelPortalInterface*>(arg)->PadAccept();
}
static void OnPadBack(KeyState* key, void* arg)
{
    static_cast<SMBLevelPortalInterface*>(arg)->PadBack(key);
}
template <int STEP>
static void OnPadTab(KeyState* key, void* arg)
{
    if (key->state == KEYSTATE_PRESSED)
        static_cast<SMBLevelPortalInterface*>(arg)->PadChangeTab(STEP);
}

// Closing the page puts back what the level select had bound. A and B trade
// places by themselves with the X / O setting.
void SMBLevelPortalInterface::BindPads()
{
    Pads_SetPovCallback(PADPOV_UP, OnPadMove<PADPOV_UP>, this);
    Pads_SetPovCallback(PADPOV_DOWN, OnPadMove<PADPOV_DOWN>, this);
    Pads_SetPovCallback(PADPOV_LEFT, OnPadMove<PADPOV_LEFT>, this);
    Pads_SetPovCallback(PADPOV_RIGHT, OnPadMove<PADPOV_RIGHT>, this);
    Pads_SetButtonCallback(PADBUTTON_A, OnPadAccept, this);
    Pads_SetButtonCallback(PADBUTTON_B, OnPadBack, this);
    Pads_SetButtonCallback(PADBUTTON_LB, OnPadTab<-1>, this);
    Pads_SetButtonCallback(PADBUTTON_RB, OnPadTab<1>, this);
}

SMBLevelPortalInterface::Grid SMBLevelPortalInterface::PadGrid()
{
    Grid grid;
    auto add = [&grid](std::initializer_list<EditorButton*> buttons) {
        std::vector<EditorButton*> row;
        for (EditorButton* button : buttons)
            if (button && button->Element())
                row.push_back(button);
        if (!row.empty())
            grid.push_back(row);
    };
    auto used = [](Row& row) { return row.id != -1 ? &row.button : nullptr; };
    if (m_idle == m_portalPage) {
        add({ &m_recommended, &m_levelPortal, &m_chapterPortal, &m_search, &m_go });
        add({ &m_name, &m_difficultyHead, &m_funFactor });
        for (Row& row : m_lines)
            add({ used(row) });
        add({ &m_arrowLeft, &m_arrowRight });
    } else if (m_idle == m_unknownPage) {
        for (DifficultyBar& bar : m_difficultyBars)
            add({ &bar.button });
    } else {
        for (int i = 0; i < FEATURED_ROWS; ++i)
            add({ used(m_chapterBars[i]), used(m_levelBars[i]) });
    }
    return grid;
}

bool SMBLevelPortalInterface::FindPadButton(const Grid& grid, int* row, int* column)
{
    for (size_t r = 0; r < grid.size(); ++r) {
        for (size_t c = 0; c < grid[r].size(); ++c) {
            if (grid[r][c] == m_padButton) {
                *row = (int)r;
                *column = (int)c;
                return true;
            }
        }
    }
    // The first line of a list goes before the buttons over it.
    m_padButton = grid.empty() ? nullptr : grid[0][0];
    if (m_idle == m_portalPage && m_lines[0].id != -1)
        m_padButton = &m_lines[0].button;
    else if (m_idle == m_portalPage && m_start > 0 && m_arrowLeft.Element())
        m_padButton = &m_arrowLeft;   // past the end of the list
    m_padColumn = -1000.0f;
    return false;
}

bool SMBLevelPortalInterface::PadUsable() const
{
    return IsShown() && !m_loading && g_menuInputLock == 0 && g_levelInputLock == 0;
}

bool SMBLevelPortalInterface::Typing() const
{
    return m_search.Field() && m_search.Field()->Focused();
}

bool SMBLevelPortalInterface::PadTakeOver()
{
    if (g_mouse) {
        m_padMouse[0] = g_mouse->m_x;
        m_padMouse[1] = g_mouse->m_y;
    }
    bool before = m_padUsed;
    m_padUsed = true;
    return !before;
}

void SMBLevelPortalInterface::CheckMouse()
{
    if (!m_padUsed || !g_mouse)
        return;
    // A few pixels, so that a knock on the desk doesn't count.
    if (fabsf(g_mouse->m_x - m_padMouse[0]) > 0.01f || fabsf(g_mouse->m_y - m_padMouse[1]) > 0.01f ||
        g_mouse->m_buttons[MOUSE_LEFT].state == KEYSTATE_PRESSED)
        m_padUsed = false;
}

void SMBLevelPortalInterface::PadMove(int dir, KeyState* key)
{
    bool pressed = key->state == KEYSTATE_PRESSED;
    if (!pressed && key->state != KEYSTATE_HELD)
        return;
    if (pressed) {
        m_padRepeat = PAD_FIRST_REPEAT;
    } else {
        m_padRepeat -= g_engine->TimeStepMs();
        if (m_padRepeat >= 1)
            return;
        m_padRepeat = PAD_REPEAT;
    }
    if (!PadUsable())
        return;
    if (Typing())
        m_search.Clear();
    Grid grid = PadGrid();
    int row = 0, column = 0;
    // After the mouse, the first press only shows what is picked.
    if (PadTakeOver() | !FindPadButton(grid, &row, &column))
        return;
    bool onLine = m_idle == m_portalPage && m_padButton >= &m_lines[0].button &&
                  m_padButton <= &m_lines[LIST_ROWS - 1].button;
    if (onLine && (dir == PADPOV_LEFT || dir == PADPOV_RIGHT)) {
        // The page before or after, one for each press. A page that isn't
        // full is the last.
        bool more = dir == PADPOV_LEFT ? m_start > 0 : m_lines[LIST_ROWS - 1].id != -1;
        if (pressed && more)
            MovePage(dir == PADPOV_LEFT ? -LIST_ROWS : LIST_ROWS);
        return;
    }
    if (dir == PADPOV_LEFT || dir == PADPOV_RIGHT) {
        column += dir == PADPOV_LEFT ? -1 : 1;
        if (column < 0 || column >= (int)grid[row].size())
            return;
        m_padButton = grid[row][column];
        m_padColumn = m_padButton->Element()->m_position[0];
        return;
    }
    // Round from one end to the other, but only with a new press.
    int rows = (int)grid.size();
    row += dir == PADPOV_UP ? -1 : 1;
    if ((row < 0 || row >= rows) && !pressed)
        return;
    row = (row + rows) % rows;
    float nearest = 0.0f;
    m_padButton = nullptr;
    for (EditorButton* button : grid[row]) {
        float distance = fabsf(button->Element()->m_position[0] - m_padColumn);
        if (!m_padButton || distance < nearest) {
            m_padButton = button;
            nearest = distance;
        }
    }
}

void SMBLevelPortalInterface::PadAccept()
{
    if (!PadUsable())
        return;
    int row = 0, column = 0;
    if (PadTakeOver() | !FindPadButton(PadGrid(), &row, &column))
        return;
    if (Typing()) {
        // The search is typed on the keyboard; A then looks for it.
        m_search.Clear();
        m_go.Click();
        return;
    }
    m_padButton->Click();
}

void SMBLevelPortalInterface::PadBack(KeyState* key)
{
    if (key->state != KEYSTATE_PRESSED)
        return;
    if (Typing()) {
        m_search.Clear();
        return;
    }
    OnLevelBack(key, nullptr);
}

// Also while a page is loading: its answer is then no longer waited for.
void SMBLevelPortalInterface::PadChangeTab(int step)
{
    if (!IsShown() || g_menuInputLock != 0 || g_levelInputLock != 0)
        return;
    PadTakeOver();
    m_search.Clear();
    m_padButton = nullptr;
    int tab = m_idle == m_featuredPage ? 0 : m_idle == m_portalPage ? 1 : 2;
    Tabs& tabs = tab == 0 ? m_featuredTabs : tab == 1 ? m_portalTabs : m_unknownTabs;
    EditorButton* buttons[3] = { &tabs.featured, &tabs.levels, &tabs.unknown };
    buttons[(tab + step + 3) % 3]->Click();
}

void SMBLevelPortalInterface::UpdateButton(EditorButton& button)
{
    button.Update(!m_padUsed               ? EditorButton::MOUSE
                  : &button == m_padButton ? EditorButton::PAD_ON_IT
                                           : EditorButton::PAD_ELSEWHERE);
}

void SMBLevelPortalInterface::ShowPicked(EditorButton& button)
{
    if (m_padUsed && &button == m_padButton)
        button.Highlight();
    else
        button.Select();
}

// ---------------------------------------------------------------------------
// Up and away

// 0x0049d4c0
void SMBLevelPortalInterface::Open()
{
    if (IsShown())
        Close();   // the original would lose the keys it put aside
    if (m_idle == nullptr)
        return;
    g_portal->m_mode = m_idle == m_unknownPage    ? PORTAL_UNKNOWN
                       : m_idle == m_featuredPage ? PORTAL_FEATURED
                       : g_portal->m_mode;
    m_title = L"";
    SMBSelectionMenu::Open();
    BindPads();   // (the original: only B, 0x004c8d80)
    m_padRepeat = PAD_FIRST_REPEAT;
    m_padUsed = false;
    if (Input_PromptPad() >= 0)
        PadTakeOver();
    if (g_keyboard)
        g_keyboard->SetCallback(0x23, OnLevelBack, nullptr);
    if (g_portal->m_mode != PORTAL_UNKNOWN)
        Request();
}

// 0x0049d760
void SMBLevelPortalInterface::Close()
{
    if (!IsShown())
        return;
    m_search.Clear();   // the keyboard goes back first (not in the original)
    SMBSelectionMenu::Close();
    m_flags &= 0xfffffc00;
}

// ---------------------------------------------------------------------------
// The site's answers

void SMBLevelPortalInterface::ClearRows()
{
    char name[32];
    for (int i = 1; i <= LIST_ROWS; ++i) {
        for (const char* field : { "portalname%i", "portalnumber%i", "fauthor%i" }) {
            snprintf(name, sizeof(name), field, i);
            m_library->SetText(name, "%s", "");
        }
    }
    auto clear = [](Row& row) {
        row.id = -1;
        row.button.Clear();   // (the original leaves an empty line lit)
    };
    std::for_each(std::begin(m_lines), std::end(m_lines), clear);
    std::for_each(std::begin(m_chapterBars), std::end(m_chapterBars), clear);
    std::for_each(std::begin(m_levelBars), std::end(m_levelBars), clear);
}

// 0x0049e770
void SMBLevelPortalInterface::Request()
{
    m_loading = true;
    ClearRows();
    m_levelRequest = nullptr;
    m_chapterRequest = nullptr;
    std::string search;
    if (m_search.Field())
        for (wchar_t c : m_search.Field()->Text())
            search += (char)c;
    switch (g_portal->m_mode) {
    case PORTAL_FEATURED:
        m_levelRequest = Portal_AskFeaturedLevels();
        m_chapterRequest = Portal_AskFeaturedChapters();
        break;
    case PORTAL_CHAPTERS:
        m_chapterRequest = search.empty() ? Portal_AskChapterList(m_start, m_order, m_reversed)
                                          : Portal_AskChapterSearch(m_start, search);
        break;
    case PORTAL_RECOMMENDED:
        m_chapterRequest = Portal_AskRecommendedChapters(m_start);
        break;
    case PORTAL_LEVELS:
        m_levelRequest = search.empty() ? Portal_AskLevelList(m_start, m_order, m_reversed)
                                        : Portal_AskLevelSearch(m_start, search);
        break;
    case PORTAL_UNKNOWN:
        m_loading = false;
        break;
    }
}

// 0x0049dd10
void SMBLevelPortalInterface::FillRow(Row& row, const XmlElement& element, bool isLevel, int nameField, int authorField)
{
    row.isLevel = isLevel;
    row.id = element.IntValue(isLevel ? "level_id" : "chapter_id");
    row.palette = element.IntValue("palette");
    row.characterId = element.IntValue("char_id");
    float played = element.FloatValue(isLevel ? "times_played" : "timesplayed");
    float died = element.FloatValue(isLevel ? "times_died" : "timesdied");
    row.difficultyValue = played < 1.0f ? 0.0f : died / played;
    float ratings = element.FloatValue(isLevel ? "num_fun_ratings" : "numratings");
    float raw = element.FloatValue(isLevel ? "raw_fun_ratings" : "rawratings");
    row.funValue = ratings < 1.0f ? 0.0f : raw / ratings;

    char field[32];
    snprintf(field, sizeof(field), "portalname%i", nameField);
    std::string name = Base64_Decode(element.Value(isLevel ? "levelname" : "chaptername"));
    m_library->SetText(field, "%s", name.substr(0, 15).c_str());
    if (authorField > 0) {
        snprintf(field, sizeof(field), "fauthor%i", authorField);
        std::string author = Base64_Decode(element.Value("author_name"));
        m_library->SetText(field, "%s", author.substr(0, 13).c_str());
    }
}

// 0x0049d890
void SMBLevelPortalInterface::ShowResults()
{
    struct { const PortalRequest::Ref& request; bool isLevel; } answers[] = { { m_chapterRequest, false },
                                                                              { m_levelRequest, true } };
    for (const auto& answer : answers) {
        // (Without an answer the original waits for ever.)
        if (!answer.request || !answer.request->Succeeded())
            continue;
        bool featured = g_portal->m_mode == PORTAL_FEATURED;
        int first = featured && answer.isLevel ? FEATURED_ROWS : 0;
        Row* rows = !featured ? m_lines : answer.isLevel ? m_levelBars : m_chapterBars;
        int count = featured ? FEATURED_ROWS : LIST_ROWS, i = 0;
        for (const XmlElement& element : answer.request->Reply().children) {
            if (i >= count)
                break;
            if (element.name != (answer.isLevel ? "level" : "chapter"))
                continue;
            FillRow(rows[i], element, answer.isLevel, first + i + 1, featured ? first + i + 1 : 0);
            ++i;
        }
    }
    m_loading = false;
}

// ---------------------------------------------------------------------------
// The buttons

// 0x004a0800, 0x004a0890, 0x004a0970, 0x004a0a90
void SMBLevelPortalInterface::ShowList(int mode)
{
    g_portal->m_mode = (PortalMode)mode;
    m_idle = m_portalPage;
    m_start = 0;
    m_order = 0;
    m_reversed = 0;
    Request();
}

// 0x004a0760: the same heading again turns the order round.
void SMBLevelPortalInterface::SortBy(int order)
{
    m_start = 0;
    m_reversed = m_order == order ? (m_reversed == 0) : 0;
    m_order = order;
    Request();
}

void SMBLevelPortalInterface::MovePage(int entries)
{
    m_start = std::max(0, m_start + entries);
    Request();
}

// 0x004a0920
void SMBLevelPortalInterface::ShowFeatured()
{
    g_portal->m_mode = PORTAL_FEATURED;
    m_start = 0;
    m_idle = m_featuredPage;
    if (m_icons)
        m_icons->SetFrame(RandomInt(1, 10));
    Request();
}

// 0x004a0b60
void SMBLevelPortalInterface::ShowUnknown()
{
    g_portal->m_mode = PORTAL_UNKNOWN;
    m_start = 0;
    m_idle = m_unknownPage;
}

// 0x004a0a00
void SMBLevelPortalInterface::ClickRow(Row& row)
{
    m_selected = &row;
    if (row.id == -1)
        return;
    if (row.isLevel)
        g_menu->StartPortalLevel(row.characterId);
    else
        g_menu->OpenPortalChapter();   // 0x004cd180
}

void SMBLevelPortalInterface::UpdateTabs(Tabs& tabs)
{
    UpdateButton(tabs.featured);
    UpdateButton(tabs.levels);
    UpdateButton(tabs.unknown);
}

// 0x004a0ee0. A click can change the page or the state, so each step ends
// with the page it began with.
void SMBLevelPortalInterface::Update()
{
    if (!IsShown())
        return;
    if (m_loading) {
        if ((m_levelRequest && !m_levelRequest->Finished()) || (m_chapterRequest && !m_chapterRequest->Finished()))
            return;
        ShowResults();
        return;
    }
    CheckMouse();
    if (m_padUsed) {
        int row, column;
        FindPadButton(PadGrid(), &row, &column);
    }
    if (m_idle == m_portalPage) {
        for (Row& row : m_lines)
            if (row.id != -1)
                UpdateButton(row.button);
        UpdateTabs(m_portalTabs);
        for (EditorButton* button : { &m_levelPortal, &m_chapterPortal, &m_recommended, &m_num, &m_name,
                                      &m_difficultyHead, &m_funFactor, &m_tileSetHead, &m_charHead, &m_arrowLeft,
                                      &m_arrowRight, &m_go, &m_search })
            UpdateButton(*button);
        ShowPicked(m_portalTabs.levels);
        if (g_portal->m_mode == PORTAL_LEVELS)
            ShowPicked(m_levelPortal);
        else if (g_portal->m_mode == PORTAL_CHAPTERS)
            ShowPicked(m_chapterPortal);
        else if (g_portal->m_mode == PORTAL_RECOMMENDED)
            ShowPicked(m_recommended);
        if (m_idle != m_portalPage)
            m_search.Clear();
    } else if (m_idle == m_unknownPage) {
        UpdateTabs(m_unknownTabs);
        for (DifficultyBar& bar : m_difficultyBars)
            UpdateButton(bar.button);
        ShowPicked(m_unknownTabs.unknown);
    } else {
        UpdateTabs(m_featuredTabs);
        for (Row& row : m_chapterBars)
            if (row.id != -1)
                UpdateButton(row.button);
        for (Row& row : m_levelBars)
            if (row.id != -1)
                UpdateButton(row.button);
        ShowPicked(m_featuredTabs.featured);
    }
}

// ---------------------------------------------------------------------------
// Drawing

// 0x004a0540: the bar is only drawn where a mask as wide as its value was
// written into the depth buffer first.
void SMBLevelPortalInterface::DrawBar(FlashLibraryInstance* clip, float value)
{
    if (!clip)
        return;
    value = std::min(5.0f, std::max(0.0f, value));
    float halfWidth = 0, halfHeight = 0, centre[2] = {};
    clip->GetExtents(&halfWidth, &halfHeight, centre);
    float width = clip->m_scale[0] * halfWidth, height = clip->m_scale[1] * halfHeight;
    float shown = value / 5.0f * width;
    g_graphics->SetRenderState(RS_COLORWRITEENABLE, 0);
    g_graphics->SetRenderState(RS_ZWRITEENABLE, 1);
    g_graphics->SetRenderState(RS_ZFUNC, 7);
    Matrix44& world = g_graphics->EditMatrix(0);
    world.SetScale(shown, height);
    world.m[3] = clip->m_position[0] - (width - shown);
    world.m[7] = clip->m_position[1];
    g_graphics->ClearPixelStages();
    g_graphics->ClearTexGens();
    g_graphics->SetPixelStage(1, 0, 0, 0, 0, 1, -1);
    static const float kRed[4] = { 1.0f, 0.0f, 0.0f, 1.0f };
    g_graphics->SetPixelConstant(0, kRed);
    g_graphics->Draw(g_fullscreenQuad, nullptr);
    g_graphics->SetRenderState(RS_COLORWRITEENABLE, 1);
    g_graphics->SetRenderState(RS_ZWRITEENABLE, 1);
    g_graphics->SetRenderState(RS_ZFUNC, 2);
    clip->SetFrame(1);
    clip->Render();
    g_graphics->SetRenderState(RS_COLORWRITEENABLE, 1);
    g_graphics->SetRenderState(RS_ZWRITEENABLE, 0);
    g_graphics->SetRenderState(RS_ZFUNC, 7);
}

// 0x004a0240
void SMBLevelPortalInterface::Render()
{
    if (!IsShown())
        return;
    SetAllButtonIcons(m_library);
    SMBSelectionMenu::Render();
    Camera& camera = GameCamera();
    camera.SetOrtho(240.0f, -240.0f, -426.5f, 426.5f, -1.0f, 1.0f);
    camera.Apply(2);
    auto drawFrame = [](const std::unique_ptr<FlashLibraryInstance>& clip, int frame) {
        if (clip) {
            clip->SetFrame(frame);
            clip->Render();
        }
    };
    if (m_idle == m_portalPage) {
        for (Row& row : m_lines) {
            if (row.id == -1)
                continue;
            drawFrame(row.tileSet, row.palette);
            drawFrame(row.character, row.characterId + 1);
            DrawBar(row.difficulty.get(), row.difficultyValue);
            DrawBar(row.fun.get(), row.funValue);
        }
    } else if (m_idle == m_featuredPage) {
        for (Row& row : m_levelBars) {
            if (row.id == -1)
                continue;
            drawFrame(row.character, row.characterId + 1);
            DrawBar(row.difficulty.get(), row.difficultyValue);
            DrawBar(row.fun.get(), row.funValue);
        }
        for (Row& row : m_chapterBars)
            if (row.id != -1)
                drawFrame(row.character, row.characterId + 1);
        if (m_icons)
            m_icons->Render();
    }
    if (m_loading && m_loadingClip) {
        m_loadingClip->Render();
        std::this_thread::sleep_for(std::chrono::milliseconds(3));   // Sleep(3)
    }
    if (m_padUsed) {
        // These hardly light up, so the arrow points at them.
        bool dim = m_padButton == &m_search || m_padButton == &m_go || m_padButton == &m_arrowLeft ||
                   m_padButton == &m_arrowRight;
        if (m_cursor && dim && m_idle == m_portalPage && !m_loading) {
            m_cursor->m_position[0] = m_padButton->Element()->m_position[0] + 5.0f;
            m_cursor->m_position[1] = m_padButton->Element()->m_position[1] - 15.0f;
            m_cursor->Render();
        }
    } else if (m_cursor && g_mouse && g_window) {
        float width = (float)g_window->Width(), height = (float)g_window->Height();
        m_cursor->m_position[0] = g_mouse->m_x * 426.5f + 5.0f;
        m_cursor->m_position[1] = g_mouse->m_y * -240.0f - 15.0f;
        if (height > 0.0f && width / height != 16.0f / 9.0f)
            m_cursor->m_position[1] *= width / height;
        m_cursor->Render();
    }
}

} // namespace SMB_1
