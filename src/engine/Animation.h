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

#include "RenderLayer.h"

#include <stdint.h>
#include <string>
#include <vector>

namespace SMB_1 {

class FlashLibrary;
class FontEmitter;
class TextureAtlas;

enum FlashEntryType
{
    FLASH_SYMBOL = 0,
    FLASH_MOVIECLIP = 1,
    FLASH_TEXTFIELD = 2,
    FLASH_EDITABLE_TEXTFIELD = 4,
};

class FlashLibraryEntry
{
public:
    virtual ~FlashLibraryEntry() {}
    FlashLibrary* m_library = nullptr;   // +0x04
    int           m_type = 0;            // +0x08
};

// One placed symbol in a key (0x98 bytes).
struct FlashElement
{
    uint32_t      symbol = 0;            // +0x10 entry index in the library
    FlashLibrary* library = nullptr;     // +0x20
    float         x = 0, y = 0;          // +0x24
    float         scaleX = 0, scaleY = 0;// +0x34
    float         skewX = 0, skewY = 0;  // +0x3c radians
    float         pivotX = 0, pivotY = 0;// +0x44
    float         chainStart = 0;        // +0x50 start time of the first key in its tween chain
    float         colorOffset[4] = {};   // +0x64 r, g, b, a  (file value / 255)
    float         colorPercent[4] = {};  // +0x74 r, g, b, a  (file value / 100)
    uint32_t      flags = 0;             // +0x84
    FlashElement* next = nullptr;        // +0x88 same symbol in the next key
    FlashElement* prev = nullptr;        // +0x8c same symbol in the previous key
};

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

    int         m_loops = 0;          // +0x10 flags & 1
    int         m_unk14 = 1;          // +0x14
    float       m_duration = 0;       // +0x18 longest layer
    float       m_width = 0;          // read from the file; where the original keeps
    float       m_height = 0;         // them is not visible in the export
    int         m_numLayers = 0;      // +0x24 flags >> 1
    FlashLayer* m_layers = nullptr;   // +0x28 bottom layer first
    double      m_unk30 = -1.0;       // +0x30
};

// A clip whose name contains "textfield" (0x40 bytes).
class FlashEditableTextField : public FlashMovieClip
{
public:
    FlashEditableTextField() { m_type = FLASH_EDITABLE_TEXTFIELD; }
    // +0x38: a UITextField (0x0051d880, Src\UILabel.cpp-style UI element).
    // TODO: created when the UI form elements are rebuilt.
    void* m_textField = nullptr;
    int   m_unk3c = 1;
};

// A "*_ftex" text field: text drawn with g_font (0x14 bytes).
class FlashTextField : public FlashLibraryEntry
{
public:
    explicit FlashTextField(int alignment);   // 0x004fed40
    ~FlashTextField() override;
    FontEmitter* m_emitter = nullptr;   // +0x0c
    int          m_unk10 = 1;           // +0x10
};

// A bitmap: an index into the library's texture atlas (0x18 bytes).
class FlashSymbol : public FlashLibraryEntry
{
public:
    FlashSymbol() { m_type = FLASH_SYMBOL; }
    float m_halfWidth = 0, m_halfHeight = 0;   // +0x0c? copied by 0x004555e0
    int   m_bitmap = 0;                        // +0x14 (symbol index >> 1) - number of clips
};

// A playing copy of a movie clip (0x98 bytes).
class FlashLibraryInstance : public RenderLayerObject
{
public:
    FlashLibraryInstance(FlashLibrary* library, int clip);

    int           m_clip = -1;          // +0x10
    int           m_unk14 = 1;          // +0x14
    FlashLibrary* m_library = nullptr;  // +0x20
    float         m_scale[2] = { 1.0f, 1.0f };   // +0x34
    double        m_time = 0;           // +0x58 (engine time step x speed at creation)
    float         m_speed = 1.0f;       // +0x60
    float         m_color[4] = { 1.0f, 1.0f, 1.0f, 1.0f };   // +0x74
    int           m_unk94 = 1;          // +0x94
    // TODO: the remaining fields (position, playback state) and drawing.
};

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

    int         NumClips() const      { return m_numClips; }
    int         NumTextFields() const { return m_numTextFields; }
    const char* Name(int i) const     { return m_namePtrs[i]; }
    TextureAtlas* Atlas() const       { return m_atlas; }

private:
    // 0x00501320: finds clip `name` and returns the symbol of its first
    // layer's first key's first element, if that is a bitmap; else -1.
    int FindMarkerSymbol(const char* name);

    // 0x005005f0 (Loader job): loads <dir>/<base>.tp texture 0 and
    // <dir>/<base>_coords.itx into m_atlas.
    static void LoadTexturesJob(void* library);
    // 0x005005c0 / 0x00500990: device-created / device-released callbacks.
    void StartTextureLoad();
    void ReleaseTextures();

    // 0x00500260: finds audio/sfx/<name>.wav (or audio/<name>.wav for
    // "_music" names) and creates a cue. Returns true if the file exists.
    bool LoadSound(const char* name);

    int                 m_refCount = 1;          // +0x00
    TextureAtlas*       m_atlas = nullptr;       // +0x04 (through an 8-byte holder)
    std::vector<FlashLibraryEntry*> m_entries;   // +0x20 count, +0x30 data
    int                 m_numClips = 0;          // +0x3c
    int                 m_numTextFields = 0;     // +0x40
    std::string         m_path;                  // +0x44
    char*               m_names = nullptr;       // +0x5c
    const char**        m_namePtrs = nullptr;    // +0x60 clips, then text fields
    float               m_fps = 0;               // +0x64
    int                 m_loaderGroup = 0;       // +0x68
    int                 m_unk6c = 0;             // +0x6c
    std::vector<std::vector<std::string>> m_sounds;  // +0x74 one cue set per sound name (0x34 bytes each)
    int                 m_currentCueSet = -1;    // +0x7c
    int                 m_dotSymbol = -1;        // +0x84 marker clip "dot"
    int                 m_dot1Symbol = -1;       // +0x88 marker clip "dot1"
};

} // namespace SMB_1
