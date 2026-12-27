// WinUserProfile (Src\Win32\WinUserProfile.cpp): the PC "signed in user".
// It reads and writes the save files in UserData/ and keeps the profile
// settings (PROFILESETTING%i) in the registry. 0x34 bytes, vtable
// 0x006be5a0. Only the slots the save loading and the menus use are
// rebuilt.
#pragma once

#include "engine/Win32/File.h"
#include "platform/PlatformThread.h"

namespace SMB_1 {

class UserProfile
{
public:
    // 0x00456b10
    explicit UserProfile(int slot);
    ~UserProfile();

    // slot 3 (0x004560d0): always signed in on the PC.
    bool IsSignedIn() const { return true; }

    // slot 7 (0x00456340): opens UserData/<name>; holds the profile lock
    // until Close.
    File* OpenFile(const char* name, int write);
    // slot 8 (0x004564c0)
    void  Read(File* file, void* dst, unsigned size);
    // slot 9 (0x004564f0)
    void  Write(File* file, const void* src, unsigned size);
    // One number of the file, little-endian, through the two above.
    template <class T> void ReadValue(File* file, T& v)
    {
        uint8_t b[sizeof(T)];
        SwapToLittleEndian(&v, b, sizeof(T));   // stays as it is at the file's end
        Read(file, b, sizeof(T));
        SwapToLittleEndian(b, &v, sizeof(T));
    }
    template <class T> void WriteValue(File* file, const T& v)
    {
        uint8_t b[sizeof(T)];
        SwapToLittleEndian(&v, b, sizeof(T));
        Write(file, b, sizeof(T));
    }
    // slot 10 (0x00456540): closes `file` and releases the lock.
    void  Close(File* file);
    // slot 17 (0x004565d0): whether UserData/<name> exists.
    bool  FileExists(const char* name) const;

    // A profile setting: a (setting index, value) pair as slots 18 / 19
    // take them.
    struct Setting { int index; int value; };
    // slot 18 (0x00456a70): stores the settings as PROFILESETTING<index>
    // and saves the registry.
    void SaveSettings(const Setting* settings, unsigned count);
    // slot 19 (0x00456890): reads them back; a missing one is added with
    // value -1.
    void LoadSettings(Setting* settings, unsigned count);

    int              m_signedIn = 0;   // +0x04 set by slot 1 (sign in)
    int              m_ready = 1;      // +0x08
    int              m_index = -1;     // +0x10 user index
    Platform::CriticalSection m_lock;           // +0x1c
};

// 0x00505030 with the current user (DAT_0070c0f8): the profile of the
// player who pressed start. The PC build only ever uses slot 0.
UserProfile* CurrentProfile();

extern UserProfile* g_profiles[4];   // DAT_00711e10

} // namespace SMB_1
