#pragma once
#include <cstdint>

namespace ERHI {

enum class Limit : uint8_t {
    MaxTextureSize2D,
    MaxTextureSizeCube,
    MaxTextureLayers,
    MaxColorAttachments,
    MaxVertexAttributes,
    MaxVertexBuffers,
    MaxUniformBufferSize,
    MaxConstantsSize,
    MaxSamples,
    MaxAnisotropy,
    MaxBoundTextures,
    Count
};

const char* ToString(Limit);

struct Limits {
    uint32_t values[static_cast<int>(Limit::Count)] = {};

    uint32_t operator[](Limit l) const { return values[static_cast<int>(l)]; }
    uint32_t& operator[](Limit l) { return values[static_cast<int>(l)]; }
};

enum class LimitPolicy : uint8_t {
    Required,
    Simulated,
    Clamped,
};

struct LimitRequest {
    Limit limit;
    uint32_t value;
    LimitPolicy policy;
};

}
