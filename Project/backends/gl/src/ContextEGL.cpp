
#include "Context.h"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <android/native_window.h>

#include <string>

namespace ERHI::GL {

namespace {

std::string EglError(const char* what) {
    char buf[16];
    snprintf(buf, sizeof buf, "0x%04X", eglGetError());
    return std::string(what) + " failed (EGL error " + buf + ")";
}

class EglSurface final : public PlatformSurface {
public:
    EglSurface(EGLDisplay d, EGLConfig c, ANativeWindow* w, EGLSurface s) : display_(d), config_(c), window_(w), surface_(s) {}
    ~EglSurface() override { Destroy(); }
    Extent2D Size() const override {
        EGLint w = 0, h = 0;
        if (surface_ != EGL_NO_SURFACE) {
            eglQuerySurface(display_, surface_, EGL_WIDTH, &w);
            eglQuerySurface(display_, surface_, EGL_HEIGHT, &h);
        }
        return {static_cast<uint32_t>(w), static_cast<uint32_t>(h)};
    }
    void Destroy() {
        if (surface_ == EGL_NO_SURFACE) return;
        if (eglGetCurrentSurface(EGL_DRAW) == surface_) {
            eglMakeCurrent(display_, EGL_NO_SURFACE, EGL_NO_SURFACE, eglGetCurrentContext());
        }
        eglDestroySurface(display_, surface_);
        surface_ = EGL_NO_SURFACE;
    }
    bool Recreate(ANativeWindow* window) {
        Destroy();
        window_ = window;
        surface_ = eglCreateWindowSurface(display_, config_, window_, nullptr);
        return surface_ != EGL_NO_SURFACE;
    }
    EGLSurface Handle() const { return surface_; }

    void Suspend() override { Destroy(); }
    bool Resume(const NativeWindow& window) override {
        if (window.kind != NativeWindow::Kind::Android || !window.handle) return false;
        auto* native = static_cast<ANativeWindow*>(window.handle);
        EGLint visual = 0;
        eglGetConfigAttrib(display_, config_, EGL_NATIVE_VISUAL_ID, &visual);
        ANativeWindow_setBuffersGeometry(native, 0, 0, visual);
        return Recreate(native);
    }

private:
    EGLDisplay display_;
    EGLConfig config_;
    ANativeWindow* window_;
    EGLSurface surface_;
};

class EglContext final : public Context {
public:
    EglContext(EGLDisplay d, EGLConfig c, EGLContext ctx, bool surfaceless)
        : display(d), config(c), context(ctx), surfaceless_(surfaceless) {}
    ~EglContext() override {
        eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        eglDestroyContext(display, context);
    }
    Flavor GetFlavor() const override { return Flavor::ES; }
    bool MakeCurrent(PlatformSurface* target) override {
        EGLSurface s = target ? static_cast<EglSurface*>(target)->Handle() : EGL_NO_SURFACE;
        if (s == EGL_NO_SURFACE && target) return false;
        if (s == EGL_NO_SURFACE && !surfaceless_) return eglGetCurrentContext() == context;
        if (eglGetCurrentContext() == context && eglGetCurrentSurface(EGL_DRAW) == s) return true;
        return eglMakeCurrent(display, s, s, context) == EGL_TRUE;
    }
    void Swap(PlatformSurface* target) override {
        if (target) eglSwapBuffers(display, static_cast<EglSurface*>(target)->Handle());
    }
    bool CanSetSwapInterval() const override { return true; }
    void SetSwapInterval(PlatformSurface* target, int interval) override {
        if (MakeCurrent(target)) eglSwapInterval(display, interval);
    }
    void* NativeHandle() const override { return context; }
    bool SharesAcrossWindows() const override { return true; }

    EGLDisplay display;
    EGLConfig config;
    EGLContext context;

private:
    bool surfaceless_;
};

std::unique_ptr<EglContext> CreateContext(bool windowless, const detail::Reporter& r) {
    EGLDisplay display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (display == EGL_NO_DISPLAY || !eglInitialize(display, nullptr, nullptr)) {
        r.Error("GL: " + EglError("eglInitialize"));
        return nullptr;
    }
    const char* ext = eglQueryString(display, EGL_EXTENSIONS);
    const bool surfaceless = ext && std::string(ext).find("EGL_KHR_surfaceless_context") != std::string::npos;
    if (windowless && !surfaceless) {
        r.Info("GL: windowless needs EGL_KHR_surfaceless_context, which this device lacks");
        return nullptr;
    }

    const EGLint configAttribs[] = {
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT_KHR,
        EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
        EGL_DEPTH_SIZE, 24, EGL_STENCIL_SIZE, 8,
        EGL_NONE};
    EGLConfig config = nullptr;
    EGLint found = 0;
    if (!eglChooseConfig(display, configAttribs, &config, 1, &found) || found == 0) {
        r.Error("GL: " + EglError("eglChooseConfig (RGBA8, D24S8, GLES 3)"));
        return nullptr;
    }
    const EGLint contextAttribs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    EGLContext ctx = eglCreateContext(display, config, EGL_NO_CONTEXT, contextAttribs);
    if (ctx == EGL_NO_CONTEXT) {
        r.Error("GL: " + EglError("eglCreateContext (GLES 3.0)"));
        return nullptr;
    }
    if (windowless && !eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx)) {
        r.Error("GL: " + EglError("eglMakeCurrent (surfaceless)"));
        eglDestroyContext(display, ctx);
        return nullptr;
    }
    return std::make_unique<EglContext>(display, config, ctx, surfaceless);
}

}

std::unique_ptr<PlatformSurface> CreatePlatformSurface(const NativeWindow& window, std::unique_ptr<Context>& context,
                                                       const detail::Reporter& r) {
    if (window.kind != NativeWindow::Kind::Android || !window.handle) {
        r.Info("GL: not an Android window");
        return nullptr;
    }
    if (!context) {
        context = CreateContext(false, r);
        if (!context) return nullptr;
    }
    auto* egl = static_cast<EglContext*>(context.get());
    auto* native = static_cast<ANativeWindow*>(window.handle);

    EGLint visual = 0;
    eglGetConfigAttrib(egl->display, egl->config, EGL_NATIVE_VISUAL_ID, &visual);
    ANativeWindow_setBuffersGeometry(native, 0, 0, visual);
    EGLSurface s = eglCreateWindowSurface(egl->display, egl->config, native, nullptr);
    if (s == EGL_NO_SURFACE) {
        r.Error("GL: " + EglError("eglCreateWindowSurface"));
        return nullptr;
    }
    auto surface = std::make_unique<EglSurface>(egl->display, egl->config, native, s);
    if (!egl->MakeCurrent(surface.get())) {
        r.Error("GL: " + EglError("eglMakeCurrent"));
        return nullptr;
    }
    return surface;
}

std::unique_ptr<Context> CreateWindowlessContext(const detail::Reporter& r) { return CreateContext(true, r); }

}
