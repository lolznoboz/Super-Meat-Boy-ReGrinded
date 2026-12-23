// SMBBoss (SuperMeatBoy\Src\SMBBoss.cpp)
#include "SMBBoss.h"

#include "FactoryBoss.h"
#include "ForestBoss.h"
#include "HellBoss.h"
#include "HospitalBoss.h"
#include "FinalBoss.h"
#include "RaptureBoss.h"
#include "MeatBoyCharactor.h"
#include "SMBChapter.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/Log.h"

namespace SMB_1 {

SMBBoss* g_boss = nullptr;   // DAT_0070b3e4

SMBBoss::~SMBBoss()
{
    delete m_library;   // 0x004ff110
}

// 0x004f19f0
void SMBBoss::Reset()
{
    for (BossMarker& marker : m_markers)
        marker.active = 1;
    // The last fight may have ended with the keys taken away.
    if (g_game->m_player)
        g_game->m_player->BindKeys();   // 0x004e28e0
}

// 0x004f15b0
void SMBBoss::AddMarker(const float position[2], const float half[2], int index, TileLevelSetPiece* obj)
{
    if (index < 0 || index >= MAX_MARKERS)   // the original does not check
        return;
    BossMarker& marker = m_markers[index];
    marker.position[0] = position[0];
    marker.position[1] = position[1];
    marker.half[0] = half[0];
    marker.half[1] = half[1];
    marker.active = 1;
    marker.obj = obj;
    if (m_lastMarker < index)
        m_lastMarker = index;
}

// 0x004f1ab0
bool SMBBoss::MarkerContains(int index, const float point[2]) const
{
    Bounds2D box;
    box.SetBox(m_markers[index].position, 0.0f, m_markers[index].half);   // 0x00517c80
    return BoxContains(box, point);   // 0x0051a270
}

// 0x004f1b00
bool SMBBoss::MarkerTouches(int index, const Bounds2D& other) const
{
    Bounds2D box;
    box.SetBox(m_markers[index].position, 0.0f, m_markers[index].half);
    return BoundsIntersect(box, other);   // 0x005197d0
}

// 0x004f1600
void Boss_Create(int index)
{
    if (g_boss)
        return;
    if (index == -1)
        index = g_chapter->m_chapter - 1;
    switch (index) {
    case 0:
        g_boss = new ForestBoss;   // 0x004ed6f0
        break;
    case 1:
        g_boss = new HospitalBoss;   // 0x004eee10
        break;
    case 2:
        g_boss = new FactoryBoss;   // 0x004ec680
        break;
    case 3:
        g_boss = new HellBoss;   // 0x004ee0c0
        break;
    case 4:
        g_boss = new RaptureBoss;   // 0x004efb20
        break;
    case 5:
        g_boss = new FinalBoss;   // 0x004ecba0
        break;
    // (0x004ecba0).
    default:
        Log_Printf(g_engineLog, "TODO: boss %d", index);
        break;
    }
}

// 0x004f19c0
void Boss_Delete()
{
    delete g_boss;
    g_boss = nullptr;
}

void Boss_Render()
{
    if (g_boss)
        g_boss->Render();
}

void Boss_Update()
{
    if (g_boss)
        g_boss->Update();
}

void Boss_Reset()
{
    if (g_boss)
        g_boss->Reset();
}

bool Boss_HitTest(const Bounds2D& box)
{
    return g_boss && g_boss->HitTest(box);
}

void Boss_AddMarker(const float position[2], const float half[2], int index, TileLevelSetPiece* obj)
{
    if (g_boss)
        g_boss->AddMarker(position, half, index, obj);
}

} // namespace SMB_1
