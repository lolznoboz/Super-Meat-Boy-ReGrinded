// CharProps/*.props - character physics/animation tuning.
//
// u32 version (4 or 6) followed by 32-bit words (mostly floats, a few ints).
//   version 6: 91 words (368 bytes)   version 4: 72 words (292 bytes)
// Word meanings (index into `words`, i.e. after the version), from the PC
// version's MeatBoyCharactor loader and update (SuperMeatBoy.exe):
//   [0]  run speed factor: top speed x30, acceleration x60 per second (13)
//   [1]  walk speed factor (8)
//   [2]  jump speed (300)
//   [3]  wall jump upward speed (350)
//   [4]  wall jump sideways push (300)
//   [5]  wall friction: share of gravity a wall takes away (0.4)
//   [6]  velocity damping in the physics step (0)
//   [7]  gravity (-550)
//   [8]  1.0, copied to two body scale fields
//   [9], [10]  collision probe sizes (6, 6)
//   then 16 x 2 and 23 x 3 floats (animation offsets), and at the end:
//   [n-5] seconds between dust puffs walking (0.09)   [n-4] 0.1, unknown
//   [n-3] seconds between dust puffs running (0.07)
//   [n-2] top speed factor on some slopes (0.4 / 0.65)
//   [n-1] acceleration multiplier against the current motion (2)
#pragma once

#include "../core/Types.h"
#include <string>
#include <vector>

namespace smb {

struct CharProps
{
    u32 version;
    std::vector<u32> words;      // raw 32-bit values, host order

    f32 f(size_t i) const;       // word i as float
    u32 u(size_t i) const { return i < words.size() ? words[i] : 0; }
};

bool loadCharProps(const std::vector<u8>& data, CharProps& out, std::string* error = NULL);

} // namespace smb
