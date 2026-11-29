#pragma once

#include <ERHI/Detail/Backend.h>
#include <ERHI/Explicit/Backend.h>
#include <ERHI/L1/L1.h>

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace ERHI::Explicit {

class Device;


struct Range {
    uint64_t offset, size;
};

struct Block {
    L1::Memory* memory = nullptr;
    uint64_t size = 0;
    L1::MemoryLocation location = L1::MemoryLocation::Device;
    uint32_t typeMask = 0;
    bool dedicated = false;
    unsigned char* mapped = nullptr;
    std::vector<Range> free;
};

struct Allocation {
    L1::Memory* memory = nullptr;
    uint64_t offset = 0, size = 0;
    unsigned char* mapped = nullptr;
    Block* block = nullptr;
};

class Allocator {
public:
    Allocator(L1::Device& device, const detail::Reporter& reporter) : device_(device), reporter_(reporter) {}
    ~Allocator();
    Allocation Allocate(const L1::MemoryRequirements& req, L1::MemoryLocation location);
    void Free(const Allocation& a);
    size_t BlockCount() const { return blocks_.size(); }

private:
    L1::Device& device_;
    const detail::Reporter& reporter_;
    std::mutex mutex_;
    std::vector<std::unique_ptr<Block>> blocks_;
};


class Buffer final : public detail::IBuffer {
public:
    Buffer(Device& d) : device(d) {}
    ~Buffer() override;
    const BufferDesc& Desc() const override { return desc; }

    Device& device;
    BufferDesc desc;
    L1::Buffer* l1 = nullptr;
    Allocation memory;
    L1::Access state = L1::Access::None;
    bool ownsL1 = true;
    L1::Buffer* mapBuffer = nullptr;
    uint64_t mapOffset = 0;
};

class TextureView;

class Texture final : public detail::ITexture {
public:
    Texture(Device& d) : device(d) {}
    ~Texture() override;
    const TextureDesc& Desc() const override { return desc; }
    detail::ITextureView* DefaultView() override;

    Device& device;
    TextureDesc desc;
    L1::Texture* l1 = nullptr;
    Allocation memory;
    L1::Layout layout = L1::Layout::Undefined;
    bool swapchainImage = false;
    std::unique_ptr<TextureView> defaultView;
};

class TextureView final : public detail::ITextureView {
public:
    TextureView(Texture& t, const TextureViewDesc& d) : texture(t), desc(d) {}
    ~TextureView() override;
    const TextureViewDesc& Desc() const override { return desc; }
    Extent2D Extent() const override;
    uint32_t Samples() const override { return texture.desc.samples; }
    uint32_t Bind() const override { return texture.desc.bind; }

    Texture& texture;
    TextureViewDesc desc;
    L1::TextureView* l1 = nullptr;
    bool ownsL1 = true;
};

class Sampler final : public detail::ISampler {
public:
    Sampler(Device& d) : device(d) {}
    ~Sampler() override;
    Device& device;
    L1::Sampler* l1 = nullptr;
};

class RenderPass final : public detail::IRenderPass {
public:
    explicit RenderPass(const RenderPassDesc& d) : desc(d) {}
    const RenderPassDesc& Desc() const override { return desc; }
    RenderPassDesc desc;
};

class Framebuffer final : public detail::IFramebuffer {
public:
    Extent2D Extent() const override { return extent; }
    std::vector<TextureView*> colors;
    TextureView* depth = nullptr;
    std::vector<TextureView*> resolves;
    Extent2D extent;
};

struct Slot {
    uint32_t set = 0, binding = 0;
    L1::DescriptorType type = L1::DescriptorType::UniformBuffer;
    bool constants = false;
};

struct Written {
    bool valid = false;
    L1::DescriptorWrite write;
    TextureView* view = nullptr;
    Buffer* buffer = nullptr;
};

class Signature final : public detail::ISignature {
public:
    Signature(Device& d, const SignatureDesc& desc) : ISignature(desc), device(d) {}
    ~Signature() override;
    void SetStaticBuffer(uint32_t slot, detail::IBuffer* buffer, uint64_t offset, uint64_t size) override;
    void SetStaticView(uint32_t slot, detail::ITextureView* view) override;
    void SetStaticSampler(uint32_t slot, detail::ISampler* sampler) override;
    std::unique_ptr<detail::IBinding> CreateBinding(const char* name) override;

    Device& device;
    std::vector<Slot> slots;
    std::vector<L1::DescriptorLayout*> layouts;
    L1::PipelineLayout* layout = nullptr;
    uint32_t constantsSize = 0;
    std::vector<Written> statics;
    uint32_t staticsVersion = 0;
};

class Binding final : public detail::IBinding {
public:
    explicit Binding(Signature& s)
        : signature(s), written(s.slots.size()), sets(s.layouts.size(), nullptr), pools(s.layouts.size(), nullptr) {}
    ~Binding() override;
    void SetBuffer(uint32_t slot, detail::IBuffer* buffer, uint64_t offset, uint64_t size) override;
    void SetView(uint32_t slot, detail::ITextureView* view) override;
    void SetSampler(uint32_t slot, detail::ISampler* sampler) override;
    void Prepare();

    Signature& signature;
    std::vector<Written> written;
    std::vector<L1::DescriptorSet*> sets;
    std::vector<L1::DescriptorPool*> pools;
    bool dirty = true;
    bool committed = false;
    uint32_t staticsVersion = ~0u;
};

class Pipeline final : public detail::IPipeline {
public:
    Pipeline(Device& d) : device(d) {}
    ~Pipeline() override;
    Device& device;
    L1::Pipeline* l1 = nullptr;
    Signature* signature = nullptr;
};

class Query final : public detail::IQuery {
public:
    Query(Device& d) : device(d) {}
    ~Query() override;
    Device& device;
    L1::QueryPool* pool = nullptr;
    QueryType type = QueryType::Occlusion;
};


class CommandList final : public detail::ICommandList {
public:
    CommandList(Device& d, ListMode mode, L1::CommandBuffer* cb);
    ListMode Mode() const override { return mode_; }

    void BeginRenderPass(detail::IRenderPass* pass, detail::IFramebuffer* fb, std::span<const ClearValue> clears) override;
    void EndRenderPass() override;
    void SetViewport(const Viewport& v) override;
    void SetScissor(const Rect2D& s) override;
    void BeginRegion(const char* name) override { cb_->BeginRegion(name); }
    void EndRegion() override { cb_->EndRegion(); }
    void SetPipeline(detail::IPipeline* p) override;
    void Commit(detail::IBinding* b) override;
    void SetVertexBuffers(uint32_t first, std::span<detail::IBuffer* const> buffers, std::span<const uint64_t> offsets) override;
    void SetIndexBuffer(detail::IBuffer* buffer, IndexType type, uint64_t offset) override;
    void SetConstants(const void* data, uint32_t size) override;
    void Draw(const DrawArgs& a) override;
    void DrawIndexed(const DrawIndexedArgs& a) override;
    void CopyBuffer(detail::IBuffer* dst, uint64_t dstOffset, detail::IBuffer* src, uint64_t srcOffset, uint64_t size) override;
    void CopyBufferToTexture(detail::ITexture* dst, const TextureRegion& r, detail::IBuffer* src, uint64_t srcOffset,
                             uint32_t rowPitch) override;
    void CopyTexture(detail::ITexture* dst, const TextureRegion& d, detail::ITexture* src, const TextureRegion& s) override;
    void Blit(detail::ITexture* dst, const TextureRegion& d, detail::ITexture* src, const TextureRegion& s, Filter f) override;
    void GenerateMips(detail::ITexture* t) override;
    void ExecuteLists(std::span<detail::ICommandList* const> lists) override;
    void BeginQuery(detail::IQuery* q) override;
    void EndQuery(detail::IQuery* q) override;
    void WriteTimestamp(detail::IQuery* q) override;
    void Transition(detail::ITexture* t, ResourceState state) override;
    void Transition(detail::IBuffer* b, ResourceState state) override;
    void SetComputePipeline(detail::IPipeline* p) override;
    void CommitCompute(detail::IBinding* b) override;
    void Dispatch(uint32_t groupsX, uint32_t groupsY, uint32_t groupsZ) override;

    void CopyTextureToBuffer(Buffer& dst, uint64_t dstOffset, uint32_t rowPitch, Texture& src, const TextureRegion& r);

    void Require(Texture* t, L1::Layout layout);
    void Require(Buffer* b, L1::Access access);

    struct TextureUse {
        L1::Layout first, current;
    };
    struct BufferUse {
        L1::Access first, current;
    };
    std::unordered_map<Texture*, TextureUse> textures;
    std::unordered_map<Buffer*, BufferUse> buffers;
    std::vector<L1::CommandBuffer*> commandBuffers;
    L1::CommandBuffer* Current() const { return cb_; }
    void Close();

private:
    void Interrupt();
    void BeginRendering();

    Device& device_;
    ListMode mode_;
    L1::CommandBuffer* cb_;
    bool closed_ = false;
    bool inPass_ = false;
    L1::RenderingDesc rendering_;
    std::vector<L1::TextureView*> resumeViews_;
    Pipeline* pipeline_ = nullptr;
    Viewport viewport_{};
    bool viewportSet_ = false;
};


class Swapchain final : public detail::ISwapchain {
public:
    Swapchain(Device& d, L1::Surface* surface, const SwapchainDesc& desc);
    ~Swapchain() override;
    bool Valid() const { return l1_ != nullptr; }
    Extent2D Extent() const override { return extent_; }
    Format GetFormat() const override { return format_; }
    PresentMode GetPresentMode() const override { return desc_.presentMode; }
    detail::IRenderPass* GetRenderPass() override { return pass_.get(); }
    detail::IFramebuffer* CurrentFramebuffer() override { return framebuffers_[index_].get(); }
    bool AcquireNext() override;
    void Present() override;
    void Resize(Extent2D size) override;

    L1::Swapchain* L1() const { return l1_; }
    Texture* CurrentImage() const { return images_[index_].get(); }

private:
    void Build();
    void Release();

    Device& device_;
    L1::Surface* surface_;
    SwapchainDesc desc_;
    L1::Swapchain* l1_ = nullptr;
    Extent2D extent_;
    Format format_ = Format::BGRA8Unorm;
    std::unique_ptr<RenderPass> pass_;
    std::vector<std::unique_ptr<Texture>> images_;
    std::vector<std::unique_ptr<Framebuffer>> framebuffers_;
    std::unique_ptr<Texture> depth_;
    uint32_t index_ = 0;
};


class Device final : public detail::IDevice {
public:
    Device(L1::Device* l1, const detail::DeviceCreateInfo& info, BackendKind kind);
    ~Device() override;

    void WaitIdle() override;
    std::unique_ptr<detail::ISwapchain> CreateSwapchain(const SwapchainDesc& desc, detail::ISurface* surface) override;
    std::unique_ptr<detail::IRenderPass> CreateRenderPass(const RenderPassDesc& desc) override;
    std::unique_ptr<detail::ICommandList> BeginList(ListMode mode, const char* name) override;
    void Submit(std::span<detail::ICommandList* const> lists) override;
    void BeginFrame(uint64_t frame) override;
    void EndFrame(uint64_t frame) override;
    void Release(std::unique_ptr<detail::IObject> object) override;
    void Suspend(detail::ISurface* surface) override;
    bool Resume(detail::ISurface* surface, const NativeWindow& window) override;
    std::unique_ptr<detail::IBuffer> CreateBuffer(const BufferDesc& desc) override;
    void Write(detail::IBuffer* buffer, uint64_t offset, const void* data, uint64_t size) override;
    void* Map(detail::IBuffer* buffer, MapMode mode) override;
    void Unmap(detail::IBuffer* buffer) override;
    std::unique_ptr<detail::ISignature> CreateSignature(const SignatureDesc& desc) override;
    void CreatePipeline(const GraphicsPipelineDesc& desc, detail::ISignature* signature, detail::IRenderPass* pass,
                        PipelineDone done) override;
    std::unique_ptr<detail::ITexture> CreateTexture(const TextureDesc& desc) override;
    void WriteTexture(detail::ITexture* texture, const TextureRegion& region, const void* data, uint32_t rowPitch) override;
    std::unique_ptr<detail::ITextureView> CreateView(detail::ITexture* texture, const TextureViewDesc& desc) override;
    std::unique_ptr<detail::ISampler> CreateSampler(const SamplerDesc& desc) override;
    std::unique_ptr<detail::IFramebuffer> CreateFramebuffer(const FramebufferDesc& desc, detail::IRenderPass* pass,
                                                            std::span<detail::ITextureView* const> colors,
                                                            detail::ITextureView* depthStencil,
                                                            std::span<detail::ITextureView* const> resolves) override;
    std::unique_ptr<detail::IQuery> CreateQuery(QueryType type, const char* name) override;
    void ReadQuery(detail::IQuery* q, std::function<void(uint64_t)> done) override;
    void ReadBuffer(detail::IBuffer* b, uint64_t offset, uint64_t size,
                    std::function<void(std::span<const std::byte>)> done) override;
    void ReadTexture(detail::ITexture* t, const TextureRegion& r,
                     std::function<void(std::span<const std::byte>, uint32_t)> done) override;
    void CreateComputePipeline(const ComputePipelineDesc& desc, detail::ISignature* signature, PipelineDone done) override;

    std::unique_ptr<detail::IBuffer> CreateStorageBuffer(const BufferDesc& desc);

    L1::Device& L1Device() { return *l1_; }
    Allocator& Memory() { return *allocator_; }
    const detail::Reporter& Report() const { return *reporter_; }
    BackendKind Kind() const { return kind_; }
    void Defer(std::function<void()> what);
    L1::CommandBuffer* NewCommandBuffer();
    L1::DescriptorSet* AllocateSet(L1::DescriptorLayout* layout, L1::DescriptorPool** fromPool);
    Texture* MakeTexture(const TextureDesc& desc, bool forSwapchain);
    void SetPendingAcquire(Swapchain* s) { pendingAcquire_ = s; }
    void PresentSwapchain(Swapchain& s);
    CommandList& UploadList();
    struct Staging {
        L1::Buffer* buffer;
        uint64_t offset;
        unsigned char* cpu;
    };
    Staging StageUpload(uint64_t size, uint64_t alignment = 16);

private:
    void SubmitLists(std::vector<CommandList*> lists, bool waitImage, Swapchain* present);
    void Poll(bool wait);

    L1::Device* l1_;
    const detail::Reporter* reporter_;
    BackendKind kind_;
    std::unique_ptr<Allocator> allocator_;
    L1::Queue* queue_;
    L1::Fence* fence_;
    uint64_t submitted_ = 0;
    uint32_t framesInFlight_;
    uint32_t slot_ = 0;
    std::mutex submitMutex_;

    struct Frame {
        uint64_t fenceValue = 0;
        std::vector<std::function<void()>> deletions;
        std::map<std::thread::id, L1::CommandPool*> pools;
        L1::Buffer* staging = nullptr;
        Allocation stagingMemory;
        uint64_t stagingSize = 0, stagingUsed = 0;
        std::vector<std::pair<L1::Buffer*, Allocation>> extraStaging;
    };
    std::vector<Frame> frames_;
    std::mutex frameMutex_;

    std::vector<L1::DescriptorPool*> descriptorPools_;
    std::mutex descriptorMutex_;

    std::unique_ptr<CommandList> upload_;
    std::mutex uploadMutex_;
    Swapchain* pendingAcquire_ = nullptr;

    struct PendingRead {
        uint64_t fenceValue;
        Buffer* buffer;
        size_t size;
        uint32_t rowPitch;
        std::function<void(std::span<const std::byte>)> bufferDone;
        std::function<void(std::span<const std::byte>, uint32_t)> textureDone;
    };
    struct PendingQuery {
        uint64_t fenceValue;
        Query* query;
        std::function<void(uint64_t)> done;
    };
    std::vector<PendingRead> reads_;
    std::vector<PendingQuery> queries_;
    std::string cacheFile_;
};


class Surface final : public detail::ISurface {
public:
    Surface(L1::Instance& i, L1::Surface* s) : instance(i), l1(s) {}
    ~Surface() override { instance.DestroySurface(l1); }
    L1::Instance& instance;
    L1::Surface* l1;
};

class Checklist final : public FeatureChecklist {
public:
    explicit Checklist(const FeatureChecklist& l1) : l1_(l1) {}
    FeatureState RecordedLists() const override { return FeatureState::Native; }
    FeatureState L1Access() const override { return FeatureState::Native; }
    FeatureState Compute() const override { return l1_.Compute(); }
    FeatureState StorageResources() const override { return l1_.StorageResources(); }
    FeatureState GenerateMips() const override {
        return l1_.Blit() == FeatureState::Missing ? FeatureState::Missing : FeatureState::Emulated;
    }
    FeatureState PipelineCache() const override { return FeatureState::Native; }
    FeatureState SeveralSwapchains() const override { return FeatureState::Native; }
    FeatureState DebugNames() const override { return FeatureState::Native; }
    FeatureState MemoryAliasing() const override { return l1_.MemoryAliasing(); }
    FeatureState BaseVertex() const override { return l1_.BaseVertex(); }
    FeatureState BaseInstance() const override { return l1_.BaseInstance(); }
    FeatureState OcclusionQueries() const override { return l1_.OcclusionQueries(); }
    FeatureState TimestampQueries() const override { return l1_.TimestampQueries(); }
    FeatureState TextureCopy() const override { return l1_.TextureCopy(); }
    FeatureState Blit() const override { return l1_.Blit(); }
    FeatureState Multisampling() const override { return l1_.Multisampling(); }
    FeatureState TransientAttachments() const override { return l1_.TransientAttachments(); }
    FeatureState AnisotropicFiltering() const override { return l1_.AnisotropicFiltering(); }
    FeatureState CubeMapArrays() const override { return l1_.CubeMapArrays(); }
    FeatureState BorderClamp() const override { return l1_.BorderClamp(); }
    FeatureState FloatRenderTargets() const override { return l1_.FloatRenderTargets(); }
    FeatureState DepthClamp() const override { return l1_.DepthClamp(); }
    FeatureState TextureBC() const override { return l1_.TextureBC(); }
    FeatureState TextureETC2() const override { return l1_.TextureETC2(); }
    FeatureState TextureASTC() const override { return l1_.TextureASTC(); }
    FeatureState PresentMailbox() const override { return l1_.PresentMailbox(); }
    FeatureState PresentImmediate() const override { return l1_.PresentImmediate(); }
    FeatureState ComputeQueue() const override { return l1_.ComputeQueue(); }
    FeatureState CopyQueue() const override { return l1_.CopyQueue(); }
    FeatureState Windowless() const override { return l1_.Windowless(); }

private:
    const FeatureChecklist& l1_;
};

}
