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

} // namespace Platform
