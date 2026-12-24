// The DualShock 4 and DualSense, read as HID devices over USB or Bluetooth.
// Not in the original, which left them to DirectInput without knowing which
// button is which. Nothing is ever written to the pad, so its lights and
// report mode stay as they are for other programs.
#include "PadBackends.h"
#include "platform/SonyPadReport.h"

#include <windows.h>
#include <hidsdi.h>

namespace Platform {

struct SonyPad
{
    HANDLE      file = INVALID_HANDLE_VALUE;
    OVERLAPPED  overlapped = {};
    bool        reading = false;    // a ReadFile is under way into `buffer`
    bool        present = false;    // false for the USB adapter without a pad
    PadKind     kind = PAD_KIND_DUALSHOCK4;
    PadState    state;
    std::string path;
    DWORD       reportSize = 0;     // the longest input report (at most 547 bytes)
    uint8_t     buffer[1024];
};
static SonyPad g_pads[PAD_SONY_MAX];
static bool    g_lookAgain = false;   // a pad was closed

static bool KindFromProduct(uint16_t product, PadKind* kind)
{
    switch (product) {
    case 0x05c4:   // DualShock 4
    case 0x09cc:   // DualShock 4, second model
    case 0x0ba0:   // its USB wireless adapter
        *kind = PAD_KIND_DUALSHOCK4;
        return true;
    case 0x0ce6:   // DualSense
    case 0x0df2:   // DualSense Edge
        *kind = PAD_KIND_DUALSENSE;
        return true;
    }
    return false;
}

bool SonyPad_Handles(uint16_t vendor, uint16_t product)
{
    PadKind kind;
    return vendor == 0x054c && KindFromProduct(product, &kind);
}

static void ClosePad(SonyPad& pad)
{
    if (pad.file == INVALID_HANDLE_VALUE)
        return;
    if (pad.reading) {
        CancelIo(pad.file);
        DWORD got;
        GetOverlappedResult(pad.file, &pad.overlapped, &got, TRUE);
        pad.reading = false;
    }
    CloseHandle(pad.file);
    CloseHandle(pad.overlapped.hEvent);
    pad.file = INVALID_HANDLE_VALUE;
    pad.overlapped = {};
    pad.present = false;
    pad.path.clear();
    g_lookAgain = true;
}

// The size reads of `file` must have, or 0.
static DWORD InputReportSize(HANDLE file)
{
    PHIDP_PREPARSED_DATA data = nullptr;
    if (!HidD_GetPreparsedData(file, &data))
        return 0;
    HIDP_CAPS caps = {};
    const bool ok = HidP_GetCaps(data, &caps) == HIDP_STATUS_SUCCESS;
    HidD_FreePreparsedData(data);
    return ok ? caps.InputReportByteLength : 0;
}

static void OpenPad(SonyPad& pad, const HidPad& device, PadKind kind)
{
    HANDLE file = CreateFileA(device.path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                              OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return;   // kept by another program
    const DWORD reportSize = InputReportSize(file);
    HANDLE event = nullptr;
    if (reportSize > 0 && reportSize <= sizeof(pad.buffer))
        event = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    if (!event) {
        CloseHandle(file);
        return;
    }
    pad.file = file;
    pad.overlapped = {};
    pad.overlapped.hEvent = event;
    pad.reading = false;
    pad.reportSize = reportSize;
    pad.kind = kind;
    pad.state = PadState();
    pad.path = device.path;
    // The adapter is there without a pad until a report says otherwise.
    pad.present = device.product != 0x0ba0;
}

// Opens the pads plugged in since the last look, when Windows' device list
// has changed. Asked at most twice a second.
static void LookForPads()
{
    static bool looked = false;
    static DWORD lastLook = 0;
    static std::vector<HANDLE> lastDevices;
    DWORD now = GetTickCount();
    if (looked && now - lastLook < 500)
        return;
    lastLook = now;

    UINT count = 0;
    GetRawInputDeviceList(nullptr, &count, sizeof(RAWINPUTDEVICELIST));
    std::vector<RAWINPUTDEVICELIST> list(count + 8);
    count = (UINT)list.size();
    UINT found = GetRawInputDeviceList(list.data(), &count, sizeof(RAWINPUTDEVICELIST));
    if (found == (UINT)-1)
        return;
    std::vector<HANDLE> devices;
    for (UINT i = 0; i < found; ++i)
        devices.push_back(list[i].hDevice);
    if (looked && !g_lookAgain && devices == lastDevices)
        return;
    looked = true;
    g_lookAgain = false;
    lastDevices.swap(devices);

    for (const HidPad& device : ListHidPads()) {
        PadKind kind;
        if (!SonyPad_Handles(device.vendor, device.product) || !KindFromProduct(device.product, &kind))
            continue;
        SonyPad* freePad = nullptr;
        bool open = false;
        for (SonyPad& pad : g_pads) {
            if (pad.file == INVALID_HANDLE_VALUE) {
                if (!freePad)
                    freePad = &pad;
            } else if (pad.path == device.path) {
                open = true;
            }
        }
        if (!open && freePad)
            OpenPad(*freePad, device, kind);
    }
}

// Takes every report that has come in; a pad reports up to 1000 times a
// second and Windows keeps the last few.
static void ReadReports(SonyPad& pad)
{
    for (int i = 0; i < 128; ++i) {
        if (!pad.reading) {
            ResetEvent(pad.overlapped.hEvent);
            if (!ReadFile(pad.file, pad.buffer, pad.reportSize, nullptr, &pad.overlapped) &&
                GetLastError() != ERROR_IO_PENDING) {
                ClosePad(pad);   // unplugged
                return;
            }
            pad.reading = true;
        }
        DWORD got = 0;
        if (!GetOverlappedResult(pad.file, &pad.overlapped, &got, FALSE)) {
            if (GetLastError() == ERROR_IO_INCOMPLETE)
                return;
            pad.reading = false;
            ClosePad(pad);
            return;
        }
        pad.reading = false;
        switch (SonyPad_Decode(pad.kind, pad.buffer, got, &pad.state)) {
        case SONYREPORT_STATE:
            pad.present = true;
            break;
        case SONYREPORT_NO_PAD:
            pad.present = false;
            break;
        default:
            break;
        }
    }
}

bool SonyPad_Read(int slot, PadState* state)
{
    if (slot == 0)
        LookForPads();
    SonyPad& pad = g_pads[slot];
    if (pad.file == INVALID_HANDLE_VALUE)
        return false;
    ReadReports(pad);
    if (!pad.present)
        return false;
    *state = pad.state;
    return true;
}

PadKind SonyPad_Kind(int slot)
{
    return g_pads[slot].kind;
}

} // namespace Platform
