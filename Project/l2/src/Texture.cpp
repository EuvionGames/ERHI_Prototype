
#include <ERHI/CommandList.h>
#include <ERHI/Detail/State.h>

#include <algorithm>
#include <string>

namespace ERHI {

using namespace detail;

namespace {

template <class T>
T* As(IObject* o) {
    return static_cast<T*>(o);
}

const Reporter& R(const ObjectRef& r) { return *r.Device()->reporter; }

uint32_t MipSize(uint32_t size, uint32_t mip) { return std::max(1u, size >> mip); }

uint32_t FullChain(uint32_t w, uint32_t h) {
    uint32_t levels = 1;
    while ((w | h) >> levels) ++levels;
    return levels;
}

uint32_t Layers(const TextureDesc& d) { return d.type == TextureType::Tex3D ? 1 : d.depthOrLayers; }

bool Resolve(const Reporter& r, const TextureDesc& d, TextureRegion& region, const char* what) {
    if (region.mip >= d.mipLevels) {
        r.Error(std::string(what) + ": mip " + std::to_string(region.mip) + " doesn't exist");
        return false;
    }
    const uint32_t w = MipSize(d.width, region.mip), h = MipSize(d.height, region.mip);
    if (!region.width) region.width = w - std::min(region.x, w);
    if (!region.height) region.height = h - std::min(region.y, h);
    const uint32_t layers = d.type == TextureType::Tex3D ? MipSize(d.depthOrLayers, region.mip) : d.depthOrLayers;
    if (region.x + region.width > w || region.y + region.height > h || region.layer >= layers) {
        r.Error(std::string(what) + ": the region is outside the texture");
        return false;
    }
    return true;
}

Feature CompressedFeature(Format f) {
    switch (f) {
    case Format::ETC2RGB8Unorm: case Format::ETC2RGB8UnormSrgb: case Format::ETC2RGBA8Unorm:
    case Format::ETC2RGBA8UnormSrgb:
        return Feature::TextureETC2;
    case Format::ASTC4x4Unorm: case Format::ASTC4x4UnormSrgb:
        return Feature::TextureASTC;
    default:
        return Feature::TextureBC;
    }
}

bool CheckVariable(const Reporter& r, const ISignature& sig, uint32_t slot, ResourceKind want, bool onSignature,
                   bool committed) {
    const ShaderBundle& b = *sig.desc.shader;
    if (slot >= b.resourceCount) {
        r.Error("Set: no such shader resource");
        return false;
    }
    const ShaderResource& res = b.resources[slot];
    if (res.kind != want) {
        r.Error(std::string("Set: '") + res.name + "' takes another kind of resource");
        return false;
    }
    const VariableType t = sig.types[slot];
    if (onSignature != (t == VariableType::Static)) {
        r.Error(std::string("Set: '") + res.name +
                (onSignature ? "' is not Static; set it on a binding" : "' is Static; set it on the signature"));
        return false;
    }
    if (!onSignature && t == VariableType::Mutable && committed) {
        r.Error(std::string("Set: '") + res.name + "' is Mutable and the binding was already committed");
        return false;
    }
    return true;
}

uint32_t FindResource(const ShaderBundle& b, std::string_view name) {
    for (uint32_t i = 0; i < b.resourceCount; ++i) {
        if (name == b.resources[i].name) return i;
    }
    return ~0u;
}

}


const TextureDesc& Texture::Desc() const { return As<ITexture>(ref_.Get())->Desc(); }
const TextureViewDesc& TextureView::Desc() const { return As<ITextureView>(ref_.Get())->Desc(); }

const TextureView& Texture::DefaultView() const {
    defaultView_.ref_ = ObjectRef::Borrowed(As<ITexture>(ref_.Get())->DefaultView());
    return defaultView_;
}


Texture Device::CreateTexture(const TextureDesc& in) {
    Texture result;
    if (!s_) return result;
    const Reporter& r = *s_->reporter;
    auto fail = [&](const std::string& why) {
        r.Error("CreateTexture" + (in.name.empty() ? std::string() : " '" + in.name + "'") + ": " + why);
        return Texture{};
    };
    TextureDesc d = in;
    const FormatInfo fi = GetFormatInfo(d.format);
    if (d.format == Format::Unknown || d.format == Format::Count) return fail("no format");
    if (!d.width || !d.height || !d.depthOrLayers) return fail("a size is 0");
    const uint32_t max = d.type == TextureType::Cube ? s_->limits[Limit::MaxTextureSizeCube] : s_->limits[Limit::MaxTextureSize2D];
    if (d.width > max || d.height > max) return fail("larger than the device's limit");
    if (d.type == TextureType::Cube && (d.width != d.height || d.depthOrLayers != 6)) {
        return fail("a cube is square with depthOrLayers = 6");
    }
    if (fi.compressed && !Has(CompressedFeature(d.format))) {
        return fail(std::string(ToString(d.format)) + " is Missing on this device (" +
                    ToString(CompressedFeature(d.format)) + ")");
    }
    if (d.samples > 1) {
        if (!Has(Feature::Multisampling)) return fail("Multisampling is Missing on this device");
        if (d.mipLevels > 1 || d.autoMips) return fail("a multisampled texture has one mip");
        if (d.samples > s_->limits[Limit::MaxSamples]) return fail("more samples than MaxSamples");
    }
    if ((d.samples > 1 || d.transient) && (d.bind & TextureBind::ShaderResource)) {
        return fail("multisampled and transient textures aren't sampled; resolve them into another texture");
    }
    if (d.mipLevels == 0) d.mipLevels = FullChain(d.width, d.height);
    if (d.autoMips && (fi.compressed || fi.depth || !Has(Feature::GenerateMips))) {
        return fail("autoMips needs GenerateMips and an uncompressed colour format");
    }
    if ((d.bind & TextureBind::DepthStencil) && !fi.depth) return fail("DepthStencil needs a depth format");
    if ((d.bind & TextureBind::RenderTarget) && (fi.depth || fi.compressed)) {
        return fail("RenderTarget needs an uncompressed colour format");
    }
    if (d.bind & TextureBind::Storage && !Has(Feature::StorageResources)) {
        return fail("StorageResources is Missing on this device");
    }
    std::unique_ptr<ITexture> impl = s_->impl->CreateTexture(d);
    if (!impl) return result;
    ++s_->liveObjects;
    result.ref_ = ObjectRef(s_.get(), impl.release());
    return result;
}

void Device::WriteTexture(Texture& texture, const TextureRegion& in, const void* data, uint32_t rowPitch) {
    if (!s_ || !texture) return;
    const TextureDesc& d = texture.Desc();
    if (d.usage == Usage::Immutable) {
        s_->reporter->Error("WriteTexture: the texture is Immutable");
        return;
    }
    if (d.samples > 1 || GetFormatInfo(d.format).depth) {
        s_->reporter->Error("WriteTexture: multisampled and depth textures are written by rendering, not uploads");
        return;
    }
    TextureRegion region = in;
    if (!Resolve(*s_->reporter, d, region, "WriteTexture")) return;
    s_->impl->WriteTexture(As<ITexture>(texture.Impl()), region, data, rowPitch);
}

TextureView Device::CreateView(const Texture& texture, const TextureViewDesc& in) {
    TextureView result;
    if (!s_ || !texture) return result;
    const TextureDesc& t = texture.Desc();
    TextureViewDesc d = in;
    if (d.format == Format::Unknown) d.format = t.format;
    if (!d.mipCount) d.mipCount = t.mipLevels - std::min(d.baseMip, t.mipLevels);
    if (!d.layerCount) d.layerCount = Layers(t) - std::min(d.baseLayer, Layers(t));
    if (d.baseMip + d.mipCount > t.mipLevels || d.baseLayer + d.layerCount > Layers(t) || !d.mipCount || !d.layerCount) {
        s_->reporter->Error("CreateView: the mip or layer range is outside the texture");
        return result;
    }
    std::unique_ptr<ITextureView> impl = s_->impl->CreateView(As<ITexture>(texture.Impl()), d);
    if (!impl) return result;
    ++s_->liveObjects;
    result.ref_ = ObjectRef(s_.get(), impl.release());
    return result;
}

Sampler Device::CreateSampler(const SamplerDesc& in) {
    Sampler result;
    if (!s_) return result;
    SamplerDesc d = in;
    if (d.maxAnisotropy > 1.0f) {
        if (!Has(Feature::AnisotropicFiltering)) {
            s_->reporter->Warn("CreateSampler: AnisotropicFiltering is Missing; using plain filtering");
            d.maxAnisotropy = 1.0f;
        } else {
            d.maxAnisotropy = std::min(d.maxAnisotropy, float(s_->limits[Limit::MaxAnisotropy]));
        }
    }
    const bool border = d.u == AddressMode::ClampToBorder || d.v == AddressMode::ClampToBorder ||
                        d.w == AddressMode::ClampToBorder;
    if (border && !Has(Feature::BorderClamp)) {
        s_->reporter->Warn("CreateSampler: BorderClamp is Missing; clamping to the edge instead");
        for (AddressMode* m : {&d.u, &d.v, &d.w}) {
            if (*m == AddressMode::ClampToBorder) *m = AddressMode::ClampToEdge;
        }
    }
    std::unique_ptr<ISampler> impl = s_->impl->CreateSampler(d);
    if (!impl) return result;
    ++s_->liveObjects;
    result.ref_ = ObjectRef(s_.get(), impl.release());
    return result;
}


bool Signature::Set(std::string_view name, const TextureView& view) {
    if (!ref_ || !view) return false;
    auto* sig = As<ISignature>(ref_.Get());
    const uint32_t slot = FindResource(*sig->desc.shader, name);
    if (slot == ~0u || !CheckVariable(R(ref_), *sig, slot, ResourceKind::Texture, true, false)) return false;
    sig->SetStaticView(slot, As<ITextureView>(view.Impl()));
    return true;
}

bool Signature::Set(std::string_view name, const Sampler& sampler) {
    if (!ref_ || !sampler) return false;
    auto* sig = As<ISignature>(ref_.Get());
    const uint32_t slot = FindResource(*sig->desc.shader, name);
    if (slot == ~0u || !CheckVariable(R(ref_), *sig, slot, ResourceKind::Sampler, true, false)) return false;
    sig->SetStaticSampler(slot, As<ISampler>(sampler.Impl()));
    return true;
}

bool ShaderResourceBinding::Set(std::string_view name, const TextureView& view) {
    if (!ref_) return false;
    return Set(FindResource(*As<ISignature>(signature_)->desc.shader, name), view);
}

bool ShaderResourceBinding::Set(uint32_t slot, const TextureView& view) {
    if (!ref_ || !view) return false;
    if (!CheckVariable(R(ref_), *As<ISignature>(signature_), slot, ResourceKind::Texture, false, committed_)) return false;
    As<IBinding>(ref_.Get())->SetView(slot, As<ITextureView>(view.Impl()));
    return true;
}

bool ShaderResourceBinding::Set(std::string_view name, const Sampler& sampler) {
    if (!ref_) return false;
    return Set(FindResource(*As<ISignature>(signature_)->desc.shader, name), sampler);
}

bool ShaderResourceBinding::Set(uint32_t slot, const Sampler& sampler) {
    if (!ref_ || !sampler) return false;
    if (!CheckVariable(R(ref_), *As<ISignature>(signature_), slot, ResourceKind::Sampler, false, committed_)) return false;
    As<IBinding>(ref_.Get())->SetSampler(slot, As<ISampler>(sampler.Impl()));
    return true;
}


void CommandList::CopyBuffer(Buffer& dst, uint64_t dstOffset, const Buffer& src, uint64_t srcOffset, uint64_t size) {
    if (!ref_) return;
    if (inPass_) {
        R(ref_).Error("CopyBuffer inside a render pass; copies go between passes");
        return;
    }
    if (!dst || !src || dstOffset + size > dst.Desc().size || srcOffset + size > src.Desc().size) {
        R(ref_).Error("CopyBuffer: empty buffer, or the range runs past its end");
        return;
    }
    As<ICommandList>(ref_.Get())->CopyBuffer(As<IBuffer>(dst.Impl()), dstOffset, As<IBuffer>(src.Impl()), srcOffset, size);
}

void CommandList::CopyBufferToTexture(Texture& dst, const TextureRegion& in, const Buffer& src, uint64_t srcOffset,
                                      uint32_t rowPitch) {
    if (!ref_ || !dst || !src) return;
    if (inPass_) {
        R(ref_).Error("CopyBufferToTexture inside a render pass");
        return;
    }
    TextureRegion region = in;
    if (!Resolve(R(ref_), dst.Desc(), region, "CopyBufferToTexture")) return;
    As<ICommandList>(ref_.Get())->CopyBufferToTexture(As<ITexture>(dst.Impl()), region, As<IBuffer>(src.Impl()),
                                                      srcOffset, rowPitch);
}

void CommandList::CopyTexture(Texture& dst, const TextureRegion& dstIn, const Texture& src, const TextureRegion& srcIn) {
    if (!ref_ || !dst || !src) return;
    if (inPass_) {
        R(ref_).Error("CopyTexture inside a render pass");
        return;
    }
    TextureRegion d = dstIn, s = srcIn;
    if (!Resolve(R(ref_), src.Desc(), s, "CopyTexture (source)")) return;
    if (!d.width) d.width = s.width;
    if (!d.height) d.height = s.height;
    if (!Resolve(R(ref_), dst.Desc(), d, "CopyTexture (destination)")) return;
    if (d.width != s.width || d.height != s.height) {
        R(ref_).Error("CopyTexture: the regions differ in size; use Blit to scale");
        return;
    }
    As<ICommandList>(ref_.Get())->CopyTexture(As<ITexture>(dst.Impl()), d, As<ITexture>(src.Impl()), s);
}

void CommandList::Blit(Texture& dst, const TextureRegion& dstIn, const Texture& src, const TextureRegion& srcIn,
                       Filter filter) {
    if (!ref_ || !dst || !src) return;
    if (inPass_) {
        R(ref_).Error("Blit inside a render pass");
        return;
    }
    if (!(dst.Desc().bind & TextureBind::RenderTarget)) {
        R(ref_).Error("Blit: the destination needs TextureBind::RenderTarget");
        return;
    }
    TextureRegion d = dstIn, s = srcIn;
    if (!Resolve(R(ref_), src.Desc(), s, "Blit (source)") || !Resolve(R(ref_), dst.Desc(), d, "Blit (destination)")) {
        return;
    }
    As<ICommandList>(ref_.Get())->Blit(As<ITexture>(dst.Impl()), d, As<ITexture>(src.Impl()), s, filter);
}

void CommandList::GenerateMips(Texture& texture) {
    if (!ref_ || !texture) return;
    if (inPass_) {
        R(ref_).Error("GenerateMips inside a render pass");
        return;
    }
    const TextureDesc& d = texture.Desc();
    if (d.mipLevels < 2) return;
    if (ref_.Device()->states[size_t(Feature::GenerateMips)] == FeatureState::Missing) {
        R(ref_).Error("GenerateMips is Missing on this device");
        return;
    }
    if (GetFormatInfo(d.format).compressed || GetFormatInfo(d.format).depth) {
        R(ref_).Error("GenerateMips: compressed and depth formats can't be filtered into mips");
        return;
    }
    As<ICommandList>(ref_.Get())->GenerateMips(As<ITexture>(texture.Impl()));
}

}
