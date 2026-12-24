// Not in the original (see ConsoleCharacters.h).
#include "ConsoleCharacters.h"
#include "MeatBoyCharactor.h"
#include "SMBChapterData.h"

namespace SMB_1 {

int g_characterSet = CHARSET_BOTH;

namespace {

// The console unlocks (bandages): Gish 10, Tim 50, Spelunky 70, Pink
// Knight 90, The Ninja 100, the counts of the PC characters they replace.
struct Pair { int console, pc; };
const Pair kPairs[] = {
    { CHAR_GISH,       CHAR_HEADCRAB },
    { CHAR_TIM,        CHAR_NAIJA },
    { CHAR_SPELUNKY,   CHAR_RUNMAN },
    { CHAR_PINKKNIGHT, CHAR_VVVVVV },
    { CHAR_THENINJA,   CHAR_MRMINECRAFT },
};

} // namespace

int ConsolePcCounterpart(int character)
{
    for (const Pair& p : kPairs)
        if (p.console == character)
            return p.pc;
    return -1;
}

int ConsoleReplacement(int pcCharacter)
{
    for (const Pair& p : kPairs)
        if (p.pc == pcCharacter)
            return p.console;
    return -1;
}

bool IsConsoleCharacter(int character)
{
    return ConsolePcCounterpart(character) != -1;
}

bool CharacterOffered(int character)
{
    if (IsConsoleCharacter(character))
        return g_characterSet != CHARSET_PC;
    // Josef is PC only too (the consoles have Alien Hominid in his
    // place), though no console character replaces him.
    if (ConsoleReplacement(character) != -1 || character == CHAR_MACHINARIUM)
        return g_characterSet != CHARSET_CONSOLE;
    return true;
}

bool CharacterUnlocked(int character)
{
    int pc = ConsolePcCounterpart(character);
    return g_chapterData->IsFlagSet(pc != -1 ? pc : character);   // 0x004798d0
}

} // namespace SMB_1
