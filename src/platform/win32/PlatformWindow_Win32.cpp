// Windows backend of PlatformWindow.h, and the program's entry.
#include "platform/PlatformWindow.h"
#include "platform/PlatformInput.h"
#include "platform/win32/Resource.h"

#include <windows.h>
#include <shellapi.h>
#include <stdlib.h>
#include <string.h>

namespace Platform {

static const char* const kClassName = "TOMMUNISMENGINE_GAME";
static HWND g_gameWindow = nullptr;   // the window whose pointer is hidden
static MSG  g_message;

// 0x00455110
static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (g_gameWindow)
        ShowCursor(FALSE);   // Window +0x50, which nothing sets
    if (msg == WM_MOUSEWHEEL)
        Mouse_AddWheel((float)GET_WHEEL_DELTA_WPARAM(wp) / (float)WHEEL_DELTA);
    if (msg == WM_CLOSE) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

// The window part of 0x00454ea0.
void* Window_Create(const WindowParams& params, int* screenWidth, int* screenHeight)
{
    HINSTANCE instance = GetModuleHandleA(nullptr);
    WNDCLASSEXA wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WindowProc;
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorA(nullptr, (LPCSTR)IDC_ARROW);
    // Not in the original, which leaves both icons empty.
    wc.hIcon = (HICON)LoadImageA(instance, MAKEINTRESOURCEA(IDI_GAME), IMAGE_ICON,
                                 GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_SHARED);
    wc.hIconSm = (HICON)LoadImageA(instance, MAKEINTRESOURCEA(IDI_GAME), IMAGE_ICON,
                                   GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED);
    wc.lpszClassName = kClassName;
    if (!RegisterClassExA(&wc))
        return nullptr;

    *screenWidth = GetSystemMetrics(SM_CXSCREEN);
    *screenHeight = GetSystemMetrics(SM_CYSCREEN);
    int x, y, w, h;
    DWORD style;
    if (params.fullscreen) {
        // TODO: the export loses the height here; the screen height is the obvious fit.
        x = 0; y = 0;
        w = *screenWidth; h = *screenHeight;
        style = WS_POPUP;
    } else {
        style = WS_OVERLAPPEDWINDOW;   // 0x00cf0000
        RECT rc;
        SetRect(&rc, 0, 0, params.width, params.height);
        AdjustWindowRectEx(&rc, style, FALSE, WS_EX_APPWINDOW);
        w = rc.right - rc.left;
        h = rc.bottom - rc.top;
        x = (*screenWidth >> 1) - (params.width >> 1);
        y = (*screenHeight >> 1) - (params.height >> 1);
        if (x < 0) x = 0;
        if (y < 0) y = 0;
    }
    HWND hwnd = CreateWindowExA(WS_EX_APPWINDOW, kClassName, params.title,
                                style | WS_CLIPSIBLINGS | WS_CLIPCHILDREN,
                                x, y, w, h, nullptr, nullptr, instance, nullptr);
    if (hwnd && params.show) {
        ShowWindow(hwnd, SW_SHOWNORMAL);
        UpdateWindow(hwnd);
        BringWindowToTop(hwnd);
    }
    return hwnd;
}

// 0x004550e0
void Window_Destroy(void* window)
{
    if (window)
        DestroyWindow((HWND)window);
    UnregisterClassA(kClassName, GetModuleHandleA(nullptr));
}

void Window_SetGame(void* window)
{
    g_gameWindow = (HWND)window;
}

// The window part of 0x00628160.
void Window_SetMode(void* window, uint16_t width, uint16_t height, bool fullscreen)
{
    HWND hwnd = (HWND)window;
    const int screenWidth = GetSystemMetrics(SM_CXSCREEN), screenHeight = GetSystemMetrics(SM_CYSCREEN);
    int x = 0, y = 0, w, h;
    LONG style, exStyle;
    if (!fullscreen) {
        style = WS_OVERLAPPEDWINDOW;   // 0x00cf0000
        exStyle = WS_EX_APPWINDOW | WS_EX_WINDOWEDGE;   // 0x40100
        RECT rc;
        SetRect(&rc, 0, 0, width, height);
        AdjustWindowRectEx(&rc, style, FALSE, exStyle);
        w = rc.right - rc.left;
        h = rc.bottom - rc.top;
        x = (screenWidth >> 1) - (w >> 1);
        y = (screenHeight >> 1) - (h >> 1);
    } else {
        style = WS_POPUP;
        exStyle = WS_EX_APPWINDOW;   // 0x40000
        w = screenWidth;
        h = screenHeight;
    }
    SetWindowLongA(hwnd, GWL_EXSTYLE, exStyle);
    SetWindowLongA(hwnd, GWL_STYLE, style | WS_CLIPSIBLINGS | WS_CLIPCHILDREN);
    // SWP_SHOWWINDOW: the style above has no WS_VISIBLE.
    SetWindowPos(hwnd, nullptr, x, y, w, h, SWP_NOZORDER | SWP_FRAMECHANGED | SWP_SHOWWINDOW);   // 0x160
}

// The message part of 0x004f91d0.
WindowEvent Window_NextMessage()
{
    PeekMessageA(&g_message, nullptr, 0, 0, PM_NOREMOVE);
    if (!PeekMessageA(&g_message, nullptr, 0, 0, PM_REMOVE))
        return WINDOW_NOTHING;
    return g_message.message == WM_QUIT ? WINDOW_QUIT : WINDOW_MESSAGE;
}

void Window_Dispatch()
{
    TranslateMessage(&g_message);
    DispatchMessageA(&g_message);
}

void Window_PostQuit()
{
    PostQuitMessage(0);
}

void Window_ShowError(void* window, const char* title, const char* text)
{
    MessageBoxA((HWND)window, text, title, MB_ICONERROR);
}

void Debug_Print(const char* text)
{
    OutputDebugStringA(text);
}

bool App_HasOption(const char* option)
{
    for (int i = 1; i < __argc; ++i)
        if (strcmp(__argv[i], option) == 0)
            return true;
    return false;
}

// Part of 0x004f8300.
void App_Restart(void* window, const char* arguments)
{
    char exe[0x100];
    GetModuleFileNameA(GetModuleHandleA(nullptr), exe, sizeof(exe));
    SHELLEXECUTEINFOA info = {};
    info.cbSize = sizeof(info);
    info.hwnd = (HWND)window;
    info.lpVerb = "open";
    info.lpFile = exe;
    info.lpParameters = arguments;
    info.nShow = SW_SHOWDEFAULT;
    ShellExecuteExA(&info);
}

} // namespace Platform

int WINAPI WinMain(HINSTANCE instance, HINSTANCE /*prev*/, LPSTR commandLine, int /*show*/)
{
    return Game_Main(instance, commandLine);
}
