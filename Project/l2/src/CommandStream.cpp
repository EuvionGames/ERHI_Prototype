#include <ERHI/Detail/CommandStream.h>

#include <cstring>
#include <string>

namespace ERHI::detail {

enum class CommandStream::Op : uint8_t {
    BeginRenderPass, EndRenderPass, SetViewport, SetScissor, BeginRegion, EndRegion,
    SetPipeline, Commit, SetVertexBuffers, SetIndexBuffer, SetConstants, Draw, DrawIndexed,
    CopyBuffer, CopyBufferToTexture, CopyTexture, Blit, GenerateMips,
    BeginQuery, EndQuery, WriteTimestamp,
    TransitionTexture, TransitionBuffer,
};

namespace {

struct Header {
    uint8_t op;
    uint8_t pad[3];
    uint32_t payload;
    uint32_t extra;
    uint32_t total;
};

constexpr uint32_t Align8(uint32_t n) { return (n + 7u) & ~7u; }

struct PassPayload { IRenderPass* pass; IFramebuffer* fb; };
struct VBPayload { uint32_t first; uint32_t count; };
struct IndexPayload { IBuffer* buffer; uint64_t offset; IndexType type; };
struct CopyBufferPayload { IBuffer* dst; IBuffer* src; uint64_t dstOffset, srcOffset, size; };
struct BufferToTexturePayload { ITexture* dst; IBuffer* src; uint64_t srcOffset; TextureRegion region; uint32_t rowPitch; };
struct CopyTexturePayload { ITexture* dst; ITexture* src; TextureRegion d, s; Filter filter; };
struct Empty {};
struct TransitionPayload { void* object; ResourceState state; };

template <class T>
const T& Read(const std::byte* p) {
    return *reinterpret_cast<const T*>(p);
}

}

template <class T>
void CommandStream::Put(Op op, const T& payload, const void* extra, uint32_t extraSize) {
    const uint32_t payloadSize = std::is_same_v<T, Empty> ? 0 : static_cast<uint32_t>(sizeof(T));
    const uint32_t total = Align8(sizeof(Header) + Align8(payloadSize) + extraSize);
    const size_t at = bytes_.size();
    bytes_.resize(at + total);
    Header h{static_cast<uint8_t>(op), {}, payloadSize, extraSize, total};
    std::byte* packet = bytes_.data() + at;
    std::memcpy(packet, &h, sizeof h);
    if (payloadSize) std::memcpy(packet + sizeof h, &payload, payloadSize);
    if (extraSize) std::memcpy(packet + sizeof h + Align8(payloadSize), extra, extraSize);
    ++commands_;
}

void CommandStream::BeginRenderPass(IRenderPass* pass, IFramebuffer* fb, std::span<const ClearValue> clears) {
    Put(Op::BeginRenderPass, PassPayload{pass, fb}, clears.data(), static_cast<uint32_t>(clears.size_bytes()));
}
void CommandStream::EndRenderPass() { Put(Op::EndRenderPass, Empty{}); }
void CommandStream::SetViewport(const Viewport& v) { Put(Op::SetViewport, v); }
void CommandStream::SetScissor(const Rect2D& s) { Put(Op::SetScissor, s); }
void CommandStream::BeginRegion(const char* name) {
    Put(Op::BeginRegion, Empty{}, name, static_cast<uint32_t>(std::strlen(name) + 1));
}
void CommandStream::EndRegion() { Put(Op::EndRegion, Empty{}); }
void CommandStream::SetPipeline(IPipeline* p) { Put(Op::SetPipeline, p); }
void CommandStream::Commit(IBinding* b) { Put(Op::Commit, b); }

void CommandStream::SetVertexBuffers(uint32_t first, std::span<IBuffer* const> buffers, std::span<const uint64_t> offsets) {
    std::vector<std::byte> extra(buffers.size_bytes() + offsets.size_bytes());
    std::memcpy(extra.data(), buffers.data(), buffers.size_bytes());
    std::memcpy(extra.data() + buffers.size_bytes(), offsets.data(), offsets.size_bytes());
    Put(Op::SetVertexBuffers, VBPayload{first, static_cast<uint32_t>(buffers.size())}, extra.data(),
        static_cast<uint32_t>(extra.size()));
}

void CommandStream::SetIndexBuffer(IBuffer* buffer, IndexType type, uint64_t offset) {
    Put(Op::SetIndexBuffer, IndexPayload{buffer, offset, type});
}
void CommandStream::SetConstants(const void* data, uint32_t size) { Put(Op::SetConstants, Empty{}, data, size); }
void CommandStream::Draw(const DrawArgs& a) { Put(Op::Draw, a); }
void CommandStream::DrawIndexed(const DrawIndexedArgs& a) { Put(Op::DrawIndexed, a); }
void CommandStream::CopyBuffer(IBuffer* dst, uint64_t dstOffset, IBuffer* src, uint64_t srcOffset, uint64_t size) {
    Put(Op::CopyBuffer, CopyBufferPayload{dst, src, dstOffset, srcOffset, size});
}
void CommandStream::CopyBufferToTexture(ITexture* dst, const TextureRegion& r, IBuffer* src, uint64_t srcOffset,
                                        uint32_t rowPitch) {
    Put(Op::CopyBufferToTexture, BufferToTexturePayload{dst, src, srcOffset, r, rowPitch});
}
void CommandStream::CopyTexture(ITexture* dst, const TextureRegion& d, ITexture* src, const TextureRegion& s) {
    Put(Op::CopyTexture, CopyTexturePayload{dst, src, d, s, Filter::Nearest});
}
void CommandStream::Blit(ITexture* dst, const TextureRegion& d, ITexture* src, const TextureRegion& s, Filter f) {
    Put(Op::Blit, CopyTexturePayload{dst, src, d, s, f});
}
void CommandStream::GenerateMips(ITexture* t) { Put(Op::GenerateMips, t); }
void CommandStream::BeginQuery(IQuery* q) { Put(Op::BeginQuery, q); }
void CommandStream::EndQuery(IQuery* q) { Put(Op::EndQuery, q); }
void CommandStream::WriteTimestamp(IQuery* q) { Put(Op::WriteTimestamp, q); }
void CommandStream::Transition(ITexture* t, ResourceState s) { Put(Op::TransitionTexture, TransitionPayload{t, s}); }
void CommandStream::Transition(IBuffer* b, ResourceState s) { Put(Op::TransitionBuffer, TransitionPayload{b, s}); }

void CommandStream::Replay(ICommandList& c) const {
    size_t at = 0;
    while (at < bytes_.size()) {
        const std::byte* packet = bytes_.data() + at;
        const Header& h = Read<Header>(packet);
        const std::byte* p = packet + sizeof(Header);
        const std::byte* extra = p + Align8(h.payload);
        switch (static_cast<Op>(h.op)) {
        case Op::BeginRenderPass: {
            const auto& pp = Read<PassPayload>(p);
            c.BeginRenderPass(pp.pass, pp.fb,
                              std::span<const ClearValue>(reinterpret_cast<const ClearValue*>(extra),
                                                          h.extra / sizeof(ClearValue)));
            break;
        }
        case Op::EndRenderPass: c.EndRenderPass(); break;
        case Op::SetViewport: c.SetViewport(Read<Viewport>(p)); break;
        case Op::SetScissor: c.SetScissor(Read<Rect2D>(p)); break;
        case Op::BeginRegion: c.BeginRegion(reinterpret_cast<const char*>(extra)); break;
        case Op::EndRegion: c.EndRegion(); break;
        case Op::SetPipeline: c.SetPipeline(Read<IPipeline*>(p)); break;
        case Op::Commit: c.Commit(Read<IBinding*>(p)); break;
        case Op::SetVertexBuffers: {
            const auto& v = Read<VBPayload>(p);
            const auto* buffers = reinterpret_cast<IBuffer* const*>(extra);
            const auto* offsets = reinterpret_cast<const uint64_t*>(extra + v.count * sizeof(IBuffer*));
            c.SetVertexBuffers(v.first, std::span<IBuffer* const>(buffers, v.count),
                               std::span<const uint64_t>(offsets, v.count));
            break;
        }
        case Op::SetIndexBuffer: {
            const auto& i = Read<IndexPayload>(p);
            c.SetIndexBuffer(i.buffer, i.type, i.offset);
            break;
        }
        case Op::SetConstants: c.SetConstants(extra, h.extra); break;
        case Op::Draw: c.Draw(Read<DrawArgs>(p)); break;
        case Op::DrawIndexed: c.DrawIndexed(Read<DrawIndexedArgs>(p)); break;
        case Op::CopyBuffer: {
            const auto& x = Read<CopyBufferPayload>(p);
            c.CopyBuffer(x.dst, x.dstOffset, x.src, x.srcOffset, x.size);
            break;
        }
        case Op::CopyBufferToTexture: {
            const auto& x = Read<BufferToTexturePayload>(p);
            c.CopyBufferToTexture(x.dst, x.region, x.src, x.srcOffset, x.rowPitch);
            break;
        }
        case Op::CopyTexture: {
            const auto& x = Read<CopyTexturePayload>(p);
            c.CopyTexture(x.dst, x.d, x.src, x.s);
            break;
        }
        case Op::Blit: {
            const auto& x = Read<CopyTexturePayload>(p);
            c.Blit(x.dst, x.d, x.src, x.s, x.filter);
            break;
        }
        case Op::GenerateMips: c.GenerateMips(Read<ITexture*>(p)); break;
        case Op::BeginQuery: c.BeginQuery(Read<IQuery*>(p)); break;
        case Op::EndQuery: c.EndQuery(Read<IQuery*>(p)); break;
        case Op::WriteTimestamp: c.WriteTimestamp(Read<IQuery*>(p)); break;
        case Op::TransitionTexture: {
            const auto& t = Read<TransitionPayload>(p);
            c.Transition(static_cast<ITexture*>(t.object), t.state);
            break;
        }
        case Op::TransitionBuffer: {
            const auto& t = Read<TransitionPayload>(p);
            c.Transition(static_cast<IBuffer*>(t.object), t.state);
            break;
        }
        }
        at += h.total;
    }
}

}
