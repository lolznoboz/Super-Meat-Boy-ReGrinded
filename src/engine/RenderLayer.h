// Render layers (Src\RenderLayer.cpp).
//
// The engine draws a list of RenderLayers in order; each layer holds a
// list of RenderLayerObjects (the game itself, menus, text, animation
// instances, ...). The UI layer (g_uiLayer) is kept last: adding any
// other layer swaps it into the UI layer's place.
#pragma once

#include "GPUState.h"
#include "Texture.h"
#include "platform/PlatformThread.h"
namespace SMB_1 {

class RenderLayer;

// RenderLayerObject: vtable + 3 links (0x10 bytes).
class RenderLayerObject
{
public:
    virtual ~RenderLayerObject() {}
    // vtable slot 1: draws the object; called by its layer each frame.
    virtual void Render() {}

    RenderLayerObject* m_next = nullptr;   // +0x04
    RenderLayerObject* m_prev = nullptr;   // +0x08
    RenderLayer*       m_layer = nullptr;  // +0x0c
};

// 0x384 bytes.
class RenderLayer
{
public:
    // 0x004f3de0
    RenderLayer();
    virtual ~RenderLayer();

    // 0x004f46f0 (vtable slot 1): tints by m_color through the fog stage,
    // binds the layer's render target if it has one, and renders every
    // object in order.
    virtual void Render();

    // 0x004f4010: appends `obj`, taking it out of its old layer first.
    void AddObject(RenderLayerObject* obj);
    // 0x004f4630
    void RemoveObject(RenderLayerObject* obj);
    // 0x004f4370: puts `obj` before `before` (last if NULL). Unlike
    // AddObject, `obj` must not be in a layer already.
    void InsertObject(RenderLayerObject* obj, RenderLayerObject* before);
    // 0x004f42c0: puts `obj` after `after` (first if NULL).
    void InsertObjectAfter(RenderLayerObject* obj, RenderLayerObject* after);

    RenderLayerObject* m_first = nullptr;  // +0x04
    RenderLayerObject* m_last = nullptr;   // +0x08
    Texture*           m_renderTarget = nullptr; // +0x0c
    GPUState           m_state;            // +0x10 reset by 0x004f1e70
    RenderLayer*       m_nextLayer = nullptr; // +0x34c
    RenderLayer*       m_prevLayer = nullptr; // +0x350
    Platform::CriticalSection m_lock;      // +0x354
    float              m_color[4];         // +0x36c white (DAT_006f8d8c)
    float              m_shaderParam = 0;  // +0x37c x of the pixel shader's vShaderParams
    int                m_enabled = 1;      // +0x380 (name guessed)
};

// 0x004f3f50: appends `layer` to the layer list (no-op if already there),
// then swaps it with g_uiLayer so the UI stays last.
void RenderLayer_Add(RenderLayer* layer);
// 0x004f4550
void RenderLayer_Remove(RenderLayer* layer);
// 0x004f4100: moves `layer` to just after `prev` (to the front if NULL).
void RenderLayer_InsertAfter(RenderLayer* layer, RenderLayer* prev);
// 0x004f41e0: moves `layer` to just before `next` (to the end if NULL).
void RenderLayer_InsertBefore(RenderLayer* layer, RenderLayer* next);

// 0x004f4420: whether `layer` is in the list.
bool RenderLayer_IsAdded(const RenderLayer* layer);
RenderLayer* RenderLayer_First();   // DAT_0070b660

// 0x004f47e0: renders every enabled layer, first to last.
void RenderLayer_RenderAll();

// 0x00505330: creates and adds g_uiLayer, loads the font (0x00505130).
void UIBase_Init();

extern RenderLayer* g_uiLayer;   // DAT_0070c104

} // namespace SMB_1
