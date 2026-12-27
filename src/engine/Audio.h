// Audio (Src\Audio.cpp; the voices are in XAudioWin.h).
//
// An AudioCue is a loaded sound: cues are shared by path, so creating a
// cue for a path already loaded returns a new AudioCue around the same
// sound. AudioCue::Play starts a voice for the cue; music cues stream
// from their file.
//
// The audio device (Audio, g_audio) keeps the sounds the game started
// without keeping them itself (the Flash clips' key sounds), the effects
// (fades) acting on playing sounds, and the listener: once a frame
// (Update) it frees finished sounds, runs the effects and sets the volume
// of each positioned sound by its distance from the listener.
#pragma once

#include "WaveFile.h"

#include <stdint.h>
#include <string>
#include <vector>

namespace SMB_1 {

class XAudioCue;
struct VoiceSlot;

// SoundInstance::position of a sound that has none (DAT_006f9150 and
// DAT_006f9164, both -1).
extern const float* const kNoSoundPosition;

// A playing sound (0x20 bytes): a member of the object that plays it, or
// one the audio device owns.
struct SoundInstance
{
    VoiceSlot*   voice = nullptr;      // +0x00 NULL once stopped or finished
    int          volume = 100;         // +0x04 0..100
    const float* position = nullptr;   // +0x08 where it plays (x, y, z, w), for the distance volume
    int          playing = 0;          // +0x0c set by Play, cleared by Stop
    int          fixedVolume = 0;      // +0x10 1: the distance does not change its volume
    int          held = 0;             // +0x14 volume changes wait (Audio_SetHeld)
    const void*  owner = nullptr;      // +0x18 who started it (Audio::StopOwner)
    int          unk1c = 0;

    // 0x004fb900
    bool IsPlaying() const { return playing != 0; }
    // 0x004fca30
    void Stop();
    // 0x004fca00
    void SetVolume(int volume);
};

// One cue (0x34 bytes).
class AudioCue
{
public:
    // 0x004fab20: logs "Creating Audio Cue from %s" ... "Finished Creating
    // Cue %s". Loads the sound unless a cue with this path exists.
    static AudioCue* Create(const AudioCueDesc& desc);
    // 0x004fa200: lets go of the shared sound (0x004faeb0), which goes
    // once no cue holds it.
    ~AudioCue();

    // 0x004fb8f0: a music or looping cue.
    bool IsMusic() const { return (m_desc.flags & (AUDIOCUE_MUSIC | AUDIOCUE_LOOP)) != 0; }

    // 0x004fbd00: plays the cue at `volume` (0..100) into `instance`.
    // With `flags` 1 and no instance the audio device makes (and owns) a
    // new one. `mode` 2 lists a music cue without playing it. Music
    // instances are remembered so that Audio_SetMusicVolume reaches them.
    SoundInstance* Play(int mode, int volume, int flags, SoundInstance* instance);

    XAudioCue*   m_sound = nullptr;   // +0x00 shared sound
    int          m_volume = 100;      // +0x04
    int          m_loaderGroup = -1;  // +0x08
    std::string  m_path;              // +0x0c
    AudioCueDesc m_desc;              // +0x24 (desc.path points at m_path)
};

// SMB_1::AudioEffectBase: something that changes playing sounds over time.
class AudioEffect
{
public:
    virtual ~AudioEffect() {}
    // slot 0: one frame.
    virtual void Update() = 0;
    // slot 1: finished (the device then drops it).
    virtual bool IsDone() = 0;
    // slot 2: acts on `instance`.
    virtual bool Uses(const SoundInstance* instance) const = 0;

    uint32_t m_flags = 0;   // +0x04 bit 0: the device deletes it when done
};

// The audio device (0x80 bytes, DAT_0070bf94).
class Audio
{
public:
    // 0x004f9c80: opens the platform audio (0x005305e0).
    Audio();
    ~Audio();

    // 0x004fca80: once a frame (Engine::Update).
    void Update();

    // 0x004fbba0: lists a sound; with `flags` bit 0 the device frees it
    // once it has stopped.
    void AddInstance(SoundInstance* instance, uint32_t flags);
    // 0x004fbad0
    void AddEffect(AudioEffect* effect);
    // 0x004fb730: drops the effects acting on `instance`, and marks it
    // stopped if listed.
    void DropEffectsOn(const SoundInstance* instance);

    // 0x004fb090: stops and frees the listed sounds: all of them (0), or
    // (1) those that play at a position.
    void StopSounds(int positionedOnly);
    // 0x004fc420: those started by `owner`.
    void StopOwner(const void* owner);
    // 0x004fc590: those playing at `position`.
    void StopAtPosition(const float* position);

    // 0x004fc8e0
    void SetListener(const float* position);
    // 0x004fc8c0: the distance at which a sound is silent.
    void SetMaxDistance(float distance) { m_maxDistanceSq = distance * distance; }
    // 0x004fb240 (1) / 0x004fb230 (0): whether distance changes the
    // volume (on in a level, off for the menus and the HUD).
    void SetAttenuation(int on) { m_attenuate[m_player] = on; }
    int  Attenuation() const { return m_attenuate[m_player]; }

    // Not in the original (there the second player's copy of the game has
    // an audio device of its own): whose sounds the calls above and the
    // sounds started from now on are, 0 or 1. Each player hears their own
    // from where they are.
    void SetPlayer(int player) { m_player = player; }

private:
    struct Entry
    {
        uint32_t       flags;      // bit 0: owned
        SoundInstance* instance;
        int            player;
    };
    // Stops `instance`'s voice and frees it (the block the original
    // inlines in each Stop*: 0x005308e0, 0x00530d10, free).
    static void FreeInstance(SoundInstance* instance);

    std::vector<Entry>        m_instances;          // +0x18
    float                     m_listener[2][4] = {};   // +0x34
    float                     m_maxDistanceSq = 0;  // +0x44
    int                       m_attenuate[2] = {};  // +0x48
    int                       m_player = 0;
    std::vector<AudioEffect*> m_effects;            // +0x64
};

// 0x004fc910: the volume of every music cue played so far.
void Audio_SetMusicVolume(int volume);
// 0x004fbc90: while set, music volume changes are kept but not heard
// (and the music is silent).
void Audio_SetHeld(int held);
// 0x00530a40 / 0x00530db0: silences every voice, keeping its volume, and
// gives it back.
void Audio_MuteAll();
void Audio_UnmuteAll();

extern Audio* g_audio;   // DAT_0070bf94

// Guards the device's lists. Taken before XAudio_VoiceLock, never after.
Platform::RecursiveMutex& Audio_DeviceLock();

// The 0x004fb230 ... 0x004fb240 pair the menus, the HUD and the
// cutscenes put around their drawing: the clips drawn in between play
// their sounds at a fixed volume, and distance counts again afterwards.
struct AudioFixedVolumeScope
{
    AudioFixedVolumeScope()  { if (g_audio) g_audio->SetAttenuation(0); }
    ~AudioFixedVolumeScope() { if (g_audio) g_audio->SetAttenuation(1); }
};

// The player's volumes, 0..100 (defined with the game's settings).
extern int g_musicVolume;   // DAT_006f9154
extern int g_soundVolume;   // DAT_006f9158

} // namespace SMB_1
