
#include "Context.h"

#include <emscripten/html5.h>

#include <string>

namespace ERHI::GL {

namespace {

class WebSurface final : public PlatformSurface {
public:
    explicit WebSurface(std::string canvas) : canvas_(std::move(canvas)) {}
    Extent2D Size() const override {
        int w = 0, h = 0;
        emscripten_get_canvas_element_size(canvas_.c_str(), &w, &h);
        return {static_cast<uint32_t>(w), static_cast<uint32_t>(h)};
    }
    void SetSize(Extent2D e) override {
        emscripten_set_canvas_element_size(canvas_.c_str(), static_cast<int>(e.width), static_cast<int>(e.height));
    }

private:
    std::string canvas_;
};

class WebContext final : public Context {
public:
    explicit WebContext(EMSCRIPTEN_WEBGL_CONTEXT_HANDLE h) : handle_(h) {}
    ~WebContext() override { emscripten_webgl_destroy_context(handle_); }
    Flavor GetFlavor() const override { return Flavor::Web; }
    bool MakeCurrent(PlatformSurface*) override {
        if (emscripten_webgl_get_current_context() == handle_) return true;
        return emscripten_webgl_make_context_current(handle_) == EMSCRIPTEN_RESULT_SUCCESS;
    }
    void Swap(PlatformSurface*) override {}
    bool CanSetSwapInterval() const override { return false; }
    void SetSwapInterval(PlatformSurface*, int) override {}
    void* NativeHandle() const override { return reinterpret_cast<void*>(static_cast<intptr_t>(handle_)); }
    bool SharesAcrossWindows() const override { return false; }

private:
    EMSCRIPTEN_WEBGL_CONTEXT_HANDLE handle_;
};

}

std::unique_ptr<PlatformSurface> CreatePlatformSurface(const NativeWindow& window, std::unique_ptr<Context>& context,
                                                       const detail::Reporter& r) {
    if (window.kind != NativeWindow::Kind::Web || !window.canvas) {
        r.Info("GL: not a canvas");
        return nullptr;
    }
    if (context) {
        r.Info("GL: WebGL contexts can't share resources between canvases");
        return nullptr;
    }
    EmscriptenWebGLContextAttributes a;
    emscripten_webgl_init_context_attributes(&a);
    a.majorVersion = 2;
    a.minorVersion = 0;
    a.alpha = false;
    a.depth = true;
    a.stencil = true;
    a.antialias = false;
    a.powerPreference = EM_WEBGL_POWER_PREFERENCE_HIGH_PERFORMANCE;
    EMSCRIPTEN_WEBGL_CONTEXT_HANDLE h = emscripten_webgl_create_context(window.canvas, &a);
    if (h <= 0) {
        r.Error(std::string("GL: no WebGL2 context for canvas ") + window.canvas + " (error " + std::to_string(h) + ")");
        return nullptr;
    }
    auto web = std::make_unique<WebContext>(h);
    web->MakeCurrent(nullptr);
    context = std::move(web);
    return std::make_unique<WebSurface>(window.canvas);
}

std::unique_ptr<Context> CreateWindowlessContext(const detail::Reporter& r) {
    r.Info("GL: windowless rendering on the web needs a canvas");
    return nullptr;
}

}
