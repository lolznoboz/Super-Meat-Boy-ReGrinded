#include "UserProfile.h"
#include "File.h"
#include "../Registry.h"

#include <stdio.h>
#include <string>

namespace SMB_1 {

UserProfile* g_profiles[4] = {};

UserProfile* CurrentProfile()
{
    return g_profiles[0];
}

// 0x00456b10
UserProfile::UserProfile(int slot)
{
    InitializeCriticalSection(&m_lock);
    m_ready = 1;
    g_profiles[slot] = this;
}

UserProfile::~UserProfile()
{
    DeleteCriticalSection(&m_lock);
}

// 0x00456340
File* UserProfile::OpenFile(const char* name, int write)
{
    EnterCriticalSection(&m_lock);
    std::string path = std::string("UserData/") + name;
    FileDesc desc;
    desc.path = path.c_str();
    desc.mode = write ? "wb" : "rb";
    desc.noPackage = 1;
    return new File(desc);   // 0x00453e90
}

// 0x004564c0
void UserProfile::Read(File* file, void* dst, unsigned size)
{
    if (!file)
        return;   // "pFile != NULL && \"No User Profile File is Open\"" in the original
    file->Read(dst, size);
}

// 0x004564f0
void UserProfile::Write(File* file, const void* src, unsigned size)
{
    if (!file)
        return;   // "pFile != NULL && \"No User Profile File is Open\"" in the original
    file->Write(src, size);
}

// 0x00456540
void UserProfile::Close(File* file)
{
    delete file;
    LeaveCriticalSection(&m_lock);
}

// 0x004565d0
bool UserProfile::FileExists(const char* name) const
{
    std::string path = std::string("UserData/") + name;
    return File::Exists(path.c_str(), 0);
}

// 0x00456a70
void UserProfile::SaveSettings(const Setting* settings, unsigned count)
{
    char name[128];
    for (unsigned i = 0; i < count; ++i) {
        sprintf_s(name, "PROFILESETTING%i", settings[i].index);
        Registry::Entry* entry = nullptr;
        g_registry->Get(name, &entry);
        entry->value.i = settings[i].value;
        entry->type = Registry::TYPE_INT;
    }
    g_registry->Save();
}

// 0x00456890
void UserProfile::LoadSettings(Setting* settings, unsigned count)
{
    char name[128];
    for (unsigned i = 0; i < count; ++i) {
        sprintf_s(name, "PROFILESETTING%i", settings[i].index);
        Registry::Entry* entry = nullptr;
        if (g_registry->Get(name, &entry))
            settings[i].value = entry->value.i;
        else
            settings[i].value = -1;   // added to the registry, unset
    }
}

} // namespace SMB_1
