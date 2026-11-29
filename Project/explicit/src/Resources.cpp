
#include "Explicit.h"

#include <algorithm>
#include <cstring>

namespace ERHI::Explicit {

using namespace detail;


Texture::~Texture() {
    defaultView.reset();
    if (!swapchainImage) {
        device.L1Device().DestroyTexture(l1);
        device.Memory().Free(memory);
    }
}

ITextureView* Texture::DefaultView() { return defaultView.get(); }

TextureView::~TextureView() {
    if (ownsL1 && l1) texture.device.L1Device().DestroyView(l1);
}

Extent2D TextureView::Extent() const {
    return {std::max(1u, texture.desc.width >> desc.baseMip), std::max(1u, texture.desc.height >> desc.baseMip)};
}

Texture* Device::MakeTexture(const TextureDesc& desc, bool) {
    auto t = std::make_unique<Texture>(*this);
    t->desc = desc;
    L1::TextureDesc ld;
    ld.type = desc.type;
    ld.format = desc.format;
    ld.width = desc.width;
    ld.height = desc.height;
    ld.depthOrLayers = desc.depthOrLayers;
    ld.mipLevels = desc.mipLevels;
    ld.samples = desc.samples;
    ld.name = desc.name;
    ld.usage = L1::TextureUsage::CopySrc | L1::TextureUsage::CopyDst;
    if (desc.bind & TextureBind::ShaderResource) ld.usage |= L1::TextureUsage::Sampled;
    if (desc.bind & TextureBind::RenderTarget) ld.usage |= L1::TextureUsage::RenderTarget;
    if (desc.bind & TextureBind::DepthStencil) ld.usage |= L1::TextureUsage::DepthStencil;
    if (desc.transient) ld.usage = (ld.usage & ~(L1::TextureUsage::CopySrc | L1::TextureUsage::CopyDst)) | L1::TextureUsage::Transient;
    t->l1 = l1_->CreateTexture(ld);
    if (!t->l1) return nullptr;
    t->memory = allocator_->Allocate(l1_->Requirements(t->l1), L1::MemoryLocation::Device);
    if (!t->memory.memory || !l1_->BindMemory(t->l1, t->memory.memory, t->memory.offset)) return nullptr;
    if (!desc.name.empty()) l1_->SetName(t->l1, desc.name.c_str());

    TextureViewDesc vd;
    vd.type = desc.type;
    vd.format = desc.format;
    vd.mipCount = desc.mipLevels;
    vd.layerCount = desc.type == TextureType::Tex3D ? 1 : desc.depthOrLayers;
    t->defaultView = std::make_unique<TextureView>(*t, vd);
    t->defaultView->l1 = l1_->CreateView(t->l1, vd);
    return t.release();
}

std::unique_ptr<ITexture> Device::CreateTexture(const TextureDesc& desc) {
    return std::unique_ptr<ITexture>(MakeTexture(desc, false));
}

void Device::WriteTexture(ITexture* texture, const TextureRegion& r, const void* data, uint32_t rowPitch) {
    auto* t = static_cast<Texture*>(texture);
    const FormatInfo fi = GetFormatInfo(t->desc.format);
    const uint32_t rows = fi.compressed ? (r.height + fi.blockHeight - 1) / fi.blockHeight : r.height;
    const uint32_t tight = (fi.compressed ? (r.width + fi.blockWidth - 1) / fi.blockWidth : r.width) * fi.bytesPerBlock;
    const uint32_t srcPitch = rowPitch ? rowPitch : tight;
    const Staging s = StageUpload(uint64_t(tight) * rows, 16);
    for (uint32_t y = 0; y < rows; ++y) {
        std::memcpy(s.cpu + size_t(y) * tight, static_cast<const unsigned char*>(data) + size_t(y) * srcPitch, tight);
    }
    std::lock_guard<std::mutex> lock(uploadMutex_);
    CommandList& up = UploadList();
    up.Require(t, L1::Layout::CopyDst);
    up.Current()->CopyBufferToTexture(t->l1, r, s.buffer, s.offset, tight);
    if (t->desc.autoMips && r.mip == 0 && t->desc.mipLevels > 1) up.GenerateMips(t);
}

std::unique_ptr<ITextureView> Device::CreateView(ITexture* texture, const TextureViewDesc& desc) {
    auto* t = static_cast<Texture*>(texture);
    auto v = std::make_unique<TextureView>(*t, desc);
    v->l1 = l1_->CreateView(t->l1, desc);
    return v;
}

Sampler::~Sampler() { device.L1Device().DestroySampler(l1); }

std::unique_ptr<ISampler> Device::CreateSampler(const SamplerDesc& desc) {
    auto s = std::make_unique<Sampler>(*this);
    s->l1 = l1_->CreateSampler(desc);
    return s;
}

std::unique_ptr<IRenderPass> Device::CreateRenderPass(const RenderPassDesc& desc) {
    return std::make_unique<RenderPass>(desc);
}

std::unique_ptr<IFramebuffer> Device::CreateFramebuffer(const FramebufferDesc&, IRenderPass*,
                                                        std::span<ITextureView* const> colors, ITextureView* depth,
                                                        std::span<ITextureView* const> resolves) {
    auto fb = std::make_unique<Framebuffer>();
    for (ITextureView* v : colors) fb->colors.push_back(static_cast<TextureView*>(v));
    fb->depth = static_cast<TextureView*>(depth);
    for (ITextureView* v : resolves) fb->resolves.push_back(static_cast<TextureView*>(v));
    ITextureView* first = colors.empty() ? depth : colors[0];
    fb->extent = first ? first->Extent() : Extent2D{};
    return fb;
}


Signature::~Signature() {
    device.L1Device().DestroyPipelineLayout(layout);
    for (L1::DescriptorLayout* l : layouts) device.L1Device().DestroyDescriptorLayout(l);
}

static L1::DescriptorType TypeOf(ResourceKind k) {
    switch (k) {
    case ResourceKind::UniformBuffer: return L1::DescriptorType::UniformBuffer;
    case ResourceKind::Texture: return L1::DescriptorType::SampledTexture;
    case ResourceKind::Sampler: return L1::DescriptorType::Sampler;
    case ResourceKind::StorageBuffer: return L1::DescriptorType::StorageBuffer;
    case ResourceKind::StorageTexture: return L1::DescriptorType::StorageTexture;
    case ResourceKind::Constants: break;
    }
    return L1::DescriptorType::UniformBuffer;
}

std::unique_ptr<ISignature> Device::CreateSignature(const SignatureDesc& desc) {
    auto s = std::make_unique<Signature>(*this, desc);
    const ShaderBundle& b = *desc.shader;
    s->slots.resize(b.resourceCount);
    s->statics.resize(b.resourceCount);
    std::vector<std::vector<L1::DescriptorBinding>> sets;
    for (uint32_t i = 0; i < b.resourceCount; ++i) {
        const ShaderResource& r = b.resources[i];
        Slot& slot = s->slots[i];
        if (r.kind == ResourceKind::Constants) {
            slot.constants = true;
            s->constantsSize = 128;
            continue;
        }
        slot.set = r.set;
        slot.binding = r.binding;
        slot.type = TypeOf(r.kind);
        if (sets.size() <= r.set) sets.resize(r.set + 1);
        sets[r.set].push_back({r.binding, slot.type, r.stages ? r.stages : StageBit::Graphics});
    }
    for (const auto& bindings : sets) s->layouts.push_back(l1_->CreateDescriptorLayout(bindings));
    s->layout = l1_->CreatePipelineLayout({s->layouts, s->constantsSize});
    return s;
}

static L1::DescriptorWrite WriteFor(const Slot& slot) {
    L1::DescriptorWrite w;
    w.binding = slot.binding;
    w.type = slot.type;
    return w;
}

void Signature::SetStaticBuffer(uint32_t i, IBuffer* buffer, uint64_t offset, uint64_t size) {
    Written& w = statics[i];
    w.valid = true;
    w.write = WriteFor(slots[i]);
    w.buffer = static_cast<Buffer*>(buffer);
    w.write.buffer = w.buffer->l1;
    w.write.offset = offset;
    w.write.size = size;
    ++staticsVersion;
}

void Signature::SetStaticView(uint32_t i, ITextureView* view) {
    Written& w = statics[i];
    w.valid = true;
    w.write = WriteFor(slots[i]);
    w.view = static_cast<TextureView*>(view);
    w.write.view = w.view->l1;
    ++staticsVersion;
}

void Signature::SetStaticSampler(uint32_t i, ISampler* sampler) {
    Written& w = statics[i];
    w.valid = true;
    w.write = WriteFor(slots[i]);
    w.write.sampler = static_cast<Sampler*>(sampler)->l1;
    ++staticsVersion;
}

std::unique_ptr<IBinding> Signature::CreateBinding(const char*) { return std::make_unique<Binding>(*this); }


L1::DescriptorSet* Device::AllocateSet(L1::DescriptorLayout* layout, L1::DescriptorPool** fromPool) {
    std::lock_guard<std::mutex> lock(descriptorMutex_);
    for (auto it = descriptorPools_.rbegin(); it != descriptorPools_.rend(); ++it) {
        if (L1::DescriptorSet* s = l1_->AllocateSet(*it, layout)) {
            *fromPool = *it;
            return s;
        }
    }
    descriptorPools_.push_back(l1_->CreateDescriptorPool({}));
    *fromPool = descriptorPools_.back();
    return l1_->AllocateSet(descriptorPools_.back(), layout);
}

Binding::~Binding() {
    for (size_t s = 0; s < sets.size(); ++s) {
        if (sets[s]) signature.device.L1Device().FreeSet(pools[s], sets[s]);
    }
}

void Binding::SetBuffer(uint32_t i, IBuffer* buffer, uint64_t offset, uint64_t size) {
    Written& w = written[i];
    w.valid = true;
    w.write = WriteFor(signature.slots[i]);
    w.buffer = static_cast<Buffer*>(buffer);
    w.write.buffer = w.buffer->l1;
    w.write.offset = offset;
    w.write.size = size;
    dirty = true;
}

void Binding::SetView(uint32_t i, ITextureView* view) {
    Written& w = written[i];
    w.valid = true;
    w.write = WriteFor(signature.slots[i]);
    w.view = static_cast<TextureView*>(view);
    w.write.view = w.view->l1;
    dirty = true;
}

void Binding::SetSampler(uint32_t i, ISampler* sampler) {
    Written& w = written[i];
    w.valid = true;
    w.write = WriteFor(signature.slots[i]);
    w.write.sampler = static_cast<Sampler*>(sampler)->l1;
    dirty = true;
}

void Binding::Prepare() {
    if (!dirty && staticsVersion == signature.staticsVersion) return;
    Device& d = signature.device;
    for (size_t s = 0; s < sets.size(); ++s) {
        if (sets[s]) {
            L1::DescriptorSet* old = sets[s];
            L1::DescriptorPool* pool = pools[s];
            d.Defer([&d, old, pool] { d.L1Device().FreeSet(pool, old); });
        }
        sets[s] = d.AllocateSet(signature.layouts[s], &pools[s]);
        std::vector<L1::DescriptorWrite> writes;
        for (size_t i = 0; i < written.size(); ++i) {
            const Slot& slot = signature.slots[i];
            if (slot.constants || slot.set != s) continue;
            if (signature.statics[i].valid) writes.push_back(signature.statics[i].write);
            else if (written[i].valid) writes.push_back(written[i].write);
        }
        d.L1Device().UpdateSet(sets[s], writes);
    }
    dirty = false;
    staticsVersion = signature.staticsVersion;
}


Pipeline::~Pipeline() { device.L1Device().DestroyPipeline(l1); }

void Device::CreatePipeline(const GraphicsPipelineDesc& desc, ISignature* signature, IRenderPass* pass, PipelineDone done) {
    auto* sig = static_cast<Signature*>(signature);
    const RenderPassDesc& rp = static_cast<RenderPass*>(pass)->desc;
    L1::GraphicsPipelineDesc pd;
    pd.layout = sig->layout;
    for (uint32_t i = 0; i < desc.shader->stageCount; ++i) {
        const ShaderStageCode& s = desc.shader->stages[i];
        pd.stages.push_back({s.stage, s.spirv, s.spirvSize, s.entry});
    }
    pd.buffers = desc.buffers;
    pd.attributes = desc.attributes;
    pd.topology = desc.topology;
    pd.raster = desc.raster;
    pd.depth = desc.depth;
    for (size_t i = 0; i < rp.colors.size(); ++i) {
        pd.colorFormats.push_back(rp.colors[i].format);
        pd.blend.push_back(i < desc.blend.size() ? desc.blend[i] : BlendState{});
    }
    pd.depthFormat = rp.depthStencil.format;
    pd.samples = rp.colors.empty() ? rp.depthStencil.samples : rp.colors[0].samples;
    pd.name = desc.name.empty() ? desc.shader->name : desc.name;
    auto p = std::make_unique<Pipeline>(*this);
    p->l1 = l1_->CreatePipeline(pd);
    p->signature = sig;
    if (!p->l1) {
        reporter_->Error("ERHI_Explicit: pipeline '" + pd.name + "' failed");
        done(nullptr);
        return;
    }
    done(std::move(p));
}

}
