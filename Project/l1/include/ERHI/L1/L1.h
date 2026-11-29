#pragma once

#include <ERHI/Backend.h>
#include <ERHI/Features.h>
#include <ERHI/Limits.h>
#include <ERHI/Message.h>
#include <ERHI/Pipeline.h>
#include <ERHI/Query.h>
#include <ERHI/Shader.h>
#include <ERHI/Swapchain.h>
#include <ERHI/Texture.h>
#include <ERHI/Types.h>
#include <ERHI/Window.h>

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace ERHI::detail {
class Reporter;
}

namespace ERHI::L1 {

class Adapter;
class Device;


class Surface {
public:
    virtual ~Surface() = default;
};

class Instance {
public:
    virtual ~Instance() = default;
    virtual std::vector<Adapter*> Adapters() = 0;
    virtual Surface* CreateSurface(const NativeWindow& window) = 0;
    virtual void DestroySurface(Surface* surface) = 0;
};

enum class QueueRole : uint8_t { Graphics, Compute, Copy };

struct QueueRequest {
    QueueRole role;
    uint32_t count = 1;
};

struct DeviceDesc {
    std::vector<QueueRequest> queues = {{QueueRole::Graphics, 1}};
    bool validation = true;
};

class Adapter {
public:
    virtual ~Adapter() = default;
    virtual const AdapterInfo& Info() const = 0;
    virtual const FeatureChecklist& Features() const = 0;
    virtual const Limits& GetLimits() const = 0;
    virtual bool CanPresent(Surface* surface) const = 0;
    virtual uint32_t QueueCount(QueueRole role) const = 0;
    virtual Device* CreateDevice(const DeviceDesc& desc) = 0;
};


enum class MemoryLocation : uint8_t {
    Device,
    Upload,
    Readback,
};

struct MemoryRequirements {
    uint64_t size = 0;
    uint64_t alignment = 1;
    uint32_t typeMask = ~0u;
};

struct MemoryDesc {
    uint64_t size = 0;
    MemoryLocation location = MemoryLocation::Device;
    uint32_t typeMask = ~0u;
};

class Memory {
public:
    virtual ~Memory() = default;
};


namespace BufferUsage {
inline constexpr uint32_t Vertex = 1u << 0;
inline constexpr uint32_t Index = 1u << 1;
inline constexpr uint32_t Uniform = 1u << 2;
inline constexpr uint32_t Storage = 1u << 3;
inline constexpr uint32_t Indirect = 1u << 4;
inline constexpr uint32_t CopySrc = 1u << 5;
inline constexpr uint32_t CopyDst = 1u << 6;
}

namespace TextureUsage {
inline constexpr uint32_t Sampled = 1u << 0;
inline constexpr uint32_t RenderTarget = 1u << 1;
inline constexpr uint32_t DepthStencil = 1u << 2;
inline constexpr uint32_t Storage = 1u << 3;
inline constexpr uint32_t CopySrc = 1u << 4;
inline constexpr uint32_t CopyDst = 1u << 5;
inline constexpr uint32_t Transient = 1u << 6;
}

struct BufferDesc {
    uint64_t size = 0;
    uint32_t usage = 0;
    std::string name;
};

struct TextureDesc {
    TextureType type = TextureType::Tex2D;
    Format format = Format::RGBA8Unorm;
    uint32_t width = 1, height = 1, depthOrLayers = 1, mipLevels = 1, samples = 1;
    uint32_t usage = TextureUsage::Sampled;
    std::string name;
};

class Buffer {
public:
    virtual ~Buffer() = default;
};

class Texture {
public:
    virtual ~Texture() = default;
};

class TextureView {
public:
    virtual ~TextureView() = default;
};

class Sampler {
public:
    virtual ~Sampler() = default;
};


enum class Layout : uint8_t {
    Undefined,
    RenderTarget,
    DepthWrite,
    DepthRead,
    ShaderRead,
    Storage,
    CopySrc,
    CopyDst,
    Present,
};
const char* ToString(Layout);

enum class Access : uint8_t {
    None,
    VertexOrIndex,
    Uniform,
    ShaderRead,
    ShaderWrite,
    Indirect,
    CopySrc,
    CopyDst,
    HostRead,
    ComputeRead,
    ComputeWrite,
};

struct TextureBarrier {
    Texture* texture = nullptr;
    Layout before = Layout::Undefined;
    Layout after = Layout::Undefined;
    uint32_t baseMip = 0, mipCount = ~0u;
    uint32_t baseLayer = 0, layerCount = ~0u;
};

struct BufferBarrier {
    Buffer* buffer = nullptr;
    Access before = Access::None;
    Access after = Access::None;
};


enum class DescriptorType : uint8_t { UniformBuffer, SampledTexture, Sampler, StorageBuffer, StorageTexture };

struct DescriptorBinding {
    uint32_t binding = 0;
    DescriptorType type = DescriptorType::UniformBuffer;
    uint32_t stages = StageBit::Graphics;
};

class DescriptorLayout {
public:
    virtual ~DescriptorLayout() = default;
};

struct PipelineLayoutDesc {
    std::vector<DescriptorLayout*> sets;
    uint32_t pushConstantsSize = 0;
};

class PipelineLayout {
public:
    virtual ~PipelineLayout() = default;
};

struct DescriptorPoolDesc {
    uint32_t maxSets = 256;
    uint32_t uniformBuffers = 256, sampledTextures = 256, samplers = 256, storageBuffers = 0, storageTextures = 0;
};

class DescriptorSet {
public:
    virtual ~DescriptorSet() = default;
};

class DescriptorPool {
public:
    virtual ~DescriptorPool() = default;
};

struct DescriptorWrite {
    uint32_t binding = 0;
    DescriptorType type = DescriptorType::UniformBuffer;
    Buffer* buffer = nullptr;
    uint64_t offset = 0, size = 0;
    TextureView* view = nullptr;
    Sampler* sampler = nullptr;
};


struct ShaderCode {
    ShaderStage stage;
    const void* spirv;
    size_t size;
    const char* entry;
};

struct GraphicsPipelineDesc {
    PipelineLayout* layout = nullptr;
    std::vector<ShaderCode> stages;
    std::vector<VertexBufferLayout> buffers;
    std::vector<VertexAttribute> attributes;
    Topology topology = Topology::Triangles;
    RasterState raster;
    DepthState depth;
    std::vector<BlendState> blend;
    std::vector<Format> colorFormats;
    Format depthFormat = Format::Unknown;
    uint32_t samples = 1;
    std::string name;
};

class Pipeline {
public:
    virtual ~Pipeline() = default;
};

struct ComputePipelineDesc {
    PipelineLayout* layout = nullptr;
    ShaderCode shader;
    std::string name;
};


struct RenderingAttachment {
    TextureView* view = nullptr;
    LoadOp load = LoadOp::Clear;
    StoreOp store = StoreOp::Store;
    ClearValue clear;
    TextureView* resolve = nullptr;
};

struct RenderingDesc {
    std::vector<RenderingAttachment> colors;
    RenderingAttachment depthStencil;
    Extent2D extent;
};

class QueryPool {
public:
    virtual ~QueryPool() = default;
};

class CommandBuffer {
public:
    virtual ~CommandBuffer() = default;
    virtual void Begin() = 0;
    virtual void End() = 0;

    virtual void Barrier(std::span<const TextureBarrier> textures, std::span<const BufferBarrier> buffers) = 0;

    virtual void BeginRendering(const RenderingDesc& desc) = 0;
    virtual void EndRendering() = 0;
    virtual void SetViewport(const Viewport& v) = 0;
    virtual void SetScissor(const Rect2D& r) = 0;

    virtual void BindPipeline(Pipeline* pipeline) = 0;
    virtual void BindDescriptorSet(PipelineLayout* layout, uint32_t setIndex, DescriptorSet* set) = 0;
    virtual void PushConstants(PipelineLayout* layout, const void* data, uint32_t size) = 0;
    virtual void BindVertexBuffers(uint32_t first, std::span<Buffer* const> buffers, std::span<const uint64_t> offsets) = 0;
    virtual void BindIndexBuffer(Buffer* buffer, uint64_t offset, IndexType type) = 0;
    virtual void Draw(uint32_t vertexCount, uint32_t instanceCount, uint32_t firstVertex, uint32_t firstInstance) = 0;
    virtual void DrawIndexed(uint32_t indexCount, uint32_t instanceCount, uint32_t firstIndex, int32_t baseVertex,
                             uint32_t firstInstance) = 0;

    virtual void CopyBuffer(Buffer* dst, uint64_t dstOffset, Buffer* src, uint64_t srcOffset, uint64_t size) = 0;
    virtual void CopyBufferToTexture(Texture* dst, const TextureRegion& region, Buffer* src, uint64_t srcOffset,
                                     uint32_t rowPitch) = 0;
    virtual void CopyTextureToBuffer(Buffer* dst, uint64_t dstOffset, uint32_t rowPitch, Texture* src,
                                     const TextureRegion& region) = 0;
    virtual void CopyTexture(Texture* dst, const TextureRegion& d, Texture* src, const TextureRegion& s) = 0;
    virtual void Blit(Texture* dst, const TextureRegion& d, Texture* src, const TextureRegion& s, Filter filter) = 0;

    virtual void BeginQuery(QueryPool* pool, uint32_t index) = 0;
    virtual void EndQuery(QueryPool* pool, uint32_t index) = 0;
    virtual void WriteTimestamp(QueryPool* pool, uint32_t index) = 0;
    virtual void ResetQueries(QueryPool* pool, uint32_t first, uint32_t count) = 0;

    virtual void BeginRegion(const char* name) = 0;
    virtual void EndRegion() = 0;

    virtual void BindComputePipeline(Pipeline* pipeline) = 0;
    virtual void BindComputeDescriptorSet(PipelineLayout* layout, uint32_t setIndex, DescriptorSet* set) = 0;
    virtual void Dispatch(uint32_t groupsX, uint32_t groupsY, uint32_t groupsZ) = 0;
};

class CommandPool {
public:
    virtual ~CommandPool() = default;
};

class Fence {
public:
    virtual ~Fence() = default;
    virtual uint64_t CompletedValue() = 0;
    virtual bool Wait(uint64_t value, uint64_t timeoutNs) = 0;
};

class Swapchain;

struct FenceValue {
    Fence* fence = nullptr;
    uint64_t value = 0;
};

struct SubmitDesc {
    std::span<CommandBuffer* const> commandBuffers;
    std::span<const FenceValue> waits;
    std::span<const FenceValue> signals;
    Swapchain* waitForImage = nullptr;
    Swapchain* signalPresent = nullptr;
};

class Queue {
public:
    virtual ~Queue() = default;
    virtual QueueRole Role() const = 0;
    virtual void Submit(const SubmitDesc& desc) = 0;
    virtual bool Present(Swapchain* swapchain) = 0;
    virtual void WaitIdle() = 0;
};


struct SwapchainDesc {
    Surface* surface = nullptr;
    Queue* presentQueue = nullptr;
    Extent2D size;
    Format format = Format::BGRA8Unorm;
    PresentMode presentMode = PresentMode::Fifo;
    uint32_t imageCount = 3;
};

class Swapchain {
public:
    virtual ~Swapchain() = default;
    virtual Format GetFormat() const = 0;
    virtual Extent2D Extent() const = 0;
    virtual uint32_t ImageCount() const = 0;
    virtual Texture* Image(uint32_t index) = 0;
    virtual TextureView* ImageView(uint32_t index) = 0;
    virtual uint32_t AcquireNext() = 0;
    virtual bool Resize(Extent2D size) = 0;
};


class Device {
public:
    virtual ~Device() = default;

    virtual Queue* GetQueue(QueueRole role, uint32_t index = 0) = 0;
    virtual void WaitIdle() = 0;

    virtual MemoryRequirements Requirements(Buffer* buffer) = 0;
    virtual MemoryRequirements Requirements(Texture* texture) = 0;
    virtual Memory* AllocateMemory(const MemoryDesc& desc) = 0;
    virtual void FreeMemory(Memory* memory) = 0;
    virtual void* Map(Memory* memory) = 0;
    virtual void Unmap(Memory* memory) = 0;

    virtual Buffer* CreateBuffer(const BufferDesc& desc) = 0;
    virtual bool BindMemory(Buffer* buffer, Memory* memory, uint64_t offset) = 0;
    virtual void DestroyBuffer(Buffer* buffer) = 0;
    virtual Texture* CreateTexture(const TextureDesc& desc) = 0;
    virtual bool BindMemory(Texture* texture, Memory* memory, uint64_t offset) = 0;
    virtual void DestroyTexture(Texture* texture) = 0;
    virtual TextureView* CreateView(Texture* texture, const TextureViewDesc& desc) = 0;
    virtual void DestroyView(TextureView* view) = 0;
    virtual ERHI::L1::Sampler* CreateSampler(const SamplerDesc& desc) = 0;
    virtual void DestroySampler(ERHI::L1::Sampler* sampler) = 0;

    virtual DescriptorLayout* CreateDescriptorLayout(std::span<const DescriptorBinding> bindings) = 0;
    virtual void DestroyDescriptorLayout(DescriptorLayout* layout) = 0;
    virtual PipelineLayout* CreatePipelineLayout(const PipelineLayoutDesc& desc) = 0;
    virtual void DestroyPipelineLayout(PipelineLayout* layout) = 0;
    virtual DescriptorPool* CreateDescriptorPool(const DescriptorPoolDesc& desc) = 0;
    virtual void DestroyDescriptorPool(DescriptorPool* pool) = 0;
    virtual DescriptorSet* AllocateSet(DescriptorPool* pool, DescriptorLayout* layout) = 0;
    virtual void FreeSet(DescriptorPool* pool, DescriptorSet* set) = 0;
    virtual void UpdateSet(DescriptorSet* set, std::span<const DescriptorWrite> writes) = 0;

    virtual ERHI::L1::Pipeline* CreatePipeline(const GraphicsPipelineDesc& desc) = 0;
    virtual void DestroyPipeline(ERHI::L1::Pipeline* pipeline) = 0;
    virtual ERHI::L1::Pipeline* CreateComputePipeline(const ComputePipelineDesc& desc) = 0;
    virtual std::vector<unsigned char> SavePipelineCache() = 0;
    virtual void LoadPipelineCache(std::span<const unsigned char> bytes) = 0;

    virtual CommandPool* CreateCommandPool(QueueRole role) = 0;
    virtual void ResetCommandPool(CommandPool* pool) = 0;
    virtual void DestroyCommandPool(CommandPool* pool) = 0;
    virtual CommandBuffer* AllocateCommandBuffer(CommandPool* pool) = 0;

    virtual Fence* CreateFence(uint64_t initialValue = 0) = 0;
    virtual void DestroyFence(Fence* fence) = 0;

    virtual QueryPool* CreateQueryPool(QueryType type, uint32_t count) = 0;
    virtual void DestroyQueryPool(QueryPool* pool) = 0;
    virtual bool QueryResults(QueryPool* pool, uint32_t first, uint32_t count, uint64_t* out) = 0;

    virtual ERHI::L1::Swapchain* CreateSwapchain(const SwapchainDesc& desc) = 0;
    virtual void DestroySwapchain(ERHI::L1::Swapchain* swapchain) = 0;

    virtual void SetName(Buffer* buffer, const char* name) = 0;
    virtual void SetName(Texture* texture, const char* name) = 0;
};

struct InstanceCreateInfo {
    const detail::Reporter* reporter = nullptr;
    bool validation = true;
    const char* appName = "ERHI app";
};

using InstanceFactory = std::unique_ptr<Instance> (*)(const InstanceCreateInfo& info);

}
