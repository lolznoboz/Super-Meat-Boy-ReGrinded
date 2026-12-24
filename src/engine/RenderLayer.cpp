// Src\RenderLayer.cpp, plus UIBase_Init from Src\UIBase.cpp
#include "RenderLayer.h"
#include "FontEmitter.h"
#include "Graphics.h"

namespace SMB_1 {

RenderLayer* g_uiLayer = nullptr;   // DAT_0070c104

namespace {

RenderLayer* g_firstLayer = nullptr;   // DAT_0070b660
RenderLayer* g_lastLayer = nullptr;    // DAT_0070b664

struct LayerListLock   // DAT_0070b684
{
    LayerListLock()  { InitializeCriticalSection(&cs); }
    CRITICAL_SECTION cs;
};

CRITICAL_SECTION& ListLock()
{
    static LayerListLock lock;
    return lock.cs;
}

struct ScopedLock
{
    explicit ScopedLock(CRITICAL_SECTION& c) : cs(c) { EnterCriticalSection(&cs); }
    ~ScopedLock() { LeaveCriticalSection(&cs); }
    CRITICAL_SECTION& cs;
};

void Unlink(RenderLayer* layer)
{
    if (layer == g_firstLayer)
        g_firstLayer = layer->m_nextLayer;
    if (layer == g_lastLayer)
        g_lastLayer = layer->m_prevLayer;
    if (layer->m_prevLayer)
        layer->m_prevLayer->m_nextLayer = layer->m_nextLayer;
    if (layer->m_nextLayer)
        layer->m_nextLayer->m_prevLayer = layer->m_prevLayer;
    layer->m_prevLayer = nullptr;
    layer->m_nextLayer = nullptr;
}

// 0x004f4100: puts `layer` after `prev` (at the front if `prev` is NULL).
void InsertAfter(RenderLayer* layer, RenderLayer* prev)
{
    RenderLayer* next = prev ? prev->m_nextLayer : g_firstLayer;
    layer->m_prevLayer = prev;
    layer->m_nextLayer = next;
    if (prev) prev->m_nextLayer = layer; else g_firstLayer = layer;
    if (next) next->m_prevLayer = layer; else g_lastLayer = layer;
}

// 0x004f4880: swaps the list positions of two layers.
void Swap(RenderLayer* a, RenderLayer* b)
{
    ScopedLock lock(ListLock());
    RenderLayer* aPrev = a->m_prevLayer;
    RenderLayer* bPrev = b->m_prevLayer;
    Unlink(a);
    Unlink(b);
    if (aPrev == b) {            // b directly before a
        InsertAfter(a, bPrev);
        InsertAfter(b, a);
    } else if (bPrev == a) {     // a directly before b
        InsertAfter(b, aPrev);
        InsertAfter(a, b);
    } else {
        InsertAfter(a, bPrev);
        InsertAfter(b, aPrev);
    }
}

} // namespace

// 0x004f3de0
RenderLayer::RenderLayer()
{
    m_state.Reset();
    InitializeCriticalSection(&m_lock);
    for (float& c : m_color)
        c = 1.0f;
}

RenderLayer::~RenderLayer()
{
    RenderLayer_Remove(this);
    DeleteCriticalSection(&m_lock);
}

// 0x004f4010
void RenderLayer::AddObject(RenderLayerObject* obj)
{
    ScopedLock lock(m_lock);
    if (obj->m_layer)
        obj->m_layer->RemoveObject(obj);
    if (!m_first) {
        m_first = obj;
        obj->m_prev = nullptr;
    } else if (m_last) {
        m_last->m_next = obj;
        obj->m_prev = m_last;
    }
    m_last = obj;
    obj->m_layer = this;
}

// 0x004f4630
void RenderLayer::RemoveObject(RenderLayerObject* obj)
{
    if (obj == m_first) m_first = obj->m_next;
    if (obj == m_last)  m_last = obj->m_prev;
    if (obj->m_prev) obj->m_prev->m_next = obj->m_next;
    if (obj->m_next) obj->m_next->m_prev = obj->m_prev;
    obj->m_next = obj->m_prev = nullptr;
    obj->m_layer = nullptr;
}

// 0x004f3f50
void RenderLayer_Add(RenderLayer* layer)
{
    ScopedLock lock(ListLock());
    for (RenderLayer* l = g_firstLayer; l; l = l->m_nextLayer)
        if (l == layer)
            return;
    if (!g_firstLayer) {
        g_firstLayer = layer;
        layer->m_prevLayer = nullptr;
    } else if (g_lastLayer) {
        g_lastLayer->m_nextLayer = layer;
        layer->m_prevLayer = g_lastLayer;
    }
    g_lastLayer = layer;
    if (g_uiLayer && g_uiLayer != layer)   // the original assumes the UI layer exists
        Swap(g_uiLayer, layer);
}

// 0x004f4100
void RenderLayer_InsertAfter(RenderLayer* layer, RenderLayer* prev)
{
    RenderLayer_Remove(layer);
    ScopedLock lock(ListLock());
    InsertAfter(layer, prev);
}

// 0x004f41e0
void RenderLayer_InsertBefore(RenderLayer* layer, RenderLayer* next)
{
    RenderLayer_Remove(layer);
    ScopedLock lock(ListLock());
    InsertAfter(layer, next ? next->m_prevLayer : g_lastLayer);
}

// 0x004f4370
void RenderLayer::InsertObject(RenderLayerObject* obj, RenderLayerObject* before)
{
    ScopedLock lock(m_lock);
    RenderLayerObject* prev = before ? before->m_prev : m_last;
    obj->m_prev = prev;
    obj->m_next = before;
    if (prev) prev->m_next = obj; else m_first = obj;
    if (before) before->m_prev = obj; else m_last = obj;
    obj->m_layer = this;
}

// 0x004f42c0
void RenderLayer::InsertObjectAfter(RenderLayerObject* obj, RenderLayerObject* after)
{
    ScopedLock lock(m_lock);
    RenderLayerObject* next = after ? after->m_next : m_first;
    obj->m_prev = after;
    obj->m_next = next;
    if (after) after->m_next = obj; else m_first = obj;
    if (next) next->m_prev = obj; else m_last = obj;
    obj->m_layer = this;
}

// 0x004f4550
void RenderLayer_Remove(RenderLayer* layer)
{
    ScopedLock lock(ListLock());
    for (RenderLayer* l = g_firstLayer; l; l = l->m_nextLayer) {
        if (l == layer) {
            Unlink(layer);
            return;
        }
    }
}

// 0x004f4420
bool RenderLayer_IsAdded(const RenderLayer* layer)
{
    ScopedLock lock(ListLock());
    for (RenderLayer* l = g_firstLayer; l; l = l->m_nextLayer)
        if (l == layer)
            return true;
    return false;
}

RenderLayer* RenderLayer_First()
{
    return g_firstLayer;
}

// 0x004f46f0
void RenderLayer::Render()
{
    ScopedLock lock(m_lock);
    // The fog stage blends every draw towards the layer colour (pixel
    // constant 1) by vShaderParams.x; 0 leaves it untouched.
    g_graphics->SetFogStage(SRC_OUTCOLOR, 0, SRC_CONSTANT2, 0, OP_LERP_X);
    g_graphics->SetShaderParams(m_shaderParam, 0.0f, 0.0f, 0.0f);
    g_graphics->SetPixelConstant(1, m_color);
    if (m_renderTarget)
        g_graphics->SetRenderTarget(m_renderTarget);
    for (RenderLayerObject* obj = m_first; obj; obj = obj->m_next)
        obj->Render();
    g_graphics->DisableFog();
}

// 0x004f47e0. The original also holds a second lock (DAT_0070b66c).
void RenderLayer_RenderAll()
{
    ScopedLock lock(ListLock());
    for (RenderLayer* layer = g_firstLayer; layer; layer = layer->m_nextLayer) {
        if (layer->m_enabled == 1)
            layer->Render();
    }
}

// 0x00505330
void UIBase_Init()
{
    g_uiLayer = new RenderLayer;
    RenderLayer_Add(g_uiLayer);
    UIBase_LoadFont();
    // TODO: registers UIBase_LoadFont / 0x005052a0 as device-created and
    // device-released callbacks (0x004f3570 / 0x004f3610).
}

} // namespace SMB_1
