#pragma once
#include <ERHI/Buffer.h>
#include <ERHI/Object.h>
#include <ERHI/RenderPass.h>
#include <ERHI/Shader.h>
#include <ERHI/Types.h>

#include <string>
#include <string_view>
#include <vector>

namespace ERHI {


enum class VariableType : uint8_t {
    Static,
    Mutable,
    Dynamic,
};

struct VariableOverride {
    std::string name;
    VariableType type;
};

struct SignatureDesc {
    const ShaderBundle* shader = nullptr;
    VariableType defaultType = VariableType::Mutable;
    std::vector<VariableOverride> overrides;
    std::string name;
};

class ShaderResourceBinding;
class TextureView;
class Sampler;

class Signature {
public:
    Signature() = default;
    explicit operator bool() const { return bool(ref_); }

    bool Set(std::string_view name, const Buffer& buffer, uint64_t offset = 0, uint64_t size = 0);
    bool Set(std::string_view name, const TextureView& view);
    bool Set(std::string_view name, const Sampler& sampler);

    ShaderResourceBinding CreateBinding(const char* name = nullptr);

    uint32_t Find(std::string_view name) const;
    const ShaderBundle& Shader() const;

    detail::IObject* Impl() const { return ref_.Get(); }

private:
    friend class Device;
    detail::ObjectRef ref_;
};

class ShaderResourceBinding {
public:
    ShaderResourceBinding() = default;
    explicit operator bool() const { return bool(ref_); }

    bool Set(std::string_view name, const Buffer& buffer, uint64_t offset = 0, uint64_t size = 0);
    bool Set(uint32_t slot, const Buffer& buffer, uint64_t offset = 0, uint64_t size = 0);
    bool Set(std::string_view name, const TextureView& view);
    bool Set(uint32_t slot, const TextureView& view);
    bool Set(std::string_view name, const Sampler& sampler);
    bool Set(uint32_t slot, const Sampler& sampler);

    detail::IObject* Impl() const { return ref_.Get(); }

private:
    friend class Signature;
    friend class CommandList;
    detail::ObjectRef ref_;
    detail::IObject* signature_ = nullptr;
    bool committed_ = false;
};


enum class Topology : uint8_t { Triangles, TriangleStrip, Lines, LineStrip, Points };
enum class CullMode : uint8_t { None, Front, Back };
enum class FrontFace : uint8_t { CounterClockwise, Clockwise };
enum class BlendFactor : uint8_t {
    Zero, One, SrcColor, OneMinusSrcColor, DstColor, OneMinusDstColor,
    SrcAlpha, OneMinusSrcAlpha, DstAlpha, OneMinusDstAlpha,
};
enum class BlendOp : uint8_t { Add, Subtract, ReverseSubtract, Min, Max };

struct VertexAttribute {
    uint32_t location = 0;
    Format format = Format::RGBA32Float;
    uint32_t offset = 0;
    uint32_t buffer = 0;
};

struct VertexBufferLayout {
    uint32_t stride = 0;
    bool perInstance = false;
};

struct RasterState {
    CullMode cull = CullMode::None;
    FrontFace front = FrontFace::CounterClockwise;
    bool depthClamp = false;
};

struct DepthState {
    bool test = false;
    bool write = false;
    CompareOp compare = CompareOp::Less;
};

struct BlendState {
    bool enable = false;
    BlendFactor srcColor = BlendFactor::One, dstColor = BlendFactor::Zero;
    BlendOp colorOp = BlendOp::Add;
    BlendFactor srcAlpha = BlendFactor::One, dstAlpha = BlendFactor::Zero;
    BlendOp alphaOp = BlendOp::Add;
    uint8_t writeMask = 0xF;

    static BlendState Alpha() {
        return {true, BlendFactor::SrcAlpha, BlendFactor::OneMinusSrcAlpha, BlendOp::Add,
                BlendFactor::One, BlendFactor::OneMinusSrcAlpha, BlendOp::Add, 0xF};
    }
};

struct GraphicsPipelineDesc {
    const ShaderBundle* shader = nullptr;
    const Signature* signature = nullptr;
    const RenderPass* renderPass = nullptr;
    std::vector<VertexBufferLayout> buffers;
    std::vector<VertexAttribute> attributes;
    Topology topology = Topology::Triangles;
    RasterState raster;
    DepthState depth;
    std::vector<BlendState> blend;
    std::string name;
};


struct ComputePipelineDesc {
    const ShaderBundle* shader = nullptr;
    const Signature* signature = nullptr;
    std::string name;
};

class Pipeline {
public:
    Pipeline() = default;
    explicit operator bool() const { return bool(ref_); }

    detail::IObject* Impl() const { return ref_.Get(); }

private:
    friend class Device;
    friend class CommandList;
    detail::ObjectRef ref_;
    detail::IObject* signature_ = nullptr;
    bool compute_ = false;
    uint32_t vertexBufferMask_ = 0;
    bool needsConstants_ = false;
    bool needsBinding_ = false;
};

}
