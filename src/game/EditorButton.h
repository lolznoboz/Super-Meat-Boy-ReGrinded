// A button of a clip that the mouse works (Super Meat World's screens, and
// the level editor's): its clip's frame 1 is how it looks, 2 under the
// pointer, 3 picked. A latched button (the editor's layers and modes) stays
// at 3.
#pragma once

namespace SMB_1 {

class FlashLibrary;
class FlashLibraryInstance;
class UITextField;

class EditorButton
{
public:
    typedef void (*Callback)(void* arg);

    // The element of clip `page` placed from clip `name`. A text field
    // (0x00681e10) takes the keyboard when clicked and has no frames.
    void Bind(FlashLibrary* library, FlashLibraryInstance* page, const char* name, bool textField = false);
    // 0x004b0290 (the click part)
    void OnClick(Callback fn, void* arg) { m_click = fn; m_clickArg = arg; }
    // The same: called while the pointer is on it.
    void OnHover(Callback fn, void* arg) { m_hover = fn; m_hoverArg = arg; }

    // Who works the buttons (a pad can't in the original).
    enum Pointer { MOUSE, PAD_ON_IT, PAD_ELSEWHERE };

    // 0x004b23f0 / 0x004b27e0
    void Update(Pointer pointer = MOUSE);
    // Picked and its callback called, as a click does.
    void Click();
    // Frame 2.
    void Highlight() { SetFrame(2); }
    // 0x004b1df0 and frame 1, or the keyboard given back.
    void Clear();
    // Frame 3, or the keyboard taken (vtable +0x18).
    void Select();

    // Stays picked until something else is clicked (+0x26).
    void SetLatched(bool latched);
    // A button that is off is not drawn and does nothing (+0x27).
    void SetEnabled(bool enabled);
    // 0x004aa9a0: the pointer is on it.
    bool Hit() const;

    FlashLibraryInstance* Element() const { return m_element; }
    UITextField*          Field() const { return m_field; }

private:
    void SetFrame(int frame);

    FlashLibraryInstance* m_element = nullptr;   // +0x08
    Callback              m_hover = nullptr;     // +0x0c
    void*                 m_hoverArg = nullptr;  // +0x18
    bool                  m_latched = false;     // +0x26
    bool                  m_enabled = true;      // +0x27
    int                   m_entry = -1;          // +0x28 the element's entry, while it is off
    Callback              m_click = nullptr;     // +0x14
    void*                 m_clickArg = nullptr;  // +0x20
    UITextField*          m_field = nullptr;     // of +0x2c's clip
};

} // namespace SMB_1
