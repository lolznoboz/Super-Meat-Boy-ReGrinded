#include "SMBEditorForms.h"
#include "Lighting2D.h"
#include "SMBAnimal.h"
#include "SMBEditor.h"
#include "SMBGameCamera.h"
#include "SMBPalette.h"
#include "SuperMeatBoy.h"
#include "engine/Animation.h"
#include "engine/Keyboard.h"
#include "engine/PopupMessage.h"
#include "engine/UITextField.h"
#include "platform/PlatformFile.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace SMB_1 {

static std::string Numbered(const char* format, int number)
{
    char name[32];
    snprintf(name, sizeof(name), format, number);
    return name;
}

// ---------------------------------------------------------------------------
// EditorForm

EditorForm::EditorForm(const EditorFormDesc& desc) : m_desc(desc)
{
    m_clip = g_editorLibrary->FindMovieClip(desc.clip);   // 0x00501800
    m_apply.Bind(g_editorLibrary, m_clip, "apply");
    m_cancel.Bind(g_editorLibrary, m_clip, "cancel");
    m_applyAll.Bind(g_editorLibrary, m_clip, "applytoall");
    m_apply.OnClick(
        [](void* arg) {
            EditorForm* form = (EditorForm*)arg;
            if (form->m_onApply)
                form->m_onApply(form);
        },
        this);
    m_cancel.OnClick([](void* arg) { ((EditorForm*)arg)->Close(); }, this);
    m_applyAll.OnClick(
        [](void* arg) {
            EditorForm* form = (EditorForm*)arg;
            if (form->m_onApplyAll)
                form->m_onApplyAll(form);
        },
        this);
    for (int i = 0; i < MAX_FIELDS; ++i)
        m_fields[i].Bind(g_editorLibrary, m_clip, Numbered("textfield%i", i + 1).c_str(), true);
}

void EditorForm::Open()
{
    if (g_editor->m_form || PopupMessage_IsOpen())
        return;
    if (g_keyboard)
        g_keyboard->SaveCallbacks(&m_savedKeys);   // 0x004f6aa0
    g_editor->EndHighlight();
    g_editor->m_form = this;
    m_closing = false;
    // The forms share their text fields, so all are set again.
    g_editorLibrary->SetText("formlabel", "%s", m_desc.title);
    g_editorLibrary->SetText("apply", "%s", m_desc.okText);
    g_editorLibrary->SetText("cancel", "%s", m_desc.cancelText);
    if (m_desc.applyAllText)
        g_editorLibrary->SetText("applytoall", "%s", m_desc.applyAllText);
    for (int i = 0; i < 5; ++i) {
        std::string name = Numbered("labeltext%i", i + 1);
        if (m_desc.labels[i])
            g_editorLibrary->SetText(name.c_str(), "%s", m_desc.labels[i]);
        if (FlashTextField* label = g_editorLibrary->FindTextField(name.c_str()))
            label->m_unk10 = 1;
    }
    for (EditorButton& field : m_fields) {
        if (!field.Field())
            continue;
        field.Field()->SetText(L"");   // 0x00503bb0
        field.Field()->m_enabled = true;
    }
    m_fields[0].Select();
}

void EditorForm::Fill(const EditorFormValues& values)
{
    if (g_editor->m_form != this)
        return;
    if (values.title)
        g_editorLibrary->SetText("formlabel", "%s", values.title);
    for (int i = 0; i < MAX_FIELDS && !values.labels.empty(); ++i) {
        std::string name = Numbered("labeltext%i", i + 1);
        const bool used = i < (int)values.labels.size();
        if (used)
            g_editorLibrary->SetText(name.c_str(), "%s", values.labels[i]);
        if (FlashTextField* label = g_editorLibrary->FindTextField(name.c_str()))
            label->m_unk10 = used ? 1 : 0;   // drawn
    }
    for (int i = 0; i < MAX_FIELDS; ++i) {
        UITextField* field = m_fields[i].Field();
        if (!field)
            continue;
        field->m_enabled = i < (int)values.values.size();
        if (!field->m_enabled)
            continue;
        const EditorFormValues::Value& value = values.values[i];
        wchar_t text[32];
        if (value.isFloat)
            swprintf(text, 32, L"%.02f", value.number);
        else
            swprintf(text, 32, L"%i", value.integer);
        field->SetText(text);
    }
}

void EditorForm::Update()
{
    m_apply.Update();
    m_cancel.Update();
    m_applyAll.Update();
    for (EditorButton& field : m_fields)
        field.Update();
    if (g_keyboard && g_keyboard->m_keys[0x6c].state == KEYSTATE_PRESSED && !m_closing)   // enter
        m_apply.Click();
    if (!m_closing)
        return;
    m_closing = false;
    for (EditorButton& field : m_fields)
        field.Clear();
    if (g_editor->m_form == this)
        g_editor->m_form = nullptr;
    if (g_keyboard)
        g_keyboard->RestoreCallbacks(&m_savedKeys);   // 0x004f6bf0
}

void EditorForm::Render()
{
    if (m_clip)
        m_clip->Render();
}

std::string EditorForm::Text(int index) const
{
    std::string text;
    if (const UITextField* field = m_fields[index].Field()) {
        for (wchar_t c : field->Text())
            text += (char)c;
    }
    return text;
}

float EditorForm::Float(int index) const { return (float)atof(Text(index).c_str()); }
int EditorForm::Int(int index) const { return atoi(Text(index).c_str()); }

// ---------------------------------------------------------------------------
// The forms with pictures

PickerForm::PickerForm(const EditorFormDesc& desc, const char* buttonFormat, const char* label,
                       const char* const* names, int count)
    : EditorForm(desc), m_label(label), m_names(names)
{
    for (int i = 0; i < count; ++i) {
        EditorButton* button = new EditorButton;
        button->Bind(g_editorLibrary, m_clip, Numbered(buttonFormat, i + 1).c_str());
        button->OnClick(   // 0x004a98f0, 0x004a8c50
            [](void* arg) {
                Choice* choice = (Choice*)arg;
                choice->form->m_picked = choice->index;
            },
            new Choice{ this, i });
        m_choices.push_back(button);
    }
}

void PickerForm::Update()
{
    for (EditorButton* choice : m_choices)
        choice->Update();
    for (int i = 0; i < (int)m_choices.size(); ++i)
        m_choices[i]->SetLatched(i == m_picked);
    g_editorLibrary->SetText(m_label, "%s", m_names[m_picked]);
    EditorForm::Update();
}

static const char* const kPaletteNames[] = { "Forest", "Hospital", "Salt Factory", "Hell", "Rapture",
                                             "The End", "8 Bit", "Gameboy", "4 Bit" };   // PTR_s_Forest_006f7468
static const char* const kPaletteFiles[] = { "forest.lp", "hospital.lp", "factory.lp", "hell.lp", "rapture.lp",
                                             "end.lp", "retro1.lp", "gb.lp", "4bit1.lp" };

NewLevelForm::NewLevelForm(const EditorFormDesc& desc) : PickerForm(desc, "ch%iicon", "labeltext4", kPaletteNames, 9) {}

void NewLevelForm::Open()
{
    EditorForm::Open();
    EditorFormValues values;
    values.Add(50);
    values.Add(40);
    Fill(values);
}

const char* NewLevelForm::PaletteFile() const { return kPaletteFiles[Picked()]; }

static const char* const kCharacterNames[] = {
    "Meat Boy", "8 Bit Meat Boy", "4 Bit Meat Boy", "Gameboy Meat Boy", "Bandage Girl", "Commander Video", "Jill",
    "Ogmo", "Flywrench", "The Kid", "Headcrab", "Machinarium", "Naija", "Runman", "VVVVVV", "Goo Ball", "Steve?",
    "Tofu Boy", "Meat Ninja", "Brownie",
};
static const int kCharacters[] = { 0, 1, 3, 2, 6, 11, 18, 24, 16, 22, 23, 21, 10, 12, 19, 13, 14, 20, 7, 5 };

CharacterForm::CharacterForm(const EditorFormDesc& desc) : PickerForm(desc, "charicon%i", "labeltext1", kCharacterNames, 20)
{
}

int CharacterForm::Character() const { return kCharacters[Picked()]; }

// ---------------------------------------------------------------------------
// The kinds of objects: what their fields mean, and what a new one has (the
// table at PTR_s_shooter1_006f6cf8)

struct ObjectDefaults
{
    float timeOffset, speed, interval, unk40;
    int   delay, shotSpeed;
};

struct ObjectKind
{
    const char* title;
    const char* labels[6];
    ObjectDefaults defaults;
};

static const ObjectKind kDefaultKind = {
    "Object Properties",
    { "Start Time", "Time Mod", "Float Prop 1", "Float Prop 2", "Int Prop 1", "Int Prop 2" },
    { 0.0f, 1.0f, 0.0f, 0.0f, 0, 0 },
};
static const ObjectKind kKeyKind = {
    "Key Properties",
    { "N/A", "N/A", "Break Speed", "N/A", "Start Block X", "Start Block Y" },
    { 0.0f, 0.75f, 0.0f, 0.0f, 0, 0 },
};
static const ObjectKind kShooterKind = {
    "Shooter Properties",
    { "N/A", "Shoot Speed", "Reload Time", "N/A", "Initial Delay", "N/A" },
    { 0.0f, 1.0f, 0.0f, 0.0f, 0, 0 },
};
static const ObjectKind kFanKind = {
    "Fan Properties",
    { "N/A", "N/A", "Power", "Distance", "N/A", "N/A" },
    { 0.0f, 1.5f, 370.0f, 350.0f, 0, 0 },
};
static const ObjectKind kOrbKind = {
    "Orb Properties",
    { "N/A", "N/A", "Outer Force", "Inner Force", "Outer Radius", "Inner Radius" },
    { 0.0f, 1.0f, -1800.0f, 0.0f, 0xaa, 0 },
};
static const ObjectKind kSwitchKind = {
    "Switch Properties",
    { "Delay", "Time Off", "Unlock Speed", "Time On", "Start Block X", "Start Block Y" },
    { -1.0f, 1.0f, 0.06f, 2.5f, 0, 0 },
};
static const ObjectKind kQuakeKind = {
    "Quake Emitter Properties",
    { "N/A", "N/A", "Shake Offset", "N/A", "Delay (in MS)", "Duration (in MS)" },
    { 0.0f, 6.0f, 3.0f, 0.0f, 0, 3000 },
};
static const ObjectKind kParticleKind = {
    "Particle Emitter Properties",
    { "N/A", "Max. Velocity", "Lifetime Max", "Delay Between Spawns", "Color (Hex to INT)", "Particles Per Frame" },
    { 7.0f, 250.0f, 1.0f, 0.0f, 0xfaffad, 8 },
};
static const ObjectKind kSmokeKind = {
    "Smoke Emitter Properties",
    { "N/A", "Time Between Spawns", "X Velocity", "Y Velocity", "Color (Hex to INT)", "Max Lifetime (in MS)" },
    { 0.0f, 0.08f, -15.0f, 60.0f, 0xc0c0c0, 1500 },
};
static const ObjectKind kLaserKind = {
    "Laser Properties",
    { "N/A", "N/A", "Time Off", "Time On", "N/A", "N/A" },
    { 0.0f, 1.0f, 1.5f, 1.5f, 0, 0 },
};

// 0x004aa1b0
static const ObjectKind* KindOf(const TileLevelSetPiece* piece)
{
    static const struct { const char* clip; const ObjectKind* kind; } kKinds[] = {
        { "particle", &kParticleKind }, { "quake", &kQuakeKind },         { "smoke", &kSmokeKind },
        { "shooter1", &kShooterKind },  { "shooter2", &kShooterKind },    { "cannon", &kShooterKind },
        { "buttholeidle", &kShooterKind }, { "turret1idle", &kShooterKind }, { "launcher2shoot", &kShooterKind },
        { "lazeroff", &kLaserKind },    { "hominglazeron", &kLaserKind }, { "key", &kKeyKind },
        { "switchidle", &kSwitchKind }, { "orb", &kOrbKind },             { "fan", &kFanKind },
    };
    SMBPalette* palette = SMBPalette_Current();
    if ((piece->m_id & 0x3000) != 0x3000 || !palette || !palette->ObstacleLibrary())
        return &kDefaultKind;
    int clip = piece->m_id & 0xff;
    if (clip >= palette->ObstacleLibrary()->NumClips())
        return &kDefaultKind;
    const char* name = palette->ObstacleLibrary()->Name(clip);
    for (const auto& entry : kKinds) {
        if (strcmp(entry.clip, name) == 0)
            return entry.kind;
    }
    return &kDefaultKind;
}

void EditorKind_SetDefaults(TileLevelSetPiece* piece)
{
    const ObjectKind* kind = KindOf(piece);
    if (kind == &kDefaultKind)
        return;
    piece->m_timeOffset = kind->defaults.timeOffset;
    piece->m_speed = kind->defaults.speed;
    piece->m_interval = kind->defaults.interval;
    piece->m_unk40 = kind->defaults.unk40;
    piece->m_delay = kind->defaults.delay;
    piece->m_shotSpeed = kind->defaults.shotSpeed;
}

// ---------------------------------------------------------------------------
// The editor's forms

void SMBEditor::CreateForms()
{
    m_newForm = new NewLevelForm({ "newlevel", "New Level", { "Width", "Height", "Palette" }, "Ok", "Cancel", nullptr });
    m_newForm->OnApply([](EditorForm* form) {   // 0x004a9140
        int width = form->Int(0) & 0xffff, height = form->Int(1) & 0xffff;
        // (The original does not look at the size.)
        if (width < 1 || height < 1 || width > 1000 || height > 1000) {
            Editor_Notice(L"New Level", L"The width and height must be\nfrom 1 to 1000");
            return;
        }
        g_editor->NewLevel(width, height, static_cast<NewLevelForm*>(form)->PaletteFile());
        form->Close();
    });

    auto apply = [](EditorForm* form) {
        g_editor->ApplyProperties();
        form->Close();
    };
    m_objectForm = new EditorForm({ "objectprops", "Object Properties", {}, "Apply", "Cancel", nullptr });
    m_objectForm->OnApply(apply);
    m_animalForm = new EditorForm(
        { "animalprops", "Animal Properties", { "Init. Velocity", "Gravity" }, "Apply", "Cancel", nullptr });
    m_animalForm->OnApply(apply);
    m_lightForm = new EditorForm({ "lightprops", "Light Properties", { "Red", "Green", "Blue" }, "Ok", "Cancel", nullptr });
    m_lightForm->OnApply(apply);
    m_cameraForm = new EditorForm({ "cameraprops", "Camera Properties", { "Start Time", "Zoom" }, "Ok", "Cancel", nullptr });
    m_cameraForm->OnApply(apply);

    m_layerForm = new EditorForm({ "layerprops", "Layer Properties", { "Red", "Green", "Blue", "Alpha", "Amount" },
                                   "Apply", "Cancel", "Apply To All" });
    m_layerForm->OnApply([](EditorForm* form) {
        g_editor->ApplyLayerForm(false);
        form->Close();
    });
    m_layerForm->OnApplyAll([](EditorForm* form) {
        g_editor->ApplyLayerForm(true);
        form->Close();
    });

    m_loadForm = new EditorForm({ "saveload", "Load Level", {}, "Ok", "Cancel", nullptr });
    m_loadForm->OnApply([](EditorForm* form) {   // 0x004a90b0
        form->Close();
        g_game->LoadSMBLevel(form->Text(0).c_str());
    });
    m_saveForm = new EditorForm({ "saveload", "Save Level", {}, "Ok", "Cancel", nullptr });
    m_saveForm->OnApply([](EditorForm* form) {   // 0x004a96b0
        form->Close();
        g_editor->Save(form->Text(0).c_str(), false);
    });

    // F10 (0x004ba8b0; a window of the engine's own in the original).
    m_resizeForm = new EditorForm({ "cameraprops", "Resize Level", { "Width", "Height" }, "Ok", "Cancel", nullptr });
    m_resizeForm->OnApply([](EditorForm* form) {
        form->Close();
        int width = form->Int(0), height = form->Int(1);
        if (width <= 1000 && height <= 1000)
            g_editor->Resize(width, height);
    });

    m_characterForm = new CharacterForm({ "charform", "Select Character", { "None" }, "Ok", "Cancel", nullptr });
    m_characterForm->OnApply([](EditorForm* form) {   // 0x004a8d30
        g_game->SetCharacter(static_cast<CharacterForm*>(form)->Character());
        form->Close();
    });
}

void SMBEditor::OpenLayerForm()
{
    m_layerForm->Open();
    if (m_form != m_layerForm)
        return;
    const LevelRenderLayer* layer = g_game->m_level->Layer(m_layer);
    EditorFormValues values;
    for (float c : layer->m_color)
        values.Add((int)(c * 255.0f + 0.5f));   // (the original rounds down, losing 1 each time)
    values.Add(layer->m_shaderParam);
    m_layerForm->Fill(values);
}

void SMBEditor::ApplyLayerForm(bool all)
{
    for (int i = 0; i < TileLevel::NUM_LAYERS; ++i) {
        if (!all && i != m_layer)
            continue;
        LevelRenderLayer* layer = g_game->m_level->Layer(i);
        for (int c = 0; c < 4; ++c)
            layer->m_color[c] = (float)m_layerForm->Int(c) / 255.0f;
        layer->m_shaderParam = m_layerForm->Float(4);
    }
}

void SMBEditor::OpenLightForm()
{
    const Light2D* light = m_light ? m_light : m_brushLight;
    if (m_mode != EDITMODE_LIGHTS || !light)
        return;
    m_lightForm->Open();
    EditorFormValues values;
    for (int c = 0; c < 3; ++c)
        values.Add((int)(light->colour[c] * 255.0f + 0.5f));
    m_lightForm->Fill(values);
}

void SMBEditor::OpenCameraForm()
{
    if (m_mode != EDITMODE_CAMERA || !m_cameraPoint)
        return;
    m_cameraForm->Open();
    EditorFormValues values;
    values.Add(m_cameraPoint->time);
    values.Add(m_cameraPoint->position[2]);
    m_cameraForm->Fill(values);
}

void SMBEditor::OpenResizeForm()
{
    m_resizeForm->Open();
    EditorFormValues values;
    values.Add((int)g_game->m_level->m_width);
    values.Add((int)g_game->m_level->m_height);
    m_resizeForm->Fill(values);
}

void SMBEditor::OpenPropertiesForm()
{
    EditorFormValues values;
    if (m_mode == EDITMODE_ANIMALS && m_animal) {
        m_animalForm->Open();
        values.Add(m_animal->SpawnVelocity()[0]);
        values.Add(m_animal->SpawnVelocity()[1]);
        values.Add(m_animal->SpawnGravity()[0]);
        values.Add(m_animal->SpawnGravity()[1]);
        m_animalForm->Fill(values);
    } else if ((m_mode == EDITMODE_OBJECTS || m_mode == EDITMODE_ANIPROPS) && !m_selected.empty()) {
        const TileLevelSetPiece* piece = m_selected[0];
        const ObjectKind* kind = KindOf(piece);
        m_objectForm->Open();
        values.title = kind->title;
        values.labels.assign(kind->labels, kind->labels + 6);
        values.Add(piece->m_timeOffset);
        values.Add(piece->m_speed);
        values.Add(piece->m_interval);
        values.Add(piece->m_unk40);
        values.Add((int)piece->m_delay);
        values.Add((int)piece->m_shotSpeed);
        m_objectForm->Fill(values);
    }
}

void SMBEditor::ApplyProperties()
{
    if (m_mode == EDITMODE_LIGHTS) {
        Light2D* light = m_light ? m_light : m_brushLight;
        if (!light)
            return;
        for (int c = 0; c < 3; ++c)
            light->colour[c] = (float)m_lightForm->Int(c) / 255.0f;
        light->type = LIGHT_POINT;
    } else if (m_mode == EDITMODE_CAMERA) {
        if (!m_cameraPoint)
            return;
        m_cameraPoint->time = m_cameraForm->Float(0);
        m_cameraPoint->position[2] = m_cameraForm->Float(1);
    } else if (m_mode == EDITMODE_ANIMALS) {
        if (!m_animal)
            return;
        for (int i = 0; i < 2; ++i) {
            m_animal->SpawnVelocity()[i] = m_animalForm->Float(i);
            m_animal->SpawnGravity()[i] = m_animalForm->Float(i + 2);
        }
    } else if (!m_selected.empty()) {
        TileLevelSetPiece* piece = m_selected[0];
        piece->m_timeOffset = m_objectForm->Float(0);
        piece->m_speed = m_objectForm->Float(1);
        piece->m_interval = m_objectForm->Float(2);
        piece->m_unk40 = m_objectForm->Float(3);
        piece->m_delay = m_objectForm->Int(4);
        piece->m_shotSpeed = m_objectForm->Int(5);
    }
}

// 0x004b3c90: without Steam (which this version does not use) the original
// uploads nothing either.
void SMBEditor::NeedsSteam()
{
    Editor_Notice(L"Steam Login Required", L"You must be logged into \nSteam in order to use this feature");
}

// The original opens http://supermeatboy.com/forum in Steam's overlay.
void SMBEditor::ShowHelp()
{
    Editor_Notice(L"Editor Help",
                  L"Left click places, right click erases\nShift + drag selects, Ctrl + drag deselects\n"
                  L"Mouse wheel changes the brush\nW A S D Q E move the view\nB sets the start, F9 saves");
}

// 0x004af5c0
void SMBEditor::Save(const char* name, bool quiet)
{
    const bool notice = !quiet && g_game->m_state == GAMESTATE_EDITOR;
    // A name that is a path would be written elsewhere.
    bool ok = name[0] != 0 && !strpbrk(name, "\\/:*?\"<>|") && g_game->m_level;
    if (ok) {
        EndHighlight();
        // The light that follows the pointer is not the level's yet.
        const bool brush = m_brushLight != nullptr;
        DropBrushLight();
        std::string path = std::string("Levels/") + name + ".smbl";
        ok = g_game->m_level->Save(path.c_str(), SMBPalette_Current()->Name().c_str(), 7, WriteLevelTrailer);
        if (brush)
            NewBrushLight();
    }
    if (ok)
        m_levelName = name;
    if (!ok)   // (the original says nothing when quiet)
        Editor_Notice(L"Save Level", L"Failed to Save Level");
    else if (notice)
        Editor_Notice(L"Save Level", L"Level Saved");
}

} // namespace SMB_1
