// SuperMeatBoy\Src\SuperMeatBoy.cpp
#include "SuperMeatBoy.h"
#include "CutSceneManager.h"
#include "MeatBoyCharactor.h"
#include "engine/Graphics.h"
#include "engine/Keyboard.h"
#include "engine/Log.h"
#include "engine/PropertiesFile.h"
#include "engine/Registry.h"
#include "engine/Window.h"
#include "engine/Win32/File.h"

#include <stdlib.h>
#include <string.h>
#include <windows.h>

namespace SMB_1 {

int g_keyJump = 118;
int g_keySpecial = 67;
int g_keyLeft = 65;
int g_keyRight = 109;
int g_keyUp = 127;
int g_keyDown = 31;
int g_padJump = 0;
int g_padSpecial = 2;
int g_padUseAnalog = 1;

static const int kProfileSetting0Default = 50;   // DAT_006f915c
static const int kProfileSetting1Default = 70;   // DAT_006f9160
int g_profileSetting0 = 100;
int g_profileSetting1 = 100;
int g_oldSaveFound = 0;

// 0x00455fe0: logs "ERROR: <msg>" and shows it, without exiting.
static void ShowError(const char* msg)
{
    Log_Printf(g_engineLog, "ERROR: %s", msg);
    MessageBoxA(g_window ? g_window->Handle() : nullptr, msg, "Error", MB_ICONERROR);
}

// 0x00466900
static int PadButton(const PropertiesValue* v)
{
    int button = atoi(v->value) - 1;
    if (button < 1)
        button = 0;
    if (button > 11)
        button = 11;
    return button;
}

// 0x00467a60
void LoadButtonMap()
{
    if (!File::Exists("buttonmap.cfg", 0))
        return;

    PropertiesFile config;
    config.Load("buttonmap.cfg", 0);
    bool invalid = false;

    const PropertiesBlock* pad = nullptr;
    config.FindBlock(&pad, "gamepad");
    if (pad) {
        const PropertiesValue* jump = PropertiesFile::FindValue(pad, "jump");
        const PropertiesValue* special = PropertiesFile::FindValue(pad, "special");
        const PropertiesValue* analog = PropertiesFile::FindValue(pad, "useanalog");
        if (!jump || !special || !analog)
            invalid = true;
        if (jump)
            g_padJump = PadButton(jump);
        if (special)
            g_padSpecial = PadButton(special);
        if (analog)
            g_padUseAnalog = strcmp(analog->value, "true") == 0;
    }

    const PropertiesBlock* keys = nullptr;
    config.FindBlock(&keys, "keyboard");
    if (keys) {
        const PropertiesValue* up = PropertiesFile::FindValue(keys, "up");
        const PropertiesValue* down = PropertiesFile::FindValue(keys, "down");
        const PropertiesValue* right = PropertiesFile::FindValue(keys, "right");
        const PropertiesValue* left = PropertiesFile::FindValue(keys, "left");
        const PropertiesValue* jump = PropertiesFile::FindValue(keys, "jump");
        const PropertiesValue* special = PropertiesFile::FindValue(keys, "special");
        if (!jump || !special || !up || !down || !right || !left || invalid) {
            g_keyUp = 127;
            g_keyDown = 31;
            g_keyRight = 109;
            g_keyLeft = 65;
            g_keySpecial = 67;
            g_keyJump = 118;
            g_padJump = 0;
            g_padSpecial = 1;
            ShowError("The Button Config File is Invalid\n"
                      "Copy buttonmap.cfg.bak in the install directory and rename it to buttonmap.cfg\n"
                      "Controls are now being set to Defaults");
        } else {
            g_keyUp = Keyboard_KeyFromName(up->value);
            g_keyDown = Keyboard_KeyFromName(down->value);
            g_keyRight = Keyboard_KeyFromName(right->value);
            g_keyLeft = Keyboard_KeyFromName(left->value);
            g_keyJump = Keyboard_KeyFromName(jump->value);
            g_keySpecial = Keyboard_KeyFromName(special->value);
        }
    }
    // Note: a file with no "keyboard" block never reports a bad gamepad block.
}

// 0x00465480: TODO (only the shell exists so the engine can start)
GSuperMeatBoy::GSuperMeatBoy(const char* /*commandLine*/)
{
}

// 0x00467060
void GSuperMeatBoy::Init()
{
    // TODO: 0x00456b10 x4 creates the four WinUserProfile slots
    // (DAT_00711e10[0..3]).
    LoadButtonMap();
    g_graphics->SetViewportMode(1);
    g_profileSetting0 = kProfileSetting0Default;
    g_profileSetting1 = kProfileSetting1Default;
    // TODO: DAT_0070a238 = profile setting 0; 0x00465380 fills a 250-entry
    // identity table (DAT_007099b8); 0x00458b90 / 0x00458bb0 store two
    // table pointers; Steam overlay and callback setup (0x00456c20); a
    // second Registry(1) (DAT_0070a228).

    Registry::Entry* entry = nullptr;
    if (g_registry->Get("PROFILESETTING1", &entry))
        g_profileSetting1 = entry->value.i;
    else
        entry->value.i = kProfileSetting1Default;
    if (g_registry->Get("PROFILESETTING0", &entry))
        g_profileSetting0 = entry->value.i;
    else
        entry->value.i = kProfileSetting0Default;
    if (g_registry->Get("oldost", &entry)) {
        g_oldSaveFound = entry->value.i;
    } else {
        bool exists = File::Exists("UserData/savegame.dat", 0);
        entry->value.i = exists ? 1 : 0;
        entry->type = Registry::TYPE_INT;
        g_oldSaveFound = exists ? 1 : 0;
        g_registry->Save();
    }

    g_cutSceneManager = new GSMBCutSceneManager(1);

    // TODO: key callbacks (0x004f6a60 x3), 0x004babd0 (0x190 bytes,
    // DAT_0070a230) and the character list (0x004e8e10, DAT_0070b298).

    // Every character, for both players.
    for (int type = 0; type < NUM_CHARACTER_SLOTS; ++type) {
        LoadCharacterSlot(type, 0, 1);
        LoadCharacterSlot(type, 1, 1);
    }

    // TODO: the rest of 0x00467060: 0x0046c110 (0x220 bytes), the first
    // player's character, the game render layers (RenderSetup, Light,
    // Boss, Animal, Resolution, Last), 0x00462360 and the first game state.
}

} // namespace SMB_1
