// The level editor's tools: what the mouse's buttons, delete, the arrows
// and the clipboard do in each mode.
#include "SMBEditor.h"
#include "Lighting2D.h"
#include "SMBAnimal.h"
#include "SMBEditorForms.h"
#include "SMBGameCamera.h"
#include "SMBPalette.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/Camera.h"
#include "engine/Keyboard.h"
#include "engine/Mouse.h"
#include "engine/PopupMessage.h"

#include <algorithm>
#include <math.h>
#include <string.h>

namespace SMB_1 {

static const float kTurns[4] = { 0.0f, 1.5707964f, 3.1415927f, -1.5707964f };   // DAT_00681ca0
static const float kFlips[4][2] = { { 1.0f, 1.0f }, { -1.0f, 1.0f }, { 1.0f, -1.0f }, { -1.0f, -1.0f } };   // DAT_006f73ec

// 0x00504990: where on the screen a point of the world is.
static void WorldToScreen(const float* world, float* ndc)
{
    const Camera& c = GameCamera();
    float h = tanf(c.m_fov * 0.5f) * (c.m_eye[2] - world[2]);
    ndc[0] = (world[0] - c.m_eye[0]) / -(h * c.m_aspect);
    ndc[1] = (world[1] - c.m_eye[1]) / h;
}

void SMBEditor::OnMouse(KeyState* button, void* arg)
{
    SMBEditor* e = g_editor;
    if (!e->PointerFree() || g_game->m_state != GAMESTATE_EDITOR || !g_game->m_level)
        return;
    bool pressed = button->state == KEYSTATE_PRESSED;
    if ((int)(intptr_t)arg == MOUSE_RIGHT) {
        if (e->m_pasting) {   // 0x004a7210, 0x004a7270
            if (pressed)
                e->m_pasting = false;
        } else if (e->m_mode == EDITMODE_TILES) {
            e->TileErase(button);
        } else if (!pressed) {
            return;
        } else if (e->m_mode == EDITMODE_CAMERA) {
            e->PickCameraPoint();
        } else if (e->m_mode == EDITMODE_LIGHTS) {
            e->PickLight();
        } else if (e->m_mode == EDITMODE_ANIMALS) {
            e->PickAnimal();
        } else if (!e->m_waypoints) {   // 0x004af3a0
            e->m_selected.clear();
        }
        return;
    }
    if (e->m_mode == EDITMODE_TILES) {
        if (!e->m_pasting)
            e->TileButton(button);
        else if (pressed)
            e->PasteTiles();
    } else if (e->m_mode == EDITMODE_CAMERA) {
        e->CameraButton(button);
    } else if (e->m_mode == EDITMODE_LIGHTS) {
        if (pressed)
            e->PlaceLight();
    } else if (e->m_mode == EDITMODE_ANIMALS) {
        if (pressed)
            e->PlaceAnimal();
    } else if (!e->m_pasting) {
        e->PieceButton(button);
    } else if (pressed) {
        e->PastePieces();
    }
}

void SMBEditor::OnDeleteKey(KeyState* key, void*)
{
    SMBEditor* e = g_editor;
    if (key->state != KEYSTATE_PRESSED || !e->PointerFree())
        return;
    switch (e->m_mode) {
    case EDITMODE_TILES:   // 0x004a7cc0
        e->ForSelectedTiles(&SMBEditor::EraseTile);
        break;
    case EDITMODE_CAMERA:   // 0x004a7c50
        if (e->m_cameraPoint && e->m_cameraPoint != LevelCamera().m_first)
            LevelCamera().RemovePoint(e->m_cameraPoint);
        e->m_cameraPoint = nullptr;
        break;
    case EDITMODE_LIGHTS:   // 0x004a7d30
        if (e->m_light) {
            Lighting2D::RemoveLight(&e->m_light);
            e->m_light = nullptr;
            e->NewBrushLight();
        }
        break;
    case EDITMODE_ANIMALS:   // 0x004a7cf0
        if (e->m_animal && Animals_Current())
            Animals_Current()->Remove(e->m_animal);
        e->m_animal = nullptr;
        break;
    default:
        e->DeletePieces();
        break;
    }
}

// The arrow keys' part of 0x004ab600: up works on a press, and all four
// while held.
void SMBEditor::ArrowKeys(float step, float* move)
{
    move[0] = move[1] = 0.0f;
    if (!g_keyboard)
        return;
    const KeyState& up = g_keyboard->m_keys[0x7f];
    if (g_keyboard->State(0x7f) == KEYSTATE_PRESSED || (g_keyboard->State(0x7f) == KEYSTATE_HELD && up.heldMs > 50))
        move[1] += step;
    if (g_keyboard->State(0x1f) == KEYSTATE_HELD)
        move[1] -= step;
    if (g_keyboard->State(0x6d) == KEYSTATE_HELD)
        move[0] += step;
    if (g_keyboard->State(0x41) == KEYSTATE_HELD)
        move[0] -= step;
}

// ---------------------------------------------------------------------------
// Tiles

bool SMBEditor::CellUnder(const float* world, int* column, int* row) const
{
    g_game->m_level->TileAt(world, column, row);   // 0x0050c560
    return g_game->m_level->Contains(world);
}

bool SMBEditor::TilePicked(int column, int row) const
{
    size_t index = (size_t)(row * g_game->m_level->m_width + column);
    return m_tilesSelected[index] || m_tilesHovered[index];
}

void SMBEditor::ClearTileSelection()
{
    std::fill(m_tilesSelected.begin(), m_tilesSelected.end(), (uint8_t)0);
    std::fill(m_tilesHovered.begin(), m_tilesHovered.end(), (uint8_t)0);
}

void SMBEditor::ForSelectedTiles(void (SMBEditor::*fn)(int column, int row))
{
    const int width = g_game->m_level->m_width;
    for (size_t i = 0; i < m_tilesSelected.size(); ++i) {
        if (m_tilesSelected[i])
            (this->*fn)((int)i % width, (int)i / width);
    }
}

void SMBEditor::FillTile(int column, int row) { g_game->m_level->SetTile(column, row, m_tile, m_layer); }
void SMBEditor::EraseTile(int column, int row) { g_game->m_level->SetTile(column, row, 0, m_layer); }

void SMBEditor::ReplaceTile(int column, int row)
{
    if (*g_game->m_level->TileAtCell(column, row, m_layer) & 0xff)
        g_game->m_level->SetTile(column, row, m_tile, m_layer);
}

void SMBEditor::PickTile()
{
    if (!PointerFree())
        return;
    float world[4] = {};
    PointerAt(0.0f, world);
    int column, row;
    CellUnder(world, &column, &row);
    LevelTile tile = *g_game->m_level->TileAtCell(column, row, m_layer);
    if (tile & 0xff)
        m_tile = tile & 0x3fffff;
}

void SMBEditor::CopyTiles()
{
    m_pasteTurn = 0;
    m_pasteFlip = 0;
    m_copiedTiles.clear();
    TileLevel* level = g_game->m_level;
    for (int column = 0; column < level->m_width; ++column) {
        for (int row = 0; row < level->m_height; ++row) {
            if (!m_tilesSelected[row * level->m_width + column])
                continue;
            CopiedTile copy;
            copy.tile = *level->TileAtCell(column, row, m_layer) & 0x3fffff;
            if ((copy.tile & 0xff) == 0)
                continue;
            level->CellCentre(column, row, copy.position);
            m_copiedTiles.push_back(copy);
        }
    }
    m_copiedCentre[0] = m_copiedCentre[1] = 0.0f;
    for (const CopiedTile& copy : m_copiedTiles) {
        m_copiedCentre[0] += copy.position[0] / (float)m_copiedTiles.size();
        m_copiedCentre[1] += copy.position[1] / (float)m_copiedTiles.size();
    }
}

void SMBEditor::PasteTiles()
{
    TileLevel* level = g_game->m_level;
    float at[4] = {};
    PointerAt(0.0f, at);
    Matrix44 place;
    place.SetScaleRotateTranslate(kFlips[m_pasteFlip], &kTurns[m_pasteTurn], at);
    for (const CopiedTile& copy : m_copiedTiles) {
        float from[2] = { copy.position[0] - m_copiedCentre[0], copy.position[1] - m_copiedCentre[1] };
        float world[4] = {};
        place.Transform2(world, from, true);
        if (!level->Contains(world))
            continue;   // (the original puts them in the nearest cell)
        // A flip over one axis turns the tile the other way; 0 and a half
        // turn stay as they are.
        unsigned turn = (copy.tile >> 12) & 3;
        unsigned flip = (copy.tile >> 14) & 3;
        if (m_pasteFlip == 1 || m_pasteFlip == 2)
            turn = (4 - turn) & 3;
        flip ^= (unsigned)m_pasteFlip;
        turn = (turn + (unsigned)m_pasteTurn) & 3;
        int column, row;
        level->TileAt(world, &column, &row);
        level->SetTile(column, row, (copy.tile & ~0xf000u) | turn << 12 | flip << 14, m_layer);
    }
}

void SMBEditor::TileButton(KeyState* button)
{
    TileLevel* level = g_game->m_level;
    const bool picking = Shift() || Ctrl();
    float world[4] = {};
    PointerAt(0.0f, world);
    int column, row;
    if (button->state == KEYSTATE_PRESSED || (button->state == KEYSTATE_HELD && button->heldMs > 200)) {
        if (!picking) {
            if (CellUnder(world, &column, &row))
                FillTile(column, row);
            ClearTileSelection();
            return;
        }
    }
    if (button->state == KEYSTATE_PRESSED) {
        m_dragFrom[0] = m_dragTo[0] = world[0];
        m_dragFrom[1] = m_dragTo[1] = world[1];
        std::fill(m_tilesHovered.begin(), m_tilesHovered.end(), (uint8_t)0);
        level->TileAt(world, &column, &row);
        size_t index = (size_t)(row * level->m_width + column);
        if (Ctrl())
            m_tilesSelected[index] = 0;
        else
            m_tilesHovered[index] = 1;
    } else if (button->state == KEYSTATE_HELD && picking) {
        m_dragTo[0] = world[0];
        m_dragTo[1] = world[1];
        std::fill(m_tilesHovered.begin(), m_tilesHovered.end(), (uint8_t)0);
        int from[2], to[2];
        level->TileAt(m_dragFrom, &from[0], &from[1]);
        level->TileAt(m_dragTo, &to[0], &to[1]);
        for (int i = 0; i < 2; ++i) {
            if (from[i] > to[i])
                std::swap(from[i], to[i]);
        }
        // (In the original the row the drag ends on is left out.)
        for (column = from[0]; column <= to[0]; ++column) {
            for (row = from[1]; row <= to[1]; ++row) {
                size_t index = (size_t)(row * level->m_width + column);
                if (Ctrl())
                    m_tilesSelected[index] = 0;
                else
                    m_tilesHovered[index] = 1;
            }
        }
    } else if (button->state == KEYSTATE_RELEASED) {
        for (size_t i = 0; i < m_tilesSelected.size(); ++i)
            m_tilesSelected[i] |= m_tilesHovered[i];
        std::fill(m_tilesHovered.begin(), m_tilesHovered.end(), (uint8_t)0);
    }
}

void SMBEditor::TileErase(KeyState*)
{
    ClearTileSelection();
    float world[4] = {};
    PointerAt(0.0f, world);
    int column, row;
    if (CellUnder(world, &column, &row))
        EraseTile(column, row);
}

// ---------------------------------------------------------------------------
// Parallax strips, props, animated props and objects

TilePalette* SMBEditor::Palette() const { return SMBPalette_Current(); }

bool SMBEditor::InMode(const TileLevelSetPiece& piece) const
{
    if (!piece.m_level || (piece.m_id & 0x200) || piece.m_layer != g_game->m_level->Layer(m_layer))
        return false;
    switch (m_mode) {
    case EDITMODE_PARALLAX: return (piece.m_id & 0x100) != 0;
    case EDITMODE_PROPS:    return (piece.m_id & 0x1100) == 0;   // (the original also takes clips)
    case EDITMODE_ANIPROPS: return (piece.m_id & 0x3000) == 0x1000;
    case EDITMODE_OBJECTS:  return (piece.m_id & 0x3000) == 0x3000;
    }
    return false;
}

bool SMBEditor::Selected(const TileLevelSetPiece* piece) const
{
    return std::find(m_selected.begin(), m_selected.end(), piece) != m_selected.end();
}

// 0x004a6670
void SMBEditor::Select(TileLevelSetPiece* piece)
{
    if (!Selected(piece))
        m_selected.push_back(piece);
}

// 0x004ad0c0
void SMBEditor::Deselect(TileLevelSetPiece* piece)
{
    m_selected.erase(std::remove(m_selected.begin(), m_selected.end(), piece), m_selected.end());
}

void SMBEditor::PieceButton(KeyState* button)
{
    TileLevel* level = g_game->m_level;
    const bool picking = Shift() || Ctrl();
    if (m_waypoints) {
        if (button->state != KEYSTATE_PRESSED || m_selected.empty())
            return;
        LevelPath* path = level->m_paths.Find(m_selected[0]);   // 0x00514280
        if (picking) {
            if (path)
                m_node = PickNode(path);
            return;
        }
        // The path's next point, where the brush is.
        if (!path)
            path = level->m_paths.Add(m_selected[0]);
        m_node = nullptr;   // (the points may move in memory)
        if (path->nodes.size() < LevelPaths::MAX_NODES) {   // 0x00513980
            PathNode node;
            memcpy(node.position, m_piece.m_position, sizeof(node.position));
            node.scale[0] = m_piece.m_scale[0];
            node.scale[1] = m_piece.m_scale[1];
            node.rotation = m_piece.m_rotation;
            path->nodes.push_back(node);
        }
        return;
    }
    float world[4] = {};
    if (button->state == KEYSTATE_PRESSED) {
        if (!picking) {
            TileLevelSetPiece piece;
            piece.CopyFrom(m_piece);
            EditorKind_SetDefaults(&piece);   // 0x004b0fb0
            level->AddObject(piece, m_layer);
            m_selected.clear();
            return;
        }
        PointerAt(0.0f, world);
        m_dragFrom[0] = m_dragTo[0] = world[0];
        m_dragFrom[1] = m_dragTo[1] = world[1];
        // The nearest object under the pointer.
        TileLevelSetPiece* nearest = nullptr;
        for (int i = 0; i < TileLevel::MAX_OBJECTS; ++i) {
            TileLevelSetPiece& piece = level->m_objects[i];
            if (!InMode(piece) || piece.m_position[2] <= GameCamera().m_eye[2] ||
                (nearest && piece.m_position[2] >= nearest->m_position[2]))
                continue;
            float half[2];
            SMBPalette_Current()->GetExtents(&piece, half);
            PointerAt(piece.m_position[2], world);
            if (fabsf(world[0] - piece.m_position[0]) < fabsf(half[0] * piece.m_scale[0]) &&
                fabsf(world[1] - piece.m_position[1]) < fabsf(half[1] * piece.m_scale[1]))
                nearest = &piece;
        }
        if (nearest && Ctrl())
            Deselect(nearest);
        else if (nearest)
            Select(nearest);
    } else if (button->state == KEYSTATE_HELD && picking) {
        PointerAt(0.0f, world);
        m_dragTo[0] = world[0];
        m_dragTo[1] = world[1];
        m_hovered.clear();
        float from[3] = { m_dragFrom[0], m_dragFrom[1], 0.0f };
        float a[2];
        WorldToScreen(from, a);
        const float b[2] = { g_mouse->m_x, g_mouse->m_y };
        for (int i = 0; i < TileLevel::MAX_OBJECTS; ++i) {
            TileLevelSetPiece& piece = level->m_objects[i];
            if (!InMode(piece))
                continue;
            float at[2];
            WorldToScreen(piece.m_position, at);
            if ((at[0] > a[0]) == (at[0] > b[0]) || (at[1] > a[1]) == (at[1] > b[1]))
                continue;
            if (Ctrl())
                Deselect(&piece);
            else
                m_hovered.push_back(&piece);
        }
    } else if (button->state == KEYSTATE_RELEASED) {
        for (TileLevelSetPiece* piece : m_hovered)
            Select(piece);
        m_hovered.clear();
    }
}

void SMBEditor::PastePieces()
{
    float at[4] = {};
    PointerAt(0.0f, at);
    for (const TileLevelSetPiece& copy : m_copiedPieces) {
        // (The original sets what an object of its kind starts with again;
        // a copy keeps what the first one was given.)
        TileLevelSetPiece piece;
        piece.CopyFrom(copy);
        piece.m_position[0] += at[0] - m_copiedCentre[0];
        piece.m_position[1] += at[1] - m_copiedCentre[1];
        g_game->m_level->AddObject(piece, m_layer);
    }
}

void SMBEditor::DeletePieces()
{
    TileLevel* level = g_game->m_level;
    if (m_waypoints && !m_selected.empty() && m_node) {
        // Only the point picked (the original takes the object with it).
        if (LevelPath* path = level->m_paths.Find(m_selected[0])) {
            path->nodes.erase(path->nodes.begin() + (m_node - path->nodes.data()));   // 0x00514ba0
            if (path->nodes.size() < 2)
                level->m_paths.Remove(m_selected[0]);
        }
        m_node = nullptr;
        return;
    }
    for (TileLevelSetPiece* piece : m_selected) {
        level->m_paths.Remove(piece);   // 0x00513a80
        level->RemoveObject(piece);     // 0x0050d510
    }
    m_selected.clear();
    m_hovered.clear();
    m_node = nullptr;
}

void SMBEditor::MovePieces()
{
    if (Ctrl())
        return;
    float move[2];
    ArrowKeys(Shift() ? 10.0f : 1.0f, move);
    if (m_waypoints) {
        if (m_node) {
            m_node->position[0] += move[0];
            m_node->position[1] += move[1];
        }
        return;
    }
    for (TileLevelSetPiece* piece : m_selected) {
        piece->m_position[0] += move[0];
        piece->m_position[1] += move[1];
    }
}

// Control and up or down: the selected objects in front of the next one at
// the same depth, or behind the one before; with shift, all the way.
void SMBEditor::OrderPieces()
{
    if (!Ctrl())
        return;
    const bool up = g_keyboard->State(0x7f) == KEYSTATE_PRESSED;
    const bool down = g_keyboard->State(0x1f) == KEYSTATE_PRESSED;
    if (!up && !down)
        return;
    const float z = m_selected[0]->m_position[2];
    TileLevel* level = g_game->m_level;
    RenderLayer* layer = level->Layer(m_layer);
    // In the order they are drawn.
    std::vector<TileLevelSetPiece*> pieces;
    for (RenderLayerObject* obj = layer->m_first; obj; obj = obj->m_next) {
        if (!level->Owns(obj) || !Selected(static_cast<TileLevelSetPiece*>(obj)))
            continue;
        if (static_cast<TileLevelSetPiece*>(obj)->m_position[2] != z)
            return;
        pieces.push_back(static_cast<TileLevelSetPiece*>(obj));
    }
    if (pieces.size() != m_selected.size())
        return;
    auto movable = [&](RenderLayerObject* obj) {
        return obj && level->Owns(obj) && !(static_cast<TileLevelSetPiece*>(obj)->m_id & 0x200) &&
               static_cast<TileLevelSetPiece*>(obj)->m_position[2] == z;
    };
    RenderLayerObject* past = up ? pieces.back()->m_next : pieces.front()->m_prev;
    if (!movable(past))
        return;
    while (Shift() && movable(up ? past->m_next : past->m_prev))
        past = up ? past->m_next : past->m_prev;
    for (TileLevelSetPiece* piece : pieces)
        layer->RemoveObject(piece);   // 0x004f4630
    RenderLayerObject* after = up ? past : past->m_prev;
    for (TileLevelSetPiece* piece : pieces) {
        layer->InsertObjectAfter(piece, after);   // 0x004f42c0
        after = piece;
    }
}

// 0x00513fc0: the point under the pointer (not the first, which is the
// object itself).
PathNode* SMBEditor::PickNode(LevelPath* path)
{
    float half[2];
    SMBPalette_Current()->GetExtents(path->obj, half);
    for (size_t i = 1; i < path->nodes.size(); ++i) {
        PathNode& node = path->nodes[i];
        float world[4] = {};
        PointerAt(node.position[2], world);
        if (fabsf(world[0] - node.position[0]) < fabsf(half[0] * node.scale[0]) &&
            fabsf(world[1] - node.position[1]) < fabsf(half[1] * node.scale[1]))
            return &node;
    }
    return nullptr;
}

// "g" and the button: only with an object selected.
void SMBEditor::ToggleWaypoints()
{
    if (PopupMessage_IsOpen() || FormOpen())
        return;
    m_waypoints = !m_waypoints && !m_selected.empty();
    m_node = nullptr;
}

// ---------------------------------------------------------------------------
// The camera's points, lights and animals

void SMBEditor::CameraButton(KeyState* button)
{
    TileLevel* level = g_game->m_level;
    float world[4] = {};
    PointerAt(0.0f, world);
    if (button->state == KEYSTATE_PRESSED) {
        m_dragFrom[0] = m_dragTo[0] = world[0];
        m_dragFrom[1] = m_dragTo[1] = world[1];
        if (!Shift()) {
            CameraPoint point;
            level->SnapPoint(world, 1.0f);   // 0x0050e0e0
            point.position[0] = world[0];
            point.position[1] = world[1];
            point.position[2] = -500.0f;
            m_cameraPoint = LevelCamera().AddPoint(point);   // 0x00462680
        }
    } else if (button->state == KEYSTATE_HELD && Shift()) {
        // What the camera may show. (The original makes it a single point
        // as soon as the button goes down, shift or not.)
        m_dragTo[0] = world[0];
        m_dragTo[1] = world[1];
        for (int i = 0; i < 2; ++i) {
            level->m_boundsMin[i] = fminf(m_dragFrom[i], world[i]);
            level->m_boundsMax[i] = fmaxf(m_dragFrom[i], world[i]);
        }
    }
}

void SMBEditor::PickCameraPoint()
{
    float world[4] = {};
    PointerAt(0.0f, world);
    m_cameraPoint = nullptr;
    float best = 1600.0f;
    for (CameraPoint* point = LevelCamera().m_first; point; point = point->next) {
        float dx = world[0] - point->position[0], dy = world[1] - point->position[1];
        if (dx * dx + dy * dy < best) {
            best = dx * dx + dy * dy;
            m_cameraPoint = point;
        }
    }
}

void SMBEditor::NewBrushLight()
{
    if (!g_game->m_lighting)
        return;
    Light2D light;
    PointerAt(0.0f, light.position);
    light.colour[0] = light.colour[1] = light.colour[2] = 0.25f;
    light.radius = 100.0f;
    light.type = LIGHT_POINT;
    m_brushLight = g_game->m_lighting->AddLight(light);   // 0x0046c380
}

void SMBEditor::DropBrushLight()
{
    if (m_brushLight)
        Lighting2D::RemoveLight(&m_brushLight);   // 0x0046cae0
    m_brushLight = nullptr;
}

void SMBEditor::PlaceLight()
{
    Lighting2D* lighting = g_game->m_lighting;
    Light2D* light = m_light ? m_light : m_brushLight;
    if (!light || !lighting)
        return;
    // It stays, and another like it follows the pointer (none once all ten
    // are used).
    Light2D copy = *light;
    copy.shadows = nullptr;
    copy.dirty = 1;
    m_light = nullptr;
    DropBrushLight();
    lighting->AddLight(copy);
    m_brushLight = lighting->AddLight(copy);
}

void SMBEditor::PickLight()
{
    Lighting2D* lighting = g_game->m_lighting;
    if (!lighting)
        return;
    DropBrushLight();
    Light2D* before = m_light;
    m_light = nullptr;
    for (int i = 0; i < Lighting2D::MAX_LIGHTS; ++i) {
        Light2D& light = lighting->Light(i);
        if (light.type == LIGHT_OFF || &light == before)
            continue;
        float world[4] = {};
        PointerAt(light.position[2], world);
        float dx = world[0] - light.position[0], dy = world[1] - light.position[1];
        if (dx * dx + dy * dy < light.radius * light.radius &&
            (!m_light || light.position[2] < m_light->position[2]))
            m_light = &light;
    }
    if (!m_light)
        NewBrushLight();
}

void SMBEditor::PlaceAnimal()
{
    SMBAnimals* animals = Animals_Current();
    if (!animals || !animals->HasType(m_animalType))
        return;
    float world[4] = {};
    PointerAt(0.0f, world);
    AnimalRecord record;   // a pull of (0, -550)
    record.type = (uint32_t)m_animalType;
    record.position[0] = world[0];
    record.position[1] = world[1];
    animals->Add(record);   // 0x004d56a0
}

void SMBEditor::PickAnimal()
{
    m_animal = nullptr;
    SMBAnimals* animals = Animals_Current();
    if (!animals)
        return;
    float world[4] = {};
    PointerAt(0.0f, world);
    SMBAnimal* animal = animals->Nearest(world);   // 0x004d5a10
    if (!animal)
        return;
    Bounds2D box = animal->Box();
    box.centre[0] = animal->Spawn()[0];
    box.centre[1] = animal->Spawn()[1];
    if (BoxContains(box, world))   // 0x0051a270
        m_animal = animal;
}

// ---------------------------------------------------------------------------
// The obstacles each palette offers

int SMBEditor::NextObstacle(int id, int by) const
{
    const int count = (int)m_obstacles.size();
    if (count == 0)
        return id;
    int at = (int)(std::find(m_obstacles.begin(), m_obstacles.end(), id) - m_obstacles.begin());
    if (at == count)
        return m_obstacles[0];
    return m_obstacles[(at + by + count) % count];
}

void SMBEditor::SetObstacleTable(const char* palette)
{
    static const char* const kForest[] = { "saw", "fire - small", "fire - med", "fire - large", "shooter1", "movin",
                                           "spinner", "spinner2", "bandaid", "particle", "quake", "smoke", "levelend1" };
    static const char* const kHospital[] = { "saw", "key", "bandaid", "particle", "quake", "smoke", "shooter1", "fan",
                                             "lazeroff", "needlesplatter", "needlefall", "Symbol 111", "levelend1" };
    static const char* const kFactory[] = { "saw", "key", "bandaid", "particle", "quake", "smoke", "shooter1",
                                            "platform", "fan", "saltfall", "saltsplash", "salt3", "salt2x", "bigsalt",
                                            "Symbol 1", "cannon", "levelend1" };
    static const char* const kHell[] = { "saw", "key", "bandaid", "particle", "quake", "smoke", "shooter1",
                                         "portalidle", "buttholeidle", "hominglazeron", "fire - med", "fire - large",
                                         "forest - river copy", "blood", "lava", "needles", "cannon", "platform",
                                         "buttholekiller", "launcher2shoot", "levelend1" };
    static const char* const kRapture[] = { "saw", "key", "bandaid", "particle", "quake", "smoke", "shooter1",
                                            "shooter2", "maggots", "flow", "cannon", "platform", "switchidle", "orb",
                                            "turret1idle", "levelend1" };
    static const char* const kEnd[] = { "saw", "key", "bandaid", "particle", "quake", "smoke", "blood", "lava",
                                        "needles", "spinner", "spinner2", "switchidle", "superfuck", "levelend1" };
    static const char* const kRetro[] = { "saw", "shooter1", "needles", "spikes", "spikesjill", "buttholeidle",
                                          "platform", "key", "fan", "cannon", "lazeron", "bandaid", "buttholekiller",
                                          "levelend1" };
    static const char* const k4Bit[] = { "bandaid", "saw", "shooter1", "levelend1" };
    static const char* const kGameboy[] = { "saw", "shooter1", "key", "fan", "lazeron", "bandaid", "levelend1" };
#define TABLE(name, table) { name, table, sizeof(table) / sizeof(table[0]) }
    static const struct { const char* palette; const char* const* names; size_t count; } kTables[] = {
        TABLE("forest.lp", kForest), TABLE("hospital.lp", kHospital), TABLE("factory.lp", kFactory),
        TABLE("hell.lp", kHell),     TABLE("rapture.lp", kRapture),   TABLE("end.lp", kEnd),
        TABLE("retro1.lp", kRetro),  TABLE("4bit1.lp", k4Bit),        TABLE("gb.lp", kGameboy),
    };
#undef TABLE
    m_obstacles.clear();
    m_brushId[EDITMODE_OBJECTS] = 0;
    FlashLibrary* library = SMBPalette_Current()->ObstacleLibrary();
    if (!library)
        return;
    const auto* table = &kTables[0];   // any other palette has the forest's
    for (const auto& entry : kTables) {
        if (_stricmp(entry.palette, palette) == 0)
            table = &entry;
    }
    for (size_t i = 0; i < table->count; ++i) {
        int clip = library->FindClipIndex(table->names[i]);   // 0x00501280
        if (clip >= 0)
            m_obstacles.push_back(clip);
    }
    if (m_obstacles.empty())
        return;
    m_brushId[EDITMODE_OBJECTS] = m_obstacles[0];
    if (m_mode == EDITMODE_OBJECTS)
        m_piece.m_id = (uint16_t)(0x3000 | m_obstacles[0]);
}

} // namespace SMB_1
