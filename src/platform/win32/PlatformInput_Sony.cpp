// The DualShock 4 and DualSense, read as HID devices over USB or Bluetooth.
// Not in the original, which left them to DirectInput without knowing which
// button is which. All that is written to a pad is the colour of its light.
// Over Bluetooth that also turns the pad's full reports on, until it is
// switched off.
#include "PadBackends.h"
#include "platform/SonyPadReport.h"

#include <windows.h>
#include <hidsdi.h>
#include <string.h>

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

    bool        writable = false;   // opened for writing too
    bool        bluetooth = false;
    bool        writing = false;    // a WriteFile is under way from `out`
    OVERLAPPED  writeOverlapped = {};
    DWORD       outSize = 0;        // the size writes must have
    uint8_t     out[1024];
    uint8_t     sequence = 0;
    bool        setupSent = false;  // the DualSense's first report
    bool        lightSent = false;
    DWORD       lightTime = 0;      // when it was
};
static SonyPad g_pads[PAD_SONY_MAX];
static bool    g_lookAgain = false;   // a pad was closed
static bool    g_lightOn = false;     // SonyPad_SetLight was called
static uint8_t g_light[3] = {};

// The colour is sent again this often, in case the pad's own light (as when
// it has just connected) or another program replaced it.
static const DWORD kLightAgainMs = 3000;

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
    if (pad.writing) {
        CancelIo(pad.file);
        DWORD sent;
        GetOverlappedResult(pad.file, &pad.writeOverlapped, &sent, TRUE);
        pad.writing = false;
    }
    CloseHandle(pad.file);
    CloseHandle(pad.overlapped.hEvent);
    if (pad.writeOverlapped.hEvent)
        CloseHandle(pad.writeOverlapped.hEvent);
    pad.file = INVALID_HANDLE_VALUE;
    pad.overlapped = {};
    pad.writeOverlapped = {};
    pad.present = false;
    pad.path.clear();
    g_lookAgain = true;
}

// The sizes reads and writes of `file` must have, or 0.
static void ReportSizes(HANDLE file, DWORD* input, DWORD* output)
{
    *input = *output = 0;
    PHIDP_PREPARSED_DATA data = nullptr;
    if (!HidD_GetPreparsedData(file, &data))
        return;
    HIDP_CAPS caps = {};
    if (HidP_GetCaps(data, &caps) == HIDP_STATUS_SUCCESS) {
        *input = caps.InputReportByteLength;
        *output = caps.OutputReportByteLength;
    }
    HidD_FreePreparsedData(data);
}

static void OpenPad(SonyPad& pad, const HidPad& device, PadKind kind)
{
    bool writable = true;
    HANDLE file = CreateFileA(device.path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        writable = false;   // its light stays as it is
        file = CreateFileA(device.path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                           OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    }
    if (file == INVALID_HANDLE_VALUE)
        return;   // kept by another program
    DWORD reportSize, outSize;
    ReportSizes(file, &reportSize, &outSize);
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

    pad.bluetooth = reportSize != 64;   // USB reports are 64 bytes long
    pad.writing = false;
    pad.writeOverlapped = {};
    pad.writeOverlapped.hEvent = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    pad.outSize = outSize;
    pad.writable = writable && pad.writeOverlapped.hEvent && outSize <= sizeof(pad.out);
    pad.sequence = 0;
    pad.setupSent = false;
    pad.lightSent = false;
}

// Whether the last write is over; `waitMs` is how long to wait for it.
static bool WriteDone(SonyPad& pad, DWORD waitMs)
{
    if (!pad.writing)
        return true;
    if (WaitForSingleObject(pad.writeOverlapped.hEvent, waitMs) != WAIT_OBJECT_0)
        return false;
    DWORD sent;
    GetOverlappedResult(pad.file, &pad.writeOverlapped, &sent, FALSE);
    pad.writing = false;
    return true;
}

// Sends a light report without waiting. A pad that is gone is found out by
// its reads.
static void SendLight(SonyPad& pad, bool setup, const uint8_t rgb[3])
{
    memset(pad.out, 0, sizeof(pad.out));
    size_t size = SonyPad_EncodeLight(pad.kind, pad.bluetooth, setup, pad.sequence, rgb, pad.out);
    pad.sequence = (uint8_t)((pad.sequence + 1) & 15);
    if (size < pad.outSize)
        size = pad.outSize;   // Windows wants the longest report's size
    ResetEvent(pad.writeOverlapped.hEvent);
    if (WriteFile(pad.file, pad.out, (DWORD)size, nullptr, &pad.writeOverlapped) ||
        GetLastError() == ERROR_IO_PENDING)
        pad.writing = true;
}

static void UpdateLight(SonyPad& pad)
{
    if (!g_lightOn || !pad.writable || !WriteDone(pad, 0))
        return;
    if (pad.kind == PAD_KIND_DUALSENSE && !pad.setupSent) {
        SendLight(pad, true, g_light);
        pad.setupSent = true;
        return;
    }
    const DWORD now = GetTickCount();
    if (pad.lightSent && now - pad.lightTime < kLightAgainMs)
        return;
    SendLight(pad, false, g_light);
    pad.lightSent = true;
    pad.lightTime = now;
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
    if (!pad.present) {
        pad.lightSent = false;
        return false;
    }
    UpdateLight(pad);
    *state = pad.state;
    return true;
}

PadKind SonyPad_Kind(int slot)
{
    return g_pads[slot].kind;
}

void SonyPad_SetLight(uint8_t red, uint8_t green, uint8_t blue)
{
    g_light[0] = red;
    g_light[1] = green;
    g_light[2] = blue;
    g_lightOn = true;
    for (SonyPad& pad : g_pads)
        pad.lightSent = false;
}

// The light would keep the game's colour; the dim blue of a console's first
// player is what most programs leave a pad with.
void SonyPad_Shutdown()
{
    static const uint8_t kBlue[3] = { 0, 0, 64 };
    for (SonyPad& pad : g_pads) {
        if (pad.file == INVALID_HANDLE_VALUE)
            continue;
        if (g_lightOn && pad.writable && pad.present && pad.lightSent && WriteDone(pad, 200)) {
            SendLight(pad, false, kBlue);
            WriteDone(pad, 200);
        }
        ClosePad(pad);
    }
    g_lightOn = false;
}

} // namespace Platform
