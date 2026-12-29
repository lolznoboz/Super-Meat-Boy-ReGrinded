// SuperMeatBoy\Src\MeatBoyCharactor.cpp, SMBCharacters.cpp and the
// per-character constructors (DefaultMeatBoy.cpp, ...).
#include "MeatBoyCharactor.h"
#include "MeatChunks.h"
#include "SMBCharacters.h"
#include "ReplayRecorder.h"
#include "../engine/Animation.h"
#include "../engine/Audio.h"
#include "../engine/Engine.h"
#include "../engine/Log.h"
#include "../engine/Win32/File.h"
#include "platform/PlatformTime.h"


#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <map>

namespace SMB_1 {

namespace {

// Animation libraries by the FNV-1a hash of their path (0x004e5720 /
// 0x004e0550, end DAT_0070b1d4). Characters of the same type share one.
std::map<uint32_t, FlashLibrary*>& CharacterLibraries()
{
    static std::map<uint32_t, FlashLibrary*> libraries;
    return libraries;
}

uint32_t HashPath(const std::string& path)
{
    uint32_t h = 0x811c9dc5;
    for (unsigned char c : path)
        h = (h ^ c) * 0x1000193;
    return h;
}

// The state clips (0x006f8448). Entry 23 is unused.
const char* const kStateClips[CharacterClips::NUM_STATES] = {
    "idle1", "idle2", "idle3", "walk", "run", "run fast", "jump", "fallstart",
    "fall", "wallslide", "turn", "up turn", "down turn", "run turn", "death ani 1",
    "land", "appear", "shock", "jump stop", "fall stop", "slantup", "slantdown",
    "shock", nullptr,
};

// The effect clips (0x006f84a8).
const char* const kEffectClips[CharacterClips::NUM_EFFECTS] = {
    "land splat", "Jumping blood1", "wall land", "wall blood poof", "Bloodgush4",
    "blood gush 3", "bloodgush1", "splat", "slide blood",
};

[[noreturn]] void ClipNotFound(const char* name)
{
    std::string msg = "Could not find Clip: ";
    msg += name;
    FatalError(msg.c_str());
}

// The animation library of each character type (the subclass
// constructors; 0x00453d80 adds the art folder).
const char* LibraryName(int type)
{
    switch (type) {
    case CHAR_MEATBOY_8BIT:    return "/Animations/retromeatboyfinal.am";   // 0x004db7c0
    case CHAR_MEATBOY_4COLOR:  return "/Animations/gameboy.am";             // 0x004db720
    case CHAR_MEATBOY_4BIT:    return "/Animations/4bitmeatboyfinal.am";    // 0x004db680
    case CHAR_DRFETUS:         return "/Animations/drfetus.am";             // 0x004dc210
    case CHAR_BROWNIE:         return "/Animations/brownie.am";             // 0x004db4c0
    case CHAR_BANDAGEGIRL:     return "/Animations/bandagegirl.am";         // 0x004db420
    case CHAR_MEATNINJA:       return "/Animations/meatninja.am";           // 0x004e5980
    case CHAR_GISH:            return "/Animations/gish.am";                // console only
    case CHAR_SPELUNKY:        return "/Animations/spelunky.am";            // console only
    case CHAR_PINKKNIGHT:      return "/Animations/cc.am";                  // console only
    case CHAR_THENINJA:        return "/Animations/N.am";                   // console only
    case CHAR_NAIJA:           return "/Animations/naija.am";               // 0x004e6f10
    case CHAR_COMMANDERVIDEO:  return "/Animations/commander_video.am";     // 0x004da810
    case CHAR_RUNMAN:          return "/Animations/runman.am";              // 0x004e7cf0
    case CHAR_GOOBALL:         return "/Animations/wog.am";                 // 0x004dd190
    case CHAR_MRMINECRAFT:     return "/Animations/mrmine.am";              // 0x004e6100
    case CHAR_FLYWRENCH:       return "/Animations/flywrench.am";           // 0x004dcf00
    case CHAR_JILL:            return "/Animations/jill.am";                // 0x004dd7f0
    case CHAR_VVVVVV:          return "/Animations/vvvvvv.am";              // 0x004ec2d0
    case CHAR_TOFUBOY:         return "/Animations/tofuboy.am";             // 0x004dbac0
    case CHAR_MACHINARIUM:     return "/Animations/mech.am";                // 0x004ddd50
    case CHAR_THEKID:          return "/Animations/kid.am";                 // 0x004eb5c0
    case CHAR_HEADCRAB:        return "/Animations/headcrab.am";            // 0x004dd4c0
    case CHAR_OGMO:            return "/Animations/ogmo.am";                // 0x004e7810
    case CHAR_POTATOBOY:       return "/Animations/potatoboy.am";           // 0x004db900
    case CHAR_MEATBOY_ENDING:  return "/Animations/meatboyend.am";          // 0x004db860
    case CHAR_ALIENHOMINID:    return "/Animations/ah.am";                  // 0x004da150
    case CHAR_SPRINTMEATBOY:   return "/Animations/meatboyanim.am";         // 0x004db9a0
    case CHAR_TIM:             return "/Animations/Tim.am";                 // 0x004ebab0
    default:                   return "/Animations/meatboyanim.am";         // 0x004db560 DefaultMeatBoy
    }
}

// The character list (SMBCharacters, 0x34 bytes, DAT_0070b298; made by
// 0x004e8e10) and the two players' slot tables.
std::vector<MeatBoyCharactor*>& CharacterList()
{
    static std::vector<MeatBoyCharactor*> list;
    return list;
}

std::map<int, MeatBoyCharactor*>& SlotTable(int secondPlayer)
{
    static std::map<int, MeatBoyCharactor*> slots[2];   // ends DAT_0070b2c0 / DAT_0070b2a0
    return slots[secondPlayer ? 1 : 0];
}

} // namespace

// 0x004dee80
MeatBoyCharactor::MeatBoyCharactor(const std::string& libraryPath, int type)
    : m_type(type)
{
    // TODO: the SceneObject2D base (0x0047d980), the 40 hit records at
    // +0xdc and the rest of the movement state.
    Log_Printf(g_engineLog, "Loading Character: %s", libraryPath.c_str());
    Log::Indent(g_engineLog);
    m_clips = new CharacterClips;
    LoadClips(libraryPath, true);
    m_recorder = g_replayRecorder;
    if (m_recorder)
        m_recorder->Clear();   // 0x004bb590
    LoadProps(libraryPath);
    SetUpBoxes();
    // DefaultMeatBoy's constructor (0x004db560) adds the meat chunks.
    if (m_type == CHAR_MEATBOY || m_type == CHAR_SPRINTMEATBOY)
        m_chunks = new MeatChunks;   // 0x004d8ee0 (SprintMeatBoy 0x004db9a0 too)
    // TODO: the hazard box (props value 10, 0x00517c80 -> +0x71c). The
    // original also binds the keys here (0x004e28e0), so the character
    // loaded last owns them until LoadCharacterSlot binds the player's;
    // that is left to LoadCharacterSlot so the menus keep theirs.
    Log::Unindent(g_engineLog);
    Log_Printf(g_engineLog, "Finished Loading Character: %s", libraryPath.c_str());
}

// 0x004e0c20
MeatBoyCharactor::MeatBoyCharactor(const MeatBoyCharactor& source, int cloneIndex)
    : m_type(source.m_type)
{
    Log_Printf(g_engineLog, "Cloning Charactor");
    Log::Indent(g_engineLog);
    m_cloneIndex = cloneIndex;
    m_isClone = 1;
    m_recorder = source.m_recorder;
    m_clips = source.m_clips;
    m_extraClips = source.m_extraClips;   // each class's clone ctor copies its clips
    m_props = source.m_props;   // 0x004e0260
    SetUpBoxes();
    Log::Unindent(g_engineLog);
    Log_Printf(g_engineLog, "Finished Charactor");
}

MeatBoyCharactor::~MeatBoyCharactor()
{
    // TODO: 0x004e0740. Clones share the clips of their source.
    // 0x004dffe0 stops the sounds at the character's effect slots; here
    // its sounds play at m_cameraTarget, so those stop.
    if (g_audio)
        g_audio->StopAtPosition(m_cameraTarget);   // 0x004fc590
    if (!m_isClone) {
        delete m_chunks;
        for (MeatBoyCharactor* clone : m_clones)
            delete clone;
    }
}

// 0x004e1030
void MeatBoyCharactor::LoadClips(const std::string& libraryPath, bool registerLibrary)
{
    std::map<uint32_t, FlashLibrary*>& libraries = CharacterLibraries();
    uint32_t hash = HashPath(libraryPath);
    auto it = libraries.find(hash);
    if (it == libraries.end()) {
        FlashLibrary* library = new FlashLibrary(libraryPath.c_str());
        libraries[hash] = library;
        m_clips->library = library;
    } else {
        m_clips->library = it->second;
    }
    FlashLibrary* library = m_clips->library;
    // TODO: library +0x71 = 1 (not yet named in FlashLibrary).

    for (int i = 0; i < CharacterClips::NUM_STATES; ++i) {
        const char* name = kStateClips[i];
        if (!name)
            continue;
        FlashLibraryInstance* clip = library->FindMovieClip(name);
        if (!clip)
            ClipNotFound(name);
        m_clips->states[i].push_back(clip);
        // Variants "<name>_alt1", "<name>_alt2", ... until one is missing.
        for (int alt = 1;; ++alt) {
            char altName[0x80];
            sprintf_s(altName, "%s_alt%i", name, alt);
            FlashLibraryInstance* altClip = library->FindMovieClip(altName);
            if (!altClip)
                break;
            m_clips->states[i].push_back(altClip);
        }
    }
    for (int i = 0; i < CharacterClips::NUM_EFFECTS; ++i) {
        m_clips->effects[i] = library->FindMovieClip(kEffectClips[i]);
        if (!m_clips->effects[i])
            ClipNotFound(kEffectClips[i]);
    }
    // The original then passes the path to 0x00456fd0 (a debug memory
    // label that does nothing in this build).
    (void)registerLibrary;
}

// The props part of 0x004dee80.
void MeatBoyCharactor::LoadProps(const std::string& libraryPath)
{
    // "CharProps/" + the library's file name without its extension.
    size_t slash = libraryPath.rfind('/');
    size_t dot = libraryPath.rfind('.');
    std::string base = libraryPath.substr(slash + 1, dot - slash - 1);
    m_propsPath = "CharProps/" + base + ".props";

    // A character with no props file gets a copy of Meat Boy's.
    if (!File::Exists(m_propsPath.c_str(), 0)) {
        FileDesc src;
        src.path = "CharProps/meatboyanim.props";
        src.flags = 2;
        File in(src);
        void* data = malloc(in.Size());
        uint32_t size = in.Read(data, in.Size());
        FileDesc dst;
        dst.path = m_propsPath.c_str();
        dst.mode = "wb";
        File out(dst);
        out.Write(data, size);
        free(data);
    }

    CharacterProps& p = m_props;
    if (!File::Exists(m_propsPath.c_str(), 0)) {
        // Built-in defaults.
        p.values[0] = 20.0f;     p.values[1] = 10.0f;     p.values[2] = 500.0f;
        p.values[3] = 750.0f;    p.values[4] = 300.0f;    p.values[5] = 0.0f;
        p.values[6] = 0.001f;    p.values[7] = -1000.0f;  p.values[8] = 1.2f;
        p.values[9] = 6.0f;      p.values[10] = 6.0f;
        memset(p.vec2, 0, sizeof(p.vec2));
        memset(p.vec4, 0, sizeof(p.vec4));
        for (int i = 0; i < 9; ++i)
            p.vec4[i][2] = 1.0f;
        p.extra[0] = 0.5f; p.extra[1] = 0.5f; p.extra[2] = 0.5f;
        p.extra[3] = 0.65f; p.extra[4] = 0.5f;
        return;
    }

    FileDesc fd;
    fd.path = m_propsPath.c_str();
    fd.flags = 2;
    File file(fd);
    memset(p.vec2, 0, sizeof(p.vec2));
    memset(p.vec4, 0, sizeof(p.vec4));
    int version = 0;
    file.ReadValue(version);
    for (int i = 0; i < 11; ++i)
        file.ReadValue(p.values[i]);

    auto readVectors = [&](int numVec2, int numVec4) {
        for (int i = 0; i < numVec2; ++i)
            for (int k = 0; k < 2; ++k)
                file.ReadF32LE(p.vec2[i][k]);
        for (int i = 0; i < numVec4; ++i)
            for (int k = 0; k < 3; ++k)
                file.ReadF32LE(p.vec4[i][k]);
    };
    auto readExtra = [&](int count) {
        // The file order is +0x9d0, +0x9c8, +0x9cc, +0x9d4, +0x9d8.
        float* order[5] = { &p.extra[2], &p.extra[0], &p.extra[1], &p.extra[3], &p.extra[4] };
        for (int i = 0; i < count; ++i)
            file.ReadF32LE(*order[i]);
    };

    if (version < 5) {
        readVectors(16, 8);
        p.extra[3] = 0.65f;
        p.extra[4] = 2.0f;
        if (version == 1) {
            p.extra[0] = p.extra[1] = p.extra[2] = 0.5f;
        } else if (version == 2) {
            // From the last vec4: +0x9d0 = vec4[8].x, +0x9c8 = .y, +0x9cc = .z.
            p.extra[2] = p.vec4[8][0];
            p.extra[0] = p.vec4[8][1];
            p.extra[1] = p.vec4[8][2];
        } else if (version == 3) {
            readExtra(3);
        } else if (version == 4) {
            readExtra(5);
        }
    } else if (version == 5) {
        readVectors(22, 9);
        readExtra(5);
    } else {
        readVectors(24, 9);
        readExtra(5);
    }
}

// The box that hits tiles (+0x44, 0x00517c80 with props value 9 as its
// half size) and the sprite scale (+0xb4 / +0xb8, value 8).
void MeatBoyCharactor::SetUpBoxes()
{
    m_hitHalfSize[0] = m_hitHalfSize[1] = m_props.values[9];
    m_ownerHalfSize = m_hitHalfSize;
    m_halfSize[0] = m_halfSize[1] = m_props.values[8];
}

// 0x004e15d0
void MeatBoyCharactor::Initialize()
{
    Log_Printf(g_engineLog, "Initialize Character");
    Log::Indent(g_engineLog);
    CreateClones();
    Log::Unindent(g_engineLog);
    Log_Printf(g_engineLog, "Finished Initializing Char");
}

// The clips some characters find before making their clones (their
// vtable +0x2c overrides), with where each class keeps them.
static const struct { int type; const char* names[3]; } kExtraClips[] = {
    { CHAR_DRFETUS,        { "shoot", "missile", "explosion" } },   // 0x004dc440 +0xa48..+0xa50
    { CHAR_MEATNINJA,      { "meatpoof" } },                        // 0x004e5c30 +0xa48
    { CHAR_NAIJA,          { "attack", "charge" } },                // 0x004e71c0 +0xa6c, +0xa68
    { CHAR_COMMANDERVIDEO, { "float", "float move" } },             // 0x004daa80 +0xa5c, +0xa60
    { CHAR_MRMINECRAFT,    { "hack" } },                            // 0x004e6550 +0xa88
    { CHAR_JILL,           { "slowfall" } },                        // 0x004dd9f0 +0xa48
    { CHAR_VVVVVV,         { "up", "down" } },                      // 0x004ec380 +0xa54, +0xa58
    { CHAR_MACHINARIUM,    { "kickjump" } },                        // 0x004ddec0 +0xa4c
    { CHAR_PINKKNIGHT,     { "kickjump" } },                        // 360 0x821c8558 +0x9b4
    { CHAR_SPELUNKY,       { "fly", "explosion" } },                // 360 0x821d7388 +0x9b4, +0x9b8 (names guessed)
    { CHAR_THEKID,         { "jump" } },                            // 0x004eb730 +0xa4c
    { CHAR_OGMO,           { "doublejump" } },                      // 0x004e7980 +0xa4c
    { CHAR_ALIENHOMINID,   { "shoot", "bullet", "bulletbreak" } },  // 0x004da320 +0xa48..+0xa50
    { CHAR_TIM,            { "glow" } },                            // 0x004ebd80 +0xa48
};

// 0x004e0e30 (and the overrides above)
void MeatBoyCharactor::CreateClones()
{
    for (const auto& extra : kExtraClips) {
        if (extra.type != m_type)
            continue;
        for (const char* name : extra.names)
            if (name)
                m_extraClips.push_back(m_clips->library->FindMovieClip(name));
    }
    for (int i = 0; i < NUM_CLONES; ++i)
        m_clones[i] = CloneCharacter(*this, i);
}

void MeatBoyCharactor::LevelGoes()
{
    for (MeatBoyCharactor* clone : m_clones)
        if (clone)
            clone->LevelGoes();
}

// The base class's part of 0x004e9460 (the classes without abilities).
MeatBoyCharactor* MeatBoyCharactor::MakeClone(int cloneIndex) const
{
    return new MeatBoyCharactor(*this, cloneIndex);
}

// 0x004e9460: each type has its own clone constructor (0x004db500 for
// DefaultMeatBoy, ...).
MeatBoyCharactor* CloneCharacter(const MeatBoyCharactor& source, int cloneIndex)
{
    MeatBoyCharactor* clone = source.MakeClone(cloneIndex);
    clone->m_flags = (clone->m_flags & ~0x10000000u) | (source.m_flags & 0x10000000u);
    return clone;
}

// 0x004ea1b0
MeatBoyCharactor* CreateCharacter(int type, int secondPlayer, int notListed)
{
    uint32_t start = Platform::Time_Ms();
    // The subclass constructors: each passes its library (and its type,
    // except DefaultMeatBoy, which stores 0).
    bool isDefault = strcmp(LibraryName(type), LibraryName(CHAR_MEATBOY)) == 0 && type != CHAR_SPRINTMEATBOY;
    MeatBoyCharactor* c = NewCharacterOfType(isDefault ? CHAR_MEATBOY : type, PlatformPath(LibraryName(type)));
    c->m_flags = (c->m_flags & ~0x10000000u) | ((uint32_t)secondPlayer << 28 & 0x10000000u);
    c->Initialize();
    if (!notListed)
        CharacterList().push_back(c);
    uint32_t end = Platform::Time_Ms();
    // The original unindents here with no matching indent, so the log's
    // indent level drops by one for every character loaded.
    Log::Unindent(g_engineLog);
    Log_Printf(g_engineLog, "Finished Loading Meat Boy Charactor in %i milliseconds", (int)(end - start));
    return c;
}

// 0x004e9b00
MeatBoyCharactor* LoadCharacterSlot(int type, int secondPlayer, int notListed)
{
    std::map<int, MeatBoyCharactor*>& slots = SlotTable(secondPlayer);
    auto it = slots.find(type);
    if (it == slots.end()) {
        MeatBoyCharactor* c = CreateCharacter(type, secondPlayer, notListed);
        slots[type] = c;
        if (!notListed && !secondPlayer)
            c->BindKeys();   // the constructor's 0x004e28e0
        return c;
    }
    // Loaded before: reset and reused.
    MeatBoyCharactor* c = it->second;
    c->Reset();
    c->m_flags = (c->m_flags & ~0x10000000u) | ((uint32_t)secondPlayer << 28 & 0x10000000u);
    if (notListed)
        return c;
    CharacterList().push_back(c);   // 0x004e9340
    if (!secondPlayer) {
        c->BindKeys();
        // TODO: the library's memory label (0x0044ad80) and 0x00456fd0(9).
    }
    return c;
}

// 0x004e9cd0: takes `c` off the character list. TODO: 0x004e1be0.
void RemoveCharacter(MeatBoyCharactor* c)
{
    if (!c)
        return;
    std::vector<MeatBoyCharactor*>& list = CharacterList();
    for (size_t i = 0; i < list.size(); ++i) {
        if (list[i] == c) {
            list.erase(list.begin() + i);
            return;
        }
    }
}

// 0x004e9fc0: draws every character on the list.
void RenderCharacters()
{
    for (MeatBoyCharactor* c : CharacterList())
        c->Render();
}

} // namespace SMB_1
