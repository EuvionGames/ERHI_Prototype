#include "Debug.h"

#include <string>

#if defined(__ANDROID__)
#include <EGL/egl.h>
#endif

#ifndef GL_DEBUG_OUTPUT
#define GL_DEBUG_OUTPUT 0x92E0
#define GL_DEBUG_OUTPUT_SYNCHRONOUS 0x8242
#define GL_DEBUG_SOURCE_APPLICATION 0x824A
#define GL_DEBUG_SEVERITY_HIGH 0x9146
#define GL_DEBUG_SEVERITY_MEDIUM 0x9147
#define GL_DEBUG_SEVERITY_LOW 0x9148
#define GL_DEBUG_SEVERITY_NOTIFICATION 0x826B
#endif

namespace ERHI::GL::Debug {

namespace {

#if defined(__ANDROID__)
using DebugProc = void (*)(GLenum, GLenum, GLuint, GLenum, GLsizei, const GLchar*, const void*);
using PFN_Callback = void (*)(DebugProc, const void*);
using PFN_Push = void (*)(GLenum, GLuint, GLsizei, const GLchar*);
using PFN_Pop = void (*)();
using PFN_Label = void (*)(GLenum, GLuint, GLsizei, const GLchar*);
PFN_Callback pCallback = nullptr;
PFN_Push pPush = nullptr;
PFN_Pop pPop = nullptr;
PFN_Label pLabel = nullptr;
#define ERHI_DEBUG_CALLBACK_CONV
#elif !defined(__EMSCRIPTEN__)
#define ERHI_DEBUG_CALLBACK_CONV GLAD_API_PTR
#endif

#if !defined(__EMSCRIPTEN__)
void ERHI_DEBUG_CALLBACK_CONV OnMessage(GLenum, GLenum, GLuint, GLenum severity, GLsizei length, const GLchar* message,
                                        const void* user) {
    const auto* r = static_cast<const detail::Reporter*>(user);
    if (!r || severity == GL_DEBUG_SEVERITY_NOTIFICATION) return;
    std::string text = "GL driver: ";
    text.append(message, length > 0 ? static_cast<size_t>(length) : std::char_traits<char>::length(message));
    if (severity == GL_DEBUG_SEVERITY_HIGH) {
        r->Error(text);
    } else {
        r->Warn(text);
    }
}
#endif

}

void Install(const Caps& caps, const detail::Reporter* reporter) {
    if (!caps.debug || !reporter->Validation()) return;
#if defined(__EMSCRIPTEN__)
    (void)caps;
#elif defined(__ANDROID__)
    pCallback = reinterpret_cast<PFN_Callback>(eglGetProcAddress("glDebugMessageCallbackKHR"));
    pPush = reinterpret_cast<PFN_Push>(eglGetProcAddress("glPushDebugGroupKHR"));
    pPop = reinterpret_cast<PFN_Pop>(eglGetProcAddress("glPopDebugGroupKHR"));
    pLabel = reinterpret_cast<PFN_Label>(eglGetProcAddress("glObjectLabelKHR"));
    if (!pCallback) return;
    glEnable(GL_DEBUG_OUTPUT);
    glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
    pCallback(OnMessage, reporter);
#else
    glEnable(GL_DEBUG_OUTPUT);
    glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
    glDebugMessageCallback(OnMessage, reporter);
#endif
}

void PushGroup(const Caps& caps, const char* name) {
    if (!caps.debug) return;
#if defined(__ANDROID__)
    if (pPush) pPush(GL_DEBUG_SOURCE_APPLICATION, 0, -1, name);
#elif !defined(__EMSCRIPTEN__)
    glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, -1, name);
#else
    (void)name;
#endif
}

void PopGroup(const Caps& caps) {
    if (!caps.debug) return;
#if defined(__ANDROID__)
    if (pPop) pPop();
#elif !defined(__EMSCRIPTEN__)
    glPopDebugGroup();
#endif
}

void Label(const Caps& caps, GLenum identifier, GLuint object, const char* name) {
    if (!caps.debug || !name || !*name) return;
#if defined(__ANDROID__)
    if (pLabel) pLabel(identifier, object, -1, name);
#elif !defined(__EMSCRIPTEN__)
    glObjectLabel(identifier, object, -1, name);
#else
    (void)identifier;
    (void)object;
#endif
}

}
