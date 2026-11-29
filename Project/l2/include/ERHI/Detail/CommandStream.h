#pragma once

#include <ERHI/Detail/Backend.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace ERHI::detail {

class CommandStream {
public:
    void BeginRenderPass(IRenderPass* pass, IFramebuffer* fb, std::span<const ClearValue> clears);
    void EndRenderPass();
    void SetViewport(const Viewport& v);
    void SetScissor(const Rect2D& s);
    void BeginRegion(const char* name);
    void EndRegion();
    void SetPipeline(IPipeline* p);
    void Commit(IBinding* b);
    void SetVertexBuffers(uint32_t first, std::span<IBuffer* const> buffers, std::span<const uint64_t> offsets);
    void SetIndexBuffer(IBuffer* buffer, IndexType type, uint64_t offset);
    void SetConstants(const void* data, uint32_t size);
    void Draw(const DrawArgs& a);
    void DrawIndexed(const DrawIndexedArgs& a);
    void CopyBuffer(IBuffer* dst, uint64_t dstOffset, IBuffer* src, uint64_t srcOffset, uint64_t size);
    void CopyBufferToTexture(ITexture* dst, const TextureRegion& r, IBuffer* src, uint64_t srcOffset, uint32_t rowPitch);
    void CopyTexture(ITexture* dst, const TextureRegion& d, ITexture* src, const TextureRegion& s);
    void Blit(ITexture* dst, const TextureRegion& d, ITexture* src, const TextureRegion& s, Filter f);
    void GenerateMips(ITexture* t);
    void BeginQuery(IQuery* q);
    void EndQuery(IQuery* q);
    void WriteTimestamp(IQuery* q);
    void Transition(ITexture* t, ResourceState s);
    void Transition(IBuffer* b, ResourceState s);

    void Replay(ICommandList& target) const;

    size_t Bytes() const { return bytes_.size(); }
    uint32_t Commands() const { return commands_; }

private:
    enum class Op : uint8_t;
    template <class T>
    void Put(Op op, const T& payload, const void* extra = nullptr, uint32_t extraSize = 0);

    std::vector<std::byte> bytes_;
    uint32_t commands_ = 0;
};

class RecordingList final : public ICommandList {
public:
    ListMode Mode() const override { return ListMode::Recorded; }
    void BeginRenderPass(IRenderPass* p, IFramebuffer* f, std::span<const ClearValue> c) override {
        stream.BeginRenderPass(p, f, c);
    }
    void EndRenderPass() override { stream.EndRenderPass(); }
    void SetViewport(const Viewport& v) override { stream.SetViewport(v); }
    void SetScissor(const Rect2D& s) override { stream.SetScissor(s); }
    void BeginRegion(const char* n) override { stream.BeginRegion(n); }
    void EndRegion() override { stream.EndRegion(); }
    void SetPipeline(IPipeline* p) override { stream.SetPipeline(p); }
    void Commit(IBinding* b) override { stream.Commit(b); }
    void SetVertexBuffers(uint32_t first, std::span<IBuffer* const> b, std::span<const uint64_t> o) override {
        stream.SetVertexBuffers(first, b, o);
    }
    void SetIndexBuffer(IBuffer* b, IndexType t, uint64_t o) override { stream.SetIndexBuffer(b, t, o); }
    void SetConstants(const void* d, uint32_t s) override { stream.SetConstants(d, s); }
    void Draw(const DrawArgs& a) override { stream.Draw(a); }
    void DrawIndexed(const DrawIndexedArgs& a) override { stream.DrawIndexed(a); }
    void CopyBuffer(IBuffer* d, uint64_t dofs, IBuffer* s, uint64_t sofs, uint64_t size) override {
        stream.CopyBuffer(d, dofs, s, sofs, size);
    }
    void CopyBufferToTexture(ITexture* d, const TextureRegion& r, IBuffer* s, uint64_t o, uint32_t p) override {
        stream.CopyBufferToTexture(d, r, s, o, p);
    }
    void CopyTexture(ITexture* d, const TextureRegion& dr, ITexture* s, const TextureRegion& sr) override {
        stream.CopyTexture(d, dr, s, sr);
    }
    void Blit(ITexture* d, const TextureRegion& dr, ITexture* s, const TextureRegion& sr, Filter f) override {
        stream.Blit(d, dr, s, sr, f);
    }
    void GenerateMips(ITexture* t) override { stream.GenerateMips(t); }
    void ExecuteLists(std::span<ICommandList* const>) override {}
    void BeginQuery(IQuery* q) override { stream.BeginQuery(q); }
    void EndQuery(IQuery* q) override { stream.EndQuery(q); }
    void WriteTimestamp(IQuery* q) override { stream.WriteTimestamp(q); }
    void Transition(ITexture* t, ResourceState s) override { stream.Transition(t, s); }
    void Transition(IBuffer* b, ResourceState s) override { stream.Transition(b, s); }

    CommandStream stream;
};

}
