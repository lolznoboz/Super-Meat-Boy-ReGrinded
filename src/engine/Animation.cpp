// Src\Animation.cpp (library loading and lookups; playback and drawing
// are not rebuilt yet)
#include "Animation.h"
#include "FontEmitter.h"
#include "Loader.h"
#include "Log.h"
#include "Texture.h"
#include "TexturePackage.h"
#include "Win32/File.h"

#include <windows.h>
#include <mmsystem.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

namespace SMB_1 {

static const uint32_t kMagic001F = 0x46313030;   // "001F"
static const uint32_t kMagic101F = 0x46313031;   // "101F"

// ---------------------------------------------------------------------------
// Entries

FlashMovieClip::~FlashMovieClip()
{
    for (int i = 0; i < m_numLayers; ++i) {
        FlashLayer& layer = m_layers[i];
        for (int k = 0; k < layer.numKeys; ++k)
            delete[] layer.keys[k].elements;
        delete[] layer.keys;
    }
    delete[] m_layers;
}

// 0x004fed40 (the "_l_ftex" case is the same code inlined in the loader)
FlashTextField::FlashTextField(int alignment)
{
    m_type = FLASH_TEXTFIELD;
    m_emitter = new FontEmitter(nullptr, g_font);   // 0x004f4a50
    m_emitter->m_alignment = alignment;
}

FlashTextField::~FlashTextField()
{
    delete m_emitter;
}

// 0x00501800 (the inlined constructor)
FlashLibraryInstance::FlashLibraryInstance(FlashLibrary* library, int clip)
    : m_clip(clip), m_library(library)
{
    // The original seeds m_time with the engine's time step (0x004f9920)
    // times m_speed. TODO when the engine timing is rebuilt.
}

// ---------------------------------------------------------------------------
// Loading

// 0x004fd200
FlashLibrary::FlashLibrary(const char* path)
    : m_path(path)
{
    Log_Printf(g_engineLog, "Creating Animation Library: %s", path);
    Log::Indent(g_engineLog);
    DWORD start = timeGetTime();

    // The texture atlas loads in the background while the timelines parse.
    m_loaderGroup = Loader_NewGroup();
    m_unk6c = m_loaderGroup;
    LoaderJobDesc job = { &FlashLibrary::LoadTexturesJob, this, m_loaderGroup, 0 };
    Loader_Start(job);
    // TODO: registers StartTextureLoad / ReleaseTextures as device-created
    // and device-released callbacks (0x004f3570 / 0x004f3610).

    FileDesc desc;
    desc.path = path;
    File file(desc);

    // Header. Files without a magic start straight with the sizes word.
    uint32_t magic = 0, sizes = 0;
    file.ReadValue(magic);
    if (magic == kMagic001F || magic == kMagic101F) {
        file.ReadValue(sizes);
    } else {
        sizes = magic;
        magic = 0;
    }
    file.ReadValue(m_fps);
    uint32_t textCount = 0;
    if (magic == kMagic101F)
        file.ReadValue(textCount);
    m_numTextFields = (int)textCount;
    m_numClips = (int)(sizes >> 16);
    int namesSize = (int16_t)(sizes & 0xffff);

    m_names = new char[namesSize];
    m_namePtrs = new const char*[m_numClips + m_numTextFields];
    file.Read(m_names, namesSize);

    // One entry per clip name. Names containing "textfield" are editable
    // text fields (UI forms); everything else is a movie clip.
    int pos = 0;
    for (int i = 0; i < m_numClips; ++i) {
        const char* name = m_names + pos;
        FlashLibraryEntry* entry;
        if (strstr(name, "textfield"))
            entry = new FlashEditableTextField;
        else
            entry = new FlashMovieClip;
        entry->m_library = this;
        m_entries.push_back(entry);
        m_namePtrs[i] = name;
        pos += (int)strlen(name) + 1;
    }

    // Then the "*_ftex" text fields; the suffix picks the alignment.
    for (int i = 0; i < m_numTextFields; ++i) {
        const char* name = m_names + pos;
        m_namePtrs[m_numClips + i] = name;
        int alignment = 0;
        if (strstr(name, "_l_ftex"))
            alignment = 1;
        else if (strstr(name, "_r_ftex"))
            alignment = 2;
        FlashTextField* field = new FlashTextField(alignment);
        field->m_library = this;
        m_entries.push_back(field);
        pos += (int)strlen(name) + 1;
    }

    // Timelines.
    for (int c = 0; c < m_numClips; ++c) {
        uint32_t flags = 0;
        float width = 0, height = 0;
        file.ReadValue(flags);
        file.ReadValue(width);
        file.ReadValue(height);

        FlashMovieClip* clip = (FlashMovieClip*)m_entries[c];
        clip->m_loops = flags & 1;
        clip->m_numLayers = (int)(flags >> 1);
        clip->m_width = width;
        clip->m_height = height;
        clip->m_layers = new FlashLayer[clip->m_numLayers];
        for (int l = 0; l < clip->m_numLayers; ++l) {
            uint32_t numKeys = 0;
            file.ReadValue(numKeys);
            clip->m_layers[l].numKeys = (int)numKeys;
            clip->m_layers[l].keys = new FlashKey[numKeys];
        }

        float longest = 0;
        for (int l = 0; l < clip->m_numLayers; ++l) {
            FlashLayer& layer = clip->m_layers[l];
            float time = 0;
            for (int k = 0; k < layer.numKeys; ++k) {
                FlashKey& key = layer.keys[k];
                uint32_t tween = 0, count = 0;
                float duration = 0;
                int32_t sound0 = -1, sound1 = -1, sound2 = -1;
                file.ReadValue(tween);
                file.ReadValue(count);
                file.ReadValue(duration);
                if (magic != 0) {
                    file.ReadValue(sound0);
                    file.ReadValue(sound1);
                    file.ReadValue(sound2);
                }
                key.duration = duration;
                key.numElements = (int)count;
                key.tween = tween;
                key.sound[0] = sound0;
                key.sound[1] = sound1;
                key.sound[2] = sound2;
                key.startTime = time;
                time += duration;

                key.elements = new FlashElement[count];
                for (uint32_t e = 0; e < count; ++e) {
                    FlashElement& el = key.elements[e];
                    file.ReadValue(el.symbol);
                    file.ReadValue(el.x);
                    file.ReadValue(el.y);
                    file.ReadValue(el.scaleX);
                    file.ReadValue(el.scaleY);
                    file.ReadValue(el.skewX);
                    file.ReadValue(el.skewY);
                    file.ReadValue(el.pivotX);
                    file.ReadValue(el.pivotY);
                    // Colour transform: {offset, percent} per channel, read
                    // as unsigned 16-bit (movzx), so negative values in the
                    // file come out large. Kept as the original does it.
                    uint16_t offset[4], percent[4];
                    for (int ch = 0; ch < 4; ++ch) {
                        file.ReadValue(offset[ch]);
                        file.ReadValue(percent[ch]);
                    }
                    for (int ch = 0; ch < 4; ++ch) {
                        el.colorOffset[ch] = (float)offset[ch] / 255.0f;
                        el.colorPercent[ch] = (float)percent[ch] / 100.0f;
                    }
                    file.ReadValue(el.flags);
                    el.library = this;
                }
            }
            if (longest < time)
                longest = time;

            // Link each element to the element with the same symbol in the
            // next key, and record where its tween chain started.
            float keyStart = 0;
            for (int k = 0; k < layer.numKeys; ++k) {
                FlashKey& key = layer.keys[k];
                for (int e = 0; e < key.numElements; ++e) {
                    FlashElement& el = key.elements[e];
                    if (k + 1 < layer.numKeys) {
                        FlashKey& nextKey = layer.keys[k + 1];
                        FlashElement* match = nullptr;
                        for (int n = 0; n < nextKey.numElements; ++n) {
                            if (nextKey.elements[n].symbol == el.symbol) {
                                match = &nextKey.elements[n];
                                break;
                            }
                        }
                        el.next = match;
                        if (match)
                            match->prev = &el;
                    }
                    el.chainStart = el.prev ? el.prev->chainStart : keyStart;
                }
                keyStart += key.duration;
            }
        }
        clip->m_duration = longest;
    }

    // Symbol table: only bitmaps (even ids) become entries.
    uint32_t numSymbols = 0;
    file.ReadValue(numSymbols);
    for (uint32_t i = 0; i < numSymbols; ++i) {
        int32_t id = 0;
        float size[2] = {};
        file.ReadValue(id);
        file.ReadValue(size[0]);
        file.ReadValue(size[1]);
        if ((id & 1) == 0) {
            FlashSymbol* symbol = new FlashSymbol;
            symbol->m_library = this;
            symbol->m_bitmap = (id >> 1) - m_numClips;
            symbol->m_halfWidth = size[0];
            symbol->m_halfHeight = size[1];
            m_entries.push_back(symbol);
        }
    }

    // Sounds (versioned files only). A name ending in '0' is the first of
    // a numbered set: name0, name1, ... while the files exist.
    if (magic != 0) {
        uint32_t numSounds = 0;
        file.ReadValue(numSounds);
        m_sounds.assign(numSounds, std::vector<std::string>());   // 0x00502050
        m_currentCueSet = -1;
        uint32_t next = file.Position();
        for (uint32_t i = 0; i < numSounds; ++i) {
            char name[0x100] = {};
            file.Read(name, sizeof(name));
            name[sizeof(name) - 1] = '\0';
            int length = (int)strlen(name);
            int last = length - 1 < 0 ? 0 : length - 1;
            ++m_currentCueSet;
            if (name[last] == '0') {
                char base[0x100];
                memcpy(base, name, length + 1);
                base[last] = '\0';
                char numbered[0x100];
                int n = 0;
                sprintf(numbered, "%s%i", base, n);
                while (LoadSound(numbered))
                    sprintf(numbered, "%s%i", base, ++n);
            } else {
                LoadSound(name);
            }
            next += length + 1;
            file.Seek(next);
        }
    }

    m_dotSymbol = FindMarkerSymbol("dot");
    m_dot1Symbol = FindMarkerSymbol("dot1");
    Loader_WaitGroup(m_loaderGroup, 0);

    DWORD ms = timeGetTime() - start;
    Log::Unindent(g_engineLog);
    Log_Printf(g_engineLog, "Animation Library: %s Loaded Successfully in %i milliseconds", path, (int)ms);
}

FlashLibrary::~FlashLibrary()
{
    // TODO: the original destructor is not located yet. This waits for the
    // texture job and frees what the constructor made.
    Loader_WaitGroup(m_loaderGroup, 1);
    for (FlashLibraryEntry* e : m_entries)
        delete e;
    delete[] m_namePtrs;
    delete[] m_names;
    delete m_atlas;
}

// 0x00500260
bool FlashLibrary::LoadSound(const char* name)
{
    assert(m_currentCueSet >= 0 && "Invalid cue index, be sure to call NewCueSet before loading sounds");
    std::string path = "audio/";
    if (!strstr(name, "_music"))
        path += "sfx/";
    path += name;
    path += ".wav";   // the only extension in the list at 0x006f91e8
    if (!File::Exists(path.c_str(), 0))
        return false;
    // TODO: 0x004fab20 creates the audio cue (type 2 for sfx, 5 for
    // music); the audio engine is not rebuilt yet.
    m_sounds[m_currentCueSet].push_back(path);
    return true;
}

// ---------------------------------------------------------------------------
// Texture atlas job

// 0x005005f0
void FlashLibrary::LoadTexturesJob(void* param)
{
    FlashLibrary* lib = (FlashLibrary*)param;
    const std::string& path = lib->m_path;
    size_t slash = path.rfind('/');
    size_t dot = path.rfind('.');
    std::string dir = path.substr(0, slash + 1);
    std::string base = path.substr(slash + 1, dot - slash - 1);
    std::string tpPath = dir + base + ".tp";
    std::string coordsPath = dir + base + "_coords.itx";

    TexturePackage package(tpPath.c_str());
    Texture* texture = package.CreateTexture(0);
    lib->m_atlas = new TextureAtlas(texture, coordsPath.c_str());
    lib->m_loaderGroup = -1;
}

// 0x005005c0
void FlashLibrary::StartTextureLoad()
{
    LoaderJobDesc job = { &FlashLibrary::LoadTexturesJob, this, m_loaderGroup, 0 };
    Loader_Start(job);
}

// 0x00500990
void FlashLibrary::ReleaseTextures()
{
    Loader_WaitGroup(m_loaderGroup, 1);
    delete m_atlas;
    m_atlas = nullptr;
}

// ---------------------------------------------------------------------------
// Lookups

// 0x005016b0
FlashLibraryEntry* FlashLibrary::Entry(int index) const
{
    assert(index < (int)m_entries.size() && "Invalid library entry");
    return m_entries[index];
}

// 0x00501800
FlashLibraryInstance* FlashLibrary::FindMovieClip(const char* name)
{
    Log_Printf(g_engineLog, "Finding Movie Clip: %s", name);
    for (int i = 0; i < m_numClips; ++i)
        if (strcmp(name, m_namePtrs[i]) == 0)
            return new FlashLibraryInstance(this, i);
    return nullptr;
}

// 0x00501a60
FlashTextField* FlashLibrary::FindTextField(const char* name)
{
    static const char* const kSuffixes[] = { "", "_c", "_r", "_l" };   // 0x006f91d8
    for (const char* suffix : kSuffixes) {
        std::string want = std::string(name) + suffix + "_ftex";
        for (int i = 0; i < m_numTextFields; ++i)
            if (want == m_namePtrs[m_numClips + i])
                return (FlashTextField*)Entry(m_numClips + i);
    }
    return nullptr;
}

// 0x00501320
int FlashLibrary::FindMarkerSymbol(const char* name)
{
    int result = -1;
    FlashLibraryInstance* inst = FindMovieClip(name);
    if (!inst)
        return result;
    FlashLibraryEntry* entry = Entry(inst->m_clip);
    if (entry->m_type == FLASH_MOVIECLIP) {
        FlashMovieClip* clip = (FlashMovieClip*)entry;
        if (clip->m_numLayers > 0 && clip->m_layers[0].numKeys > 0 && clip->m_layers[0].keys[0].numElements > 0) {
            FlashLibraryEntry* first = Entry((int)clip->m_layers[0].keys[0].elements[0].symbol);
            // The original reads +0x14 of whatever entry this is; for a
            // bitmap that is its atlas index.
            if (first && first->m_type == FLASH_SYMBOL)
                result = ((FlashSymbol*)first)->m_bitmap;
        }
    }
    delete inst;
    return result;
}

} // namespace SMB_1
