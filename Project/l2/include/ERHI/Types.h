#pragma once
#include <cstdint>

namespace ERHI {

struct Extent2D {
    uint32_t width = 0, height = 0;
};

struct Offset2D {
    int32_t x = 0, y = 0;
};

struct Rect2D {
    Offset2D offset;
    Extent2D extent;
};

struct Viewport {
    float x = 0, y = 0, width = 0, height = 0, minDepth = 0, maxDepth = 1;
};

struct Color {
    float r = 0, g = 0, b = 0, a = 1;
};

enum class Format : uint16_t {
    Unknown,
    R8Unorm, RG8Unorm, RGBA8Unorm, RGBA8UnormSrgb, BGRA8Unorm, BGRA8UnormSrgb,
    R8Uint, RGBA8Uint,
    R16Float, RG16Float, RGBA16Float, R16Uint, RG16Uint,
    R32Float, RG32Float, RGB32Float, RGBA32Float, R32Uint, RG32Uint, RGBA32Uint,
    RGB10A2Unorm, RG11B10Float,
    D16Unorm, D24UnormS8Uint, D32Float, D32FloatS8Uint,
    BC1RGBAUnorm, BC1RGBAUnormSrgb, BC3RGBAUnorm, BC3RGBAUnormSrgb, BC4RUnorm, BC5RGUnorm,
    BC7RGBAUnorm, BC7RGBAUnormSrgb,
    ETC2RGB8Unorm, ETC2RGB8UnormSrgb, ETC2RGBA8Unorm, ETC2RGBA8UnormSrgb,
    ASTC4x4Unorm, ASTC4x4UnormSrgb,
    Count
};

const char* ToString(Format);

struct FormatInfo {
    uint8_t bytesPerBlock = 0;
    uint8_t blockWidth = 1, blockHeight = 1;
    bool depth = false, stencil = false, compressed = false, srgb = false;
};
FormatInfo GetFormatInfo(Format);

enum class CompareOp : uint8_t { Never, Less, Equal, LessEqual, Greater, NotEqual, GreaterEqual, Always };

enum class ResourceState : uint8_t {
    ShaderRead, RenderTarget, DepthWrite, DepthRead, CopySrc, CopyDst, Present,
    VertexBuffer, IndexBuffer, UniformBuffer,
};

enum class LoadOp : uint8_t { Load, Clear, DontCare };
enum class StoreOp : uint8_t { Store, DontCare };

struct ClearValue {
    Color color;
    float depth = 1.0f;
    uint8_t stencil = 0;
};

}
