#include "Window.h"
#include "Log.h"
#include "platform/PlatformInput.h"
#include "platform/win32/Resource.h"

Window* g_window = nullptr;   // DAT_00711dd8

static const char* kClassName = "TOMMUNISMENGINE_GAME";

// 0x00455110
LRESULT CALLBACK Window::DefaultProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (g_window && g_window->m_hwnd)
        ShowCursor(g_window->m_showCursor);
    if (msg == WM_MOUSEWHEEL)
        Platform::Mouse_AddWheel((float)GET_WHEEL_DELTA_WPARAM(wp) / (float)WHEEL_DELTA);
    if (msg == WM_CLOSE) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

// 0x00454ea0
Window::Window(const WindowDesc& desc)
    : m_hwnd(nullptr), m_desc(desc), m_screenWidth(0), m_screenHeight(0), m_aspect(1.0f)
{
    m_instance = GetModuleHandleA(nullptr);

    if (desc.createWindow != 1) {
        m_hwnd = desc.externalHwnd;
    } else {
        WNDCLASSEXA wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = desc.wndProc ? desc.wndProc : &Window::DefaultProc;
        wc.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
        wc.hInstance = m_instance;
        wc.hCursor = LoadCursorA(nullptr, (LPCSTR)IDC_ARROW);
        // Not in the original, which leaves both icons empty.
        wc.hIcon = (HICON)LoadImageA(m_instance, MAKEINTRESOURCEA(IDI_GAME), IMAGE_ICON,
                                     GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_SHARED);
        wc.hIconSm = (HICON)LoadImageA(m_instance, MAKEINTRESOURCEA(IDI_GAME), IMAGE_ICON,
                                       GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED);
        wc.lpszClassName = kClassName;
        if (!RegisterClassExA(&wc))
            FatalError("Could not register the class");

        m_screenWidth = GetSystemMetrics(SM_CXSCREEN);
        m_screenHeight = GetSystemMetrics(SM_CYSCREEN);
        int x, y, w, h;
        DWORD style;
        if (m_desc.fullscreen == 1) {
            // TODO: the export loses the height here; the screen height is the obvious fit.
            x = 0; y = 0;
            w = m_screenWidth; h = m_screenHeight;
            style = WS_POPUP;
        } else {
            style = WS_OVERLAPPEDWINDOW;   // 0x00cf0000
            RECT rc;
            SetRect(&rc, 0, 0, desc.width, desc.height);
            AdjustWindowRectEx(&rc, style, FALSE, WS_EX_APPWINDOW);
            w = rc.right - rc.left;
            h = rc.bottom - rc.top;
            x = (m_screenWidth >> 1) - (desc.width >> 1);
            y = (m_screenHeight >> 1) - (desc.height >> 1);
            if (x < 0) x = 0;
            if (y < 0) y = 0;
        }
        m_hwnd = CreateWindowExA(WS_EX_APPWINDOW, kClassName, desc.title,
                                 style | WS_CLIPSIBLINGS | WS_CLIPCHILDREN,
                                 x, y, w, h, nullptr, nullptr, m_instance, nullptr);
        if (!m_hwnd)
            FatalError("Unable to create window");
        if (desc.show == 1) {
            ShowWindow(m_hwnd, SW_SHOWNORMAL);
            UpdateWindow(m_hwnd);
            BringWindowToTop(m_hwnd);
        }
        m_desc.externalHwnd = nullptr;
    }
    m_aspect = (float)desc.width / (float)desc.height;
    g_window = this;
    // The original also calls CreateWindowStationA(NULL, 0, 0x37f, NULL)
    // here and keeps the result in DAT_00711ee4. Purpose unknown; skipped.
}

// 0x004550e0
Window::~Window()
{
    // +0x08 is cleared when this object created the window itself.
    if (m_desc.externalHwnd == nullptr)
        DestroyWindow(m_hwnd);
    UnregisterClassA(kClassName, m_instance);
    if (g_window == this)
        g_window = nullptr;
}
