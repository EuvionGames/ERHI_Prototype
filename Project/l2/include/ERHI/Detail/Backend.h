#pragma once

#include <ERHI/Backend.h>
#include <ERHI/Buffer.h>
#include <ERHI/CommandList.h>
#include <ERHI/Device.h>
#include <ERHI/Pipeline.h>
#include <ERHI/Query.h>
#include <ERHI/Shader.h>
#include <ERHI/Texture.h>
#include <ERHI/RenderPass.h>
#include <ERHI/Swapchain.h>
#include <ERHI/Types.h>
#include <ERHI/Features.h>
#include <ERHI/Limits.h>
#include <ERHI/Message.h>
#include <ERHI/Window.h>
#include <ERHI/Version.h>

#include <array>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace ERHI {
struct InstanceDesc;
struct DeviceDesc;
}

namespace ERHI::detail {

class Reporter {
public:
    explicit Reporter(MessageCallback cb, bool validation) : cb_(std::move(cb)), validation_(validation) {}

    void Info(std::string_view m) const { Send(Severity::Info, m); }
    void Warn(std::string_view m) const { Send(Severity::Warning, m); }
    void Error(std::string_view m) const { Send(Severity::Error, m); }
    void Send(Severity s, std::string_view m) const;

    bool Validation() const { return validation_; }

private:
    MessageCallback cb_;
    bool validation_;
};

struct BackendCreateInfo {
    const Reporter* reporter = nullptr;
    const InstanceDesc* desc = nullptr;
};

class ISurface {
public:
    virtual ~ISurface() = default;
};


class IDevice;

using EnabledFeatures = std::array<bool, static_cast<size_t>(Feature::Count)>;

struct DeviceCreateInfo {
    const DeviceDesc* desc = nullptr;
    ISurface* surface = nullptr;
    const Reporter* reporter = nullptr;
    EnabledFeatures enabled{};
    Limits limits;
};

class IAdapter {
public:
    virtual ~IAdapter() = default;
    virtual const AdapterInfo& Info() const = 0;
    virtual const FeatureChecklist& Features() const = 0;
    virtual const Limits& GetLimits() const = 0;
    virtual ListMode DefaultListMode() const = 0;
    virtual std::unique_ptr<IDevice> CreateDevice(const DeviceCreateInfo& info) = 0;
};

class IBackendInstance {
public:
    virtual ~IBackendInstance() = default;
    virtual std::unique_ptr<ISurface> CreateSurface(const NativeWindow& window) = 0;
    virtual std::vector<std::unique_ptr<IAdapter>> EnumerateAdapters(ISurface* surface) = 0;
};

class IObject {
public:
    virtual ~IObject() = default;
};

class IRenderPass : public IObject {
public:
    virtual const RenderPassDesc& Desc() const = 0;
};

class IFramebuffer : public IObject {
public:
    virtual Extent2D Extent() const = 0;
};

class ISwapchain : public IObject {
public:
    virtual Extent2D Extent() const = 0;
    virtual Format GetFormat() const = 0;
    virtual PresentMode GetPresentMode() const = 0;
    virtual IRenderPass* GetRenderPass() = 0;
    virtual IFramebuffer* CurrentFramebuffer() = 0;
    virtual bool AcquireNext() = 0;
    virtual void Present() = 0;
    virtual void Resize(Extent2D size) = 0;
};

class IBuffer : public IObject {
public:
    virtual const BufferDesc& Desc() const = 0;
};

class ITextureView : public IObject {
public:
    virtual const TextureViewDesc& Desc() const = 0;
    virtual Extent2D Extent() const = 0;
    virtual uint32_t Samples() const = 0;
    virtual uint32_t Bind() const = 0;
};

class ITexture : public IObject {
public:
    virtual const TextureDesc& Desc() const = 0;
    virtual ITextureView* DefaultView() = 0;
};

class ISampler : public IObject {};

class IQuery : public IObject {};

class IBinding : public IObject {
public:
    virtual void SetBuffer(uint32_t slot, IBuffer* buffer, uint64_t offset, uint64_t size) = 0;
    virtual void SetView(uint32_t slot, ITextureView* view) = 0;
    virtual void SetSampler(uint32_t slot, ISampler* sampler) = 0;
};

class ISignature : public IObject {
public:
    explicit ISignature(const SignatureDesc& d) : desc(d) {}
    virtual void SetStaticBuffer(uint32_t slot, IBuffer* buffer, uint64_t offset, uint64_t size) = 0;
    virtual void SetStaticView(uint32_t slot, ITextureView* view) = 0;
    virtual void SetStaticSampler(uint32_t slot, ISampler* sampler) = 0;
    virtual std::unique_ptr<IBinding> CreateBinding(const char* name) = 0;

    SignatureDesc desc;
    std::vector<VariableType> types;
};

class IPipeline : public IObject {};

class ICommandList : public IObject {
public:
    virtual ListMode Mode() const = 0;
    virtual void BeginRenderPass(IRenderPass* pass, IFramebuffer* framebuffer, std::span<const ClearValue> clears) = 0;
    virtual void EndRenderPass() = 0;
    virtual void SetViewport(const Viewport& viewport) = 0;
    virtual void SetScissor(const Rect2D& scissor) = 0;
    virtual void BeginRegion(const char* name) = 0;
    virtual void EndRegion() = 0;

    virtual void SetPipeline(IPipeline* pipeline) = 0;
    virtual void Commit(IBinding* binding) = 0;
    virtual void SetVertexBuffers(uint32_t first, std::span<IBuffer* const> buffers,
                                  std::span<const uint64_t> offsets) = 0;
    virtual void SetIndexBuffer(IBuffer* buffer, IndexType type, uint64_t offset) = 0;
    virtual void SetConstants(const void* data, uint32_t size) = 0;
    virtual void Draw(const DrawArgs& args) = 0;
    virtual void DrawIndexed(const DrawIndexedArgs& args) = 0;

    virtual void CopyBuffer(IBuffer* dst, uint64_t dstOffset, IBuffer* src, uint64_t srcOffset, uint64_t size) = 0;
    virtual void CopyBufferToTexture(ITexture* dst, const TextureRegion& region, IBuffer* src, uint64_t srcOffset,
                                     uint32_t rowPitch) = 0;
    virtual void CopyTexture(ITexture* dst, const TextureRegion& dstRegion, ITexture* src,
                             const TextureRegion& srcRegion) = 0;
    virtual void Blit(ITexture* dst, const TextureRegion& dstRegion, ITexture* src, const TextureRegion& srcRegion,
                      Filter filter) = 0;
    virtual void GenerateMips(ITexture* texture) = 0;

    virtual void ExecuteLists(std::span<ICommandList* const> lists) = 0;

    virtual void BeginQuery(IQuery* q) = 0;
    virtual void EndQuery(IQuery* q) = 0;
    virtual void WriteTimestamp(IQuery* q) = 0;

    virtual void Transition(ITexture* t, ResourceState state) = 0;
    virtual void Transition(IBuffer* b, ResourceState state) = 0;
    virtual void SetComputePipeline(IPipeline*) {}
    virtual void CommitCompute(IBinding*) {}
    virtual void Dispatch(uint32_t, uint32_t, uint32_t) {}
};

class IDevice {
public:
    virtual ~IDevice() = default;
    virtual void WaitIdle() = 0;

    virtual std::unique_ptr<ISwapchain> CreateSwapchain(const SwapchainDesc& desc, ISurface* surface) = 0;
    virtual std::unique_ptr<IRenderPass> CreateRenderPass(const RenderPassDesc& desc) = 0;
    virtual std::unique_ptr<ICommandList> BeginList(ListMode mode, const char* name) = 0;
    virtual void Submit(std::span<ICommandList* const> lists) = 0;
    virtual void BeginFrame(uint64_t frame) = 0;
    virtual void EndFrame(uint64_t frame) = 0;
    virtual void Release(std::unique_ptr<IObject> object) = 0;

    virtual void Suspend(ISurface* surface) = 0;
    virtual bool Resume(ISurface* surface, const NativeWindow& window) = 0;

    virtual std::unique_ptr<IBuffer> CreateBuffer(const BufferDesc& desc) = 0;
    virtual void Write(IBuffer* buffer, uint64_t offset, const void* data, uint64_t size) = 0;
    virtual void* Map(IBuffer* buffer, MapMode mode) = 0;
    virtual void Unmap(IBuffer* buffer) = 0;
    virtual std::unique_ptr<ISignature> CreateSignature(const SignatureDesc& desc) = 0;
    using PipelineDone = std::function<void(std::unique_ptr<IPipeline>)>;
    virtual void CreatePipeline(const GraphicsPipelineDesc& desc, ISignature* signature, IRenderPass* pass,
                                PipelineDone done) = 0;

    virtual std::unique_ptr<ITexture> CreateTexture(const TextureDesc& desc) = 0;
    virtual void WriteTexture(ITexture* texture, const TextureRegion& region, const void* data, uint32_t rowPitch) = 0;
    virtual std::unique_ptr<ITextureView> CreateView(ITexture* texture, const TextureViewDesc& desc) = 0;
    virtual std::unique_ptr<ISampler> CreateSampler(const SamplerDesc& desc) = 0;

    virtual std::unique_ptr<IFramebuffer> CreateFramebuffer(const FramebufferDesc& desc, IRenderPass* pass,
                                                            std::span<ITextureView* const> colors,
                                                            ITextureView* depthStencil,
                                                            std::span<ITextureView* const> resolves) = 0;

    virtual std::unique_ptr<IQuery> CreateQuery(QueryType type, const char* name) = 0;
    virtual void ReadQuery(IQuery* q, std::function<void(uint64_t)> done) = 0;
    virtual void ReadBuffer(IBuffer* b, uint64_t offset, uint64_t size,
                            std::function<void(std::span<const std::byte>)> done) = 0;
    virtual void ReadTexture(ITexture* t, const TextureRegion& r,
                             std::function<void(std::span<const std::byte>, uint32_t)> done) = 0;
    virtual void CreateComputePipeline(const ComputePipelineDesc&, ISignature*, PipelineDone done) { done(nullptr); }
};

}
