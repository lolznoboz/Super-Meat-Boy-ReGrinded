// The playable characters (SuperMeatBoy\Src\MeatBoyCharactor.cpp,
// SMBCharacters.cpp and one file per character).
//
// SMB_1::MeatBoyCharactor (0xa48 bytes) is a SceneObject2D. Every
// character type is a subclass that passes its own animation library to
// the base constructor. Only loading is rebuilt so far: the library and
// its clips, the CharProps/<name>.props tuning file, and the 40 clones
// made when a character is initialised. Movement, collision and drawing
// are TODO.
#pragma once

#include <stdint.h>
#include <string>
#include <vector>

namespace SMB_1 {

class FlashLibrary;
class FlashLibraryInstance;

// Character types (the switch in 0x004ea1b0). Types with no case of
// their own are DefaultMeatBoy.
enum CharacterType
{
    CHAR_MEATBOY         = 0,    // DefaultMeatBoy     meatboyanim
    CHAR_MEATBOY_8BIT    = 1,    // MeatBoy8Bit        retromeatboyfinal
    CHAR_MEATBOY_4COLOR  = 2,    // MeatBoy4Color      gameboy
    CHAR_MEATBOY_4BIT    = 3,    // MeatBoy4Bit        4bitmeatboyfinal
    CHAR_DRFETUS         = 4,    // DrFetus            drfetus
    CHAR_BROWNIE         = 5,    // Brownie            brownie
    CHAR_BANDAGEGIRL     = 6,    // BandageGirl        bandagegirl
    CHAR_MEATNINJA       = 7,    // MeatNinja          meatninja
    CHAR_NAIJA           = 10,   // Naija              naija
    CHAR_COMMANDERVIDEO  = 11,   // CommanderVideo     commander_video
    CHAR_RUNMAN          = 12,   // Runman             runman
    CHAR_GOOBALL         = 13,   // GooBall            wog
    CHAR_MRMINECRAFT     = 14,   // MrMinecraft        mrmine
    CHAR_FLYWRENCH       = 16,   // FlyWrench          flywrench
    CHAR_JILL            = 18,   // Jill               jill
    CHAR_VVVVVV          = 19,   // VVVVVV             vvvvvv
    CHAR_TOFUBOY         = 20,   // TofuBoy            tofuboy
    CHAR_MACHINARIUM     = 21,   // Machinarium        mech
    CHAR_THEKID          = 22,   // TheKid             kid
    CHAR_HEADCRAB        = 23,   // HeadCrab           headcrab
    CHAR_OGMO            = 24,   // Ogmo               ogmo
    CHAR_POTATOBOY       = 25,   // PotatoBoy          potatoboy
    CHAR_MEATBOY_ENDING  = 26,   // MeatboyEnding      meatboyend
    CHAR_ALIENHOMINID    = 27,   // AlienHominid       ah
    CHAR_SPRINTMEATBOY   = 28,   // SprintMeatBoy      meatboyanim
    CHAR_TIM             = 29,   // Tim                Tim
    NUM_CHARACTER_SLOTS  = 31,
};

// The movement tuning read from CharProps/<name>.props (+0x84c..+0x9d8).
struct CharacterProps
{
    float values[11];        // +0x84c (0x213) speeds, gravity, jump; [8] = +0x86c, [9] = +0x870, [10] = +0x874
    float vec2[24][2];       // +0x878 (0x21e) 16, 22 or 24 used by file version
    float vec4[9][4];        // +0x938 (0x24e) 8 or 9 used, xyz read
    float extra[5];          // +0x9c8 (0x272) [0..2] colour, [3], [4]
};

// The clips a character plays (0x568 bytes at +0xd8). Each state has its
// clip and any "<name>_alt<n>" variants.
struct CharacterClips
{
    enum { NUM_STATES = 0x18, NUM_EFFECTS = 9 };
    FlashLibrary* library = nullptr;                            // +0x000
    std::vector<FlashLibraryInstance*> states[NUM_STATES];      // +0x004 0x38 each
    FlashLibraryInstance* effects[NUM_EFFECTS] = {};            // +0x544
};

class MeatBoyCharactor
{
public:
    // 0x004dee80: logs "Loading Character: %s" ... "Finished Loading
    // Character: %s".
    MeatBoyCharactor(const std::string& libraryPath, int type);
    // Clone constructor (0x004e0c20 through each type's clone ctor): logs
    // "Cloning Charactor" ... "Finished Charactor".
    MeatBoyCharactor(const MeatBoyCharactor& source, int cloneIndex);
    virtual ~MeatBoyCharactor();

    // vtable +0x28, 0x004e15d0: logs "Initialize Character" and runs
    // CreateClones.
    void Initialize();
    // vtable +0x2c, 0x004e0e30: makes the 40 clones (0x004e9460).
    virtual void CreateClones();

    int  Type() const       { return m_type; }
    bool IsClone() const    { return m_isClone != 0; }
    uint32_t m_flags = 0x50081;   // +0x7b4 bit 28: second player's slot

    enum { NUM_CLONES = 40 };

protected:
    // 0x004e1030: loads (or reuses) the library and finds the clips.
    void LoadClips(const std::string& libraryPath, bool registerLibrary);
    // The props file part of 0x004dee80.
    void LoadProps(const std::string& libraryPath);

    CharacterClips*   m_clips = nullptr;          // +0x0d8
    std::vector<FlashLibraryInstance*> m_extraClips;  // +0xa48.. per class (see kExtraClips)
    MeatBoyCharactor* m_clones[NUM_CLONES] = {};  // +0x7c0 (0xa0-byte array)
    CharacterProps    m_props = {};               // +0x84c
    std::string       m_propsPath;                // +0x9f8
    void*             m_unk9dc = nullptr;         // +0x9dc shared with clones
    int               m_isClone = 0;              // +0x9e0
    int               m_type = 0;                 // +0x9f4
    int               m_cloneIndex = 0;           // +0xa44
};

// 0x004ea1b0: creates a character of `type`, initialises it and logs
// "Finished Loading Meat Boy Charactor in %i milliseconds". Unless
// `notListed`, adds it to the character list (DAT_0070b298 +0x18).
MeatBoyCharactor* CreateCharacter(int type, int secondPlayer, int notListed);

// 0x004e9b00: (re)creates the character in slot `type` for player
// `secondPlayer` and stores it in that player's slot table.
MeatBoyCharactor* LoadCharacterSlot(int type, int secondPlayer, int notListed);

// 0x004e9460: a clone of `source` of the same type.
MeatBoyCharactor* CloneCharacter(const MeatBoyCharactor& source, int cloneIndex);

} // namespace SMB_1
