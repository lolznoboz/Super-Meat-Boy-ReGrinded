// The level editor's boxes with text fields: clips of editor.am with up to
// five labels, ten fields and the buttons "apply", "cancel" and
// "applytoall". One is open at a time, and takes the keyboard.
#pragma once

#include "EditorButton.h"

#include <string>
#include <vector>

namespace SMB_1 {

class TileLevelSetPiece;

// 0x24 bytes, on the stack of 0x004a2d30.
struct EditorFormDesc
{
    const char* clip;
    const char* title;
    const char* labels[5];
    const char* okText;
    const char* cancelText;
    const char* applyAllText;
};

// What a form shows (0x14 bytes): its title and labels (none: as the form
// was made) and its fields.
struct EditorFormValues
{
    struct Value
    {
        bool  isFloat;
        float number;
        int   integer;
    };
    const char* title = nullptr;
    std::vector<const char*> labels;
    std::vector<Value> values;

    void Add(float value) { values.push_back({ true, value, 0 }); }
    void Add(int value) { values.push_back({ false, 0.0f, value }); }
};

class EditorForm
{
public:
    enum { MAX_FIELDS = 10 };

    // 0x004a1ab0
    explicit EditorForm(const EditorFormDesc& desc);
    virtual ~EditorForm() {}

    void OnApply(void (*fn)(EditorForm* form)) { m_onApply = fn; }
    void OnApplyAll(void (*fn)(EditorForm* form)) { m_onApplyAll = fn; }

    // 0x004a5930: empty, with the keyboard in its first field.
    virtual void Open();
    // 0x004b02f0, 0x004b06c0
    void Fill(const EditorFormValues& values);
    // 0x004b2460
    virtual void Update();
    void Render();
    // At the end of this step (+0x68).
    void Close() { m_closing = true; }

    // 0x004a9fc0: what field `index` has.
    std::string Text(int index) const;
    float Float(int index) const;   // 0x0044b8b0
    int   Int(int index) const;     // 0x0044b8d0

protected:
    FlashLibraryInstance* m_clip = nullptr;   // +0x04
    EditorButton m_apply;                     // +0x08
    EditorButton m_cancel;                    // +0x0c
    EditorButton m_applyAll;                  // +0x10
    EditorButton m_fields[MAX_FIELDS];        // +0x14
    EditorFormDesc m_desc;                    // the labels +0x40, the title +0x44
    bool  m_closing = false;                  // +0x68
    void* m_savedKeys = nullptr;              // +0x6c
    void (*m_onApply)(EditorForm*) = nullptr;
    void (*m_onApplyAll)(EditorForm*) = nullptr;
};

// A form with a row of pictures, one of them picked.
class PickerForm : public EditorForm
{
public:
    // The buttons are named by `buttonFormat`; label `label` has the name
    // of the one picked.
    PickerForm(const EditorFormDesc& desc, const char* buttonFormat, const char* label, const char* const* names,
               int count);
    void Update() override;
    int  Picked() const { return m_picked; }

private:
    struct Choice { PickerForm* form; int index; };
    std::vector<EditorButton*> m_choices;   // +0x70
    const char*        m_label;
    const char* const* m_names;
    int                m_picked = 0;        // +0x98, +0xc0 (the button in the original)
};

// "New Level": its size and palette (0x004a2ad0, 0x004b26e0).
class NewLevelForm : public PickerForm
{
public:
    explicit NewLevelForm(const EditorFormDesc& desc);
    void Open() override;                // 0x004a91d0: 50 x 40
    const char* PaletteFile() const;     // 0x004aa320
};

// "Select Character" (0x004a28d0, 0x004b25e0).
class CharacterForm : public PickerForm
{
public:
    explicit CharacterForm(const EditorFormDesc& desc);
    int Character() const;               // 0x004aa2d0
};

// 0x004b0fb0: what a new object of its kind (a shooter, a key ...) starts
// with.
void EditorKind_SetDefaults(TileLevelSetPiece* piece);

} // namespace SMB_1
