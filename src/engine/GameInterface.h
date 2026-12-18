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
    // slot 4 (+0x10): the graphics device was lost (`lost` 1) or is back
    // (0). The engine only calls it with `quiet` 1, from the device reset
    // (0x004f2a60).
    virtual void OnDeviceLost(int lost, int quiet) {}

    // slot 5 (0x00508410): asks the engine to close the game.
    void RequestQuit() { m_unk04 = 1; }

    int m_unk04 = 0;                 // +0x04 in the interface: 1 = quit requested
    bool QuitRequested() const { return m_unk04 == 1; }
};
