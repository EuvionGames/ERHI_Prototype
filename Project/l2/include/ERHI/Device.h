#pragma once
#include <ERHI/Backend.h>
#include <ERHI/Buffer.h>
#include <ERHI/Pipeline.h>
#include <ERHI/Query.h>
#include <ERHI/Features.h>
#include <ERHI/Limits.h>
#include <ERHI/Message.h>
#include <ERHI/RenderPass.h>
#include <ERHI/Swapchain.h>
#include <ERHI/Texture.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string_view>

namespace ERHI {

namespace detail {
struct DeviceState;
}

class CommandList;
class Surface;
struct NativeWindow;

enum class ListMode : uint8_t {
    BackendDefault,
    Immediate,
    Recorded,
};
const char* ToString(ListMode);

enum class Event : uint8_t {
    Suspended,
    Resumed,
    SurfaceLost,
    DeviceLost,
    ContextLost,
    ContextRestored,
};
const char* ToString(Event);
using EventCallback = std::function<void(Event, std::string_view detail)>;

class Device {
public:
    Device();
    ~Device();
    Device(Device&&) noexcept;
    Device& operator=(Device&&) noexcept;

    explicit operator bool() const { return s_ != nullptr; }

    BackendKind Backend() const;
    const AdapterInfo& Adapter() const;

    FeatureState State(Feature f) const;
    bool Has(Feature f) const { return State(f) != FeatureState::Missing; }
    const Limits& GetLimits() const;

    ListMode DefaultListMode() const;

    void WaitIdle();


    Swapchain CreateSwapchain(const SwapchainDesc& desc);
    RenderPass CreateRenderPass(const RenderPassDesc& desc);

    void BeginFrame();
    void EndFrame();
    uint64_t FrameIndex() const;

    CommandList BeginList(ListMode mode = ListMode::BackendDefault, const char* name = nullptr);
    void Submit(CommandList&& list);


    void Suspend(Surface& surface);
    bool Resume(Surface& surface, const NativeWindow& window);


    Buffer CreateBuffer(const BufferDesc& desc);
    void Write(Buffer& buffer, uint64_t offset, const void* data, uint64_t size);
    void* Map(Buffer& buffer, MapMode mode);
    void Unmap(Buffer& buffer);

    Signature CreateSignature(const SignatureDesc& desc);
    void CreatePipeline(const GraphicsPipelineDesc& desc, std::function<void(Pipeline)> done);


    Texture CreateTexture(const TextureDesc& desc);
    void WriteTexture(Texture& texture, const TextureRegion& region, const void* data, uint32_t rowPitch = 0);
    TextureView CreateView(const Texture& texture, const TextureViewDesc& desc);
    Sampler CreateSampler(const SamplerDesc& desc);

    Framebuffer CreateFramebuffer(const FramebufferDesc& desc);


    Query CreateQuery(QueryType type, const char* name = nullptr);
    void ReadQuery(const Query& query, std::function<void(uint64_t value)> done);
    void Read(const Buffer& buffer, uint64_t offset, uint64_t size,
              std::function<void(std::span<const std::byte> bytes)> done);
    void Read(const Texture& texture, const TextureRegion& region,
              std::function<void(std::span<const std::byte> texels, uint32_t rowPitch)> done);

    void Report(Severity severity, std::string_view message) const;


    void CreateComputePipeline(const ComputePipelineDesc& desc, std::function<void(Pipeline)> done);

    bool Skip(Feature feature, const char* what);

    detail::DeviceState* Internal() const { return s_.get(); }

private:
    friend class Instance;
    std::unique_ptr<detail::DeviceState> s_;
};

}
