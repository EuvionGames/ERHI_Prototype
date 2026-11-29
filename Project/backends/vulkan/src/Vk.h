#pragma once

#include <volk.h>

#include <ERHI/Detail/Backend.h>
#include <ERHI/L1/L1.h>

#include <memory>
#include <string>
#include <vector>

namespace ERHI::Vulkan {

using Reporter = detail::Reporter;

VkFormat ToVk(Format f);
Format FromVk(VkFormat f);
VkImageAspectFlags AspectOf(Format f);
bool Check(VkResult r, const char* what, const Reporter& reporter);


struct Surface final : L1::Surface {
    VkInstance instance;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    ~Surface() override { vkDestroySurfaceKHR(instance, surface, nullptr); }
};

struct Memory final : L1::Memory {
    VkDeviceMemory memory = VK_NULL_HANDLE;
    void* mapped = nullptr;
};

struct Buffer final : L1::Buffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    uint64_t size = 0;
};

struct Texture final : L1::Texture {
    VkImage image = VK_NULL_HANDLE;
    L1::TextureDesc desc;
    bool swapchain = false;
};

struct TextureView final : L1::TextureView {
    VkImageView view = VK_NULL_HANDLE;
    Texture* texture = nullptr;
};

struct Sampler final : L1::Sampler {
    VkSampler sampler = VK_NULL_HANDLE;
};

struct DescriptorLayout final : L1::DescriptorLayout {
    VkDescriptorSetLayout layout = VK_NULL_HANDLE;
};

struct PipelineLayout final : L1::PipelineLayout {
    VkPipelineLayout layout = VK_NULL_HANDLE;
    uint32_t pushConstantsSize = 0;
};

struct DescriptorPool final : L1::DescriptorPool {
    VkDescriptorPool pool = VK_NULL_HANDLE;
    std::vector<std::unique_ptr<struct DescriptorSet>> sets;
};

struct DescriptorSet final : L1::DescriptorSet {
    VkDescriptorSet set = VK_NULL_HANDLE;
};

struct Pipeline final : L1::Pipeline {
    VkPipeline pipeline = VK_NULL_HANDLE;
};

struct QueryPool final : L1::QueryPool {
    VkQueryPool pool = VK_NULL_HANDLE;
    QueryType type;
};

struct Fence final : L1::Fence {
    VkDevice device;
    VkSemaphore semaphore = VK_NULL_HANDLE;
    uint64_t CompletedValue() override;
    bool Wait(uint64_t value, uint64_t timeoutNs) override;
};

class Device;

class CommandBuffer final : public L1::CommandBuffer {
public:
    CommandBuffer(Device& d, VkCommandBuffer cb) : device_(d), cb_(cb) {}
    void Begin() override;
    void End() override;
    void Barrier(std::span<const L1::TextureBarrier> textures, std::span<const L1::BufferBarrier> buffers) override;
    void BeginRendering(const L1::RenderingDesc& desc) override;
    void EndRendering() override;
    void SetViewport(const Viewport& v) override;
    void SetScissor(const Rect2D& r) override;
    void BindPipeline(L1::Pipeline* p) override;
    void BindDescriptorSet(L1::PipelineLayout* layout, uint32_t setIndex, L1::DescriptorSet* set) override;
    void PushConstants(L1::PipelineLayout* layout, const void* data, uint32_t size) override;
    void BindVertexBuffers(uint32_t first, std::span<L1::Buffer* const> buffers, std::span<const uint64_t> offsets) override;
    void BindIndexBuffer(L1::Buffer* buffer, uint64_t offset, IndexType type) override;
    void Draw(uint32_t vertexCount, uint32_t instanceCount, uint32_t firstVertex, uint32_t firstInstance) override;
    void DrawIndexed(uint32_t indexCount, uint32_t instanceCount, uint32_t firstIndex, int32_t baseVertex,
                     uint32_t firstInstance) override;
    void CopyBuffer(L1::Buffer* dst, uint64_t dstOffset, L1::Buffer* src, uint64_t srcOffset, uint64_t size) override;
    void CopyBufferToTexture(L1::Texture* dst, const TextureRegion& region, L1::Buffer* src, uint64_t srcOffset,
                             uint32_t rowPitch) override;
    void CopyTextureToBuffer(L1::Buffer* dst, uint64_t dstOffset, uint32_t rowPitch, L1::Texture* src,
                             const TextureRegion& region) override;
    void CopyTexture(L1::Texture* dst, const TextureRegion& d, L1::Texture* src, const TextureRegion& s) override;
    void Blit(L1::Texture* dst, const TextureRegion& d, L1::Texture* src, const TextureRegion& s, Filter filter) override;
    void BeginQuery(L1::QueryPool* pool, uint32_t index) override;
    void EndQuery(L1::QueryPool* pool, uint32_t index) override;
    void WriteTimestamp(L1::QueryPool* pool, uint32_t index) override;
    void ResetQueries(L1::QueryPool* pool, uint32_t first, uint32_t count) override;
    void BeginRegion(const char* name) override;
    void EndRegion() override;
    void BindComputePipeline(L1::Pipeline* pipeline) override;
    void BindComputeDescriptorSet(L1::PipelineLayout* layout, uint32_t setIndex, L1::DescriptorSet* set) override;
    void Dispatch(uint32_t groupsX, uint32_t groupsY, uint32_t groupsZ) override;

    VkCommandBuffer Handle() const { return cb_; }

private:
    Device& device_;
    VkCommandBuffer cb_;
};

struct CommandPool final : L1::CommandPool {
    VkCommandPool pool = VK_NULL_HANDLE;
    std::vector<std::unique_ptr<CommandBuffer>> buffers;
    size_t used = 0;
};

class Swapchain;

class Queue final : public L1::Queue {
public:
    Queue(Device& d, VkQueue q) : device_(d), queue_(q) {}
    L1::QueueRole Role() const override { return L1::QueueRole::Graphics; }
    void Submit(const L1::SubmitDesc& desc) override;
    bool Present(L1::Swapchain* swapchain) override;
    void WaitIdle() override { vkQueueWaitIdle(queue_); }
    VkQueue Handle() const { return queue_; }

private:
    Device& device_;
    VkQueue queue_;
};

class Swapchain final : public L1::Swapchain {
public:
    Swapchain(Device& d, const L1::SwapchainDesc& desc);
    ~Swapchain() override;
    bool Valid() const { return swapchain_ != VK_NULL_HANDLE; }
    Format GetFormat() const override { return format_; }
    Extent2D Extent() const override { return extent_; }
    uint32_t ImageCount() const override { return uint32_t(images_.size()); }
    L1::Texture* Image(uint32_t i) override { return images_[i].get(); }
    L1::TextureView* ImageView(uint32_t i) override { return views_[i].get(); }
    uint32_t AcquireNext() override;
    bool Resize(Extent2D size) override;

    VkSwapchainKHR Handle() const { return swapchain_; }
    VkSemaphore AcquireSemaphore() const { return acquired_; }
    VkSemaphore PresentSemaphore() const { return renderDone_[index_]; }
    uint32_t Index() const { return index_; }

private:
    bool Create(VkSwapchainKHR old);
    void DestroyImages();

    Device& device_;
    L1::SwapchainDesc desc_;
    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    Format format_ = Format::BGRA8Unorm;
    Extent2D extent_;
    std::vector<std::unique_ptr<Texture>> images_;
    std::vector<std::unique_ptr<TextureView>> views_;
    std::vector<VkSemaphore> acquire_;
    std::vector<VkSemaphore> renderDone_;
    VkSemaphore acquired_ = VK_NULL_HANDLE;
    uint32_t next_ = 0, index_ = 0;
};

struct AdapterCaps {
    VkPhysicalDevice physical;
    VkPhysicalDeviceProperties properties;
    VkPhysicalDeviceFeatures features;
    VkPhysicalDeviceMemoryProperties memory;
    uint32_t graphicsFamily;
};

class Device final : public L1::Device {
public:
    Device(VkInstance instance, const AdapterCaps& caps, VkDevice device, const Reporter& reporter, bool debugUtils);
    ~Device() override;

    L1::Queue* GetQueue(L1::QueueRole role, uint32_t index) override;
    void WaitIdle() override { vkDeviceWaitIdle(device_); }
    L1::MemoryRequirements Requirements(L1::Buffer* buffer) override;
    L1::MemoryRequirements Requirements(L1::Texture* texture) override;
    L1::Memory* AllocateMemory(const L1::MemoryDesc& desc) override;
    void FreeMemory(L1::Memory* memory) override;
    void* Map(L1::Memory* memory) override;
    void Unmap(L1::Memory* memory) override;
    L1::Buffer* CreateBuffer(const L1::BufferDesc& desc) override;
    bool BindMemory(L1::Buffer* buffer, L1::Memory* memory, uint64_t offset) override;
    void DestroyBuffer(L1::Buffer* buffer) override;
    L1::Texture* CreateTexture(const L1::TextureDesc& desc) override;
    bool BindMemory(L1::Texture* texture, L1::Memory* memory, uint64_t offset) override;
    void DestroyTexture(L1::Texture* texture) override;
    L1::TextureView* CreateView(L1::Texture* texture, const TextureViewDesc& desc) override;
    void DestroyView(L1::TextureView* view) override;
    L1::Sampler* CreateSampler(const SamplerDesc& desc) override;
    void DestroySampler(L1::Sampler* sampler) override;
    L1::DescriptorLayout* CreateDescriptorLayout(std::span<const L1::DescriptorBinding> bindings) override;
    void DestroyDescriptorLayout(L1::DescriptorLayout* layout) override;
    L1::PipelineLayout* CreatePipelineLayout(const L1::PipelineLayoutDesc& desc) override;
    void DestroyPipelineLayout(L1::PipelineLayout* layout) override;
    L1::DescriptorPool* CreateDescriptorPool(const L1::DescriptorPoolDesc& desc) override;
    void DestroyDescriptorPool(L1::DescriptorPool* pool) override;
    L1::DescriptorSet* AllocateSet(L1::DescriptorPool* pool, L1::DescriptorLayout* layout) override;
    void FreeSet(L1::DescriptorPool* pool, L1::DescriptorSet* set) override;
    void UpdateSet(L1::DescriptorSet* set, std::span<const L1::DescriptorWrite> writes) override;
    L1::Pipeline* CreatePipeline(const L1::GraphicsPipelineDesc& desc) override;
    void DestroyPipeline(L1::Pipeline* pipeline) override;
    L1::Pipeline* CreateComputePipeline(const L1::ComputePipelineDesc& desc) override;
    std::vector<unsigned char> SavePipelineCache() override;
    void LoadPipelineCache(std::span<const unsigned char> bytes) override;
    L1::CommandPool* CreateCommandPool(L1::QueueRole role) override;
    void ResetCommandPool(L1::CommandPool* pool) override;
    void DestroyCommandPool(L1::CommandPool* pool) override;
    L1::CommandBuffer* AllocateCommandBuffer(L1::CommandPool* pool) override;
    L1::Fence* CreateFence(uint64_t initialValue) override;
    void DestroyFence(L1::Fence* fence) override;
    L1::QueryPool* CreateQueryPool(QueryType type, uint32_t count) override;
    void DestroyQueryPool(L1::QueryPool* pool) override;
    bool QueryResults(L1::QueryPool* pool, uint32_t first, uint32_t count, uint64_t* out) override;
    L1::Swapchain* CreateSwapchain(const L1::SwapchainDesc& desc) override;
    void DestroySwapchain(L1::Swapchain* swapchain) override;
    void SetName(L1::Buffer* buffer, const char* name) override;
    void SetName(L1::Texture* texture, const char* name) override;

    VkDevice Handle() const { return device_; }
    VkPhysicalDevice Physical() const { return caps_.physical; }
    VkInstance InstanceHandle() const { return instance_; }
    const Reporter& Report() const { return reporter_; }
    bool DebugUtils() const { return debugUtils_; }
    float TimestampPeriod() const { return caps_.properties.limits.timestampPeriod; }

private:
    uint32_t MemoryType(uint32_t typeMask, L1::MemoryLocation location) const;
    void SetObjectName(VkObjectType type, uint64_t handle, const char* name);

    VkInstance instance_;
    AdapterCaps caps_;
    VkDevice device_;
    const Reporter& reporter_;
    bool debugUtils_;
    std::unique_ptr<Queue> queue_;
    VkPipelineCache cache_ = VK_NULL_HANDLE;
};

std::unique_ptr<L1::Instance> CreateInstance(const L1::InstanceCreateInfo& info);

}
