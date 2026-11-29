#pragma once
#include <ERHI/Object.h>
#include <ERHI/RenderPass.h>
#include <ERHI/Types.h>

namespace ERHI {

class Surface;

enum class PresentMode : uint8_t {
    Fifo,
    Mailbox,
    Immediate,
};

struct SwapchainDesc {
    const Surface* surface = nullptr;
    Extent2D size;
    PresentMode presentMode = PresentMode::Fifo;
    Format format = Format::RGBA8Unorm;
    LoadOp load = LoadOp::Clear;
    Format depthFormat = Format::Unknown;
    std::string name;
};

class Swapchain {
public:
    Swapchain() = default;
    explicit operator bool() const { return bool(ref_); }

    Extent2D Extent() const;
    Format GetFormat() const;
    PresentMode GetPresentMode() const;

    const RenderPass& GetRenderPass() const;
    const Framebuffer& CurrentFramebuffer() const;

    bool AcquireNext();
    void Present();
    void Resize(Extent2D size);

    detail::IObject* Impl() const { return ref_.Get(); }

private:
    friend class Device;
    detail::ObjectRef ref_;
    mutable RenderPass pass_;
    mutable Framebuffer framebuffer_;
};

}
