#include "Debug.h"
#include "Device.h"

#include <cstring>

namespace ERHI::GL {

using namespace detail;

static GLint FlipY(int32_t y, uint32_t height, uint32_t target) {
    return static_cast<GLint>(target) - y - static_cast<GLint>(height);
}

void CommandList::BeginRenderPass(IRenderPass* pass, IFramebuffer* fb, std::span<const ClearValue> clears) {
    auto* p = static_cast<RenderPass*>(pass);
    auto* f = static_cast<Framebuffer*>(fb);
    target_ = f->extent;
    pass_ = pass;
    framebuffer_ = f;
    flipped_ = f->fbo != 0;
    if (pipeline_) ApplyFlip();

    glBindFramebuffer(GL_FRAMEBUFFER, f->fbo);
    glBindVertexArray(device_.DrawVao());
    layoutDirty_ = true;
    glViewport(0, 0, static_cast<GLsizei>(target_.width), static_cast<GLsizei>(target_.height));
    glDisable(GL_SCISSOR_TEST);

    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_TRUE);
    glStencilMask(0xFF);

    const auto& colors = p->desc.colors;
    for (size_t i = 0; i < colors.size(); ++i) {
        if (colors[i].load != LoadOp::Clear) continue;
        const Color c = i < clears.size() ? clears[i].color : Color{};
        const GLfloat v[4] = {c.r, c.g, c.b, c.a};
        glClearBufferfv(GL_COLOR, static_cast<GLint>(i), v);
    }
    const AttachmentDesc& ds = p->desc.depthStencil;
    if (ds.format != Format::Unknown && ds.load == LoadOp::Clear) {
        const ClearValue c = colors.size() < clears.size() ? clears[colors.size()] : ClearValue{};
        if (GetFormatInfo(ds.format).stencil) {
            glClearBufferfi(GL_DEPTH_STENCIL, 0, c.depth, c.stencil);
        } else {
            glClearBufferfv(GL_DEPTH, 0, &c.depth);
        }
    }
}

void CommandList::EndRenderPass() {
    Framebuffer* f = framebuffer_;
    const auto& colors = static_cast<RenderPass*>(pass_)->desc.colors;
    if (f && f->resolveFbo) {
        const auto w = static_cast<GLint>(f->extent.width), h = static_cast<GLint>(f->extent.height);
        for (size_t j = 0; j < f->resolves.size(); ++j) {
            glBindFramebuffer(GL_READ_FRAMEBUFFER, f->fbo);
            glReadBuffer(GL_COLOR_ATTACHMENT0 + f->resolveFrom[j]);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, f->resolveFbo);
            GLenum draw[8] = {GL_NONE, GL_NONE, GL_NONE, GL_NONE, GL_NONE, GL_NONE, GL_NONE, GL_NONE};
            draw[j] = GL_COLOR_ATTACHMENT0 + static_cast<GLenum>(j);
            glDrawBuffers(static_cast<GLsizei>(j + 1), draw);
            glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, f->fbo);
    }
#if ERHI_GLES
    if (f && f->fbo) {
        GLenum discard[9];
        GLsizei n = 0;
        for (size_t i = 0; i < colors.size(); ++i) {
            if (colors[i].store == StoreOp::DontCare || f->colors[i]->texture.desc.transient) {
                discard[n++] = GL_COLOR_ATTACHMENT0 + static_cast<GLenum>(i);
            }
        }
        const AttachmentDesc& ds = static_cast<RenderPass*>(pass_)->desc.depthStencil;
        if (f->depth && (ds.store == StoreOp::DontCare || f->depth->texture.desc.transient)) {
            discard[n++] = GetFormatInfo(ds.format).stencil ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT;
        }
        if (n) glInvalidateFramebuffer(GL_FRAMEBUFFER, n, discard);
    }
#else
    (void)colors;
#endif
}

void CommandList::ApplyFlip() {
    if (pipeline_->flipYLocation >= 0) glUniform1f(pipeline_->flipYLocation, flipped_ ? -1.0f : 1.0f);
    const bool ccw = (pipeline_->raster.front == FrontFace::CounterClockwise) != flipped_;
    glFrontFace(ccw ? GL_CCW : GL_CW);
}

void CommandList::ExecuteLists(std::span<ICommandList* const> lists) {
    for (ICommandList* l : lists) {
        static_cast<RecordingList*>(l)->stream.Replay(*this);
        delete l;
    }
}

void CommandList::SetViewport(const Viewport& v) {
    const GLint y = flipped_ ? static_cast<GLint>(v.y)
                             : FlipY(static_cast<int32_t>(v.y), static_cast<uint32_t>(v.height), target_.height);
    glViewport(static_cast<GLint>(v.x), y,
               static_cast<GLsizei>(v.width), static_cast<GLsizei>(v.height));
#if ERHI_GLES
    glDepthRangef(v.minDepth, v.maxDepth);
#else
    glDepthRange(v.minDepth, v.maxDepth);
#endif
}

void CommandList::SetScissor(const Rect2D& s) {
    glEnable(GL_SCISSOR_TEST);
    const GLint y = flipped_ ? s.offset.y : FlipY(s.offset.y, s.extent.height, target_.height);
    glScissor(s.offset.x, y, static_cast<GLsizei>(s.extent.width),
              static_cast<GLsizei>(s.extent.height));
}

void CommandList::BeginRegion(const char* name) { Debug::PushGroup(device_.GetCaps(), name); }
void CommandList::EndRegion() { Debug::PopGroup(device_.GetCaps()); }

}


namespace ERHI::GL {

namespace {

GLenum Compare(CompareOp c) {
    switch (c) {
    case CompareOp::Never: return GL_NEVER;
    case CompareOp::Less: return GL_LESS;
    case CompareOp::Equal: return GL_EQUAL;
    case CompareOp::LessEqual: return GL_LEQUAL;
    case CompareOp::Greater: return GL_GREATER;
    case CompareOp::NotEqual: return GL_NOTEQUAL;
    case CompareOp::GreaterEqual: return GL_GEQUAL;
    case CompareOp::Always: return GL_ALWAYS;
    }
    return GL_LESS;
}

GLenum Factor(BlendFactor f) {
    switch (f) {
    case BlendFactor::Zero: return GL_ZERO;
    case BlendFactor::One: return GL_ONE;
    case BlendFactor::SrcColor: return GL_SRC_COLOR;
    case BlendFactor::OneMinusSrcColor: return GL_ONE_MINUS_SRC_COLOR;
    case BlendFactor::DstColor: return GL_DST_COLOR;
    case BlendFactor::OneMinusDstColor: return GL_ONE_MINUS_DST_COLOR;
    case BlendFactor::SrcAlpha: return GL_SRC_ALPHA;
    case BlendFactor::OneMinusSrcAlpha: return GL_ONE_MINUS_SRC_ALPHA;
    case BlendFactor::DstAlpha: return GL_DST_ALPHA;
    case BlendFactor::OneMinusDstAlpha: return GL_ONE_MINUS_DST_ALPHA;
    }
    return GL_ONE;
}

GLenum Op(BlendOp o) {
    switch (o) {
    case BlendOp::Add: return GL_FUNC_ADD;
    case BlendOp::Subtract: return GL_FUNC_SUBTRACT;
    case BlendOp::ReverseSubtract: return GL_FUNC_REVERSE_SUBTRACT;
    case BlendOp::Min: return GL_MIN;
    case BlendOp::Max: return GL_MAX;
    }
    return GL_FUNC_ADD;
}

struct AttribFormat {
    GLint components;
    GLenum type;
    GLboolean normalized;
    bool integer;
};

AttribFormat Attrib(Format f) {
    switch (f) {
    case Format::R32Float: return {1, GL_FLOAT, GL_FALSE, false};
    case Format::RG32Float: return {2, GL_FLOAT, GL_FALSE, false};
    case Format::RGB32Float: return {3, GL_FLOAT, GL_FALSE, false};
    case Format::RGBA32Float: return {4, GL_FLOAT, GL_FALSE, false};
    case Format::RG16Float: return {2, GL_HALF_FLOAT, GL_FALSE, false};
    case Format::RGBA16Float: return {4, GL_HALF_FLOAT, GL_FALSE, false};
    case Format::RGBA8Unorm: return {4, GL_UNSIGNED_BYTE, GL_TRUE, false};
    case Format::RG8Unorm: return {2, GL_UNSIGNED_BYTE, GL_TRUE, false};
    case Format::R8Unorm: return {1, GL_UNSIGNED_BYTE, GL_TRUE, false};
    case Format::RGBA8Uint: return {4, GL_UNSIGNED_BYTE, GL_FALSE, true};
    case Format::R32Uint: return {1, GL_UNSIGNED_INT, GL_FALSE, true};
    case Format::RG32Uint: return {2, GL_UNSIGNED_INT, GL_FALSE, true};
    case Format::RGBA32Uint: return {4, GL_UNSIGNED_INT, GL_FALSE, true};
    default: return {4, GL_FLOAT, GL_FALSE, false};
    }
}

}

void CommandList::SetPipeline(IPipeline* pipeline) {
    auto* p = static_cast<Pipeline*>(pipeline);
    pipeline_ = p;
    layoutDirty_ = true;
    glUseProgram(p->program);

    if (p->raster.cull == CullMode::None) {
        glDisable(GL_CULL_FACE);
    } else {
        glEnable(GL_CULL_FACE);
        glCullFace(p->raster.cull == CullMode::Back ? GL_BACK : GL_FRONT);
    }
    ApplyFlip();

    if (p->depth.test) {
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(Compare(p->depth.compare));
    } else {
        glDisable(GL_DEPTH_TEST);
    }
    glDepthMask(p->depth.write ? GL_TRUE : GL_FALSE);

    const BlendState& b = p->blend;
    if (b.enable) {
        glEnable(GL_BLEND);
        glBlendFuncSeparate(Factor(b.srcColor), Factor(b.dstColor), Factor(b.srcAlpha), Factor(b.dstAlpha));
        glBlendEquationSeparate(Op(b.colorOp), Op(b.alphaOp));
    } else {
        glDisable(GL_BLEND);
    }
    glColorMask((b.writeMask & 1) != 0, (b.writeMask & 2) != 0, (b.writeMask & 4) != 0, (b.writeMask & 8) != 0);

    Signature& sig = *p->signature;
    for (size_t i = 0; i < sig.statics.size(); ++i) {
        const BoundBuffer& s = sig.statics[i];
        if (s.id && sig.bindingPoint[i] >= 0) {
            glBindBufferRange(GL_UNIFORM_BUFFER, static_cast<GLuint>(sig.bindingPoint[i]), s.id, s.offset, s.size);
        }
    }
    BindTextureUnits(sig, nullptr);
    if (constantsSize_ > 0) constantsDirty_ = true;
}

void CommandList::Commit(IBinding* binding) {
    auto* b = static_cast<Binding*>(binding);
    for (size_t i = 0; i < b->buffers.size(); ++i) {
        const BoundBuffer& s = b->buffers[i];
        if (s.id && b->signature.bindingPoint[i] >= 0) {
            glBindBufferRange(GL_UNIFORM_BUFFER, static_cast<GLuint>(b->signature.bindingPoint[i]), s.id, s.offset,
                              s.size);
        }
    }
    BindTextureUnits(b->signature, b);
}

void CommandList::SetVertexBuffers(uint32_t first, std::span<IBuffer* const> buffers, std::span<const uint64_t> offsets) {
    for (size_t i = 0; i < buffers.size(); ++i) {
        vertexBuffers_[first + i] = {buffers[i] ? static_cast<Buffer*>(buffers[i])->id : 0,
                                     static_cast<GLintptr>(offsets[i]), 0};
    }
    layoutDirty_ = true;
}

void CommandList::SetIndexBuffer(IBuffer* buffer, IndexType type, uint64_t offset) {
    indexBuffer_ = static_cast<Buffer*>(buffer)->id;
    indexType_ = type;
    indexOffset_ = offset;
    glBindVertexArray(device_.DrawVao());
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indexBuffer_);
}

void CommandList::SetConstants(const void* data, uint32_t size) {
    std::memcpy(constants_, data, size);
    constantsSize_ = size;
    constantsDirty_ = true;
}

void CommandList::FlushConstants() {
    if (!constantsDirty_ || !pipeline_ || pipeline_->signature->constantsPoint < 0) return;
    device_.PushConstants(pipeline_->signature->constantsPoint, constants_, constantsSize_);
    constantsDirty_ = false;
}

void CommandList::ApplyVertexLayout(int32_t baseVertex, uint32_t firstInstance) {
    if (!layoutDirty_ && baseVertex == appliedBaseVertex_ && firstInstance == appliedFirstInstance_) return;
    glBindVertexArray(device_.DrawVao());
    uint32_t used = 0;
    for (const VertexAttribute& a : pipeline_->attributes) {
        const VertexBufferLayout& layout = pipeline_->buffers[a.buffer];
        const BoundBuffer& vb = vertexBuffers_[a.buffer];
        const int64_t skip = layout.perInstance ? int64_t(firstInstance) : int64_t(baseVertex);
        const auto offset = static_cast<intptr_t>(vb.offset + a.offset + skip * layout.stride);
        const AttribFormat f = Attrib(a.format);
        glBindBuffer(GL_ARRAY_BUFFER, vb.id);
        glEnableVertexAttribArray(a.location);
        if (f.integer) {
            glVertexAttribIPointer(a.location, f.components, f.type, static_cast<GLsizei>(layout.stride),
                                   reinterpret_cast<const void*>(offset));
        } else {
            glVertexAttribPointer(a.location, f.components, f.type, f.normalized, static_cast<GLsizei>(layout.stride),
                                  reinterpret_cast<const void*>(offset));
        }
        glVertexAttribDivisor(a.location, layout.perInstance ? 1 : 0);
        used |= 1u << a.location;
    }
    const uint32_t stale = device_.enabledAttributes & ~used;
    for (uint32_t loc = 0; loc < 32; ++loc) {
        if (stale & (1u << loc)) glDisableVertexAttribArray(loc);
    }
    device_.enabledAttributes = used;
    layoutDirty_ = false;
    appliedBaseVertex_ = baseVertex;
    appliedFirstInstance_ = firstInstance;
}

void CommandList::Draw(const DrawArgs& a) {
    FlushConstants();
    ApplyVertexLayout(0, a.firstInstance);
    glDrawArraysInstanced(pipeline_->topology, static_cast<GLint>(a.firstVertex), static_cast<GLsizei>(a.vertexCount),
                          static_cast<GLsizei>(a.instanceCount));
}

void CommandList::DrawIndexed(const DrawIndexedArgs& a) {
    FlushConstants();
    const GLenum type = indexType_ == IndexType::UInt16 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT;
    const uint64_t size = indexType_ == IndexType::UInt16 ? 2 : 4;
    const auto* first = reinterpret_cast<const void*>(static_cast<uintptr_t>(indexOffset_ + a.firstIndex * size));
#if ERHI_GLES
    ApplyVertexLayout(a.baseVertex, a.firstInstance);
    glDrawElementsInstanced(pipeline_->topology, static_cast<GLsizei>(a.indexCount), type, first,
                            static_cast<GLsizei>(a.instanceCount));
#else
    ApplyVertexLayout(0, a.firstInstance);
    glDrawElementsInstancedBaseVertex(pipeline_->topology, static_cast<GLsizei>(a.indexCount), type,
                                      const_cast<void*>(first), static_cast<GLsizei>(a.instanceCount), a.baseVertex);
#endif
}

}
