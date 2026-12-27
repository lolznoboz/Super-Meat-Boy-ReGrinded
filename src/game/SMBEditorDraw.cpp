// What the level editor draws over the level: the brush, frames round what
// is selected, the camera's points, the lights, and the toolbar.
#include "SMBEditor.h"
#include "Lighting2D.h"
#include "SMBAnimal.h"
#include "SMBEditorForms.h"
#include "SMBGameCamera.h"
#include "SMBPalette.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/Camera.h"
#include "engine/Graphics.h"
#include "engine/Keyboard.h"
#include "engine/Mouse.h"
#include "engine/UILabel.h"
#include "engine/VertexBuffer.h"
#include "engine/Window.h"

#include <stdarg.h>
#include <math.h>
#include <string.h>
#include <wchar.h>

namespace SMB_1 {

static const float kTurns[4] = { 0.0f, 1.5707964f, 3.1415927f, -1.5707964f };   // DAT_00681ca0
static const float kFlips[4][2] = { { 1.0f, 1.0f }, { -1.0f, 1.0f }, { 1.0f, -1.0f }, { -1.0f, -1.0f } };   // DAT_006f73ec
static const float kWhite[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
static const float kGreen[4] = { 0.0f, 1.0f, 0.0f, 1.0f };
static const float kRed[4] = { 1.0f, 0.0f, 0.0f, 1.0f };
static const float kYellow[4] = { 1.0f, 1.0f, 0.0f, 1.0f };
static const float kBlack[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
static const float kDegrees = 57.295776f;

// `shape` in one colour, sized, turned and moved.
void SMBEditor::DrawShape(VertexStream* shape, const float* colour, const float* scale, float angle, const float* at)
{
    g_graphics->ClearPixelStages();
    g_graphics->ClearTexGens();
    g_graphics->SetPixelStage(SRC_CONSTANT1, 0, SRC_NONE, 0, OP_NONE, OUT_CHANNEL1);
    g_graphics->SetPixelConstant(0, colour);
    g_graphics->EditMatrix(0).SetScaleRotateTranslate(scale, &angle, at);   // 0x00452280
    g_graphics->Draw(shape, nullptr);
}

// 0x004f66d0
static void SetLabel(UILabel* label, const wchar_t* format, ...)
{
    wchar_t text[128];
    va_list args;
    va_start(args, format);
    _vsnwprintf(text, 127, format, args);
    va_end(args);
    text[127] = 0;
    label->SetText(text);
}

void SMBEditor::DrawTiles()
{
    TileLevel* level = g_game->m_level;
    SMBPalette* palette = SMBPalette_Current();
    float at[4] = {};
    PointerAt(0.0f, at);
    palette->BeginTiles();
    if (!m_pasting) {
        if (m_tile & 0xff)
            palette->DrawTile(&m_tile, at);   // 0x00491e60
    } else {
        g_graphics->EditMatrix(0).SetScaleRotateTranslate(kFlips[m_pasteFlip], &kTurns[m_pasteTurn], at);
        g_graphics->PushMatrix(0);
        for (const CopiedTile& copy : m_copiedTiles) {
            float from[4] = { copy.position[0] - m_copiedCentre[0], copy.position[1] - m_copiedCentre[1] };
            palette->DrawTile(&copy.tile, from);
        }
        g_graphics->PopMatrix();
    }
    palette->EndTiles();
    int column, row;
    CellUnder(at, &column, &row);
    SetLabel(m_info[0], L"Grid: (%i, %i)", column, row);
    SetLabel(m_info[1], L"Pos: (%.02f, %.02f, %.02f)", at[0], at[1], at[2]);
    SetLabel(m_info[2], L"");
    SetLabel(m_info[3], L"");

    const float size[2] = { kTileSize, kTileSize };
    for (row = 0; row < level->m_height; ++row) {
        for (column = 0; column < level->m_width; ++column) {
            if (!TilePicked(column, row))
                continue;
            float centre[2];
            level->CellCentre(column, row, centre);   // 0x0050c6a0
            DrawShape(m_square, kGreen, size, 0.0f, centre);
        }
    }
}

// 0x004aec70: the next object, at the pointer.
void SMBEditor::DrawPieceBrush()
{
    TileLevel* level = g_game->m_level;
    SMBPalette* palette = SMBPalette_Current();
    PointerAt(m_depth[m_mode], m_piece.m_position);
    if (m_snap)   // "`" (and with tab, by half cells)
        level->SnapPoint(m_piece.m_position, g_keyboard->State(0x7b) == KEYSTATE_HELD ? 0.5f : 1.0f);
    m_piece.m_position[3] = 0.0f;
    m_piece.m_scale[0] = m_piece.m_scale[1] = m_size[m_mode];
    if (!m_pasting && PointerFree())
        palette->DrawObject(&m_piece, 1);   // 0x00490b70
    if (m_waypoints) {
        LevelPath* path = m_selected.empty() ? nullptr : level->m_paths.Find(m_selected[0]);
        level->m_paths.Draw(path);   // 0x00513ea0
    }
    if (m_waypoints && m_node)
        SetLabel(m_info[3], L"Start Time: %.02f sec", m_node->time);
    else
        SetLabel(m_info[3], L"Rot: %.02f deg", m_piece.m_rotation * kDegrees);
    int column, row;
    CellUnder(m_piece.m_position, &column, &row);
    SetLabel(m_info[0], L"Grid: (%i, %i)", column, row);
    SetLabel(m_info[1], L"Pos: (%.02f, %.02f, %.02f)", m_piece.m_position[0], m_piece.m_position[1],
             m_piece.m_position[2]);
    SetLabel(m_info[2], L"Scale: (%.02f, %.02f)", m_piece.m_scale[0], m_piece.m_scale[1]);

    if (m_pasting) {
        float at[4] = {};
        PointerAt(0.0f, at);
        for (const TileLevelSetPiece& copy : m_copiedPieces) {
            TileLevelSetPiece piece;
            piece.CopyFrom(copy);
            piece.m_position[0] += at[0] - m_copiedCentre[0];
            piece.m_position[1] += at[1] - m_copiedCentre[1];
            palette->DrawObject(&piece, 0);
        }
    }
    g_graphics->SetRenderState(RS_ZFUNC, 7);
    for (const TileLevelSetPiece* piece : m_selected)
        DrawPieceBox(piece, piece->m_position, piece->m_scale, piece->m_rotation, kGreen);
    for (const TileLevelSetPiece* piece : m_hovered)
        DrawPieceBox(piece, piece->m_position, piece->m_scale, piece->m_rotation, kGreen);
    if (m_waypoints && m_node && !m_selected.empty())
        DrawPieceBox(m_selected[0], m_node->position, m_node->scale, m_node->rotation, kRed);   // DAT_006f73ac
}

void SMBEditor::DrawPieceBox(const TileLevelSetPiece* piece, const float* position, const float* scale, float rotation,
                             const float* colour)
{
    float half[2];
    SMBPalette_Current()->GetExtents(piece, half);
    float size[3] = { half[0] * 2.0f * scale[0], half[1] * 2.0f * scale[1], 1.0f };
    const float q[4] = { 0.0f, 0.0f, sinf(rotation * 0.5f), cosf(rotation * 0.5f) };
    g_graphics->ClearPixelStages();
    g_graphics->ClearTexGens();
    g_graphics->SetPixelStage(SRC_CONSTANT1, 0, SRC_NONE, 0, OP_NONE, OUT_CHANNEL1);
    g_graphics->SetPixelConstant(0, colour);
    g_graphics->EditMatrix(0).SetScaleQuatTranslate(size, q, position);   // 0x00451b50
    g_graphics->Draw(m_square, nullptr);
}

void SMBEditor::DrawCameraPoints()
{
    TileLevel* level = g_game->m_level;
    float size[2] = { level->m_boundsMax[0] - level->m_boundsMin[0], level->m_boundsMax[1] - level->m_boundsMin[1] };
    float centre[2] = { level->m_boundsMin[0] + size[0] * 0.5f, level->m_boundsMin[1] + size[1] * 0.5f };
    DrawShape(m_square, kRed, size, 0.0f, centre);
    const float pointSize[2] = { 10.0f, 10.0f };
    float* out = (float*)VertexBuffer_Lock(m_lines->streams[0]);   // 0x00515e60
    int vertices = 0;
    for (const CameraPoint* point = LevelCamera().m_first; point; point = point->next) {
        for (const CameraPoint* end : { (const CameraPoint*)point->prev, point }) {
            if (!point->prev || !out || vertices >= 200)
                break;
            out[vertices * 2] = end->position[0];
            out[vertices * 2 + 1] = end->position[1];
            ++vertices;
        }
    }
    VertexBuffer_Unlock(m_lines->streams[0]);   // 0x00515f50
    for (const CameraPoint* point = LevelCamera().m_first; point; point = point->next)
        DrawShape(g_fullscreenQuad, point == m_cameraPoint ? kGreen : kRed, pointSize, 0.0f, point->position);
    if (vertices > 0) {
        m_lines->primitiveCount = vertices / 2;
        m_lines->vertexCount = vertices;
        const float one[2] = { 1.0f, 1.0f }, zero[2] = {};
        DrawShape(m_lines, kYellow, one, 0.0f, zero);
    }
}

void SMBEditor::DrawLights()
{
    if (m_light) {
        const float size[2] = { m_light->radius, m_light->radius };
        DrawShape(m_square, kRed, size, 0.0f, m_light->position);
    }
    if (Lighting2D* lighting = g_game->m_lighting) {
        const float size[2] = { 10.0f, 10.0f };
        for (int i = 0; i < Lighting2D::MAX_LIGHTS; ++i) {
            const Light2D& light = lighting->Light(i);
            if (light.type != LIGHT_OFF)
                DrawShape(m_cross, kBlack, size, 0.0f, light.position);
        }
    }
    if (const Light2D* light = m_light ? m_light : m_brushLight) {
        int column, row;
        CellUnder(light->position, &column, &row);
        SetLabel(m_info[0], L"Grid: (%i, %i)", column, row);   // 0x004b0820
        SetLabel(m_info[1], L"Pos: (%.02f, %.02f, %.02f)", light->position[0], light->position[1], light->position[2]);
        SetLabel(m_info[2], L"Scale: (%.02f, %.02f)", light->radius, light->radius);
        SetLabel(m_info[3], L"Rot: %.02f deg", light->rotation * kDegrees);
    }
}

// The labels at the window's lower right.
void SMBEditor::DrawInfo()
{
    const float width = (float)g_window->Width(), height = (float)g_window->Height();
    for (int i = 0; i < 4; ++i) {
        m_info[i]->SetPosition(width * 0.5f - 5.0f, 10.0f - height * 0.44f + 30.0f * (float)i);
        m_info[i]->Draw();
    }
}

// 0x004ad620
void SMBEditor::Draw()
{
    Camera& camera = GameCamera();
    TileLevel* level = g_game->m_level;
    if (!g_keyboard || !g_mouse || !level)
        return;
    if (g_game->m_state != GAMESTATE_EDITOR) {
        if (g_game->m_state != GAMESTATE_GAME)
            return;
        camera.SetOrtho(240.0f, -240.0f, -426.5f, 426.5f, -1.0f, 1.0f);   // 0x005047e0
        camera.Apply(2);
        if (m_f1Clip)
            m_f1Clip->Render();
        camera.Apply(1);
        return;
    }
    camera.Apply(1);
    g_graphics->SetRenderState(RS_SRCBLEND, 4);
    g_graphics->SetRenderState(RS_DESTBLEND, 5);
    g_graphics->SetRenderState(RS_ZFUNC, 7);
    float pointer[4] = {};
    PointerAt(0.0f, pointer);
    const float tile[2] = { kTileSize, kTileSize };
    switch (m_mode) {
    case EDITMODE_TILES:
        DrawTiles();
        break;
    case EDITMODE_CAMERA:
        DrawCameraPoints();
        break;
    case EDITMODE_LIGHTS:
        DrawLights();
        break;
    case EDITMODE_ANIMALS:
        if (SMBAnimals* animals = Animals_Current()) {
            if (animals->HasType(m_animalType))
                animals->DrawType(m_animalType, pointer);   // 0x004d5950
        }
        if (m_animal)
            DrawShape(m_square, kGreen, tile, 0.0f, m_animal->Spawn());
        break;
    default:
        DrawPieceBrush();
        break;
    }

    // The rectangle being dragged.
    if (!m_waypoints && !m_pasting && g_mouse->m_buttons[MOUSE_LEFT].state == KEYSTATE_HELD && (Shift() || Ctrl()) &&
        !FormOpen()) {
        const float size[2] = { m_dragTo[0] - m_dragFrom[0], m_dragTo[1] - m_dragFrom[1] };
        const float centre[2] = { m_dragFrom[0] + size[0] * 0.5f, m_dragFrom[1] + size[1] * 0.5f };
        DrawShape(m_square, kWhite, size, 0.0f, centre);
    }
    // What the wheel changes.
    if (m_icon >= 0 && !m_snap && m_icons[m_icon]) {
        g_graphics->ClearPixelStages();
        g_graphics->ClearTexGens();
        int slot = g_graphics->SetTexture(0xff, m_icons[m_icon]);   // 0x004f2e50
        g_graphics->SetPixelStage(SRC_CONSTANT1, 0, SourceTexture(slot), 1, OP_MODULATE, OUT_RESULT);
        static const float kFaint[4] = { 1.0f, 1.0f, 1.0f, 0.1f };
        g_graphics->SetPixelConstant(0, kFaint);
        const float size[2] = { 40.0f, 40.0f };
        const float angle = 0.0f;
        g_graphics->EditMatrix(0).SetScaleRotateTranslate(size, &angle, pointer);
        g_graphics->Draw(g_fullscreenQuad, nullptr);
    }
    if (m_mode != EDITMODE_CAMERA && m_startPoint) {
        m_startPoint->m_position[0] = level->m_start[0];
        m_startPoint->m_position[1] = level->m_start[1];
        m_startPoint->Render();
    }

    camera.SetOrtho(240.0f, -240.0f, -426.5f, 426.5f, -1.0f, 1.0f);   // 0x005047e0
    camera.Apply(2);
    if (m_page)
        m_page->Render();
    if (m_f1Clip)
        m_f1Clip->Render();
    if (m_form)
        m_form->Render();
    DrawInfo();
    camera.Apply(1);
}

} // namespace SMB_1
