// Flash-style animation libraries (Src\Animation.cpp).
//
// A FlashLibrary is one .am file: named movie clips (timelines of keys,
// each key a list of placed symbols), text fields, and bitmap symbols that
// index a texture atlas. The atlas (<name>.tp + <name>_coords.itx next to
// the .am) loads on a Loader thread. Clips are played through
// FlashLibraryInstances, which FindMovieClip creates.
//
// File layout: see docs/FORMATS.md (.am). The runtime structures below
// keep the original field offsets in comments.
#pragma once

#include "Matrix.h"
#include "RenderLayer.h"
#include "Audio.h"
#include "Bounds.h"
#include "Texture.h"

#include <stdint.h>
#include <atomic>
#include <string>
#include <vector>

namespace SMB_1 {

class FlashLibrary;
class FontEmitter;
class UITextField;

enum FlashEntryType
{
    FLASH_SYMBOL = 0,
    FLASH_MOVIECLIP = 1,
    FLASH_TEXTFIELD = 2,
    FLASH_EDITABLE_TEXTFIELD = 4,
};

class FlashLibraryInstance;

// DAT_0070acb4 / DAT_006f79bc: how the 16:9 art is fitted to the screen
// (0 as is; 1 / 2 stretched vertically / horizontally by 1 + g_aspectExtra).
extern int   g_aspectMode;
extern float g_aspectExtra;

class FlashLibraryEntry
{
public:
    virtual ~FlashLibraryEntry() {}
    // vtable slot 1: draws the entry at `time` (seconds into its own
    // timeline) with the accumulated colour transform. `placement` is the
    // instance or element being drawn; MATRIX 0 already holds its
    // transform.
    virtual void Draw(float time, const float* colorOffset, const float* colorMult,
                      FlashLibraryInstance* placement) {}
    // vtable slot 2: the entry's bounds at `time` in its own space, grown
    // into `min` / `max`. Entries with nothing to measure (text fields,
    // 0x00501130) give an empty box at the origin.
    virtual void GetBounds(float time, float* min, float* max)
    {
        (void)time;
        min[0] = min[1] = 0.0f;
        max[0] = max[1] = 0.0f;
    }
    // vtable slot 3: whether the entry, drawn at `time` with transform
    // `world`, touches `other`. `mode` is the placing element's hit shape
    // (1 circle, 2 box, 0 none). Text fields never hit (0x00502700).
    virtual bool HitTest(float time, const Bounds2D& other, uint32_t mode, const Matrix44& world) { return false; }

    FlashLibrary* m_library = nullptr;   // +0x04
    int           m_type = 0;            // +0x08
};

class FlashLibraryInstance;
typedef FlashLibraryInstance FlashElement;   // a placed symbol in a key

struct FlashKey   // 0x20 bytes
{
    float         duration = 0;    // +0x00 seconds
    float         startTime = 0;   // +0x04 within the layer
    uint32_t      tween = 0;       // +0x08 1 = interpolate to the next key
    int32_t       sound[3] = { -1, -1, -1 }; // +0x0c sound table indices
    int           numElements = 0; // +0x18
    FlashElement* elements = nullptr; // +0x1c
};

struct FlashLayer   // 0x0c bytes
{
    int       numKeys = 0;     // +0x00
    int       unk04 = 0;
    FlashKey* keys = nullptr;  // +0x08
};

class FlashMovieClip : public FlashLibraryEntry   // 0x38 bytes
{
public:
    FlashMovieClip() { m_type = FLASH_MOVIECLIP; }
    ~FlashMovieClip() override;

    // 0x00503480: pushes MATRIX 0 so the clip's elements draw inside it.
    void Draw(float time, const float* colorOffset, const float* colorMult,
              FlashLibraryInstance* placement) override;

    // 0x005036b0: wraps (looping) or clamps `time`, then draws the key
    // under it on every layer, tweening towards the next key.
    void DrawTimeline(float time, const float* colorOffset, const float* colorMult,
                      FlashLibraryInstance* placement);

    // 0x005010e0 -> 0x00501160: the bounds of the elements under `time`
    // (wrapped for a looping clip) on every layer.
    void GetBounds(float time, float* min, float* max) override;

    // 0x005009f0: the `skip`-th element (counting from 0) placed from
    // entry `entryIndex`, searching every layer's keys; NULL if none.
    FlashElement* FindElement(int entryIndex, int skip = 0) const;

    // 0x00501600: the key of `layer` containing `time` (and the one after
    // it). Returns the end time of the key found.
    static double FindKey(const FlashLayer& layer, double time, FlashKey** key, FlashKey** next);

    // 0x005024f0 -> 0x00502710: tests the elements under `time` that have
    // a hit shape, and every nested clip.
    bool HitTest(float time, const Bounds2D& other, uint32_t mode, const Matrix44& world) override;

    int         m_loops = 0;          // +0x10 flags & 1
    int         m_playing = 1;        // +0x14 cleared when a one-shot clip reaches its end
    float       m_duration = 0;       // +0x18 longest layer
    float       m_width = 0;          // read from the file; where the original keeps
    float       m_height = 0;         // them is not visible in the export
    int         m_numLayers = 0;      // +0x24 flags >> 1
    FlashLayer* m_layers = nullptr;   // +0x28 bottom layer first
    double      m_lastTime = -1.0;    // +0x30 time drawn last
};

// A clip whose name contains "textfield" (0x40 bytes).
class FlashEditableTextField : public FlashMovieClip
{
public:
    FlashEditableTextField();   // 0x004fe900
    ~FlashEditableTextField() override;

    // 0x00503110: the clip, then the text typed in it.
    void Draw(float time, const float* colorOffset, const float* colorMult,
              FlashLibraryInstance* placement) override;

    UITextField* Field() const { return m_textField; }

private:
    UITextField* m_textField;   // +0x38
    int          m_unk3c = 1;
};

// A "*_ftex" text field: text drawn with g_font (0x14 bytes).
class FlashTextField : public FlashLibraryEntry
{
public:
    explicit FlashTextField(int alignment);   // 0x004fed40
    ~FlashTextField() override;

    // 0x005035e0: draws the text at the placement's position, sized by
    // its x scale and coloured by the colour transform.
    void Draw(float time, const float* colorOffset, const float* colorMult,
              FlashLibraryInstance* placement) override;
    // 0x00503c90: puts `format` (wide printf format) in the field; NULL
    // clears it.
    void SetText(const wchar_t* format, ...);
    // 0x00503c40: the same with a narrow format.
    void SetTextA(const char* format, ...);

    FontEmitter* m_emitter = nullptr;   // +0x0c
    int          m_unk10 = 1;           // +0x10
};

// A bitmap: an index into the library's texture atlas (0x18 bytes).
class FlashSymbol : public FlashLibraryEntry
{
public:
    FlashSymbol() { m_type = FLASH_SYMBOL; }

    // 0x005034c0: one textured quad, the atlas sprite scaled to the
    // symbol's size, tinted by the colour transform.
    void Draw(float time, const float* colorOffset, const float* colorMult,
              FlashLibraryInstance* placement) override;

    // 0x00501100: the box from -size to +size.
    void GetBounds(float time, float* min, float* max) override;

    // 0x00502520: mode 1 a circle as wide as the larger side, mode 2 a box
    // half the drawn size, turned with the symbol.
    bool HitTest(float time, const Bounds2D& other, uint32_t mode, const Matrix44& world) override;

    float m_halfWidth = 0, m_halfHeight = 0;   // +0x0c? copied by 0x004555e0
    int   m_bitmap = 0;                        // +0x14 (symbol index >> 1) - number of clips
};

// A playing copy of a library entry (0x98 bytes). The same structure is
// used for the elements placed in a clip's keys, which is why it carries
// tween links.
class FlashLibraryInstance : public RenderLayerObject
{
public:
    FlashLibraryInstance();                                  // 0x004feab0
    FlashLibraryInstance(FlashLibrary* library, int entry);  // 0x00501800 (inlined)
    // 0x004ff4f0: the sounds its timeline started at its position stop.
    ~FlashLibraryInstance() override;

    // 0x00503240 (vtable slot 1): draws the entry at the instance's
    // position, scale and rotation and advances its time.
    void Render() override;

    // 0x00503d10: draws an element of a key. `tween` (0..1) interpolates
    // towards m_next.
    void DrawElement(float time, float tween, const float* colorOffset, const float* colorMult);

    // 0x00502120: whether the entry, at the instance's time, position,
    // scale and rotation, touches `other`.
    bool HitTest(const Bounds2D& other) const;
    // 0x005021e0: the same for an element of a key, inside `parent`.
    bool HitTestElement(const Bounds2D& other, float time, const Matrix44& parent, float tween) const;

    // 0x00500b00: grows `min` / `max` by the element's entry, measured at
    // `time` less the element's start and turned into the clip's space.
    void GrowBounds(float time, float* min, float* max, float tween) const;
    // 0x005014b0: the half width and half height of the entry at the
    // instance's time, and the centre of its box turned by the instance's
    // scale and rotation (both 0 for a text field).
    void GetExtents(float* halfWidth, float* halfHeight, float* centre) const;

    // 0x005028e0: true while a one-shot clip has not reached its end (and
    // always for looping clips).
    bool IsPlaying() const;
    // 0x00503900: back to the start of the timeline.
    void Restart();
    // 0x00501da0: jumps to frame `frame` (at the library's frame rate).
    void SetFrame(int frame);
    // 0x00501d30: plays on from frame `frame`.
    void PlayFrom(int frame);

    int           m_entry = -1;         // +0x10 entry (clip or symbol) index
    int           m_visible = 1;        // +0x14
    uint8_t       m_flip = 0;           // +0x18 1 / 2: stretch for the screen aspect (0x00503a90)
    float         m_flipOffset = 0;     // +0x1c x added when stretched
    FlashLibrary* m_library = nullptr;  // +0x20
    float         m_position[3] = {};   // +0x24 x, y, z
    float         m_unk30 = 0;          // +0x30
    float         m_scale[2] = { 1.0f, 1.0f };   // +0x34
    float         m_skew[2] = {};       // +0x3c radians; equal for a plain rotation
    float         m_pivot[2] = {};      // +0x44
    float         m_time = 0;           // +0x4c seconds into the timeline
    float         m_startTime = 0;      // +0x50 elements: start of their tween chain
    double        m_lastStep = 0;       // +0x58 step added on the last frame
    float         m_speed = 1.0f;       // +0x60
    float         m_colorOffset[4] = {};   // +0x64 added (r, g, b, a)
    float         m_colorMult[4] = { 1.0f, 1.0f, 1.0f, 1.0f };   // +0x74 multiplied
    uint32_t      m_hidden = 0;         // +0x84 instances: not drawn; elements: file flags,
                                        //       the hit shape (1 circle, 2 box)
    FlashLibraryInstance* m_next = nullptr;   // +0x88 same symbol in the next key
    FlashLibraryInstance* m_prev = nullptr;   // +0x8c same symbol in the previous key
    int           m_unk90 = 0;          // +0x90
    int           m_playState = 1;      // +0x94 1 playing, 2 held by the pause, 0 stopped
};

// DAT_0070c038: 1 while the game is paused. A playing instance of a
// library without m_ignorePause holds its time (m_playState 2) until it is
// cleared.
extern int g_flashPaused;
// 0x00502ae0
inline void Flash_SetPaused(int paused) { g_flashPaused = paused; }

// DAT_0070c040: where the sounds of the clips drawn now play (x, y, z, w),
// for the distance volume. Render points it at the instance's position
// unless the caller set one, and clears it afterwards.
extern const float* g_soundPosition;
// 0x00502d70
inline void Flash_SetSoundPosition(const float* position) { g_soundPosition = position; }

class FlashLibrary
{
public:
    // 0x004fd200: logs "Creating Animation Library: %s" ... "Animation
    // Library: %s Loaded Successfully in %i milliseconds".
    explicit FlashLibrary(const char* path);
    ~FlashLibrary();

    // 0x00501800: logs "Finding Movie Clip: %s". Returns a new instance of
    // the clip, or NULL.
    FlashLibraryInstance* FindMovieClip(const char* name);

    // 0x00501a60: the text field `name` + "" / "_c" / "_r" / "_l" + "_ftex".
    FlashTextField* FindTextField(const char* name);

    // 0x005016b0
    FlashLibraryEntry* Entry(int index) const;

    // 0x00501760: a new instance of entry `index` (no log line).
    FlashLibraryInstance* CreateInstance(int index);
    // 0x00501280: the index of clip `name`, or -1.
    int FindClipIndex(const char* name) const;
    // 0x00503cd0: puts printf-style `format` in text field `name`, if the
    // library has it.
    void SetText(const char* name, const char* format, ...);

    int         NumClips() const      { return m_numClips; }
    int         NumTextFields() const { return m_numTextFields; }
    const char* Name(int i) const     { return m_namePtrs[i]; }
    TextureAtlas* Atlas() const       { return m_atlas; }
    float       Fps() const           { return m_fps; }

    // +0x70: 1 keeps the library's clips (and their sounds) playing while
    // the game is paused.
    uint8_t     m_ignorePause = 0;

    // +0x00 flags. LIBRARY_SOUNDS (set at load): the clips' keys play
    // their sounds. 0x005009e0 sets flags, 0x005009d0 clears them.
    enum { LIBRARY_SOUNDS = 1 };
    void SetFlags(uint32_t flags)   { m_flags |= flags; }
    void ClearFlags(uint32_t flags) { m_flags &= ~flags; }
    bool PlaysSounds() const        { return (m_flags & LIBRARY_SOUNDS) != 0; }

    // 0x00502af0: plays one sound, picked at random, of sound set `set`
    // at `position` (NULL: none). Returns the new (device-owned) sound.
    SoundInstance* PlayKeySound(int set, const float* position);
    int         LoaderGroup() const   { return m_loaderGroup; }

    // 0x00503b50: binds bitmap `bitmap` of the atlas with linear filtering.
    // Returns -1 if there is nothing to draw (see TextureAtlas::Bind).
    int BindBitmap(int bitmap);

private:
    // 0x00501320: finds clip `name` and returns the symbol of its first
    // layer's first key's first element, if that is a bitmap; else -1.
    int FindMarkerSymbol(const char* name);

    // 0x005005f0 (Loader job): loads <dir>/<base>.tp texture 0 (and
    // the images of any further sheets, not in the original) and
    // <dir>/<base>_coords.itx into m_atlas.
    static void LoadTexturesJob(void* library);
    // 0x005005c0 / 0x00500990: device-created / device-released callbacks.
    void StartTextureLoad();
    void ReleaseTextures();

    // 0x00500260: finds audio/sfx/<name>.wav (or audio/<name>.wav for
    // "_music" names) and creates a cue. Returns true if the file exists.
    bool LoadSound(const char* name);

    uint32_t            m_flags = LIBRARY_SOUNDS;   // +0x00
    TextureAtlas*       m_atlas = nullptr;       // +0x04 (through an 8-byte holder)
    std::vector<FlashLibraryEntry*> m_entries;   // +0x20 count, +0x30 data
    int                 m_numClips = 0;          // +0x3c
    int                 m_numTextFields = 0;     // +0x40
    std::string         m_path;                  // +0x44
    char*               m_names = nullptr;       // +0x5c
    const char**        m_namePtrs = nullptr;    // +0x60 clips, then text fields
    float               m_fps = 0;               // +0x64
    std::atomic<int>    m_loaderGroup{ 0 };      // +0x68 -1 once the pictures are there
    int                 m_unk6c = 0;             // +0x6c
    std::vector<std::vector<AudioCue*>> m_sounds;  // +0x74 one cue set per sound name (0x34 bytes each)
    int                 m_currentCueSet = -1;    // +0x7c
    int                 m_dotSymbol = -1;        // +0x84 marker clip "dot"
    int                 m_dot1Symbol = -1;       // +0x88 marker clip "dot1"
};

// Not in the original: a library that is needed soon starts to load on a
// thread of its own, sounds and pictures too, while the animation before it
// plays. FlashLibrary_Open then hands it over, or loads it if nobody asked
// for it ahead. Only where the archives stay on the disk does this do
// anything; elsewhere loading takes no time.
void FlashLibrary_LoadAhead(const char* path);
FlashLibrary* FlashLibrary_Open(const char* path);

// Clip events (Src\Animation.cpp, the list at DAT_0070c074): a callback
// run once a clip has stopped playing, or once `*timer` reaches `time`.
// 0x14 bytes each.
typedef void (*ClipEventCallback)(FlashLibraryInstance* clip, void* arg);
struct ClipEvent
{
    ClipEventCallback     callback = nullptr;   // +0x00
    void*                 arg = nullptr;        // +0x04
    FlashLibraryInstance* clip = nullptr;       // +0x08
    float                 time = 0.0f;          // +0x0c
    const float*          timer = nullptr;      // +0x10 NULL: wait for the clip
};
// 0x004fffa0
void ClipEvents_Add(const ClipEvent& event);
// 0x005040f0 (each engine step): runs and removes the events that are due.
void ClipEvents_Run();
// 0x00502d80: drops every event.
void ClipEvents_Clear();
// 0x00503040: drops the events waiting on `clip`.
void ClipEvents_RemoveClip(const FlashLibraryInstance* clip);

// 0x005013e0: a clip's length in seconds (0 for anything else).
float ClipLength(const FlashLibraryEntry* entry);

} // namespace SMB_1
