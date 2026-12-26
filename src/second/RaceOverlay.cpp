// The two-player race's own part of the screen (see RaceOverlay.h). On the
// Switch it is in the first player's HUD (0x710001163c), as it is here: this
// file is not compiled for the second player.
#include "second/RaceOverlay.h"
#include "second/RaceLink.h"

#include "engine/Animation.h"
#include "engine/Audio.h"
#include "engine/Camera.h"
#include "engine/Engine.h"
#include "engine/FontEmitter.h"
#include "engine/GameLocalizedText.h"
#include "engine/Graphics.h"
#include "engine/VertexBuffer.h"

#include <wchar.h>

namespace SMB_1 {

// The picture is 960 x 540 with the middle at 0, 0.
static const float kHalfWidth = 480.0f, kHalfHeight = 270.0f;

enum { ALIGN_CENTRE = 0, ALIGN_LEFT = 1, ALIGN_RIGHT = 2 };

static const float kWhite[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
static const float kBlack[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
static const float kLineColour[4] = { 0.502f, 0.502f, 0.502f, 1.0f };

// The two lines to the goal, the first player's above.
static const float kLineX = 300.0f;
static const float kLineY[2] = { 260.0f, 235.0f };

static const float kTextScale = 0.65f;

// One line or two of text; it is laid out again only when it changes.
struct RaceText
{
    void Draw(const wchar_t* text, float x, float y, float scale, int alignment, const float* colour)
    {
        if (!m_emitter)
            m_emitter = new FontEmitter(nullptr, g_font);
        if (m_emitter->m_alignment != alignment || wcscmp(m_emitter->Text(), text) != 0) {
            m_emitter->m_alignment = alignment;
            m_emitter->SetText(text);
        }
        for (int i = 0; i < 4; ++i)
            m_emitter->m_color[i] = colour[i];
        m_emitter->m_position[0] = x;
        m_emitter->m_position[1] = y;
        m_emitter->m_scale[0] = m_emitter->m_scale[1] = scale;
        m_emitter->Render();
    }

    FontEmitter* m_emitter = nullptr;
};

static void DrawLine(float y)
{
    g_graphics->DisableFog();
    g_graphics->ClearTexGens();
    g_graphics->ClearPixelStages();
    const float scale[2] = { kLineX, 0.5f };
    const float position[2] = { 0.0f, y };
    g_graphics->EditMatrix(0).SetScaleRotateTranslate(scale, nullptr, position);
    g_graphics->SetPixelStage(SRC_CONSTANT1, 0, SRC_NONE, 0, OP_NONE, OUT_CHANNEL1);
    g_graphics->SetPixelConstant(0, kLineColour);
    g_graphics->SetRenderState(RS_CULLMODE, 0);
    g_graphics->Draw(g_fullscreenQuad, nullptr);
}

// Meat Boy on player `player`'s line.
static void DrawRacer(int player)
{
    static FlashLibraryInstance* icon = nullptr;
    if (!icon) {
        FlashLibrary* library = new FlashLibrary(PlatformPath("/Animations/meatboyanim.am").c_str());
        library->m_ignorePause = 1;
        icon = library->FindMovieClip("idle1");
    }
    if (!icon || icon->m_entry == -1)
        return;
    const Racer& racer = g_raceLink.racers[player];
    icon->m_scale[0] = -1.0f;   // looking to the right
    icon->m_scale[1] = 1.0f;
    icon->m_position[0] =
        racer.count > 0 ? (float)racer.current * kLineX * 2.0f / (float)racer.count - kLineX : -kLineX;
    icon->m_position[1] = kLineY[player];
    icon->Render();
}

// "3", "2", "1", "Go", larger and larger and shaking more and more.
static void DrawCountdown(float clock)
{
    static RaceText big;
    if (clock < -3.0f || clock >= 1.0f)
        return;
    wchar_t text[32];
    float grown = 1.0f, shake = 5.0f;
    if (clock >= 0.0f) {
        swprintf(text, 32, L"%ls", LocalizedText_Get(0x147));   // "Go"
    } else {
        swprintf(text, 32, L"%d", (int)((float)-(int)clock + 1.0f));
        grown = (clock + 3.0f) / 3.0f;
        shake = clock + 5.0f;
    }
    const float x = (float)RandomInt(-1000, 1000) / 1000.0f * grown * shake;
    const float y = (float)RandomInt(-1000, 1000) / 1000.0f * grown * shake;
    const float scale = grown + 2.0f;
    static const float kEdge[4][2] = { { 5.0f, 0.0f }, { 0.0f, 5.0f }, { -5.0f, 0.0f }, { 0.0f, -5.0f } };
    for (const float* edge : kEdge)
        big.Draw(text, x + edge[0], y + edge[1], scale, ALIGN_CENTRE, kBlack);
    big.Draw(text, x, y, scale, ALIGN_CENTRE, kWhite);
}

void RaceOverlay_Render()
{
    // The whole screen is not squeezed.
    const int aspectMode = g_aspectMode;
    g_aspectMode = 0;
    AudioFixedVolumeScope fixedVolume;
    g_graphics->SetRenderState(RS_ZWRITEENABLE, 0);
    g_graphics->SetRenderState(RS_ZFUNC, 7);
    g_graphics->SetRenderState(RS_ALPHATESTENABLE, 0);
    g_graphics->SetRenderState(RS_ALPHABLENDENABLE, 1);
    g_graphics->SetRenderState(RS_SRCBLEND, 4);
    g_graphics->SetRenderState(RS_DESTBLEND, 5);
    Camera& camera = GameCamera();
    camera.SetOrtho(kHalfHeight, -kHalfHeight, -kHalfWidth, kHalfWidth, -1.0f, 1.0f);
    camera.Apply(2);

    static RaceText clockText, goalText, racerText[2];
    const float clock = g_raceLink.clock;
    DrawCountdown(clock);

    wchar_t text[128];
    const int seconds = clock > 0.0f ? (int)clock : 0;
    swprintf(text, 128, L"%02d:%02d", seconds / 60, seconds % 60);
    clockText.Draw(text, 0.0f, -240.0f, 0.8f, ALIGN_CENTRE, kWhite);

    for (int i = 0; i < 2; ++i) {
        const Racer& racer = g_raceLink.racers[i];
        swprintf(text, 128, L"%ls: %i-%i%ls\n%ls: %i", LocalizedText_Get(0x144), racer.chapter, racer.number,
                 racer.dark ? L"x" : L"", LocalizedText_Get(0x17), racer.bandages);   // "Levels", "Bandages"
        racerText[i].Draw(text, i == 0 ? -470.0f : 470.0f, -230.0f, kTextScale, i == 0 ? ALIGN_LEFT : ALIGN_RIGHT,
                          kWhite);
    }

    goalText.Draw(LocalizedText_Get(0x14a), 310.0f, 250.0f, kTextScale, ALIGN_LEFT, kWhite);
    for (float y : kLineY)
        DrawLine(y);
    for (int i = 0; i < 2; ++i)
        DrawRacer(i);
    g_aspectMode = aspectMode;
}

} // namespace SMB_1
