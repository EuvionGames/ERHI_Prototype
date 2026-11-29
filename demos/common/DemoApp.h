#pragma once

#include <ERHI/Instance.h>
#include <ERHI/Swapchain.h>

#include <SDL3/SDL.h>

#include <functional>
#include <memory>
#include <vector>

namespace demo {

ERHI::NativeWindow NativeWindowOf(SDL_Window* window);

void RunLoop(std::function<bool(float seconds)> frame);

std::vector<ERHI::BackendEntry> LinkedBackends();

struct Options {
    const char* title = "ERHI demo";
    int width = 800, height = 600;
    std::vector<ERHI::FeatureRequest> features;
    ERHI::PresentMode presentMode = ERHI::PresentMode::Fifo;
    ERHI::Format depthFormat = ERHI::Format::Unknown;
};

class DemoApp {
public:
    bool Init(const Options& options);

    void Run(std::function<void(float seconds)> frame);

    std::unique_ptr<SDL_Window, void (*)(SDL_Window*)> window{nullptr, SDL_DestroyWindow};
    ERHI::Instance instance;
    ERHI::Surface surface;
    ERHI::Device device;
    ERHI::Swapchain swapchain;

    ~DemoApp();

    bool PollEvents();

private:
    bool sdlStarted_ = false;
};

}
