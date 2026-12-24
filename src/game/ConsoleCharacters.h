// Not in the original: the console characters (Gish, Tim, Spelunky, Pink
// Knight, The Ninja) and the Characters setting that picks which set the
// game offers. Each console character stands in for a PC one: it unlocks
// with the same bandage count and takes its place when only the console
// set is shown.
#pragma once

namespace SMB_1 {

// The Characters setting ("characterset" in the registry).
enum CharacterSet
{
    CHARSET_BOTH = 0,      // the PC and the console characters
    CHARSET_PC = 1,        // the PC game's characters only (the original)
    CHARSET_CONSOLE = 2,   // the console characters in place of their PC ones
    CHARSET_COUNT
};
extern int g_characterSet;

// The PC character a console character stands in for (it unlocks with
// it), or -1 for one that is not a console character.
int ConsolePcCounterpart(int character);
// The console character that stands in for a PC character, or -1.
int ConsoleReplacement(int pcCharacter);
bool IsConsoleCharacter(int character);

// Whether the character set in use offers this character (Console
// leaves out the five replaced PC characters and Josef).
bool CharacterOffered(int character);
// Unlocked: a console character with its PC counterpart.
bool CharacterUnlocked(int character);

} // namespace SMB_1
