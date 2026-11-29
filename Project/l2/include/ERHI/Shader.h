#pragma once

#include <cstddef>
#include <cstdint>

namespace ERHI {

enum class ShaderStage : uint8_t { Vertex, Fragment, Compute };

namespace StageBit {
inline constexpr uint32_t Vertex = 1u << 0;
inline constexpr uint32_t Fragment = 1u << 1;
inline constexpr uint32_t Compute = 1u << 2;
inline constexpr uint32_t Graphics = Vertex | Fragment;
}

enum class ResourceKind : uint8_t {
    Constants,
    UniformBuffer,
    Texture,
    Sampler,
    StorageBuffer,
    StorageTexture,
};

struct ShaderStageCode {
    ShaderStage stage;
    const char* entry;
    const unsigned char* spirv;
    size_t spirvSize;
    const char* glsl330;
    const char* essl300;
    const char* wgsl;
};

struct ShaderResource {
    const char* name;
    ResourceKind kind;
    uint32_t set;
    uint32_t binding;
    uint32_t stages;
    const char* glBlock;
};

struct CombinedSampler {
    const char* glName;
    const char* texture;
    const char* sampler;
};

struct VertexInput {
    uint32_t location;
    const char* name;
};

struct ShaderBundle {
    const char* name;
    const ShaderStageCode* stages;
    uint32_t stageCount;
    const ShaderResource* resources;
    uint32_t resourceCount;
    const CombinedSampler* combined;
    uint32_t combinedCount;
    const VertexInput* inputs;
    uint32_t inputCount;
};

}
