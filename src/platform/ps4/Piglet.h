// The calls of OpenGL ES 2 and EGL, for the PS4: they go to the Piglet that
// GlContext_PS4.cpp loaded. Linked in the usual way they would go to the
// console's own, which can't compile shaders.
//
// Include it after the GL's and EGL's headers. A call that is new to the game
// has to be added to the list.
#pragma once

#include <orbis/Pigletv2VSH.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>

#define PIGLET_CALLS(X) \
    X(eglBindAPI) X(eglChooseConfig) X(eglCreateContext) X(eglCreateWindowSurface) X(eglDestroyContext) \
    X(eglDestroySurface) X(eglGetDisplay) X(eglGetError) X(eglInitialize) X(eglMakeCurrent) X(eglSwapBuffers) \
    X(eglSwapInterval) X(eglTerminate) X(scePigletSetConfigurationVSH) \
    X(glAttachShader) X(glBindAttribLocation) X(glBindBuffer) X(glBindFramebuffer) X(glBindRenderbuffer) \
    X(glBindTexture) X(glBlendEquation) X(glBlendFunc) X(glBufferData) X(glBufferSubData) \
    X(glCheckFramebufferStatus) X(glClear) X(glClearColor) X(glClearDepthf) X(glColorMask) X(glCompileShader) \
    X(glCompressedTexImage2D) \
    X(glCreateProgram) X(glCreateShader) X(glCullFace) X(glDeleteBuffers) X(glDeleteFramebuffers) \
    X(glDeleteProgram) X(glDeleteShader) X(glDeleteTextures) X(glDepthFunc) X(glDepthMask) X(glDisable) \
    X(glDisableVertexAttribArray) X(glDrawArrays) X(glEnable) X(glEnableVertexAttribArray) \
    X(glFramebufferRenderbuffer) X(glFramebufferTexture2D) X(glGenBuffers) X(glGenFramebuffers) \
    X(glGenRenderbuffers) X(glGenTextures) X(glGetBooleanv) X(glGetError) X(glGetIntegerv) \
    X(glGetProgramInfoLog) X(glGetProgramiv) X(glGetShaderInfoLog) X(glGetShaderiv) X(glGetString) \
    X(glGetUniformLocation) X(glLinkProgram) X(glPixelStorei) X(glRenderbufferStorage) X(glScissor) \
    X(glShaderSource) X(glTexImage2D) X(glTexParameteri) X(glUniform1i) X(glUniform2f) X(glUniform4fv) \
    X(glUseProgram) X(glVertexAttribPointer) X(glViewport)

namespace Platform {
namespace Piglet {
#define PIGLET_DECLARE(name) extern decltype(&::name) p_##name;
PIGLET_CALLS(PIGLET_DECLARE)
#undef PIGLET_DECLARE
extern decltype(&::glDepthRangef) p_glDepthRangef;   // may be missing
} // namespace Piglet
} // namespace Platform

#define eglBindAPI ::Platform::Piglet::p_eglBindAPI
#define eglChooseConfig ::Platform::Piglet::p_eglChooseConfig
#define eglCreateContext ::Platform::Piglet::p_eglCreateContext
#define eglCreateWindowSurface ::Platform::Piglet::p_eglCreateWindowSurface
#define eglDestroyContext ::Platform::Piglet::p_eglDestroyContext
#define eglDestroySurface ::Platform::Piglet::p_eglDestroySurface
#define eglGetDisplay ::Platform::Piglet::p_eglGetDisplay
#define eglGetError ::Platform::Piglet::p_eglGetError
#define eglInitialize ::Platform::Piglet::p_eglInitialize
#define eglMakeCurrent ::Platform::Piglet::p_eglMakeCurrent
#define eglSwapBuffers ::Platform::Piglet::p_eglSwapBuffers
#define eglSwapInterval ::Platform::Piglet::p_eglSwapInterval
#define eglTerminate ::Platform::Piglet::p_eglTerminate
#define scePigletSetConfigurationVSH ::Platform::Piglet::p_scePigletSetConfigurationVSH
#define glAttachShader ::Platform::Piglet::p_glAttachShader
#define glBindAttribLocation ::Platform::Piglet::p_glBindAttribLocation
#define glBindBuffer ::Platform::Piglet::p_glBindBuffer
#define glBindFramebuffer ::Platform::Piglet::p_glBindFramebuffer
#define glBindRenderbuffer ::Platform::Piglet::p_glBindRenderbuffer
#define glBindTexture ::Platform::Piglet::p_glBindTexture
#define glBlendEquation ::Platform::Piglet::p_glBlendEquation
#define glBlendFunc ::Platform::Piglet::p_glBlendFunc
#define glBufferData ::Platform::Piglet::p_glBufferData
#define glBufferSubData ::Platform::Piglet::p_glBufferSubData
#define glCheckFramebufferStatus ::Platform::Piglet::p_glCheckFramebufferStatus
#define glClear ::Platform::Piglet::p_glClear
#define glClearColor ::Platform::Piglet::p_glClearColor
#define glClearDepthf ::Platform::Piglet::p_glClearDepthf
#define glColorMask ::Platform::Piglet::p_glColorMask
#define glCompileShader ::Platform::Piglet::p_glCompileShader
#define glCompressedTexImage2D ::Platform::Piglet::p_glCompressedTexImage2D
#define glCreateProgram ::Platform::Piglet::p_glCreateProgram
#define glCreateShader ::Platform::Piglet::p_glCreateShader
#define glCullFace ::Platform::Piglet::p_glCullFace
#define glDeleteBuffers ::Platform::Piglet::p_glDeleteBuffers
#define glDeleteFramebuffers ::Platform::Piglet::p_glDeleteFramebuffers
#define glDeleteProgram ::Platform::Piglet::p_glDeleteProgram
#define glDeleteShader ::Platform::Piglet::p_glDeleteShader
#define glDeleteTextures ::Platform::Piglet::p_glDeleteTextures
#define glDepthFunc ::Platform::Piglet::p_glDepthFunc
#define glDepthMask ::Platform::Piglet::p_glDepthMask
#define glDepthRangef ::Platform::Piglet::p_glDepthRangef
#define glDisable ::Platform::Piglet::p_glDisable
#define glDisableVertexAttribArray ::Platform::Piglet::p_glDisableVertexAttribArray
#define glDrawArrays ::Platform::Piglet::p_glDrawArrays
#define glEnable ::Platform::Piglet::p_glEnable
#define glEnableVertexAttribArray ::Platform::Piglet::p_glEnableVertexAttribArray
#define glFramebufferRenderbuffer ::Platform::Piglet::p_glFramebufferRenderbuffer
#define glFramebufferTexture2D ::Platform::Piglet::p_glFramebufferTexture2D
#define glGenBuffers ::Platform::Piglet::p_glGenBuffers
#define glGenFramebuffers ::Platform::Piglet::p_glGenFramebuffers
#define glGenRenderbuffers ::Platform::Piglet::p_glGenRenderbuffers
#define glGenTextures ::Platform::Piglet::p_glGenTextures
#define glGetBooleanv ::Platform::Piglet::p_glGetBooleanv
#define glGetError ::Platform::Piglet::p_glGetError
#define glGetIntegerv ::Platform::Piglet::p_glGetIntegerv
#define glGetProgramInfoLog ::Platform::Piglet::p_glGetProgramInfoLog
#define glGetProgramiv ::Platform::Piglet::p_glGetProgramiv
#define glGetShaderInfoLog ::Platform::Piglet::p_glGetShaderInfoLog
#define glGetShaderiv ::Platform::Piglet::p_glGetShaderiv
#define glGetString ::Platform::Piglet::p_glGetString
#define glGetUniformLocation ::Platform::Piglet::p_glGetUniformLocation
#define glLinkProgram ::Platform::Piglet::p_glLinkProgram
#define glPixelStorei ::Platform::Piglet::p_glPixelStorei
#define glRenderbufferStorage ::Platform::Piglet::p_glRenderbufferStorage
#define glScissor ::Platform::Piglet::p_glScissor
#define glShaderSource ::Platform::Piglet::p_glShaderSource
#define glTexImage2D ::Platform::Piglet::p_glTexImage2D
#define glTexParameteri ::Platform::Piglet::p_glTexParameteri
#define glUniform1i ::Platform::Piglet::p_glUniform1i
#define glUniform2f ::Platform::Piglet::p_glUniform2f
#define glUniform4fv ::Platform::Piglet::p_glUniform4fv
#define glUseProgram ::Platform::Piglet::p_glUseProgram
#define glVertexAttribPointer ::Platform::Piglet::p_glVertexAttribPointer
#define glViewport ::Platform::Piglet::p_glViewport
