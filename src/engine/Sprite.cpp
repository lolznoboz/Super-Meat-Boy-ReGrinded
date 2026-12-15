// Src\Sprite.cpp
#include "Sprite.h"
#include "Graphics.h"
#include "Texture.h"
#include "VertexBuffer.h"

namespace SMB_1 {

// 0x0051bb40
Sprite::Sprite(Texture* texture)
    : m_texture(texture)
{
    m_matrix.SetIdentity();
    m_flags &= 0xf8;
    m_sampler = 0;
}

Sprite::~Sprite()
{
    delete m_texture;
}

// 0x0051b620
const Matrix44& Sprite::Transform()
{
    if (m_dirty == 1) {
        m_matrix.SetScaleRotateTranslate(m_scale, &m_rotation, m_position);   // 0x00452280
        m_dirty = 0;
    }
    return m_matrix;
}

// 0x0051bd50
void Sprite::Render()
{
    g_graphics->SetMatrix(0, &Transform());
    if (m_flags & SPRITE_FULLSCREEN) {
        g_graphics->EditMatrix(3).SetOrtho(1.0f, -1.0f, -1.0f, 1.0f, -1.0f, 1.0f);
        g_graphics->SetMatrixMode(0);
    }
    if ((m_flags & SPRITE_KEEP_TEXGENS) == 0)
        g_graphics->ClearTexGens();
    m_sampler = (uint8_t)g_graphics->SetTexture(0xff, m_texture);
    g_graphics->SetRenderState(RS_CULLMODE, 0);
    if ((m_flags & SPRITE_KEEP_STAGES) == 0) {
        g_graphics->ClearPixelStages();
        g_graphics->SetPixelStage(SourceTexture(m_sampler), 1, SRC_NONE, 0, OP_NONE, OUT_CHANNEL1);
    }
    g_graphics->Draw(g_fullscreenQuad, nullptr);
    if ((m_flags & SPRITE_KEEP_STAGES) == 0)
        g_graphics->ClearPixelStages();
    if ((m_flags & SPRITE_KEEP_TEXGENS) == 0)
        g_graphics->ClearTexGens();
}

// 0x0051be80
void Sprite::DrawBound()
{
    g_graphics->SetMatrix(0, &Transform());
    if (m_flags & SPRITE_FULLSCREEN) {
        g_graphics->EditMatrix(3).SetOrtho(1.0f, -1.0f, -1.0f, 1.0f, -1.0f, 1.0f);
        g_graphics->SetMatrixMode(0);
    }
    if ((m_flags & SPRITE_KEEP_TEXGENS) == 0)
        g_graphics->ClearTexGens();
    if ((m_flags & SPRITE_KEEP_STAGES) == 0) {
        g_graphics->ClearPixelStages();
        g_graphics->SetPixelStage(SourceTexture(m_sampler), 1, SRC_NONE, 0, OP_NONE, OUT_CHANNEL1);
    }
    g_graphics->Draw(g_fullscreenQuad, nullptr);
    if ((m_flags & SPRITE_KEEP_STAGES) == 0)
        g_graphics->ClearPixelStages();
    if ((m_flags & SPRITE_KEEP_TEXGENS) == 0)
        g_graphics->ClearTexGens();
}

// 0x0051bf90
void Sprite::Bind()
{
    m_sampler = (uint8_t)g_graphics->SetTexture(0xff, m_texture);
    if ((m_flags & SPRITE_KEEP_STAGES) == 0) {
        g_graphics->ClearPixelStages();
        g_graphics->SetPixelStage(SourceTexture(m_sampler), 1, SRC_NONE, 0, OP_NONE, OUT_CHANNEL1);
    }
}

} // namespace SMB_1
