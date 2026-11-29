#pragma once
#include <ERHI/Device.h>
#include <ERHI/Buffer.h>
#include <ERHI/Object.h>
#include <ERHI/Pipeline.h>
#include <ERHI/Query.h>
#include <ERHI/RenderPass.h>
#include <ERHI/Texture.h>
#include <ERHI/Types.h>

#include <initializer_list>
#include <span>

namespace ERHI {

struct DrawArgs {
    uint32_t vertexCount = 0;
    uint32_t instanceCount = 1;
    uint32_t firstVertex = 0;
    uint32_t firstInstance = 0;
};

struct DrawIndexedArgs {
    uint32_t indexCount = 0;
    uint32_t instanceCount = 1;
    uint32_t firstIndex = 0;
    int32_t baseVertex = 0;
    uint32_t firstInstance = 0;
};

struct VertexBufferBinding {
    const Buffer* buffer = nullptr;
    uint64_t offset = 0;
};

struct DrawItem {
    const Pipeline* pipeline = nullptr;
    const ShaderResourceBinding* binding = nullptr;
    std::span<const VertexBufferBinding> vertexBuffers;
    const Buffer* indexBuffer = nullptr;
    IndexType indexType = IndexType::UInt16;
    uint64_t indexOffset = 0;
    const void* constants = nullptr;
    uint32_t constantsSize = 0;
    DrawArgs draw;
    DrawIndexedArgs drawIndexed;
};

class CommandList {
public:
    CommandList() = default;
    explicit operator bool() const { return bool(ref_); }
    ListMode Mode() const;

    void BeginRenderPass(const RenderPass& pass, const Framebuffer& framebuffer,
                         std::span<const ClearValue> clears = {});
    void BeginRenderPass(const RenderPass& pass, const Framebuffer& framebuffer,
                         std::initializer_list<ClearValue> clears) {
        BeginRenderPass(pass, framebuffer, std::span<const ClearValue>(clears.begin(), clears.size()));
    }
    void EndRenderPass();

    void SetViewport(const Viewport& viewport);
    void SetScissor(const Rect2D& scissor);

    void BeginRegion(const char* name);
    void EndRegion();

    void SetPipeline(const Pipeline& pipeline);
    void Commit(const ShaderResourceBinding& binding);
    void SetVertexBuffers(uint32_t first, std::span<const VertexBufferBinding> buffers);
    void SetVertexBuffers(uint32_t first, std::initializer_list<VertexBufferBinding> buffers) {
        SetVertexBuffers(first, std::span<const VertexBufferBinding>(buffers.begin(), buffers.size()));
    }
    void SetIndexBuffer(const Buffer& buffer, IndexType type, uint64_t offset = 0);
    void SetConstants(const void* data, uint32_t size);
    void Draw(const DrawArgs& args);
    void DrawIndexed(const DrawIndexedArgs& args);
    void Draw(const DrawItem& item);

    void CopyBuffer(Buffer& dst, uint64_t dstOffset, const Buffer& src, uint64_t srcOffset, uint64_t size);
    void CopyBufferToTexture(Texture& dst, const TextureRegion& region, const Buffer& src, uint64_t srcOffset,
                             uint32_t rowPitch = 0);
    void CopyTexture(Texture& dst, const TextureRegion& dstRegion, const Texture& src, const TextureRegion& srcRegion);
    void Blit(Texture& dst, const TextureRegion& dstRegion, const Texture& src, const TextureRegion& srcRegion,
              Filter filter = Filter::Linear);
    void GenerateMips(Texture& texture);

    void ExecuteLists(std::span<CommandList> lists);

    void Transition(Texture& texture, ResourceState state);
    void Transition(Buffer& buffer, ResourceState state);

    void BeginQuery(Query& occlusion);
    void EndQuery(Query& occlusion);
    void WriteTimestamp(Query& timestamp);

    void SetComputePipeline(const Pipeline& pipeline);
    void CommitCompute(const ShaderResourceBinding& binding);
    void Dispatch(uint32_t groupsX, uint32_t groupsY = 1, uint32_t groupsZ = 1);

    ~CommandList();
    CommandList(CommandList&&) noexcept;
    CommandList& operator=(CommandList&&) noexcept;

    detail::IObject* Impl() const { return ref_.Get(); }

private:
    friend class Device;
    bool ReadyToDraw(bool indexed);

    detail::ObjectRef ref_;
    bool inPass_ = false;
    bool hasPipeline_ = false;
    detail::IObject* pipelineSignature_ = nullptr;
    uint32_t requiredVertexBuffers_ = 0;
    bool needsConstants_ = false;
    bool needsBinding_ = false;
    detail::IObject* committedSignature_ = nullptr;
    uint32_t boundVertexBuffers_ = 0;
    bool indexBound_ = false;
    bool constantsSet_ = false;
    bool hasComputePipeline_ = false;
    bool needsComputeBinding_ = false;
    detail::IObject* computeSignature_ = nullptr;
    detail::IObject* committedComputeSignature_ = nullptr;
    bool immediate_ = false;
};

}
