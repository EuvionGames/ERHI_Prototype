
#include "Context.h"

#include <windows.h>

#include <glad/gl.h>
#include <glad/wgl.h>

#include <string>

namespace ERHI::GL {

namespace {

class WglSurface final : public PlatformSurface {
public:
    WglSurface(HWND hwnd, HDC dc) : hwnd_(hwnd), dc_(dc) {}
    ~WglSurface() override { ReleaseDC(hwnd_, dc_); }
    Extent2D Size() const override {
        RECT r{};
        GetClientRect(hwnd_, &r);
        return {static_cast<uint32_t>(r.right - r.left), static_cast<uint32_t>(r.bottom - r.top)};
    }
    HDC Dc() const { return dc_; }

private:
    HWND hwnd_;
    HDC dc_;
};

class WglContext final : public Context {
public:
    WglContext(HGLRC rc, HDC dc, int pixelFormat, bool owned) : rc_(rc), dc_(dc), pixelFormat_(pixelFormat), owned_(owned) {}
    ~WglContext() override {
        if (!owned_) return;
        if (wglGetCurrentContext() == rc_) wglMakeCurrent(nullptr, nullptr);
        wglDeleteContext(rc_);
    }
    Flavor GetFlavor() const override { return Flavor::Desktop; }
    bool MakeCurrent(PlatformSurface* target) override {
        HDC dc = target ? static_cast<WglSurface*>(target)->Dc() : dc_;
        if (wglGetCurrentContext() == rc_ && wglGetCurrentDC() == dc) return true;
        return wglMakeCurrent(dc, rc_) == TRUE;
    }
    void Swap(PlatformSurface* target) override {
        SwapBuffers(target ? static_cast<WglSurface*>(target)->Dc() : dc_);
    }
    bool CanSetSwapInterval() const override { return GLAD_WGL_EXT_swap_control != 0; }
    void SetSwapInterval(PlatformSurface* target, int interval) override {
        if (!GLAD_WGL_EXT_swap_control) return;
        MakeCurrent(target);
        wglSwapIntervalEXT(interval);
    }
    void* NativeHandle() const override { return rc_; }
    bool SharesAcrossWindows() const override { return true; }
    int PixelFormat() const { return pixelFormat_; }

private:
    HGLRC rc_;
    HDC dc_;
    int pixelFormat_;
    bool owned_;
};

std::string LastError(const char* what) {
    return std::string(what) + " failed (Windows error " + std::to_string(GetLastError()) + ")";
}

bool SetFormat(HDC dc, int format, const detail::Reporter& r) {
    const int existing = GetPixelFormat(dc);
    if (existing == format) return true;
    if (existing != 0) {
        r.Error("GL: this window already has another pixel format; WGL can set it only once per window");
        return false;
    }
    PIXELFORMATDESCRIPTOR pfd{};
    DescribePixelFormat(dc, format, sizeof pfd, &pfd);
    if (!SetPixelFormat(dc, format, &pfd)) {
        r.Error("GL: " + LastError("SetPixelFormat"));
        return false;
    }
    return true;
}

std::unique_ptr<WglContext> CreateContext(HDC dc, int& formatOut, const detail::Reporter& r) {
    PIXELFORMATDESCRIPTOR pfd{};
    pfd.nSize = sizeof pfd;
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cAlphaBits = 8;
    pfd.cDepthBits = 24;
    pfd.cStencilBits = 8;
    const int format = ChoosePixelFormat(dc, &pfd);
    if (!format) {
        r.Error("GL: " + LastError("ChoosePixelFormat"));
        return nullptr;
    }
    if (!SetFormat(dc, format, r)) return nullptr;

    HGLRC legacy = wglCreateContext(dc);
    if (!legacy || !wglMakeCurrent(dc, legacy)) {
        r.Error("GL: " + LastError("wglCreateContext"));
        if (legacy) wglDeleteContext(legacy);
        return nullptr;
    }
    const int wglVersion = gladLoaderLoadWGL(dc);
    if (!wglVersion || !GLAD_WGL_ARB_create_context || !GLAD_WGL_ARB_create_context_profile) {
        r.Error("GL: the driver has no WGL_ARB_create_context_profile; a GL 3.3 core context is impossible");
        wglMakeCurrent(nullptr, nullptr);
        wglDeleteContext(legacy);
        return nullptr;
    }

    const int attribs[] = {
        WGL_CONTEXT_MAJOR_VERSION_ARB, 3,
        WGL_CONTEXT_MINOR_VERSION_ARB, 3,
        WGL_CONTEXT_PROFILE_MASK_ARB, WGL_CONTEXT_CORE_PROFILE_BIT_ARB,
        WGL_CONTEXT_FLAGS_ARB, r.Validation() ? WGL_CONTEXT_DEBUG_BIT_ARB : 0,
        0};
    HGLRC rc = wglCreateContextAttribsARB(dc, nullptr, attribs);
    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(legacy);
    if (!rc) {
        r.Error("GL: " + LastError("wglCreateContextAttribsARB (3.3 core)"));
        return nullptr;
    }
    if (!wglMakeCurrent(dc, rc)) {
        r.Error("GL: " + LastError("wglMakeCurrent"));
        wglDeleteContext(rc);
        return nullptr;
    }
    if (!gladLoaderLoadGL()) {
        r.Error("GL: loading the GL functions failed");
        wglMakeCurrent(nullptr, nullptr);
        wglDeleteContext(rc);
        return nullptr;
    }
    formatOut = format;
    return std::make_unique<WglContext>(rc, dc, format, true);
}

}

std::unique_ptr<PlatformSurface> CreatePlatformSurface(const NativeWindow& window, std::unique_ptr<Context>& context,
                                                       const detail::Reporter& r) {
    if (window.kind != NativeWindow::Kind::Win32 || !window.handle) {
        r.Info("GL: not a Win32 window");
        return nullptr;
    }
    HWND hwnd = static_cast<HWND>(window.handle);
    HDC dc = GetDC(hwnd);
    if (!dc) {
        r.Error("GL: " + LastError("GetDC"));
        return nullptr;
    }
    if (!context) {
        int format = 0;
        std::unique_ptr<WglContext> created = CreateContext(dc, format, r);
        if (!created) {
            ReleaseDC(hwnd, dc);
            return nullptr;
        }
        context = std::move(created);
    } else if (!SetFormat(dc, static_cast<WglContext*>(context.get())->PixelFormat(), r)) {
        ReleaseDC(hwnd, dc);
        return nullptr;
    }
    return std::make_unique<WglSurface>(hwnd, dc);
}

std::unique_ptr<Context> CreateWindowlessContext(const detail::Reporter& r) {
    HGLRC rc = wglGetCurrentContext();
    HDC dc = wglGetCurrentDC();
    if (!rc || !dc) {
        r.Info("GL: windowless needs a GL context the app made current on this thread");
        return nullptr;
    }
    if (!gladLoaderLoadGL()) {
        r.Error("GL: loading the GL functions failed");
        return nullptr;
    }
    gladLoaderLoadWGL(dc);
    return std::make_unique<WglContext>(rc, dc, GetPixelFormat(dc), false);
}

}
