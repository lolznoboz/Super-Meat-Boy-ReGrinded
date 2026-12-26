// Sprites (Src\Sprite.cpp): one texture drawn on the -1..1 quad
// (g_fullscreenQuad) with the sprite's own scale, rotation and position.
// 0xf0 bytes in the original: a RenderLayerObject, then a SceneObject2D at
// +0x10 that keeps the transform.
#pragma once

#include "Matrix.h"
#include "RenderLayer.h"
#include "Texture.h"

#include <stdint.h>

namespace SMB_1 {

enum SpriteFlags : uint8_t
{
    SPRITE_FULLSCREEN = 0x01,     // draw on a -1..1 orthographic camera
    SPRITE_KEEP_TEXGENS = 0x02,   // the caller set the texture-coordinate generators
    SPRITE_KEEP_STAGES = 0x04,    // the caller set the pixel stages
};

class Sprite : public RenderLayerObject
{
public:
    // 0x0051bb40: takes `texture` (the original can also create it from
    // a texture package entry).
    explicit Sprite(Texture* texture);
    ~Sprite() override;

    // 0x0051bd50 (vtable slot 1): MATRIX 0 = the sprite's transform, binds
    // the texture and draws the quad (textured unless SPRITE_KEEP_STAGES).
    void Render() override;

    // 0x0051be80: the same without binding the texture (after Bind).
    void DrawBound();

    // 0x0051bf90: binds the texture (keeping its slot in m_sampler) and,
    // unless SPRITE_KEEP_STAGES, sets the plain texture pixel stage.
    void Bind();

    // 0x0049b580
    void SetScale(const float* scale) { m_scale[0] = scale[0]; m_scale[1] = scale[1]; m_dirty = 1; }

    // 0x0051b620: rebuilds the transform when it changed.
    const Matrix44& Transform();

    Texture* GetTexture() const { return m_texture; }

    Matrix44 m_matrix;               // +0x14
    int      m_dirty = 1;            // +0x90
    float    m_position[2] = {};     // +0x94
    float    m_scale[2] = { 1.0f, 1.0f };   // +0xc4
    float    m_rotation = 0.0f;      // +0xcc
    Texture* m_texture = nullptr;    // +0xe8
    uint8_t  m_flags = 0;            // +0xec SpriteFlags
    uint8_t  m_sampler = 0;          // +0xed the texture slot Bind used
};

} // namespace SMB_1
