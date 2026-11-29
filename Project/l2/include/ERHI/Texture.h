#pragma once
#include <ERHI/Buffer.h>
#include <ERHI/Object.h>
#include <ERHI/Types.h>

#include <string>

namespace ERHI {

enum class TextureType : uint8_t { Tex2D, Tex2DArray, Cube, Tex3D };

namespace TextureBind {
inline constexpr uint32_t ShaderResource = 1u << 0;
inline constexpr uint32_t RenderTarget = 1u << 1;
inline constexpr uint32_t DepthStencil = 1u << 2;
inline constexpr uint32_t Storage = 1u << 3;
}

struct TextureDesc {
    TextureType type = TextureType::Tex2D;
    Format format = Format::RGBA8Unorm;
    uint32_t width = 1, height = 1;
    uint32_t depthOrLayers = 1;
    uint32_t mipLevels = 1;
    uint32_t samples = 1;
    Usage usage = Usage::Default;
    uint32_t bind = TextureBind::ShaderResource;
    bool autoMips = false;
    bool transient = false;
    std::string name;
};

struct TextureViewDesc {
    TextureType type = TextureType::Tex2D;
    Format format = Format::Unknown;
    uint32_t baseMip = 0, mipCount = 0;
    uint32_t baseLayer = 0, layerCount = 0;
    std::string name;
};

class Texture;

class TextureView {
public:
    TextureView() = default;
    explicit operator bool() const { return bool(ref_); }
    const TextureViewDesc& Desc() const;

    detail::IObject* Impl() const { return ref_.Get(); }

private:
    friend class Device;
    friend class Texture;
    detail::ObjectRef ref_;
};

class Texture {
public:
    Texture() = default;
    explicit operator bool() const { return bool(ref_); }
    const TextureDesc& Desc() const;
    const TextureView& DefaultView() const;

    detail::IObject* Impl() const { return ref_.Get(); }

private:
    friend class Device;
    detail::ObjectRef ref_;
    mutable TextureView defaultView_;
};

struct TextureRegion {
    uint32_t mip = 0;
    uint32_t layer = 0;
    uint32_t x = 0, y = 0;
    uint32_t width = 0, height = 0;
};

enum class Filter : uint8_t { Nearest, Linear };
enum class AddressMode : uint8_t { Repeat, MirrorRepeat, ClampToEdge, ClampToBorder };

struct SamplerDesc {
    Filter minFilter = Filter::Linear, magFilter = Filter::Linear, mipFilter = Filter::Linear;
    AddressMode u = AddressMode::Repeat, v = AddressMode::Repeat, w = AddressMode::Repeat;
    float maxAnisotropy = 1.0f;
    bool compare = false;
    CompareOp compareOp = CompareOp::LessEqual;
    float minLod = 0.0f, maxLod = 1000.0f;
    Color border{0, 0, 0, 0};
    std::string name;
};

class Sampler {
public:
    Sampler() = default;
    explicit operator bool() const { return bool(ref_); }

    detail::IObject* Impl() const { return ref_.Get(); }

private:
    friend class Device;
    detail::ObjectRef ref_;
};

}
