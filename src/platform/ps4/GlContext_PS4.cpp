// The OpenGL ES 2 context of the PS4: Piglet, the system's own OpenGL ES,
// which its browser draws with (see the piglet sample of OpenOrbis).
//
// The game's shaders are GLSL and have to be compiled on the console. The
// Piglet of a PS4 as sold leaves that to a module it does not have,
// libSceShaccVSH.sprx. Homebrew has the player put both modules, taken from
// a system that has them, into /data/self/system/common/lib/; they are
// looked for there first. They are Sony's and can't be part of this project.
#include "platform/gl/GlContext.h"
#include "platform/PlatformWindow.h"

#include <orbis/Pigletv2VSH.h>
#include <orbis/Sysmodule.h>
#include <orbis/libkernel.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <stdio.h>
#include <string.h>
#include <string>

namespace Platform {

namespace {

const int kWidth = 1920, kHeight = 1080;

EGLDisplay g_display = EGL_NO_DISPLAY;
EGLSurface g_surface = EGL_NO_SURFACE;
EGLContext g_context = EGL_NO_CONTEXT;

bool LoadModule(const std::string& path)
{
    return (int32_t)sceKernelLoadStartModule(path.c_str(), 0, nullptr, 0, nullptr, nullptr) >= 0;
}

bool LoadPiglet()
{
    const std::string own = "/data/self/system/common/lib/";
    if (LoadModule(own + "libScePigletv2VSH.sprx")) {
        LoadModule(own + "libSceShaccVSH.sprx");
        return true;
    }
    return LoadModule(std::string("/") + sceKernelGetFsSandboxRandomWord() + "/common/lib/libScePigletv2VSH.sprx");
}

} // namespace

bool GlContext_Open(void*, char* error, size_t errorSize)
{
    if (!LoadPiglet()) {
        snprintf(error, errorSize, "Could not load libScePigletv2VSH.sprx");
        return false;
    }
    OrbisPglConfig memory;
    memset(&memory, 0, sizeof(memory));
    memory.size = sizeof(memory);
    memory.flags = ORBIS_PGL_FLAGS_USE_COMPOSITE_EXT | ORBIS_PGL_FLAGS_USE_FLEXIBLE_MEMORY | 0x60;
    memory.processOrder = 1;
    memory.systemSharedMemorySize = 250 * 1024 * 1024;
    memory.videoSharedMemorySize = 512 * 1024 * 1024;
    memory.maxMappedFlexibleMemory = 170 * 1024 * 1024;
    memory.drawCommandBufferSize = 1 * 1024 * 1024;
    memory.lcueResourceBufferSize = 1 * 1024 * 1024;
    memory.dbgPosCmd_0x40 = kWidth;
    memory.dbgPosCmd_0x44 = kHeight;
    memory.unk_0x5C = 2;
    static const EGLint kConfig[] = {
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
        EGL_DEPTH_SIZE, 0, EGL_STENCIL_SIZE, 0, EGL_SAMPLE_BUFFERS, 0, EGL_SAMPLES, 0,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_NONE,
    };
    static const EGLint kContext[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    static const EGLint kWindow[] = { EGL_RENDER_BUFFER, EGL_BACK_BUFFER, EGL_NONE };
    static OrbisPglWindow window = { 0, (khronos_uint32_t)kWidth, (khronos_uint32_t)kHeight, 0 };
    EGLConfig config = nullptr;
    EGLint count = 0;
    const char* step = nullptr;
    if (!scePigletSetConfigurationVSH(&memory))
        step = "scePigletSetConfigurationVSH";
    else if ((g_display = eglGetDisplay(EGL_DEFAULT_DISPLAY)) == EGL_NO_DISPLAY)
        step = "eglGetDisplay";
    else if (!eglInitialize(g_display, nullptr, nullptr))
        step = "eglInitialize";
    else if (!eglBindAPI(EGL_OPENGL_ES_API))
        step = "eglBindAPI";
    else if (!eglSwapInterval(g_display, 1))
        step = "eglSwapInterval";
    else if (!eglChooseConfig(g_display, kConfig, &config, 1, &count) || count < 1)
        step = "eglChooseConfig";
    else if ((g_surface = eglCreateWindowSurface(g_display, config, &window, kWindow)) == EGL_NO_SURFACE)
        step = "eglCreateWindowSurface";
    else if ((g_context = eglCreateContext(g_display, config, EGL_NO_CONTEXT, kContext)) == EGL_NO_CONTEXT)
        step = "eglCreateContext";
    else if (!GlContext_MakeCurrent(true))
        step = "eglMakeCurrent";
    if (step) {
        snprintf(error, errorSize, "%s failed: 0x%x", step, (unsigned)eglGetError());
        return false;
    }
    GLboolean compiler = GL_FALSE;
    glGetBooleanv(GL_SHADER_COMPILER, &compiler);
    if (!compiler) {
        snprintf(error, errorSize, "This PS4's OpenGL ES can't compile shaders: libSceShaccVSH.sprx is missing (see docs/PORTING.md)");
        return false;
    }
    return true;
}

void GlContext_Close()
{
    if (g_display == EGL_NO_DISPLAY)
        return;
    eglMakeCurrent(g_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    if (g_context != EGL_NO_CONTEXT)
        eglDestroyContext(g_display, g_context);
    if (g_surface != EGL_NO_SURFACE)
        eglDestroySurface(g_display, g_surface);
    eglTerminate(g_display);
    g_context = EGL_NO_CONTEXT;
    g_surface = EGL_NO_SURFACE;
    g_display = EGL_NO_DISPLAY;
}

bool GlContext_MakeCurrent(bool current)
{
    if (current)
        return eglMakeCurrent(g_display, g_surface, g_surface, g_context) == EGL_TRUE;
    return eglMakeCurrent(g_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT) == EGL_TRUE;
}

void GlContext_Size(int* width, int* height)
{
    *width = kWidth;
    *height = kHeight;
}

void GlContext_Swap() { eglSwapBuffers(g_display, g_surface); }

} // namespace Platform
