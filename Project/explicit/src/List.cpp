
#include "Explicit.h"

#include <algorithm>

namespace ERHI::Explicit {

using namespace detail;

static L1::Layout LayoutOf(ResourceState s) {
    switch (s) {
    case ResourceState::ShaderRead: return L1::Layout::ShaderRead;
    case ResourceState::RenderTarget: return L1::Layout::RenderTarget;
    case ResourceState::DepthWrite: return L1::Layout::DepthWrite;
    case ResourceState::DepthRead: return L1::Layout::DepthRead;
    case ResourceState::CopySrc: return L1::Layout::CopySrc;
    case ResourceState::CopyDst: return L1::Layout::CopyDst;
    case ResourceState::Present: return L1::Layout::Present;
    default: return L1::Layout::ShaderRead;
    }
}

static L1::Access AccessOf(ResourceState s) {
    switch (s) {
    case ResourceState::VertexBuffer: case ResourceState::IndexBuffer: return L1::Access::VertexOrIndex;
    case ResourceState::UniformBuffer: return L1::Access::Uniform;
    case ResourceState::CopySrc: return L1::Access::CopySrc;
    case ResourceState::CopyDst: return L1::Access::CopyDst;
    default: return L1::Access::ShaderRead;
    }
}

CommandList::CommandList(Device& d, ListMode mode, L1::CommandBuffer* cb) : device_(d), mode_(mode), cb_(cb) {
    commandBuffers.push_back(cb);
}

void CommandList::Close() {
    if (closed_) return;
    cb_->End();
    closed_ = true;
}


void CommandList::Require(Texture* t, L1::Layout layout) {
    auto [it, fresh] = textures.try_emplace(t, TextureUse{layout, layout});
    if (fresh || it->second.current == layout) return;
    const bool resume = inPass_;
    if (resume) cb_->EndRendering();
    const L1::TextureBarrier b{t->l1, it->second.current, layout};
    cb_->Barrier({&b, 1}, {});
    it->second.current = layout;
    if (resume) {
        for (L1::RenderingAttachment& a : rendering_.colors) a.load = LoadOp::Load;
        rendering_.depthStencil.load = LoadOp::Load;
        cb_->BeginRendering(rendering_);
        if (viewportSet_) cb_->SetViewport(viewport_);
        cb_->SetScissor({{0, 0}, rendering_.extent});
    }
}

void CommandList::Require(Buffer* b, L1::Access access) {
    auto [it, fresh] = buffers.try_emplace(b, BufferUse{access, access});
    if (fresh || it->second.current == access) return;
    const bool resume = inPass_;
    if (resume) cb_->EndRendering();
    const L1::BufferBarrier bb{b->l1, it->second.current, access};
    cb_->Barrier({}, {&bb, 1});
    it->second.current = access;
    if (resume) {
        for (L1::RenderingAttachment& a : rendering_.colors) a.load = LoadOp::Load;
        rendering_.depthStencil.load = LoadOp::Load;
        cb_->BeginRendering(rendering_);
        if (viewportSet_) cb_->SetViewport(viewport_);
        cb_->SetScissor({{0, 0}, rendering_.extent});
    }
}

void CommandList::Transition(ITexture* t, ResourceState s) { Require(static_cast<Texture*>(t), LayoutOf(s)); }
void CommandList::Transition(IBuffer* b, ResourceState s) { Require(static_cast<Buffer*>(b), AccessOf(s)); }


void CommandList::BeginRenderPass(IRenderPass* pass, IFramebuffer* framebuffer, std::span<const ClearValue> clears) {
    const RenderPassDesc& rp = static_cast<RenderPass*>(pass)->desc;
    auto* fb = static_cast<Framebuffer*>(framebuffer);
    for (TextureView* v : fb->colors) Require(&v->texture, L1::Layout::RenderTarget);
    for (TextureView* v : fb->resolves) Require(&v->texture, L1::Layout::RenderTarget);
    if (fb->depth) Require(&fb->depth->texture, L1::Layout::DepthWrite);

    rendering_ = {};
    rendering_.extent = fb->extent;
    size_t resolve = 0;
    for (size_t i = 0; i < rp.colors.size() && i < fb->colors.size(); ++i) {
        L1::RenderingAttachment a;
        a.view = fb->colors[i]->l1;
        a.load = rp.colors[i].load;
        a.store = rp.colors[i].store;
        if (i < clears.size()) a.clear = clears[i];
        if (rp.colors[i].resolve && resolve < fb->resolves.size()) a.resolve = fb->resolves[resolve++]->l1;
        rendering_.colors.push_back(a);
    }
    if (fb->depth) {
        rendering_.depthStencil.view = fb->depth->l1;
        rendering_.depthStencil.load = rp.depthStencil.load;
        rendering_.depthStencil.store = rp.depthStencil.store;
        if (rp.colors.size() < clears.size()) rendering_.depthStencil.clear = clears[rp.colors.size()];
    }
    cb_->BeginRendering(rendering_);
    inPass_ = true;
    viewport_ = {0, 0, float(fb->extent.width), float(fb->extent.height), 0, 1};
    viewportSet_ = true;
    cb_->SetViewport(viewport_);
    cb_->SetScissor({{0, 0}, fb->extent});
}

void CommandList::EndRenderPass() {
    cb_->EndRendering();
    inPass_ = false;
}

void CommandList::SetViewport(const Viewport& v) {
    viewport_ = v;
    viewportSet_ = true;
    cb_->SetViewport(v);
}

void CommandList::SetScissor(const Rect2D& s) { cb_->SetScissor(s); }


void CommandList::SetPipeline(IPipeline* p) {
    pipeline_ = static_cast<Pipeline*>(p);
    cb_->BindPipeline(pipeline_->l1);
}

void CommandList::Commit(IBinding* binding) {
    auto* b = static_cast<Binding*>(binding);
    b->Prepare();
    for (size_t i = 0; i < b->written.size(); ++i) {
        const Written& w = b->signature.statics[i].valid ? b->signature.statics[i] : b->written[i];
        if (w.view) Require(&w.view->texture, L1::Layout::ShaderRead);
        if (w.buffer) Require(w.buffer, L1::Access::Uniform);
    }
    for (size_t s = 0; s < b->sets.size(); ++s) cb_->BindDescriptorSet(b->signature.layout, uint32_t(s), b->sets[s]);
    b->committed = true;
}

void CommandList::SetVertexBuffers(uint32_t first, std::span<IBuffer* const> buffers, std::span<const uint64_t> offsets) {
    std::vector<L1::Buffer*> l1(buffers.size());
    for (size_t i = 0; i < buffers.size(); ++i) {
        auto* b = static_cast<Buffer*>(buffers[i]);
        if (b) Require(b, L1::Access::VertexOrIndex);
        l1[i] = b ? b->l1 : nullptr;
    }
    cb_->BindVertexBuffers(first, l1, offsets);
}

void CommandList::SetIndexBuffer(IBuffer* buffer, IndexType type, uint64_t offset) {
    auto* b = static_cast<Buffer*>(buffer);
    Require(b, L1::Access::VertexOrIndex);
    cb_->BindIndexBuffer(b->l1, offset, type);
}

void CommandList::SetConstants(const void* data, uint32_t size) {
    if (pipeline_) cb_->PushConstants(pipeline_->signature->layout, data, size);
}

void CommandList::Draw(const DrawArgs& a) { cb_->Draw(a.vertexCount, a.instanceCount, a.firstVertex, a.firstInstance); }

void CommandList::DrawIndexed(const DrawIndexedArgs& a) {
    cb_->DrawIndexed(a.indexCount, a.instanceCount, a.firstIndex, a.baseVertex, a.firstInstance);
}


void CommandList::CopyBuffer(IBuffer* dst, uint64_t dstOffset, IBuffer* src, uint64_t srcOffset, uint64_t size) {
    auto* d = static_cast<Buffer*>(dst);
    auto* s = static_cast<Buffer*>(src);
    Require(s, L1::Access::CopySrc);
    Require(d, L1::Access::CopyDst);
    cb_->CopyBuffer(d->l1, dstOffset, s->l1, srcOffset, size);
}

void CommandList::CopyBufferToTexture(ITexture* dst, const TextureRegion& r, IBuffer* src, uint64_t srcOffset, uint32_t rowPitch) {
    auto* t = static_cast<Texture*>(dst);
    auto* b = static_cast<Buffer*>(src);
    Require(b, L1::Access::CopySrc);
    Require(t, L1::Layout::CopyDst);
    cb_->CopyBufferToTexture(t->l1, r, b->l1, srcOffset, rowPitch);
}

void CommandList::CopyTextureToBuffer(Buffer& dst, uint64_t dstOffset, uint32_t rowPitch, Texture& src, const TextureRegion& r) {
    Require(&src, L1::Layout::CopySrc);
    Require(&dst, L1::Access::CopyDst);
    cb_->CopyTextureToBuffer(dst.l1, dstOffset, rowPitch, src.l1, r);
}

void CommandList::CopyTexture(ITexture* dst, const TextureRegion& d, ITexture* src, const TextureRegion& s) {
    Require(static_cast<Texture*>(src), L1::Layout::CopySrc);
    Require(static_cast<Texture*>(dst), L1::Layout::CopyDst);
    cb_->CopyTexture(static_cast<Texture*>(dst)->l1, d, static_cast<Texture*>(src)->l1, s);
}

void CommandList::Blit(ITexture* dst, const TextureRegion& d, ITexture* src, const TextureRegion& s, Filter f) {
    Require(static_cast<Texture*>(src), L1::Layout::CopySrc);
    Require(static_cast<Texture*>(dst), L1::Layout::CopyDst);
    cb_->Blit(static_cast<Texture*>(dst)->l1, d, static_cast<Texture*>(src)->l1, s, f);
}

void CommandList::GenerateMips(ITexture* texture) {
    auto* t = static_cast<Texture*>(texture);
    const uint32_t mips = t->desc.mipLevels;
    Require(t, L1::Layout::CopySrc);
    for (uint32_t m = 1; m < mips; ++m) {
        L1::TextureBarrier toDst{t->l1, L1::Layout::CopySrc, L1::Layout::CopyDst, m, 1};
        cb_->Barrier({&toDst, 1}, {});
        TextureRegion src{m - 1, 0, 0, 0, std::max(1u, t->desc.width >> (m - 1)), std::max(1u, t->desc.height >> (m - 1))};
        TextureRegion dst{m, 0, 0, 0, std::max(1u, t->desc.width >> m), std::max(1u, t->desc.height >> m)};
        cb_->Blit(t->l1, dst, t->l1, src, Filter::Linear);
        L1::TextureBarrier toSrc{t->l1, L1::Layout::CopyDst, L1::Layout::CopySrc, m, 1};
        cb_->Barrier({&toSrc, 1}, {});
    }
    Require(t, L1::Layout::ShaderRead);
}


void CommandList::ExecuteLists(std::span<ICommandList* const> lists) {
    for (ICommandList* l : lists) {
        auto* r = static_cast<CommandList*>(l);
        r->Close();
        std::vector<L1::TextureBarrier> tb;
        for (auto& [t, use] : r->textures) {
            auto it = textures.find(t);
            if (it == textures.end()) {
                textures.emplace(t, use);
            } else {
                if (it->second.current != use.first) tb.push_back({t->l1, it->second.current, use.first});
                it->second.current = use.current;
            }
        }
        std::vector<L1::BufferBarrier> bb;
        for (auto& [b, use] : r->buffers) {
            auto it = buffers.find(b);
            if (it == buffers.end()) {
                buffers.emplace(b, use);
            } else {
                if (it->second.current != use.first) bb.push_back({b->l1, it->second.current, use.first});
                it->second.current = use.current;
            }
        }
        if (!tb.empty() || !bb.empty()) cb_->Barrier(tb, bb);
        cb_->End();
        commandBuffers.insert(commandBuffers.end(), r->commandBuffers.begin(), r->commandBuffers.end());
        cb_ = device_.NewCommandBuffer();
        cb_->Begin();
        commandBuffers.push_back(cb_);
        if (pipeline_) cb_->BindPipeline(pipeline_->l1);
        delete r;
    }
}


void CommandList::BeginQuery(IQuery* q) { cb_->BeginQuery(static_cast<Query*>(q)->pool, 0); }
void CommandList::EndQuery(IQuery* q) { cb_->EndQuery(static_cast<Query*>(q)->pool, 0); }
void CommandList::WriteTimestamp(IQuery* q) { cb_->WriteTimestamp(static_cast<Query*>(q)->pool, 0); }

}
