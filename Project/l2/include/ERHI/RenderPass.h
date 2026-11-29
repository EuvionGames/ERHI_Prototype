#pragma once
#include <ERHI/Object.h>
#include <ERHI/Types.h>

#include <string>
#include <vector>

namespace ERHI {

struct AttachmentDesc {
    Format format = Format::Unknown;
    LoadOp load = LoadOp::Clear;
    StoreOp store = StoreOp::Store;
    uint32_t samples = 1;
    bool resolve = false;
};

struct RenderPassDesc {
    std::vector<AttachmentDesc> colors;
    AttachmentDesc depthStencil;
    std::string name;
};

class TextureView;

struct FramebufferDesc {
    const class RenderPass* renderPass = nullptr;
    std::vector<const TextureView*> colors;
    const TextureView* depthStencil = nullptr;
    std::vector<const TextureView*> resolves;
    std::string name;
};

class RenderPass {
public:
    RenderPass() = default;
    explicit operator bool() const { return bool(ref_); }
    const RenderPassDesc& Desc() const;

    detail::IObject* Impl() const { return ref_.Get(); }

private:
    friend class Device;
    friend class Swapchain;
    detail::ObjectRef ref_;
};

class Framebuffer {
public:
    Framebuffer() = default;
    explicit operator bool() const { return bool(ref_); }
    Extent2D Extent() const;

    detail::IObject* Impl() const { return ref_.Get(); }

private:
    friend class Device;
    friend class Swapchain;
    detail::ObjectRef ref_;
};

}
