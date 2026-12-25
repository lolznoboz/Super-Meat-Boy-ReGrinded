// The input reports of Sony's pads, decoded into a PadState. No system
// calls here: the backends only fetch the bytes.
#pragma once

#include "PlatformInput.h"

#include <stddef.h>
#include <stdint.h>

namespace Platform {

enum SonyReportResult
{
    SONYREPORT_IGNORED = 0,   // not an input report
    SONYREPORT_STATE,         // `state` was filled in
    SONYREPORT_NO_PAD,        // the DualShock 4 USB adapter, without a pad
};

// Decodes the `size` bytes of report `data` (its number first), as a
// `kind` pad (PAD_KIND_DUALSHOCK4 or PAD_KIND_DUALSENSE) sends it over USB
// or Bluetooth.
SonyReportResult SonyPad_Decode(PadKind kind, const uint8_t* data, size_t size, PadState* state);

// Builds the output report that sets the light of a `kind` pad and nothing
// else (no rumble). `bluetooth` reports end in a checksum; `sequence` counts
// them (0..15, DualSense only). `setup` is the DualSense's other report,
// sent once before the first colour: it ends the pad's own blue light.
// Returns the report's size (at most SONYREPORT_LIGHT_MAX).
enum { SONYREPORT_LIGHT_MAX = 78 };
size_t SonyPad_EncodeLight(PadKind kind, bool bluetooth, bool setup, uint8_t sequence, const uint8_t rgb[3],
                           uint8_t* data);

} // namespace Platform
