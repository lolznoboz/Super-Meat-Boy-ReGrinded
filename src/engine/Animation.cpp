// Src\Animation.cpp (library loading, lookups, playback, drawing and the
// timeline's sounds)
#include "Animation.h"
#include <stdarg.h>
#include "Audio.h"
#include "Bounds.h"
#include "Engine.h"
#include "FontEmitter.h"
#include "Graphics.h"
#include "VertexBuffer.h"
#include "Loader.h"
#include "Log.h"
#include "Texture.h"
#include "TexturePackage.h"
#include "UITextField.h"
#include "Win32/File.h"
#include "game/RaceMode.h"

#include "platform/PlatformThread.h"
#include "platform/PlatformTime.h"
#include <assert.h>
#include <stdio.h>
#include <math.h>
#include <string.h>

namespace SMB_1 {

static const uint32_t kMagic001F = 0x46313030;   // "001F"
static const uint32_t kMagic101F = 0x46313031;   // "101F"

// ---------------------------------------------------------------------------
// Entries

FlashMovieClip::~FlashMovieClip()
{
    for (int i = 0; i < m_numLayers; ++i) {
        FlashLayer& layer = m_layers[i];
        for (int k = 0; k < layer.numKeys; ++k)
            delete[] layer.keys[k].elements;
        delete[] layer.keys;
    }
    delete[] m_layers;
}

// 0x004fed40 (the "_l_ftex" case is the same code inlined in the loader)
FlashTextField::FlashTextField(int alignment)
{
    m_type = FLASH_TEXTFIELD;
    m_emitter = new FontEmitter(nullptr, g_font);   // 0x004f4a50
    m_emitter->m_alignment = alignment;
}

FlashTextField::~FlashTextField()
{
    delete m_emitter;
}

// 0x004feab0. The original multiplies the step by m_speed before setting
// it (reading an uninitialised field); the speed it means is 1.
FlashLibraryInstance::FlashLibraryInstance()
{
    m_lastStep = g_engine ? g_engine->TimeStep() : 0.0;
}

// 0x00501800 (the inlined constructor)
FlashLibraryInstance::FlashLibraryInstance(FlashLibrary* library, int entry)
    : FlashLibraryInstance()
{
    m_entry = entry;
    m_library = library;
}

// ---------------------------------------------------------------------------
// Drawing

// Set by the resolution code, which is not rebuilt yet.
int   g_aspectMode = 0;
float g_aspectExtra = 0.5f;

// 0x00503a90: the scale of a placement, stretched for the aspect mode if
// it asks to be (flip 1 grows, flip 2 shrinks).
static void AspectScale(float out[2], uint8_t flip, const float scale[2])
{
    out[0] = scale[0];
    out[1] = scale[1];
    if (flip == 1) {
        if (g_aspectMode == 1)
            out[1] = (g_aspectExtra + 1.0f) * out[1];
        else if (g_aspectMode == 2)
            out[0] = (g_aspectExtra + 1.0f) * out[0];
    } else if (flip == 2) {
        if (g_aspectMode == 1)
            out[0] = out[0] / (g_aspectExtra + 1.0f);
        else if (g_aspectMode == 2)
            out[1] = out[1] / (g_aspectExtra + 1.0f);
    }
}

int g_flashPaused = 0;   // DAT_0070c038
const float* g_soundPosition = nullptr;   // DAT_0070c040

// 0x004ff4f0 (also 0x0049cd40's inlined copy)
FlashLibraryInstance::~FlashLibraryInstance()
{
    // TODO: 0x00503040 and 0x00502f70 (the clip events naming it).
    if (g_audio)
        g_audio->StopAtPosition(m_position);   // 0x004fc590
}

// The pause check at the start of 0x00503240 and 0x00503d10: a playing
// instance is held while the game is paused, unless its library ignores
// the pause, and plays on once it is not.
static void HoldForPause(FlashLibraryInstance& inst)
{
    if (inst.m_library->m_ignorePause == 0 && g_flashPaused == 1 && inst.m_playState != 0)
        inst.m_playState = 2;
    if (inst.m_playState == 2 && g_flashPaused == 0)
        inst.m_playState = 1;
}

// 0x00503240
void FlashLibraryInstance::Render()
{
    if (m_entry == -1 || m_visible == 0 || m_hidden != 0 || m_colorMult[3] == 0.0f) {
        g_soundPosition = nullptr;
        return;
    }
    // The atlas may still be loading on the loader thread.
    if (m_library->LoaderGroup() != -1) {
        g_soundPosition = nullptr;
        Loader_WaitGroup(m_library->LoaderGroup(), 1);
    }
    // The timeline's sounds play here unless the caller said where.
    if (g_soundPosition == nullptr)
        g_soundPosition = m_position;
    HoldForPause(*this);
    g_graphics->SetRenderState(RS_CULLMODE, 0);

    double step = 0.0;
    float time = m_time;
    if (g_engine->Ticked())
        step = g_engine->TimeStep() * m_speed + 0.0;
    if (g_engine->Ticked() && m_playState == 1 && (double)m_time - step < (double)m_startTime)
        m_time = 0.0f;

    float scale[2];
    AspectScale(scale, m_flip, m_scale);
    Matrix44& world = g_graphics->EditMatrix(0);
    world.SetScaleSkewTranslate(scale, m_skew, nullptr);
    float x = m_position[0];
    if (scale[0] != m_scale[0])
        x += m_flipOffset;
    world.m[3] = x;
    world.m[7] = m_position[1];
    world.m[11] = m_position[2];

    m_library->Entry(m_entry)->Draw(time, m_colorOffset, m_colorMult, this);

    if (g_engine->Ticked())
        m_lastStep = step;
    if (m_playState == 1)
        m_time = (float)((double)m_time + step);
    g_soundPosition = nullptr;
}

static void Lerp2(float out[2], const float a[2], const float b[2], float t)   // 0x00462310
{
    for (int i = 0; i < 2; ++i)
        out[i] = a[i] * (1.0f - t) + b[i] * t;
}

static void Lerp4(float out[4], const float a[4], const float b[4], float t)   // 0x004622c0 / 0x004a1560
{
    for (int i = 0; i < 4; ++i)
        out[i] = a[i] * (1.0f - t) + b[i] * t;
}

// 0x00503d10
void FlashLibraryInstance::DrawElement(float time, float tween, const float* colorOffset, const float* colorMult)
{
    // The original first forces the flip of two symbols (0x24 and 0x39)
    // when DAT_0070acb0 is set; that flag belongs to the unrebuilt
    // resolution code.
    if (m_entry == -1 || m_visible == 0)
        return;
    HoldForPause(*this);
    if (m_playState == 1)
        time = time - m_startTime;
    else
        time = m_time;

    float offset[4], mult[4];
    Matrix44 pivot;
    pivot.SetIdentity();
    Matrix44& world = g_graphics->EditMatrix(0);
    if (!m_next || tween <= 0.0f) {
        pivot.m[3] = m_pivot[0];
        pivot.m[7] = m_pivot[1];
        float scale[2];
        AspectScale(scale, m_flip, m_scale);
        world.SetScaleSkewTranslate(scale, m_skew, nullptr);
        float x = m_position[0] - m_pivot[0];
        if (scale[0] != m_scale[0])
            x += m_flipOffset;
        world.m[3] = x;
        world.m[7] = m_position[1] - m_pivot[1];
        world.m[11] = m_position[2];
        for (int i = 0; i < 4; ++i) {
            offset[i] = m_colorOffset[i] + colorOffset[i];   // 0x004a5680
            mult[i] = m_colorMult[i] * colorMult[i];         // 0x004ff920
        }
    } else {
        const FlashLibraryInstance& to = *m_next;
        float pv[2], skew[2], scale[2], pos[4], toPos[4];
        Lerp2(pv, m_pivot, to.m_pivot, tween);
        pivot.m[3] = pv[0];
        pivot.m[7] = pv[1];
        Lerp2(skew, m_skew, to.m_skew, tween);
        Lerp2(scale, m_scale, to.m_scale, tween);
        world.SetScaleSkewTranslate(scale, skew, nullptr);
        // Position lerps as 4 floats (x, y, z and the unused +0x30).
        memcpy(pos, m_position, sizeof(pos));
        memcpy(toPos, to.m_position, sizeof(toPos));
        Lerp4(pos, pos, toPos, tween);
        world.m[3] = pos[0] - pv[0];
        world.m[7] = pos[1] - pv[1];
        world.m[11] = pos[2];
        float a[4], b[4];
        for (int i = 0; i < 4; ++i) {
            a[i] = m_colorOffset[i] + colorOffset[i];
            b[i] = to.m_colorOffset[i] + colorOffset[i];
        }
        Lerp4(offset, a, b, tween);
        for (int i = 0; i < 4; ++i) {
            a[i] = m_colorMult[i] * colorMult[i];
            b[i] = to.m_colorMult[i] * colorMult[i];
        }
        Lerp4(mult, a, b, tween);
    }
    // Rotate and scale about the pivot.
    Matrix44::Multiply(world, pivot, world);
    m_library->Entry(m_entry)->Draw(time, offset, mult, this);
}

// ---------------------------------------------------------------------------
// Hit tests

// 0x00502120
bool FlashLibraryInstance::HitTest(const Bounds2D& other) const
{
    if (m_entry == -1)
        return false;
    Matrix44 world;
    world.SetScaleSkewTranslate(m_scale, m_skew, nullptr);   // 0x004523d0
    world.m[3] = m_position[0];
    world.m[7] = m_position[1];
    world.m[11] = m_position[2];
    return m_library->Entry(m_entry)->HitTest(m_time, other, m_hidden, world);
}

// 0x005021e0: the element's matrix is built as for drawing, but in the
// order translate * scale * rotate * pivot.
bool FlashLibraryInstance::HitTestElement(const Bounds2D& other, float time, const Matrix44& parent,
                                          float tween) const
{
    if (m_entry == -1)
        return false;
    float pivot[2], skew[2], scale[2], pos[4];
    if (!m_next || tween <= 0.0f) {
        memcpy(pivot, m_pivot, sizeof(pivot));
        memcpy(skew, m_skew, sizeof(skew));
        memcpy(scale, m_scale, sizeof(scale));
        memcpy(pos, m_position, sizeof(pos));
    } else {
        const FlashLibraryInstance& to = *m_next;
        Lerp2(pivot, m_pivot, to.m_pivot, tween);
        Lerp2(skew, m_skew, to.m_skew, tween);
        Lerp2(scale, m_scale, to.m_scale, tween);
        float a[4], b[4];
        memcpy(a, m_position, sizeof(a));
        memcpy(b, to.m_position, sizeof(b));
        Lerp4(pos, a, b, tween);
    }
    Matrix44 pivotMatrix, rotate, local;
    pivotMatrix.SetIdentity();
    pivotMatrix.m[3] = pivot[0];
    pivotMatrix.m[7] = pivot[1];
    rotate.SetScaleSkewTranslate(nullptr, skew, nullptr);
    Matrix44::Multiply(pivotMatrix, pivotMatrix, rotate);      // rotate * pivot
    local.SetScaleSkewTranslate(scale, nullptr, nullptr);
    local.m[3] = pos[0] - pivot[0];
    local.m[7] = pos[1] - pivot[1];
    local.m[11] = pos[2];
    Matrix44::Multiply(local, pivotMatrix, local);             // local * rotate * pivot
    Matrix44::Multiply(local, local, parent);                  // parent * that
    return m_library->Entry(m_entry)->HitTest(time, other, m_hidden, local);
}

// 0x00502710 (through 0x005024f0). Unlike drawing, a one-shot clip's time
// is not clamped, and elements get the clip's own time.
bool FlashMovieClip::HitTest(float time, const Bounds2D& other, uint32_t mode, const Matrix44& world)
{
    (void)mode;
    float t = time;
    if (m_loops == 1 && m_duration <= time) {
        float cycles = time / m_duration;
        t = (cycles - floorf(cycles)) * m_duration;
    }
    for (int i = 0; i < m_numLayers; ++i) {
        FlashKey* key;
        FlashKey* next;
        FindKey(m_layers[i], (double)t, &key, &next);
        if (!key)
            continue;
        for (int e = 0; e < key->numElements; ++e) {
            const FlashElement& el = key->elements[e];
            if (el.m_hidden == 0) {
                // Without a hit shape only nested clips are looked into.
                const FlashLibraryEntry* entry = el.m_entry == -1 ? nullptr : m_library->Entry(el.m_entry);
                if (!entry || entry->m_type != FLASH_MOVIECLIP)
                    continue;
            }
            float tween = key->tween == 1 ? (t - key->startTime) / key->duration : 0.0f;
            if (el.HitTestElement(other, time, world, tween))
                return true;
        }
    }
    return false;
}

// 0x005010e0 -> 0x00501160.
void FlashMovieClip::GetBounds(float time, float* min, float* max)
{
    float t = time;
    if (m_loops == 1 && m_duration <= time) {
        float cycles = time / m_duration;
        t = (cycles - floorf(cycles)) * m_duration;
    }
    for (int i = 0; i < m_numLayers; ++i) {
        FlashKey* key;
        FlashKey* next;
        FindKey(m_layers[i], (double)t, &key, &next);
        if (!key)
            continue;
        for (int e = 0; e < key->numElements; ++e) {
            float tween = key->tween == 1 ? (t - key->startTime) / key->duration : 0.0f;
            key->elements[e].GrowBounds(t, min, max, tween);
        }
    }
}

// 0x00501100
void FlashSymbol::GetBounds(float time, float* min, float* max)
{
    (void)time;
    min[0] = -m_halfWidth;
    min[1] = -m_halfHeight;
    max[0] = m_halfWidth;
    max[1] = m_halfHeight;
}

// 0x00500b00
void FlashLibraryInstance::GrowBounds(float time, float* min, float* max, float tween) const
{
    if (m_entry == -1)
        return;
    FlashLibraryEntry* entry = m_library->Entry(m_entry);
    if (entry->m_type == FLASH_TEXTFIELD) {
        // A text field sets the box to nothing at the origin.
        min[0] = min[1] = 0.0f;
        max[0] = max[1] = 0.0f;
        return;
    }
    float scale[2] = { m_scale[0], m_scale[1] };
    if (m_next && tween > 0.0f)
        Lerp2(scale, m_scale, m_next->m_scale, tween);
    float childMin[2] = { 1e8f, 1e8f };
    float childMax[2] = { -1e8f, -1e8f };
    entry->GetBounds(time - m_startTime, childMin, childMax);

    Matrix44 pivotMatrix, local;
    pivotMatrix.SetIdentity();
    if (!m_next || tween <= 0.0f) {
        pivotMatrix.m[3] = m_pivot[0];
        pivotMatrix.m[7] = m_pivot[1];
        local.SetScaleSkewTranslate(scale, m_skew, nullptr);
        local.m[3] = m_position[0] - m_pivot[0];
        local.m[7] = m_position[1] - m_pivot[1];
        local.m[11] = m_position[2];
    } else {
        float pivot[2], skew[2], pos[4];
        Lerp2(pivot, m_pivot, m_next->m_pivot, tween);
        Lerp2(skew, m_skew, m_next->m_skew, tween);
        float a[4], b[4];
        memcpy(a, m_position, sizeof(float) * 3);
        a[3] = m_unk30;
        memcpy(b, m_next->m_position, sizeof(float) * 3);
        b[3] = m_next->m_unk30;
        Lerp4(pos, a, b, tween);
        pivotMatrix.m[3] = pivot[0];
        pivotMatrix.m[7] = pivot[1];
        local.SetScaleSkewTranslate(scale, skew, nullptr);
        local.m[3] = pos[0] - pivot[0];
        local.m[7] = pos[1] - pivot[1];
        local.m[11] = m_position[2];
    }
    Matrix44::Multiply(local, local, pivotMatrix);   // 0x00451490(local, pivot, local)

    const float corners[4][2] = {
        { childMin[0], childMin[1] }, { childMin[0], childMax[1] },
        { childMax[0], childMax[1] }, { childMax[0], childMin[1] },
    };
    for (int i = 0; i < 4; ++i) {
        float p[2];
        local.Transform2(p, corners[i], true);
        if (p[0] < min[0]) min[0] = p[0];
        if (p[1] < min[1]) min[1] = p[1];
        if (p[0] > max[0]) max[0] = p[0];
        if (p[1] > max[1]) max[1] = p[1];
    }
}

// 0x005014b0
void FlashLibraryInstance::GetExtents(float* halfWidth, float* halfHeight, float* centre) const
{
    if (m_entry == -1)
        return;
    FlashLibraryEntry* entry = m_library->Entry(m_entry);
    if (entry->m_type == FLASH_TEXTFIELD) {
        centre[0] = centre[1] = 0.0f;
        *halfWidth = 0.0f;
        *halfHeight = 0.0f;
        return;
    }
    float min[2] = { 1e8f, 1e8f };
    float max[2] = { -1e8f, -1e8f };
    entry->GetBounds(m_time, min, max);
    *halfWidth = (max[0] - min[0]) * 0.5f;
    *halfHeight = (max[1] - min[1]) * 0.5f;
    float c[2] = { *halfWidth + min[0], *halfHeight + min[1] };
    Matrix44 m;
    m.SetScaleRotateTranslate(m_scale, &m_skew[1], nullptr);
    m.Transform2(centre, c, true);
}

// 0x00502520. TODO: the debug drawing of the shape (DAT_0070c044).
bool FlashSymbol::HitTest(float time, const Bounds2D& other, uint32_t mode, const Matrix44& world)
{
    (void)time;
    // 0x00452cd0 / 0x00452ee0 / 0x00452e40: scale, position and turn of
    // the matrix.
    float sx = sqrtf(world.m[0] * world.m[0] + world.m[4] * world.m[4]);
    float sy = sqrtf(world.m[1] * world.m[1] + world.m[5] * world.m[5]);
    float centre[2] = { world.m[3], world.m[7] };
    Bounds2D shape;
    if (mode == 1) {
        float scale = sx >= sy ? sx : sy;
        float size = m_halfWidth >= m_halfHeight ? m_halfWidth : m_halfHeight;
        shape.SetCircle(centre, fabsf(size * scale));
    } else if (mode == 2) {
        float half[2] = { fabsf(m_halfWidth * sx * 0.5f), fabsf(m_halfHeight * sy * 0.5f) };
        float angle = atan2f(world.m[4], world.m[0]);
        shape.SetBox(centre, -angle, half);
    } else {
        return false;
    }
    return BoundsIntersect(shape, other);
}

// 0x00503480
void FlashMovieClip::Draw(float time, const float* colorOffset, const float* colorMult,
                          FlashLibraryInstance* placement)
{
    g_graphics->PushMatrix(0);
    DrawTimeline(time, colorOffset, colorMult, placement);
    g_graphics->PopMatrix();
}

// 0x00501600
double FlashMovieClip::FindKey(const FlashLayer& layer, double time, FlashKey** key, FlashKey** next)
{
    double end = 0.0, found = 9999999.9;
    for (int i = 0; i < layer.numKeys; ++i) {
        bool afterStart = end <= time;
        end += layer.keys[i].duration;
        found = end;
        if (afterStart && time <= end) {
            *key = &layer.keys[i];
            *next = i + 1 < layer.numKeys ? &layer.keys[i + 1] : nullptr;
            return end;
        }
    }
    *key = nullptr;
    *next = nullptr;
    return found;
}

// 0x005036b0
void FlashMovieClip::DrawTimeline(float time, const float* colorOffset, const float* colorMult,
                                  FlashLibraryInstance* placement)
{
    double t = time;
    m_playing = 1;
    if (m_loops != 1 || time < m_duration) {
        if (m_duration <= time) {
            // A one-shot clip holds its last frame.
            m_playing = 0;
            t = (double)m_duration - 1.0 / (double)m_library->Fps();
        }
    } else {
        float cycles = time / m_duration;
        t = (double)((cycles - floorf(cycles)) * m_duration);
    }
    for (int i = 0; i < m_numLayers; ++i) {
        FlashKey* key;
        FlashKey* next;
        double end = FindKey(m_layers[i], t, &key, &next);
        if (!key || !(t <= end))
            continue;
        // The key's sounds play when the playhead has entered the key
        // since the last ticked frame (on a wrap, since one step ago).
        // None while a race counts down (DAT_0070acf0 < 0).
        if (!SMB_1::Race_CountingDown() && g_engine->Ticked() && m_library->PlaysSounds() && key->sound[0] != -1 &&
            (g_flashPaused == 0 || m_library->m_ignorePause == 1)) {
            double before = m_lastTime;
            if (t < before)
                before = t - (placement ? placement->m_lastStep : 0.0);
            FlashKey* previous;
            FlashKey* unused;
            FindKey(m_layers[i], before, &previous, &unused);
            if (key != previous)
                m_library->PlayKeySound(key->sound[0], g_soundPosition);
        }
        float tween = key->tween == 1 ? (float)((t - (double)key->startTime) / (double)key->duration) : 0.0f;
        for (int e = 0; e < key->numElements; ++e)
            key->elements[e].DrawElement((float)t, tween, colorOffset, colorMult);
    }
    m_lastTime = t;
}

FlashEditableTextField::FlashEditableTextField()
    : m_textField(new UITextField)
{
    m_type = FLASH_EDITABLE_TEXTFIELD;
}

FlashEditableTextField::~FlashEditableTextField()
{
    delete m_textField;
}

// 0x00503110
void FlashEditableTextField::Draw(float time, const float* colorOffset, const float* colorMult,
                                  FlashLibraryInstance* placement)
{
    FlashMovieClip::Draw(time, colorOffset, colorMult, placement);
    float min[2] = { 1e8f, 1e8f }, max[2] = { -1e8f, -1e8f };
    GetBounds(0.0f, min, max);
    m_textField->m_halfSize[0] = (max[0] - min[0]) * 0.5f;
    m_textField->m_halfSize[1] = (max[1] - min[1]) * 0.5f;
    m_textField->Render(placement->m_position);
}

// 0x005034c0
void FlashSymbol::Draw(float time, const float* colorOffset, const float* colorMult,
                       FlashLibraryInstance* placement)
{
    (void)time;
    (void)placement;
    g_graphics->ClearPixelStages();
    if (colorMult[3] == 0.0f)
        return;
    g_graphics->PushMatrix(0);
    g_graphics->SetRenderState(RS_CULLMODE, 0);
    int slot = m_library->BindBitmap(m_bitmap);
    if (slot < 0) {   // its sheet is missing (not in the original)
        g_graphics->PopMatrix();
        return;
    }
    // texture * colorMult (c0) + colorOffset (c2)
    g_graphics->SetPixelStage(SourceTexture(slot), 1, SRC_CONSTANT1, 0, OP_MODULATE, OUT_NONE);
    g_graphics->SetPixelConstant(0, colorMult);
    g_graphics->SetPixelStage(SRC_OUTCOLOR, 0, SRC_CONSTANT3, 0, OP_ADD, OUT_RESULT);
    g_graphics->SetPixelConstant(2, colorOffset);
    g_graphics->SetSamplerState(slot, SS_MAGFILTER, 2);
    g_graphics->SetSamplerState(slot, SS_MINFILTER, 2);
    g_graphics->EditMatrix(0).SetScale(m_halfWidth, m_halfHeight);
    g_graphics->Draw(g_fullscreenQuad, nullptr);
    g_graphics->ClearPixelStages();
    g_graphics->PopMatrix();
}

// 0x005035e0
void FlashTextField::Draw(float time, const float* colorOffset, const float* colorMult,
                          FlashLibraryInstance* placement)
{
    (void)time;
    if (m_unk10 == 0)
        return;
    const float unitScale[2] = { 1.0f, 1.0f };
    const float position[2] = { placement->m_position[0], placement->m_position[1] };
    g_graphics->EditMatrix(0).SetScaleRotateTranslate(unitScale, nullptr, position);
    g_graphics->PushMatrix(0);
    // Black (DAT_006f9178) through the colour transform.
    static const float kBlack[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    for (int i = 0; i < 4; ++i)
        m_emitter->m_color[i] = kBlack[i] * colorMult[i] + colorOffset[i];
    m_emitter->SetHeight(placement->m_scale[0]);
    m_emitter->Render();
    g_graphics->PopMatrix();
}

// 0x00503b50
int FlashLibrary::BindBitmap(int bitmap)
{
    bool marker = bitmap == m_dotSymbol || bitmap == m_dot1Symbol;
    int slot = m_atlas->Bind(0xff, bitmap, marker);
    if (slot < 0)
        return slot;
    g_graphics->SetSamplerState(slot, SS_MINFILTER, 2);
    g_graphics->SetSamplerState(slot, SS_MAGFILTER, 2);
    return slot;
}

// ---------------------------------------------------------------------------
// Loading

// 0x004fd200
FlashLibrary::FlashLibrary(const char* path)
    : m_path(path)
{
    Log_Printf(g_engineLog, "Creating Animation Library: %s", path);
    Log::Indent(g_engineLog);
    uint32_t start = Platform::Time_Ms();

    // The texture atlas loads in the background while the timelines parse.
    m_loaderGroup = Loader_NewGroup();
    m_unk6c = m_loaderGroup;
    LoaderJobDesc job = { &FlashLibrary::LoadTexturesJob, this, m_loaderGroup, 0 };
    Loader_Start(job);
    // TODO: registers StartTextureLoad / ReleaseTextures as device-created
    // and device-released callbacks (0x004f3570 / 0x004f3610).

    FileDesc desc;
    desc.path = path;
    File file(desc);

    // Header. Files without a magic start straight with the sizes word.
    uint32_t magic = 0, sizes = 0;
    file.ReadValue(magic);
    if (magic == kMagic001F || magic == kMagic101F) {
        file.ReadValue(sizes);
    } else {
        sizes = magic;
        magic = 0;
    }
    file.ReadValue(m_fps);
    uint32_t textCount = 0;
    if (magic == kMagic101F)
        file.ReadValue(textCount);
    m_numTextFields = (int)textCount;
    m_numClips = (int)(sizes >> 16);
    int namesSize = (int16_t)(sizes & 0xffff);

    m_names = new char[namesSize];
    m_namePtrs = new const char*[m_numClips + m_numTextFields];
    file.Read(m_names, namesSize);

    // One entry per clip name. Names containing "textfield" are editable
    // text fields (UI forms); everything else is a movie clip.
    int pos = 0;
    for (int i = 0; i < m_numClips; ++i) {
        const char* name = m_names + pos;
        FlashLibraryEntry* entry;
        if (strstr(name, "textfield"))
            entry = new FlashEditableTextField;
        else
            entry = new FlashMovieClip;
        entry->m_library = this;
        m_entries.push_back(entry);
        m_namePtrs[i] = name;
        pos += (int)strlen(name) + 1;
    }

    // Then the "*_ftex" text fields; the suffix picks the alignment.
    for (int i = 0; i < m_numTextFields; ++i) {
        const char* name = m_names + pos;
        m_namePtrs[m_numClips + i] = name;
        int alignment = 0;
        if (strstr(name, "_l_ftex"))
            alignment = 1;
        else if (strstr(name, "_r_ftex"))
            alignment = 2;
        FlashTextField* field = new FlashTextField(alignment);
        field->m_library = this;
        m_entries.push_back(field);
        pos += (int)strlen(name) + 1;
    }

    // Timelines.
    for (int c = 0; c < m_numClips; ++c) {
        uint32_t flags = 0;
        float width = 0, height = 0;
        file.ReadValue(flags);
        file.ReadValue(width);
        file.ReadValue(height);

        FlashMovieClip* clip = (FlashMovieClip*)m_entries[c];
        clip->m_loops = flags & 1;
        clip->m_numLayers = (int)(flags >> 1);
        clip->m_width = width;
        clip->m_height = height;
        clip->m_layers = new FlashLayer[clip->m_numLayers];
        for (int l = 0; l < clip->m_numLayers; ++l) {
            uint32_t numKeys = 0;
            file.ReadValue(numKeys);
            clip->m_layers[l].numKeys = (int)numKeys;
            clip->m_layers[l].keys = new FlashKey[numKeys];
        }

        float longest = 0;
        for (int l = 0; l < clip->m_numLayers; ++l) {
            FlashLayer& layer = clip->m_layers[l];
            float time = 0;
            for (int k = 0; k < layer.numKeys; ++k) {
                FlashKey& key = layer.keys[k];
                uint32_t tween = 0, count = 0;
                float duration = 0;
                int32_t sound0 = -1, sound1 = -1, sound2 = -1;
                file.ReadValue(tween);
                file.ReadValue(count);
                file.ReadValue(duration);
                if (magic != 0) {
                    file.ReadValue(sound0);
                    file.ReadValue(sound1);
                    file.ReadValue(sound2);
                }
                key.duration = duration;
                key.numElements = (int)count;
                key.tween = tween;
                key.sound[0] = sound0;
                key.sound[1] = sound1;
                key.sound[2] = sound2;
                key.startTime = time;
                time += duration;

                key.elements = new FlashElement[count];
                for (uint32_t e = 0; e < count; ++e) {
                    FlashElement& el = key.elements[e];
                    file.ReadValue(el.m_entry);
                    file.ReadValue(el.m_position[0]);
                    file.ReadValue(el.m_position[1]);
                    file.ReadValue(el.m_scale[0]);
                    file.ReadValue(el.m_scale[1]);
                    file.ReadValue(el.m_skew[0]);
                    file.ReadValue(el.m_skew[1]);
                    file.ReadValue(el.m_pivot[0]);
                    file.ReadValue(el.m_pivot[1]);
                    // Colour transform: {offset, percent} per channel, read
                    // as unsigned 16-bit (movzx), so negative values in the
                    // file come out large. Kept as the original does it.
                    uint16_t offset[4], percent[4];
                    for (int ch = 0; ch < 4; ++ch) {
                        file.ReadValue(offset[ch]);
                        file.ReadValue(percent[ch]);
                    }
                    for (int ch = 0; ch < 4; ++ch) {
                        el.m_colorOffset[ch] = (float)offset[ch] / 255.0f;
                        el.m_colorMult[ch] = (float)percent[ch] / 100.0f;
                    }
                    file.ReadValue(el.m_hidden);
                    el.m_library = this;
                }
            }
            if (longest < time)
                longest = time;

            // Link each element to the element with the same symbol in the
            // next key, and record where its tween chain started.
            float keyStart = 0;
            for (int k = 0; k < layer.numKeys; ++k) {
                FlashKey& key = layer.keys[k];
                for (int e = 0; e < key.numElements; ++e) {
                    FlashElement& el = key.elements[e];
                    if (k + 1 < layer.numKeys) {
                        FlashKey& nextKey = layer.keys[k + 1];
                        FlashElement* match = nullptr;
                        for (int n = 0; n < nextKey.numElements; ++n) {
                            if (nextKey.elements[n].m_entry == el.m_entry) {
                                match = &nextKey.elements[n];
                                break;
                            }
                        }
                        el.m_next = match;
                        if (match)
                            match->m_prev = &el;
                    }
                    el.m_startTime = el.m_prev ? el.m_prev->m_startTime : keyStart;
                }
                keyStart += key.duration;
            }
        }
        clip->m_duration = longest;
    }

    // Symbol table: only bitmaps (even ids) become entries.
    uint32_t numSymbols = 0;
    file.ReadValue(numSymbols);
    for (uint32_t i = 0; i < numSymbols; ++i) {
        int32_t id = 0;
        float size[2] = {};
        file.ReadValue(id);
        file.ReadValue(size[0]);
        file.ReadValue(size[1]);
        if ((id & 1) == 0) {
            FlashSymbol* symbol = new FlashSymbol;
            symbol->m_library = this;
            symbol->m_bitmap = (id >> 1) - m_numClips;
            symbol->m_halfWidth = size[0];
            symbol->m_halfHeight = size[1];
            m_entries.push_back(symbol);
        }
    }

    // Sounds (versioned files only). A name ending in '0' is the first of
    // a numbered set: name0, name1, ... while the files exist.
    if (magic != 0) {
        uint32_t numSounds = 0;
        file.ReadValue(numSounds);
        m_sounds.assign(numSounds, std::vector<AudioCue*>());   // 0x00502050
        m_currentCueSet = -1;
        uint32_t next = file.Position();
        for (uint32_t i = 0; i < numSounds; ++i) {
            char name[0x100] = {};
            file.Read(name, sizeof(name));
            name[sizeof(name) - 1] = '\0';
            int length = (int)strlen(name);
            int last = length - 1 < 0 ? 0 : length - 1;
            ++m_currentCueSet;
            if (name[last] == '0') {
                char base[0x100];
                memcpy(base, name, length + 1);
                base[last] = '\0';
                char numbered[0x100];
                int n = 0;
                sprintf(numbered, "%s%i", base, n);
                while (LoadSound(numbered))
                    sprintf(numbered, "%s%i", base, ++n);
            } else {
                LoadSound(name);
            }
            next += length + 1;
            file.Seek(next);
        }
    }

    m_dotSymbol = FindMarkerSymbol("dot");
    m_dot1Symbol = FindMarkerSymbol("dot1");
    Loader_WaitGroup(m_loaderGroup, 0);

    uint32_t ms = Platform::Time_Ms() - start;
    Log::Unindent(g_engineLog);
    Log_Printf(g_engineLog, "Animation Library: %s Loaded Successfully in %i milliseconds", path, (int)ms);
}

#if defined(SMB_ARCHIVES_ON_DISK)
namespace {

struct LibraryAhead
{
    std::string             path;
    FlashLibrary*           library = nullptr;
    Platform::ThreadHandle* thread = nullptr;
    std::atomic<int>        done{ 0 };
};
std::vector<LibraryAhead*> g_ahead;   // only the game's own thread looks here

void LoadAheadThread(void* param)
{
    LibraryAhead* ahead = static_cast<LibraryAhead*>(param);
    FlashLibrary* library = new FlashLibrary(ahead->path.c_str());
    const int group = library->LoaderGroup();
    if (group != -1)
        Loader_WaitGroup(group, 1);
    ahead->library = library;
    ahead->done = 1;
}

FlashLibrary* TakeAhead(size_t index)
{
    LibraryAhead* ahead = g_ahead[index];
    Platform::Thread_Wait(ahead->thread);
    Platform::Thread_Release(ahead->thread);
    FlashLibrary* library = ahead->library;
    delete ahead;
    g_ahead.erase(g_ahead.begin() + index);
    return library;
}

} // namespace

void FlashLibrary_LoadAhead(const char* path)
{
    bool there = false;
    for (size_t i = 0; i < g_ahead.size();) {
        if (g_ahead[i]->path == path) {
            there = true;
            ++i;
        } else if (g_ahead[i]->done) {
            delete TakeAhead(i);   // it turned out not to be needed
        } else {
            ++i;
        }
    }
    if (there)
        return;
    LibraryAhead* ahead = new LibraryAhead;
    ahead->path = path;
    ahead->thread = Platform::Thread_Start(LoadAheadThread, ahead, Platform::THREAD_LOWEST);
    if (ahead->thread)
        g_ahead.push_back(ahead);
    else
        delete ahead;
}

FlashLibrary* FlashLibrary_Open(const char* path)
{
    for (size_t i = 0; i < g_ahead.size(); ++i)
        if (g_ahead[i]->path == path)
            return TakeAhead(i);
    return new FlashLibrary(path);
}
#else
void FlashLibrary_LoadAhead(const char*) {}
FlashLibrary* FlashLibrary_Open(const char* path) { return new FlashLibrary(path); }
#endif

// 0x004ff110
FlashLibrary::~FlashLibrary()
{
    Log_Printf(g_engineLog, "Destroying Library: %s", m_path.c_str());
    Log::Indent(g_engineLog);
    Loader_WaitGroup(m_loaderGroup, 1);   // 0x00510ff0
#if defined(SMB_PLATFORM_PS3)
    Log_Printf(g_engineLog, "Pictures");   // says where a console stopped
#endif
    delete m_atlas;
    m_atlas = nullptr;
#if defined(SMB_PLATFORM_PS3)
    Log_Printf(g_engineLog, "Clips");
#endif
    for (FlashLibraryEntry* e : m_entries)
        delete e;
    delete[] m_namePtrs;
    delete[] m_names;
#if defined(SMB_PLATFORM_PS3)
    Log_Printf(g_engineLog, "Sounds");
#endif
    // 0x004ff5c0: the sound sets, and the sounds still playing from them.
    if (g_audio)
        g_audio->StopOwner(this);   // 0x004fc420
    for (std::vector<AudioCue*>& set : m_sounds)
        for (AudioCue* cue : set)
            delete cue;   // 0x004fa200
    m_sounds.clear();
    Log::Unindent(g_engineLog);
    Log_Printf(g_engineLog, "Finished Destroying Library: %s", m_path.c_str());
}

// 0x00501760
FlashLibraryInstance* FlashLibrary::CreateInstance(int index)
{
    if (index > m_numClips)
        return nullptr;
    FlashLibraryInstance* inst = new FlashLibraryInstance();
    inst->m_entry = index;
    inst->m_library = this;
    return inst;
}

// 0x00501280
int FlashLibrary::FindClipIndex(const char* name) const
{
    for (int i = 0; i < m_numClips; ++i)
        if (strcmp(name, m_namePtrs[i]) == 0)
            return i;
    return -1;
}

// 0x00503cd0
void FlashLibrary::SetText(const char* name, const char* format, ...)
{
    FlashTextField* field = FindTextField(name);
    if (!field || !format)
        return;
    char buffer[0x400];   // DAT_00711380
    va_list ap;
    va_start(ap, format);
    _vsnprintf(buffer, sizeof(buffer), format, ap);
    va_end(ap);
    buffer[sizeof(buffer) - 1] = '\0';
    field->SetTextA("%s", buffer);
}

// 0x00503c90
void FlashTextField::SetText(const wchar_t* format, ...)
{
    if (!format) {
        m_emitter->SetText(nullptr);
        return;
    }
    wchar_t buffer[0x400];   // DAT_00711384
    va_list ap;
    va_start(ap, format);
    _vsnwprintf(buffer, 0x400, format, ap);
    va_end(ap);
    buffer[0x3ff] = L'\0';
    m_emitter->SetText(buffer);
}

// 0x00503c40
void FlashTextField::SetTextA(const char* format, ...)
{
    if (!format) {
        m_emitter->SetText(nullptr);
        return;
    }
    char narrow[0x400];   // DAT_00711380
    va_list ap;
    va_start(ap, format);
    _vsnprintf(narrow, sizeof(narrow), format, ap);
    va_end(ap);
    narrow[sizeof(narrow) - 1] = '\0';
    wchar_t wide[0x400];   // 0x0044bc70 widens byte by byte
    size_t i = 0;
    for (; narrow[i] && i < 0x3ff; ++i)
        wide[i] = (unsigned char)narrow[i];
    wide[i] = L'\0';
    m_emitter->SetText(wide);
}

// 0x005009f0
FlashElement* FlashMovieClip::FindElement(int entryIndex, int skip) const
{
    int found = 0;
    for (int l = 0; l < m_numLayers; ++l) {
        const FlashLayer& layer = m_layers[l];
        for (int k = 0; k < layer.numKeys; ++k) {
            const FlashKey& key = layer.keys[k];
            for (int e = 0; e < key.numElements; ++e) {
                if (key.elements[e].m_entry != entryIndex)
                    continue;
                if (found == skip)
                    return &key.elements[e];
                ++found;
            }
        }
    }
    return nullptr;
}

// 0x005028e0
bool FlashLibraryInstance::IsPlaying() const
{
    if (m_entry == -1)
        return false;
    FlashLibraryEntry* entry = m_library->Entry(m_entry);
    int loops = 0;
    float duration = 0.0f;
    if (entry->m_type == FLASH_MOVIECLIP) {
        loops = ((FlashMovieClip*)entry)->m_loops;
        duration = ((FlashMovieClip*)entry)->m_duration;
    }
    return m_time <= duration || loops != 0;
}

// 0x00503900
void FlashLibraryInstance::Restart()
{
    m_time = 0.0f;
    m_lastStep = (g_engine ? g_engine->TimeStep() : 0.0) * m_speed;
}

// 0x00501da0
void FlashLibraryInstance::SetFrame(int frame)
{
    float fps = m_library->Fps();
    m_playState = 0;
    if (frame < 0)
        frame = 0;
    m_time = (1.0f / fps) * (float)frame - 0.0001f;
    m_lastStep = (g_engine ? g_engine->TimeStep() : 0.0) * m_speed;
}

// 0x00501d30
void FlashLibraryInstance::PlayFrom(int frame)
{
    float fps = m_library->Fps();
    m_playState = 1;
    if (frame < 0)
        frame = 0;
    m_time = (1.0f / fps) * (float)frame;
    m_lastStep = (g_engine ? g_engine->TimeStep() : 0.0) * m_speed;
}

// 0x00502af0. The original picks twice: once to see that the set's cue
// is there, once to play.
SoundInstance* FlashLibrary::PlayKeySound(int set, const float* position)
{
    if (set < 0 || set >= (int)m_sounds.size())
        return nullptr;
    std::vector<AudioCue*>& cues = m_sounds[set];
    if (cues.empty())
        return nullptr;
    if (!cues[RandomInt(0, (int)cues.size() - 1)])   // 0x00452f00
        return nullptr;
    AudioCue* cue = cues[RandomInt(0, (int)cues.size() - 1)];
    if (!cue)
        return nullptr;
    SoundInstance* sound = cue->Play(1, 0, 1, nullptr);   // 0x004fbd00
    if (!sound)
        return nullptr;
    bool music = cue->IsMusic();   // 0x004fb8f0
    if (g_audio && g_audio->Attenuation() != 0 && !music && position) {
        // Heard by its distance from the listener (Audio::Update).
        sound->volume = g_soundVolume;
        sound->position = position;
        sound->fixedVolume = 0;
    } else {
        sound->SetVolume(music ? g_musicVolume : g_soundVolume);
        sound->position = kNoSoundPosition;
        sound->fixedVolume = 1;
    }
    // The original's owner is a value of the sound sets' holder (+0x80,
    // then +0x6c); the library is used here.
    sound->owner = this;
    return sound;
}

// 0x00500260
bool FlashLibrary::LoadSound(const char* name)
{
    assert(m_currentCueSet >= 0 && "Invalid cue index, be sure to call NewCueSet before loading sounds");
    std::string path = "audio/";
    if (!strstr(name, "_music"))
        path += "sfx/";
    path += name;
    path += ".wav";   // the only extension in the list at 0x006f91e8
    if (!File::Exists(path.c_str(), 0))
        return false;
    AudioCueDesc desc;
    desc.flags = strstr(name, "_music") ? (AUDIOCUE_MUSIC | AUDIOCUE_LOOP) : AUDIOCUE_SFX;
    desc.path = path.c_str();
    m_sounds[m_currentCueSet].push_back(AudioCue::Create(desc));
    return true;
}

// ---------------------------------------------------------------------------
// Texture atlas job

// 0x005005f0
void FlashLibrary::LoadTexturesJob(void* param)
{
    FlashLibrary* lib = (FlashLibrary*)param;
    const std::string& path = lib->m_path;
    size_t slash = path.rfind('/');
    size_t dot = path.rfind('.');
    std::string dir = path.substr(0, slash + 1);
    std::string base = path.substr(slash + 1, dot - slash - 1);
    std::string tpPath = dir + base + ".tp";
    std::string coordsPath = dir + base + "_coords.itx";

    TexturePackage package(tpPath.c_str());
    Texture* texture = package.CreateTexture(0);
    TextureAtlas* atlas = new TextureAtlas(texture, coordsPath.c_str());
    // The original stops at image 0.
    for (int i = 1; i < package.Count() && (uint32_t)i < atlas->SheetCount(); ++i)
        atlas->AddSheet(package.CreateTexture(i));
    lib->m_atlas = atlas;
    lib->m_loaderGroup = -1;
}

// 0x005005c0
void FlashLibrary::StartTextureLoad()
{
    LoaderJobDesc job = { &FlashLibrary::LoadTexturesJob, this, m_loaderGroup, 0 };
    Loader_Start(job);
}

// 0x00500990
void FlashLibrary::ReleaseTextures()
{
    Loader_WaitGroup(m_loaderGroup, 1);
    delete m_atlas;
    m_atlas = nullptr;
}

// ---------------------------------------------------------------------------
// Lookups

// 0x005016b0
FlashLibraryEntry* FlashLibrary::Entry(int index) const
{
    assert(index < (int)m_entries.size() && "Invalid library entry");
    return m_entries[index];
}

// 0x00501800
FlashLibraryInstance* FlashLibrary::FindMovieClip(const char* name)
{
    Log_Printf(g_engineLog, "Finding Movie Clip: %s", name);
    for (int i = 0; i < m_numClips; ++i)
        if (strcmp(name, m_namePtrs[i]) == 0)
            return new FlashLibraryInstance(this, i);
    return nullptr;
}

// 0x00501a60
FlashTextField* FlashLibrary::FindTextField(const char* name)
{
    static const char* const kSuffixes[] = { "", "_c", "_r", "_l" };   // 0x006f91d8
    for (const char* suffix : kSuffixes) {
        std::string want = std::string(name) + suffix + "_ftex";
        for (int i = 0; i < m_numTextFields; ++i)
            if (want == m_namePtrs[m_numClips + i])
                return (FlashTextField*)Entry(m_numClips + i);
    }
    return nullptr;
}

// 0x00501320
int FlashLibrary::FindMarkerSymbol(const char* name)
{
    int result = -1;
    FlashLibraryInstance* inst = FindMovieClip(name);
    if (!inst)
        return result;
    FlashLibraryEntry* entry = Entry(inst->m_entry);
    if (entry->m_type == FLASH_MOVIECLIP) {
        FlashMovieClip* clip = (FlashMovieClip*)entry;
        if (clip->m_numLayers > 0 && clip->m_layers[0].numKeys > 0 && clip->m_layers[0].keys[0].numElements > 0) {
            FlashLibraryEntry* first = Entry((int)clip->m_layers[0].keys[0].elements[0].m_entry);
            // The original reads +0x14 of whatever entry this is; for a
            // bitmap that is its atlas index.
            if (first && first->m_type == FLASH_SYMBOL)
                result = ((FlashSymbol*)first)->m_bitmap;
        }
    }
    delete inst;
    return result;
}

// ---------------------------------------------------------------------------
// Clip events. The original guards the list with a lock (DAT_0070c080).

static std::vector<ClipEvent> g_clipEvents;   // DAT_0070c074, count DAT_0070c064

// 0x004fffa0
void ClipEvents_Add(const ClipEvent& event)
{
    g_clipEvents.push_back(event);
}

// 0x005040f0
void ClipEvents_Run()
{
    for (size_t i = 0; i < g_clipEvents.size();) {
        ClipEvent event = g_clipEvents[i];
        bool due;
        if (event.timer && *event.timer >= event.time)
            due = true;
        else
            due = event.clip && !event.clip->IsPlaying();   // 0x005028e0
        if (!due) {
            ++i;
            continue;
        }
        g_clipEvents.erase(g_clipEvents.begin() + i);   // 0x00502ea0
        event.callback(event.clip, event.arg);
    }
}

// 0x00502d80
void ClipEvents_Clear()
{
    g_clipEvents.clear();
}

// 0x00503040
void ClipEvents_RemoveClip(const FlashLibraryInstance* clip)
{
    for (size_t i = 0; i < g_clipEvents.size();) {
        if (g_clipEvents[i].clip == clip)
            g_clipEvents.erase(g_clipEvents.begin() + i);
        else
            ++i;
    }
}

// 0x005013e0
float ClipLength(const FlashLibraryEntry* entry)
{
    if (entry->m_type == FLASH_MOVIECLIP)
        return ((const FlashMovieClip*)entry)->m_duration;
    return 0.0f;
}

} // namespace SMB_1
