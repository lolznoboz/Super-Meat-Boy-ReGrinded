// The achievements (see Achievements.h).
#include "Achievements.h"
#include "SMBMenu.h"
#include "engine/Engine.h"
#include "engine/FontEmitter.h"
#include "engine/Graphics.h"
#include "engine/Joystick.h"
#include "engine/Keyboard.h"
#include "engine/Log.h"
#include "engine/Matrix.h"
#include "engine/RenderLayer.h"
#include "engine/UILabel.h"
#include "engine/VertexBuffer.h"
#include "engine/Window.h"
#include "platform/PlatformServices.h"

#include <deque>
#include <stdio.h>
#include <string>

namespace SMB_1 {

// 0x006f64b8 (0x0c bytes each: id, Steam name, unlocked). The titles and
// texts were on Steam, not in the game. Those marked * are hidden there and
// could not be looked up: their words are this version's own.
struct AchievementInfo
{
    const char*    name;
    const wchar_t* title;
    const wchar_t* text;
};
static const AchievementInfo kAchievements[ACH_COUNT] = {
    { "ACH_IRONMAN_FOREST", L"Wood Boy", L"Complete the Forest without dying" },
    { "ACH_IRONMAN_HOSPITAL", L"Needle Boy", L"Complete the Hospital without dying" },
    { "ACH_IRONMAN_SALTFACTORY", L"Salt Boy", L"Complete the Salt Factory without dying" },
    { "ACH_IRONMAN_HELL", L"Brimstone Boy", L"Complete Hell without dying" },
    { "ACH_IRONMAN_RAPTURE", L"Maggot Boy", L"Complete the Rapture without dying" },
    { "ACH_IRONMAN_THEEND", L"Dead Boy", L"Complete The End without dying" },
    { "ACH_IRONMAN_COTTONALLEY", L"Girl Boy", L"Complete the Cotton Alley without dying" },
    { "ACH_IRONMAN_DARKFOREST", L"Squirrel Boy", L"Complete the Forest dark world without dying" },
    { "ACH_IRONMAN_DARKHOSPITAL", L"Blood Clot Boy", L"Complete the Hospital dark world without dying" },
    { "ACH_IRONMAN_DARKFACTORY", L"Missile Boy", L"Complete the Salt Factory dark world without dying" },
    { "ACH_IRONMAN_DARKHELL", L"Demon Boy", L"Complete Hell dark world without dying" },
    { "ACH_IRONMAN_DARKRAPTURE", L"Zombie Boy", L"Complete the Rapture dark world without dying" },
    { "ACH_IRONMAN_DARKTHEEND", L"Dr.Fetus Boy", L"Complete The End dark world without dying" },
    { "ACH_IRONMAN_DARKCOTTONALLEY", L"Impossible Boy", L"Complete the Cotton Alley dark world without dying" },
    { "ACH_WARP_1", L"Nostalgia", L"Unlock a single retro warp zone" },
    { "ACH_WARP_5", L"Living In the Past", L"Complete 5 retro warp zones" },
    { "ACH_WARP_10", L"Old School", L"Complete 10 retro warp zones" },
    { "ACH_WARP_20", L"Retro Rampage", L"Complete all retro warp zones" },
    { "ACH_THEEND", L"The End", L"Beat the light world" },
    { "ACH_THEREALEND", L"The Real End", L"Beat the dark world" },
    { "ACH_100%", L"Golden God", L"100% the game" },
    { "ACH_CH7LIGHT", L"Cotton Alley Complete", L"Beat every light world level of the Cotton Alley" }, // *
    { "ACH_CH7DARK", L"Cotton Alley Dark Complete", L"Beat every dark world level of the Cotton Alley" }, // *
    { "ACH_CHAR_HEADCRAB", L"I Have Crabs!", L"Unlock the Head Crab (10 bandages)" },
    { "ACH_CHAR_MACH", L"Metal Head", L"Unlock the Machinarium Robot (30 bandages)" },
    { "ACH_CHAR_NAIJA", L"I Smell something Fishy...", L"Unlock Naija (50 bandages)" },
    { "ACH_CHAR_MINECRAFT", L"Accidental Arsonist", L"Unlock Mr. Minecraft (100 bandages)" },
    { "ACH_CHAR_RUNMAN", L"MS PAINT RULZ!", L"Unlock RunMan (70 bandages)" },
    { "ACH_CHAR_V", L"Vx6", L"Unlock Captain Viridian (90 bandages)" },
    { "ACH_CHAR_CV", L"The Commander", L"Unlock CommanderVideo" },
    { "ACH_CHAR_JILL", L"The Bootlicker", L"Unlock Jill" },
    { "ACH_CHAR_OGMO", L"The Jump man", L"Unlock Ogmo" },
    { "ACH_CHAR_FLY", L"The Fly guy", L"Unlock Flywrench" },
    { "ACH_CHAR_KID", L"The Kid", L"Unlock the Kid" },
    { "ACH_GLITCH_1", L"Glitch: Forest", L"Complete the glitch level of the Forest" }, // *
    { "ACH_GLITCH_2", L"Glitch: Hospital", L"Complete the glitch level of the Hospital" }, // *
    { "ACH_GLITCH_3", L"Glitch: Salt Factory", L"Complete the glitch level of the Salt Factory" }, // *
    { "ACH_GLITCH_4", L"Glitch: Hell", L"Complete the glitch level of Hell" }, // *
    { "ACH_GLITCH_5", L"Glitch: Rapture", L"Complete the glitch level of the Rapture" }, // *
    { "ACH_GLITCH_6", L"Glitch: The End", L"Complete the glitch level of The End" }, // *
    { "ACH_CHAR_TOFU", L"Tofu Boy", L"Unlock Tofu Boy" }, // *
    { "ACH_RARE", L"Speedy: Forest", L"Best times of the Forest, light and dark, under 245 seconds in all" }, // *
    { "ACH_MEDIUMRARE", L"Speedy: Hospital", L"Best times of the Hospital, light and dark, under 425 seconds in all" }, // *
    { "ACH_MEDIUM", L"Speedy: Salt Factory", L"Best times of the Salt Factory, light and dark, under 495 seconds in all" }, // *
    { "ACH_SUMMER_HELL", L"Speedy: Hell", L"Best times of Hell, light and dark, under 478 seconds in all" }, // *
    { "ACH_WELLDONE", L"Speedy: Rapture", L"Best times of the Rapture, light and dark, under 660 seconds in all" }, // *
    { "kid_gift_1", L"The Kids Xmas!", L"Complete a level of The Kids Xmas in Super Meat World" },
    { "kid_gift_2", L"The Golden Gift!", L"Complete all of The Kids Xmas in one session" },
};

// ---------------------------------------------------------------------------
// Drawing (none of this is in the original: Steam's overlay did it)

// A plain rectangle: the middle and half the size, -1 .. 1 across the window.
static void DrawBox(float x, float y, float halfWidth, float halfHeight, const float* colour)
{
    g_graphics->DisableFog();
    g_graphics->ClearTexGens();
    g_graphics->ClearPixelStages();
    g_graphics->SetMatrixMode(0);
    g_graphics->EditMatrix(3).SetOrtho(1.0f, -1.0f, -1.0f, 1.0f, -1.0f, 1.0f);
    g_graphics->EditMatrix(2).SetIdentity();
    float scale[2] = { halfWidth, halfHeight };
    float translate[2] = { x, y };
    g_graphics->EditMatrix(0).SetScaleRotateTranslate(scale, nullptr, translate);
    g_graphics->SetPixelStage(SRC_CONSTANT1, 0, SRC_NONE, 0, OP_NONE, OUT_CHANNEL1);
    g_graphics->SetPixelConstant(0, colour);
    g_graphics->SetRenderState(RS_ZWRITEENABLE, 0);
    g_graphics->SetRenderState(RS_ZFUNC, 7);
    g_graphics->SetRenderState(RS_ALPHATESTENABLE, 0);
    g_graphics->SetRenderState(RS_ALPHABLENDENABLE, 1);
    g_graphics->SetRenderState(RS_SRCBLEND, 4);
    g_graphics->SetRenderState(RS_DESTBLEND, 5);
    g_graphics->SetRenderState(RS_CULLMODE, 0);
    g_graphics->Draw(g_fullscreenQuad, nullptr);
}

// A line of text; x and y as DrawBox's, `height` a fraction of the window's.
struct TextLine
{
    void Draw(const wchar_t* text, float x, float y, float height, int alignment, const float* colour)
    {
        if (!m_label)
            m_label = new UILabel(&m_style);
        for (int i = 0; i < 4; ++i)
            m_style.color[i] = colour[i];
        m_style.height = height * (float)g_window->Height();
        if (m_text != text) {
            m_text = text;
            m_label->SetText(text);
        }
        m_label->SetAlignment(alignment);
        m_label->SetPosition(x * 0.5f * (float)g_window->Width(), y * 0.5f * (float)g_window->Height());
        m_label->Show();
        m_label->Draw();
    }

private:
    UILabelStyle m_style;
    UILabel*     m_label = nullptr;
    std::wstring m_text;
};

static const float kWhite[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
static const float kGrey[4] = { 0.5f, 0.5f, 0.5f, 1.0f };
static const float kGold[4] = { 1.0f, 0.8f, 0.2f, 1.0f };

// ---------------------------------------------------------------------------
// The message

struct AchievementMessage
{
    std::wstring head;
    std::wstring text;
};
static std::deque<AchievementMessage> g_waiting;

class AchievementLayerObject : public RenderLayerObject
{
public:
    void Render() override;

private:
    float    m_time = 0.0f;
    TextLine m_head, m_text;
};

static AchievementLayerObject* g_messages = nullptr;
static int g_batch = 0;        // inside BeginBatch / EndBatch
static int g_batchCount = 0;

static void RenderList();

void AchievementLayerObject::Render()
{
    if (AchievementList_IsOpen())
        RenderList();
    if (g_waiting.empty())
        return;
    // In from the bottom right corner, there for a while, and out again.
    const float kSlide = 0.3f, kStay = 4.0f;
    m_time += (float)g_engine->TimeStep();
    if (m_time >= kSlide * 2.0f + kStay) {
        m_time = 0.0f;
        g_waiting.pop_front();
        return;
    }
    float shown = 1.0f;
    if (m_time < kSlide)
        shown = m_time / kSlide;
    else if (m_time > kSlide + kStay)
        shown = (kSlide * 2.0f + kStay - m_time) / kSlide;
    const float kHalfWidth = 0.34f, kHalfHeight = 0.09f;
    float x = 1.0f - kHalfWidth;
    float y = -1.0f - kHalfHeight + shown * kHalfHeight * 2.0f;
    const float dark[4] = { 0.05f, 0.05f, 0.05f, 0.85f };
    DrawBox(x, y, kHalfWidth, kHalfHeight, dark);
    const AchievementMessage& message = g_waiting.front();
    m_head.Draw(message.head.c_str(), x - kHalfWidth + 0.03f, y + 0.035f, 0.02f, 1, kGold);
    m_text.Draw(message.text.c_str(), x - kHalfWidth + 0.03f, y - 0.045f, 0.024f, 1, kWhite);
}

void Achievements_Init()
{
    if (g_messages)
        return;
    g_messages = new AchievementLayerObject;
    g_uiLayer->AddObject(g_messages);
}

// 0x00456c70
void Achievements_Unlock(int id)
{
    if (g_menuStartsLevel != 0 || id < 0 || id >= ACH_COUNT)
        return;
    const AchievementInfo& info = kAchievements[id];
    if (!Platform::Achievement_Unlock(info.name))
        return;
    Log_Printf(g_engineLog, "Achievement unlocked: %s", info.name);
    if (g_batch != 0) {
        ++g_batchCount;
        return;
    }
    g_waiting.push_back({ L"Achievement unlocked", info.title });
}

void Achievements_BeginBatch()
{
    g_batch = 1;
    g_batchCount = 0;
}

void Achievements_EndBatch()
{
    g_batch = 0;
    if (g_batchCount == 0)
        return;
    wchar_t text[64];
    swprintf_s(text, L"%i from your save", g_batchCount);
    g_waiting.push_back({ L"Achievements unlocked", text });
}

// ---------------------------------------------------------------------------
// The list

enum { LIST_ROWS = 12, LIST_PAGES = (ACH_COUNT + LIST_ROWS - 1) / LIST_ROWS };

static int      g_listOpen = 0;
static int      g_listPage = 0;
static void*    g_listKeys = nullptr;
static void*    g_listButtons[PAD_COUNT] = {};
static void*    g_listPovs[PAD_COUNT] = {};
static TextLine g_listTitle, g_listHelp, g_listNames[LIST_ROWS], g_listTexts[LIST_ROWS];

bool AchievementList_IsOpen()
{
    return g_listOpen != 0;
}

static void OnListClose(KeyState* key, void*)
{
    if (key->state != KEYSTATE_PRESSED)
        return;
    g_listOpen = 0;
    for (int i = 0; i < PAD_COUNT; ++i)
        g_pads[i].RestoreCallbacks(&g_listButtons[i], &g_listPovs[i]);
    if (g_keyboard)
        g_keyboard->RestoreCallbacks(&g_listKeys);
}

static void OnListNext(KeyState* key, void*)
{
    if (key->state == KEYSTATE_PRESSED)
        g_listPage = (g_listPage + 1) % LIST_PAGES;
}

static void OnListPrevious(KeyState* key, void*)
{
    if (key->state == KEYSTATE_PRESSED)
        g_listPage = (g_listPage + LIST_PAGES - 1) % LIST_PAGES;
}

void AchievementList_Open()
{
    if (g_listOpen != 0)
        return;
    g_listOpen = 1;
    g_listPage = 0;
    for (int i = 0; i < PAD_COUNT; ++i) {
        g_pads[i].SaveCallbacks(&g_listButtons[i], &g_listPovs[i]);
        g_pads[i].SetButtonCallback(PADBUTTON_B, OnListClose, nullptr);
        g_pads[i].SetPovCallback(PADPOV_DOWN, OnListNext, nullptr);
        g_pads[i].SetPovCallback(PADPOV_RIGHT, OnListNext, nullptr);
        g_pads[i].SetPovCallback(PADPOV_UP, OnListPrevious, nullptr);
        g_pads[i].SetPovCallback(PADPOV_LEFT, OnListPrevious, nullptr);
    }
    if (g_keyboard) {
        g_keyboard->SaveCallbacks(&g_listKeys);
        g_keyboard->SetCallback(0x23, OnListClose, nullptr);      // escape
        g_keyboard->SetCallback(0x1f, OnListNext, nullptr);       // down
        g_keyboard->SetCallback(0x6d, OnListNext, nullptr);       // right
        g_keyboard->SetCallback(0x7f, OnListPrevious, nullptr);   // up
        g_keyboard->SetCallback(0x41, OnListPrevious, nullptr);   // left
    }
}

static bool IsSonyPad(int kind)
{
    return kind == Platform::PAD_KIND_DUALSHOCK4 || kind == Platform::PAD_KIND_DUALSENSE;
}

// The key or button that closes the list.
static const wchar_t* BackKeyName()
{
    const int pad = Input_PromptPad();
    if (pad < 0)
        return L"Esc";
    if (IsSonyPad(pad))
        return g_padAcceptWithO == 1 ? L"X" : L"O";
    return L"B";
}

static void RenderList()
{
    const float dark[4] = { 0.03f, 0.03f, 0.03f, 1.0f };
    DrawBox(0.0f, 0.0f, 1.0f, 1.0f, dark);
    int unlocked = 0;
    for (const AchievementInfo& info : kAchievements)
        unlocked += Platform::Achievement_IsUnlocked(info.name) ? 1 : 0;
    wchar_t text[96];
    swprintf_s(text, L"Achievements  %i / %i", unlocked, (int)ACH_COUNT);
    g_listTitle.Draw(text, -0.92f, 0.86f, 0.035f, 1, kWhite);
    for (int row = 0; row < LIST_ROWS; ++row) {
        int id = g_listPage * LIST_ROWS + row;
        if (id >= ACH_COUNT)
            break;
        const AchievementInfo& info = kAchievements[id];
        bool got = Platform::Achievement_IsUnlocked(info.name);
        float y = 0.7f - 0.125f * (float)row;
        g_listNames[row].Draw(info.title, -0.92f, y, 0.022f, 1, got ? kGold : kGrey);
        g_listTexts[row].Draw(info.text, -0.18f, y, 0.017f, 1, got ? kWhite : kGrey);
    }
    swprintf_s(text, L"Up / Down: page %i of %i     %ls: back", g_listPage + 1, (int)LIST_PAGES, BackKeyName());
    g_listHelp.Draw(text, -0.92f, -0.9f, 0.018f, 1, kWhite);
}

void AchievementList_DrawHint()
{
    static TextLine s_hint;
    const int pad = Input_PromptPad();
    s_hint.Draw(pad < 0 ? L"W: Achievements" : IsSonyPad(pad) ? L"Triangle: Achievements" : L"Y: Achievements", 0.0f, -0.9f, 0.025f, 0, kWhite);
}

} // namespace SMB_1
