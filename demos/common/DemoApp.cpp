#include "DemoApp.h"

#if ERHI_HAS_GL
#include <ERHI/GL/Backend.h>
#endif
#if ERHI_HAS_VULKAN
#include <ERHI/Vulkan/Backend.h>
#endif

#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
#endif

#include <cstdio>
#include <cstdlib>
#include <string>

namespace demo {

ERHI::NativeWindow NativeWindowOf(SDL_Window* window) {
    SDL_PropertiesID props = SDL_GetWindowProperties(window);
#if defined(_WIN32)
    void* hwnd = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
    void* hinstance = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WIN32_INSTANCE_POINTER, nullptr);
    return ERHI::NativeWindow::Win32(hwnd, hinstance);
#elif defined(__ANDROID__)
    auto* native = static_cast<ANativeWindow*>(
        SDL_GetPointerProperty(props, SDL_PROP_WINDOW_ANDROID_WINDOW_POINTER, nullptr));
    return ERHI::NativeWindow::Android(native);
#elif defined(__EMSCRIPTEN__)
    (void)props;
    return ERHI::NativeWindow::Web("#canvas");
#else
    (void)props;
    return {};
#endif
}

std::vector<ERHI::BackendEntry> LinkedBackends() {
    const char* only = std::getenv("ERHI_BACKEND");
    const std::string want = only ? only : "";
    std::vector<ERHI::BackendEntry> list;
#if ERHI_HAS_VULKAN && !defined(__ANDROID__)
    if (want.empty() || want == "vulkan") list.push_back(ERHI::Vulkan::Backend());
#elif ERHI_HAS_VULKAN
    if (want == "vulkan") list.push_back(ERHI::Vulkan::Backend());
#endif
#if ERHI_HAS_GL
    if (want.empty() || want == "gl") list.push_back(ERHI::GL::Backend());
#endif
    return list;
}

static void PrintMessage(ERHI::Severity s, std::string_view m) {
    SDL_Log("ERHI %s: %.*s", ERHI::ToString(s), static_cast<int>(m.size()), m.data());
}

bool DemoApp::Init(const Options& o) {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return false;
    }
    sdlStarted_ = true;
    window.reset(SDL_CreateWindow(o.title, o.width, o.height, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY));
    if (!window) {
        SDL_Log("SDL_CreateWindow failed: %s", SDL_GetError());
        return false;
    }

    instance = ERHI::Instance::Create({LinkedBackends(), PrintMessage});
    if (!instance) return false;
    surface = instance.CreateSurface(NativeWindowOf(window.get()));
    if (!surface) return false;

    ERHI::DeviceDesc dd;
    dd.surface = &surface;
    dd.features = o.features;
    instance.CreateDevice(dd, [this](ERHI::Device d) { device = std::move(d); });
    if (!device) return false;
    SDL_Log("ERHI device: %s, %s", device.Adapter().name.c_str(), device.Adapter().apiVersion.c_str());

    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(window.get(), &w, &h);
    ERHI::SwapchainDesc sd;
    sd.surface = &surface;
    sd.size = {static_cast<uint32_t>(w), static_cast<uint32_t>(h)};
    sd.presentMode = o.presentMode;
    sd.depthFormat = o.depthFormat;
    swapchain = device.CreateSwapchain(sd);
    return bool(swapchain);
}

bool DemoApp::PollEvents() {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_EVENT_QUIT:
            return false;
        case SDL_EVENT_KEY_DOWN:
            if (e.key.key == SDLK_ESCAPE) return false;
            break;
        case SDL_EVENT_WILL_ENTER_BACKGROUND:
            device.Suspend(surface);
            break;
        case SDL_EVENT_DID_ENTER_FOREGROUND:
            device.Resume(surface, NativeWindowOf(window.get()));
            break;
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            swapchain.Resize({static_cast<uint32_t>(e.window.data1), static_cast<uint32_t>(e.window.data2)});
            break;
        default:
            break;
        }
    }
    return true;
}

namespace {
struct LoopState {
    std::function<bool(float)> frame;
    uint64_t last;
    long framesLeft;
};

bool Step(LoopState& s) {
    const uint64_t now = SDL_GetTicksNS();
    const float dt = static_cast<float>(now - s.last) / 1e9f;
    s.last = now;
    if (!s.frame(dt)) return false;
    if (s.framesLeft > 0 && --s.framesLeft == 0) return false;
    return true;
}
}

void RunLoop(std::function<bool(float)> frame) {
    const char* n = std::getenv("ERHI_DEMO_FRAMES");
    static LoopState state;
    state = {std::move(frame), SDL_GetTicksNS(), n ? std::atol(n) : 0};
#if defined(__EMSCRIPTEN__)
    emscripten_set_main_loop_arg([](void* p) {
        if (!Step(*static_cast<LoopState*>(p))) emscripten_cancel_main_loop();
    }, &state, 0, true);
#else
    while (Step(state)) {
    }
#endif
}

void DemoApp::Run(std::function<void(float)> frame) {
    RunLoop([this, frame = std::move(frame)](float dt) {
        if (!PollEvents()) return false;
        frame(dt);
        return true;
    });
    device.WaitIdle();
}

DemoApp::~DemoApp() {
    swapchain = {};
    device = {};
    surface = {};
    instance = {};
    window.reset();
    if (sdlStarted_) SDL_Quit();
}

}
