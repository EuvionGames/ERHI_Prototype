
#include "Debug.h"
#include "Device.h"

#include <algorithm>
#include <string>
#include <vector>

#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#endif
#ifndef GL_CLAMP_TO_BORDER
#define GL_CLAMP_TO_BORDER 0x812D
#define GL_TEXTURE_BORDER_COLOR 0x1004
#endif
#ifndef GL_BGRA
#define GL_BGRA 0x80E1
#endif

namespace ERHI::GL {

using namespace detail;


GLFormat ToGLFormat(Format f, Flavor flavor) {
    const bool desktop = flavor == Flavor::Desktop;
    switch (f) {
    case Format::R8Unorm: return {GL_R8, GL_RED, GL_UNSIGNED_BYTE, false};
    case Format::RG8Unorm: return {GL_RG8, GL_RG, GL_UNSIGNED_BYTE, false};
    case Format::RGBA8Unorm: return {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, false};
    case Format::RGBA8UnormSrgb: return {GL_SRGB8_ALPHA8, GL_RGBA, GL_UNSIGNED_BYTE, false};
    case Format::BGRA8Unorm: return desktop ? GLFormat{GL_RGBA8, GL_BGRA, GL_UNSIGNED_BYTE, false} : GLFormat{};
    case Format::BGRA8UnormSrgb: return desktop ? GLFormat{GL_SRGB8_ALPHA8, GL_BGRA, GL_UNSIGNED_BYTE, false} : GLFormat{};
    case Format::R8Uint: return {GL_R8UI, GL_RED_INTEGER, GL_UNSIGNED_BYTE, false};
    case Format::RGBA8Uint: return {GL_RGBA8UI, GL_RGBA_INTEGER, GL_UNSIGNED_BYTE, false};
    case Format::R16Float: return {GL_R16F, GL_RED, GL_HALF_FLOAT, false};
    case Format::RG16Float: return {GL_RG16F, GL_RG, GL_HALF_FLOAT, false};
    case Format::RGBA16Float: return {GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, false};
    case Format::R16Uint: return {GL_R16UI, GL_RED_INTEGER, GL_UNSIGNED_SHORT, false};
    case Format::RG16Uint: return {GL_RG16UI, GL_RG_INTEGER, GL_UNSIGNED_SHORT, false};
    case Format::R32Float: return {GL_R32F, GL_RED, GL_FLOAT, false};
    case Format::RG32Float: return {GL_RG32F, GL_RG, GL_FLOAT, false};
    case Format::RGB32Float: return {GL_RGB32F, GL_RGB, GL_FLOAT, false};
    case Format::RGBA32Float: return {GL_RGBA32F, GL_RGBA, GL_FLOAT, false};
    case Format::R32Uint: return {GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT, false};
    case Format::RG32Uint: return {GL_RG32UI, GL_RG_INTEGER, GL_UNSIGNED_INT, false};
    case Format::RGBA32Uint: return {GL_RGBA32UI, GL_RGBA_INTEGER, GL_UNSIGNED_INT, false};
    case Format::RGB10A2Unorm: return {GL_RGB10_A2, GL_RGBA, GL_UNSIGNED_INT_2_10_10_10_REV, false};
    case Format::RG11B10Float: return {GL_R11F_G11F_B10F, GL_RGB, GL_UNSIGNED_INT_10F_11F_11F_REV, false};
    case Format::D16Unorm: return {GL_DEPTH_COMPONENT16, GL_DEPTH_COMPONENT, GL_UNSIGNED_SHORT, false};
    case Format::D24UnormS8Uint: return {GL_DEPTH24_STENCIL8, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, false};
    case Format::D32Float: return {GL_DEPTH_COMPONENT32F, GL_DEPTH_COMPONENT, GL_FLOAT, false};
    case Format::D32FloatS8Uint:
        return {GL_DEPTH32F_STENCIL8, GL_DEPTH_STENCIL, GL_FLOAT_32_UNSIGNED_INT_24_8_REV, false};
    case Format::BC1RGBAUnorm: return {0x83F1, 0, 0, true};
    case Format::BC1RGBAUnormSrgb: return {0x8C4D, 0, 0, true};
    case Format::BC3RGBAUnorm: return {0x83F3, 0, 0, true};
    case Format::BC3RGBAUnormSrgb: return {0x8C4F, 0, 0, true};
    case Format::BC4RUnorm: return {0x8DBB, 0, 0, true};
    case Format::BC5RGUnorm: return {0x8DBD, 0, 0, true};
    case Format::BC7RGBAUnorm: return {0x8E8C, 0, 0, true};
    case Format::BC7RGBAUnormSrgb: return {0x8E8D, 0, 0, true};
    case Format::ETC2RGB8Unorm: return {0x9274, 0, 0, true};
    case Format::ETC2RGB8UnormSrgb: return {0x9275, 0, 0, true};
    case Format::ETC2RGBA8Unorm: return {0x9278, 0, 0, true};
    case Format::ETC2RGBA8UnormSrgb: return {0x9279, 0, 0, true};
    case Format::ASTC4x4Unorm: return {0x93B0, 0, 0, true};
    case Format::ASTC4x4UnormSrgb: return {0x93D0, 0, 0, true};
    default: return {};
    }
}

namespace {

GLenum TargetOf(const TextureDesc& d) {
    switch (d.type) {
    case TextureType::Tex2D: return GL_TEXTURE_2D;
    case TextureType::Tex2DArray: return GL_TEXTURE_2D_ARRAY;
    case TextureType::Cube: return GL_TEXTURE_CUBE_MAP;
    case TextureType::Tex3D: return GL_TEXTURE_3D;
    }
    return GL_TEXTURE_2D;
}

[[maybe_unused]] uint32_t Mip(uint32_t size, uint32_t mip) { return std::max(1u, size >> mip); }

uint32_t CompressedSize(Format f, uint32_t w, uint32_t h) {
    const FormatInfo i = GetFormatInfo(f);
    return ((w + i.blockWidth - 1) / i.blockWidth) * ((h + i.blockHeight - 1) / i.blockHeight) * i.bytesPerBlock;
}

GLenum Wrap(AddressMode m) {
    switch (m) {
    case AddressMode::Repeat: return GL_REPEAT;
    case AddressMode::MirrorRepeat: return GL_MIRRORED_REPEAT;
    case AddressMode::ClampToEdge: return GL_CLAMP_TO_EDGE;
    case AddressMode::ClampToBorder: return GL_CLAMP_TO_BORDER;
    }
    return GL_REPEAT;
}

GLenum CompareFunc(CompareOp c) {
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
    return GL_LEQUAL;
}

}


Texture::Texture(Device& d, const TextureDesc& td, GLFormat f) : device(d), desc(td), format(f), target(TargetOf(td)) {
    renderbuffer = desc.samples > 1 || desc.transient;
    if (renderbuffer) target = GL_RENDERBUFFER;
    TextureViewDesc vd;
    vd.type = desc.type;
    vd.format = desc.format;
    vd.mipCount = desc.mipLevels;
    vd.layerCount = desc.type == TextureType::Tex3D ? 1 : desc.depthOrLayers;
    defaultView = std::make_unique<TextureView>(*this, vd);
    appliedMax = desc.mipLevels - 1;
}

void Texture::Realize() {
    if (renderbuffer) {
        glGenRenderbuffers(1, &id);
        glBindRenderbuffer(GL_RENDERBUFFER, id);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, desc.samples > 1 ? static_cast<GLsizei>(desc.samples) : 0,
                                         format.internal, static_cast<GLsizei>(desc.width),
                                         static_cast<GLsizei>(desc.height));
        Debug::Label(device.GetCaps(), GL_RENDERBUFFER, id, desc.name.c_str());
        return;
    }
    glGenTextures(1, &id);
    glBindTexture(target, id);
    const GLsizei levels = static_cast<GLsizei>(desc.mipLevels);
    const auto depth = static_cast<GLsizei>(desc.depthOrLayers);

#if ERHI_GLES
    const auto w = static_cast<GLsizei>(desc.width), h = static_cast<GLsizei>(desc.height);
    if (target == GL_TEXTURE_2D_ARRAY || target == GL_TEXTURE_3D) {
        glTexStorage3D(target, levels, format.internal, w, h, depth);
    } else {
        glTexStorage2D(target, levels, format.internal, w, h);
    }
#else
    {
        const int faces = target == GL_TEXTURE_CUBE_MAP ? 6 : 1;
        std::vector<unsigned char> zeros;
        for (GLsizei m = 0; m < levels; ++m) {
            const auto mw = static_cast<GLsizei>(Mip(desc.width, m)), mh = static_cast<GLsizei>(Mip(desc.height, m));
            const GLsizei md = target == GL_TEXTURE_3D ? static_cast<GLsizei>(Mip(desc.depthOrLayers, m)) : depth;
            for (int face = 0; face < faces; ++face) {
                const GLenum t = target == GL_TEXTURE_CUBE_MAP ? GL_TEXTURE_CUBE_MAP_POSITIVE_X + face : target;
                if (format.compressed) {
                    const uint32_t layerBytes = CompressedSize(desc.format, mw, mh);
                    const uint32_t bytes = layerBytes * (target == GL_TEXTURE_2D_ARRAY || target == GL_TEXTURE_3D ? md : 1);
                    zeros.assign(bytes, 0);
                    if (target == GL_TEXTURE_2D_ARRAY || target == GL_TEXTURE_3D) {
                        glCompressedTexImage3D(t, m, format.internal, mw, mh, md, 0, static_cast<GLsizei>(bytes), zeros.data());
                    } else {
                        glCompressedTexImage2D(t, m, format.internal, mw, mh, 0, static_cast<GLsizei>(bytes), zeros.data());
                    }
                } else if (target == GL_TEXTURE_2D_ARRAY || target == GL_TEXTURE_3D) {
                    glTexImage3D(t, m, static_cast<GLint>(format.internal), mw, mh, md, 0, format.format, format.type, nullptr);
                } else {
                    glTexImage2D(t, m, static_cast<GLint>(format.internal), mw, mh, 0, format.format, format.type, nullptr);
                }
            }
        }
    }
#endif
    glTexParameteri(target, GL_TEXTURE_BASE_LEVEL, 0);
    glTexParameteri(target, GL_TEXTURE_MAX_LEVEL, levels - 1);
    Debug::Label(device.GetCaps(), GL_TEXTURE, id, desc.name.c_str());
}

Texture::~Texture() {
    if (renderbuffer) {
        glDeleteRenderbuffers(1, &id);
        return;
    }
    glDeleteTextures(1, &id);
}

Extent2D TextureView::Extent() const {
    return {Mip(texture.desc.width, desc.baseMip), Mip(texture.desc.height, desc.baseMip)};
}
uint32_t TextureView::Samples() const { return texture.desc.samples; }
uint32_t TextureView::Bind() const { return texture.desc.bind; }

ITextureView* Texture::DefaultView() { return defaultView.get(); }

void Texture::ApplyMipRange(uint32_t base, uint32_t count) {
    if (base == appliedBase && base + count - 1 == appliedMax) return;
    glTexParameteri(target, GL_TEXTURE_BASE_LEVEL, static_cast<GLint>(base));
    glTexParameteri(target, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(base + count - 1));
    appliedBase = base;
    appliedMax = base + count - 1;
}

std::unique_ptr<ITexture> Device::CreateTexture(const TextureDesc& desc) {
    const GLFormat f = ToGLFormat(desc.format, GetCaps().flavor);
    if (!f.internal) {
        reporter_->Error(std::string("GL: ") + ToString(desc.format) + " doesn't exist on this GL flavour");
        return nullptr;
    }
    auto t = std::make_unique<Texture>(*this, desc, f);
    if (OnGLThread()) {
        RunJobs();
        t->Realize();
    } else {
        Enqueue([raw = t.get()] { raw->Realize(); });
    }
    return t;
}

void Device::WriteTexture(ITexture* texture, const TextureRegion& r, const void* data, uint32_t rowPitch) {
    auto* t = static_cast<Texture*>(texture);
    if (!OnGLThread()) {
        const FormatInfo fi = GetFormatInfo(t->desc.format);
        const uint32_t rows = fi.compressed ? (r.height + fi.blockHeight - 1) / fi.blockHeight : r.height;
        const uint32_t pitch = rowPitch ? rowPitch
                                        : (fi.compressed ? (r.width + fi.blockWidth - 1) / fi.blockWidth : r.width) *
                                              fi.bytesPerBlock;
        const auto* bytes = static_cast<const unsigned char*>(data);
        Enqueue([this, texture, r, rowPitch, copy = std::vector<unsigned char>(bytes, bytes + size_t(pitch) * rows)] {
            WriteTexture(texture, r, copy.data(), rowPitch);
        });
        return;
    }
    RunJobs();
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    UploadRegion(*t, r, data, rowPitch);
    if (t->desc.autoMips && r.mip == 0 && t->desc.mipLevels > 1) glGenerateMipmap(t->target);
}

void Device::UploadRegion(Texture& t, const TextureRegion& r, const void* data, uint32_t rowPitch) {
    glBindTexture(t.target, t.id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    const FormatInfo fi = GetFormatInfo(t.desc.format);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, (rowPitch && !fi.compressed) ? static_cast<GLint>(rowPitch / fi.bytesPerBlock) : 0);
    const auto x = static_cast<GLint>(r.x), y = static_cast<GLint>(r.y);
    const auto w = static_cast<GLsizei>(r.width), h = static_cast<GLsizei>(r.height);
    const auto m = static_cast<GLint>(r.mip);
    const bool layered = t.target == GL_TEXTURE_2D_ARRAY || t.target == GL_TEXTURE_3D;
    const GLenum target2d = t.target == GL_TEXTURE_CUBE_MAP ? GL_TEXTURE_CUBE_MAP_POSITIVE_X + r.layer : t.target;
    if (t.format.compressed) {
        const auto bytes = static_cast<GLsizei>(CompressedSize(t.desc.format, r.width, r.height));
        if (layered) {
            glCompressedTexSubImage3D(t.target, m, x, y, static_cast<GLint>(r.layer), w, h, 1, t.format.internal, bytes, data);
        } else {
            glCompressedTexSubImage2D(target2d, m, x, y, w, h, t.format.internal, bytes, data);
        }
    } else if (layered) {
        glTexSubImage3D(t.target, m, x, y, static_cast<GLint>(r.layer), w, h, 1, t.format.format, t.format.type, data);
    } else {
        glTexSubImage2D(target2d, m, x, y, w, h, t.format.format, t.format.type, data);
    }
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
}

std::unique_ptr<ITextureView> Device::CreateView(ITexture* texture, const TextureViewDesc& desc) {
    auto* t = static_cast<Texture*>(texture);
    if (desc.format != t->desc.format) {
        reporter_->Error("GL: a view in another format needs texture views (GL 4.3), Missing here");
        return nullptr;
    }
    return std::make_unique<TextureView>(*t, desc);
}


Sampler::~Sampler() { glDeleteSamplers(1, &id); }

std::unique_ptr<ISampler> Device::CreateSampler(const SamplerDesc& d) {
    auto s = std::make_unique<Sampler>(d);
    if (OnGLThread()) {
        s->Realize(GetCaps());
    } else {
        Enqueue([this, raw = s.get()] { raw->Realize(GetCaps()); });
    }
    return s;
}

void Sampler::Realize(const Caps&) {
    const SamplerDesc& d = desc;
    glGenSamplers(1, &id);
    GLenum min = d.minFilter == Filter::Linear ? GL_LINEAR : GL_NEAREST;
    if (d.mipFilter == Filter::Linear) {
        min = d.minFilter == Filter::Linear ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_LINEAR;
    } else {
        min = d.minFilter == Filter::Linear ? GL_LINEAR_MIPMAP_NEAREST : GL_NEAREST_MIPMAP_NEAREST;
    }
    glSamplerParameteri(id, GL_TEXTURE_MIN_FILTER, static_cast<GLint>(min));
    glSamplerParameteri(id, GL_TEXTURE_MAG_FILTER, d.magFilter == Filter::Linear ? GL_LINEAR : GL_NEAREST);
    glSamplerParameteri(id, GL_TEXTURE_WRAP_S, static_cast<GLint>(Wrap(d.u)));
    glSamplerParameteri(id, GL_TEXTURE_WRAP_T, static_cast<GLint>(Wrap(d.v)));
    glSamplerParameteri(id, GL_TEXTURE_WRAP_R, static_cast<GLint>(Wrap(d.w)));
    glSamplerParameterf(id, GL_TEXTURE_MIN_LOD, d.minLod);
    glSamplerParameterf(id, GL_TEXTURE_MAX_LOD, d.maxLod);
    if (d.maxAnisotropy > 1.0f) glSamplerParameterf(id, GL_TEXTURE_MAX_ANISOTROPY_EXT, d.maxAnisotropy);
    if (d.compare) {
        glSamplerParameteri(id, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        glSamplerParameteri(id, GL_TEXTURE_COMPARE_FUNC, static_cast<GLint>(CompareFunc(d.compareOp)));
    }
#if !ERHI_GLES
    const GLfloat border[4] = {d.border.r, d.border.g, d.border.b, d.border.a};
    glSamplerParameterfv(id, GL_TEXTURE_BORDER_COLOR, border);
#endif
}


void Binding::SetView(uint32_t slot, ITextureView* view) { views[slot] = static_cast<TextureView*>(view); }
void Binding::SetSampler(uint32_t slot, ISampler* sampler) { samplers[slot] = static_cast<Sampler*>(sampler); }
void Signature::SetStaticView(uint32_t slot, ITextureView* view) { staticViews[slot] = static_cast<TextureView*>(view); }
void Signature::SetStaticSampler(uint32_t slot, ISampler* sampler) {
    staticSamplers[slot] = static_cast<Sampler*>(sampler);
}

void BindTextureUnits(const Signature& sig, const Binding* binding) {
    for (size_t k = 0; k < sig.combinedTexture.size(); ++k) {
        const uint32_t ts = sig.combinedTexture[k], ss = sig.combinedSampler[k];
        TextureView* view = sig.staticViews[ts] ? sig.staticViews[ts] : (binding ? binding->views[ts] : nullptr);
        Sampler* sampler = sig.staticSamplers[ss] ? sig.staticSamplers[ss] : (binding ? binding->samplers[ss] : nullptr);
        if (!view || !sampler) continue;
        glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(k));
        glBindTexture(view->texture.target, view->texture.id);
        view->texture.ApplyMipRange(view->desc.baseMip, view->desc.mipCount);
        glBindSampler(static_cast<GLuint>(k), sampler->id);
    }
}


static void Attach(GLenum fboTarget, GLenum attachment, TextureView& v) {
    Texture& t = v.texture;
    if (t.renderbuffer) {
        glFramebufferRenderbuffer(fboTarget, attachment, GL_RENDERBUFFER, t.id);
    } else if (t.target == GL_TEXTURE_2D_ARRAY || t.target == GL_TEXTURE_3D) {
        glFramebufferTextureLayer(fboTarget, attachment, t.id, static_cast<GLint>(v.desc.baseMip),
                                  static_cast<GLint>(v.desc.baseLayer));
    } else {
        const GLenum target = t.target == GL_TEXTURE_CUBE_MAP ? GL_TEXTURE_CUBE_MAP_POSITIVE_X + v.desc.baseLayer : t.target;
        glFramebufferTexture2D(fboTarget, attachment, target, t.id, static_cast<GLint>(v.desc.baseMip));
    }
}

static GLenum DepthAttachment(Format f) {
    return GetFormatInfo(f).stencil ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT;
}

Framebuffer::~Framebuffer() {
    if (fbo) glDeleteFramebuffers(1, &fbo);
    if (resolveFbo) glDeleteFramebuffers(1, &resolveFbo);
}

void Framebuffer::Realize() {
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    GLenum buffers[8] = {};
    for (size_t i = 0; i < colors.size(); ++i) {
        Attach(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + static_cast<GLenum>(i), *colors[i]);
        buffers[i] = GL_COLOR_ATTACHMENT0 + static_cast<GLenum>(i);
    }
    if (depth) Attach(GL_FRAMEBUFFER, DepthAttachment(depth->desc.format), *depth);
    glDrawBuffers(static_cast<GLsizei>(colors.size()), buffers);
    if (!resolves.empty()) {
        glGenFramebuffers(1, &resolveFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, resolveFbo);
        for (size_t j = 0; j < resolves.size(); ++j) Attach(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + static_cast<GLenum>(j), *resolves[j]);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        colors.front()->texture.device.Report().Error("GL: framebuffer '" + name + "' is incomplete (status " +
                                                      std::to_string(status) + ")");
    }
}

std::unique_ptr<IFramebuffer> Device::CreateFramebuffer(const FramebufferDesc& desc, IRenderPass* pass,
                                                        std::span<ITextureView* const> colors, ITextureView* depthStencil,
                                                        std::span<ITextureView* const> resolves) {
    auto* first = colors.empty() ? depthStencil : colors[0];
    auto fb = std::make_unique<Framebuffer>(0, first ? first->Extent() : Extent2D{});
    for (ITextureView* v : colors) fb->colors.push_back(static_cast<TextureView*>(v));
    fb->depth = static_cast<TextureView*>(depthStencil);
    for (ITextureView* v : resolves) fb->resolves.push_back(static_cast<TextureView*>(v));
    const auto& att = static_cast<RenderPass*>(pass)->desc.colors;
    for (uint32_t i = 0; i < att.size(); ++i) {
        if (att[i].resolve) fb->resolveFrom.push_back(i);
    }
    fb->name = desc.name;
    if (OnGLThread()) {
        RunJobs();
        fb->Realize();
    } else {
        Enqueue([raw = fb.get()] { raw->Realize(); });
    }
    return fb;
}


static GLenum AttachmentOf(Format f) {
    const FormatInfo i = GetFormatInfo(f);
    if (i.depth) return i.stencil ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT;
    return GL_COLOR_ATTACHMENT0;
}

void AttachForCopy(GLenum fboTarget, Texture& t, uint32_t mip, uint32_t layer) {
    const GLenum attachment = AttachmentOf(t.desc.format);
    if (t.target == GL_TEXTURE_2D_ARRAY || t.target == GL_TEXTURE_3D) {
        glFramebufferTextureLayer(fboTarget, attachment, t.id, static_cast<GLint>(mip), static_cast<GLint>(layer));
    } else {
        const GLenum target = t.target == GL_TEXTURE_CUBE_MAP ? GL_TEXTURE_CUBE_MAP_POSITIVE_X + layer : t.target;
        glFramebufferTexture2D(fboTarget, attachment, target, t.id, static_cast<GLint>(mip));
    }
}

void Device::BlitTextures(Texture& dst, const TextureRegion& d, Texture& src, const TextureRegion& s, GLenum filter) {
    if (!copyFbos_[0]) glGenFramebuffers(2, copyFbos_);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, copyFbos_[0]);
    AttachForCopy(GL_READ_FRAMEBUFFER, src, s.mip, s.layer);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, copyFbos_[1]);
    AttachForCopy(GL_DRAW_FRAMEBUFFER, dst, d.mip, d.layer);
    const FormatInfo fi = GetFormatInfo(src.desc.format);
    const GLbitfield mask = fi.depth ? (GL_DEPTH_BUFFER_BIT | (fi.stencil ? GL_STENCIL_BUFFER_BIT : 0)) : GL_COLOR_BUFFER_BIT;
    if (!fi.depth) {
        const GLenum buffer = GL_COLOR_ATTACHMENT0;
        glReadBuffer(buffer);
        glDrawBuffers(1, &buffer);
    }
    glDisable(GL_SCISSOR_TEST);
    glBlitFramebuffer(static_cast<GLint>(s.x), static_cast<GLint>(s.y), static_cast<GLint>(s.x + s.width),
                      static_cast<GLint>(s.y + s.height), static_cast<GLint>(d.x), static_cast<GLint>(d.y),
                      static_cast<GLint>(d.x + d.width), static_cast<GLint>(d.y + d.height), mask,
                      fi.depth ? GL_NEAREST : filter);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void CommandList::CopyBuffer(IBuffer* dst, uint64_t dstOffset, IBuffer* src, uint64_t srcOffset, uint64_t size) {
    auto* d = static_cast<Buffer*>(dst);
    auto* s = static_cast<Buffer*>(src);
    if (device_.GetCaps().flavor == Flavor::Web && ((d->desc.bind | s->desc.bind) & BindFlags::Index)) {
        device_.Report().Error("GL: WebGL can't copy into or out of index buffers");
        return;
    }
    glBindBuffer(GL_COPY_READ_BUFFER, s->id);
    glBindBuffer(GL_COPY_WRITE_BUFFER, d->id);
    glCopyBufferSubData(GL_COPY_READ_BUFFER, GL_COPY_WRITE_BUFFER, static_cast<GLintptr>(srcOffset),
                        static_cast<GLintptr>(dstOffset), static_cast<GLsizeiptr>(size));
}

void CommandList::CopyBufferToTexture(ITexture* dst, const TextureRegion& region, IBuffer* src, uint64_t srcOffset,
                                      uint32_t rowPitch) {
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, static_cast<Buffer*>(src)->id);
    device_.UploadRegion(*static_cast<Texture*>(dst), region,
                         reinterpret_cast<const void*>(static_cast<uintptr_t>(srcOffset)), rowPitch);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
}

void CommandList::CopyTexture(ITexture* dst, const TextureRegion& d, ITexture* src, const TextureRegion& s) {
    device_.BlitTextures(*static_cast<Texture*>(dst), d, *static_cast<Texture*>(src), s, GL_NEAREST);
}

void CommandList::Blit(ITexture* dst, const TextureRegion& d, ITexture* src, const TextureRegion& s, Filter filter) {
    device_.BlitTextures(*static_cast<Texture*>(dst), d, *static_cast<Texture*>(src), s,
                         filter == Filter::Linear ? GL_LINEAR : GL_NEAREST);
}

void CommandList::GenerateMips(ITexture* texture) {
    auto* t = static_cast<Texture*>(texture);
    glBindTexture(t->target, t->id);
    t->ApplyMipRange(0, t->desc.mipLevels);
    glGenerateMipmap(t->target);
}

}
