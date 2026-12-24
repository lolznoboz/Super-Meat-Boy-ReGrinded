// SMB_1::ParticleEmitter: the base of the effects a level's markers and
// shots give off.
#pragma once

namespace SMB_1 {

class TileLevel;

// SMB_1::ParticleEmitter (vtable 0x00685eb4).
class ParticleEmitter
{
public:
    virtual ~ParticleEmitter() {}
    virtual void Draw() = 0;                         // +0x04
    virtual void Update() = 0;                       // +0x08
    virtual void Reset() = 0;                        // +0x0c
    virtual void SetPosition(const float* pos) = 0;  // +0x10

    TileLevel* m_level = nullptr;   // +0x04 the level sparks bounce in
    int        m_enabled = 1;       // +0x08
};

} // namespace SMB_1
