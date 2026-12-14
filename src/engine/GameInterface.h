// The interface the engine drives the game through. GSuperMeatBoy derives
// from it at offset +0x10 (WinMain passes `game + 0x10` to the engine).
// Only the slots the startup path uses are named so far.
#pragma once

class GameInterface
{
public:
    virtual ~GameInterface() {}
    virtual void Update() {}         // slot 1: called by Engine::Update on each fixed step
    virtual void Slot2() {}          // TODO
    virtual void Init() = 0;         // slot 3 (+0x0c): called at the end of Engine::Engine

    int m_unk04 = 0;                 // +0x04 in the interface: 1 = quit requested
    bool QuitRequested() const { return m_unk04 == 1; }
};
