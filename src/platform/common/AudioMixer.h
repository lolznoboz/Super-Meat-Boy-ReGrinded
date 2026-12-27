// The software mixer behind PlatformAudio.h on every system but Windows: it
// decodes the voices' MS-ADPCM, brings them to the output's rate and adds
// them up, as XAudio2 does. The system's part is only to play the result.
#pragma once

namespace Platform {

// The mix is stereo, 48000 frames a second, as floats (-1..1, not limited).
enum { MIXER_RATE = 48000 };

// Makes the next `frames` frames. Called by the output, on its own thread;
// this is the thread the voices' listeners run on.
void Mixer_Mix(float* stereo, int frames);
// The same as 16-bit samples (limited).
void Mixer_Mix16(short* stereo, int frames);

// Each system's own: starts and stops the thread that plays the mix.
bool AudioOutput_Open();
void AudioOutput_Close();

} // namespace Platform
