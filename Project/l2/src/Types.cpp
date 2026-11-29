#include <ERHI/Types.h>

namespace ERHI {

FormatInfo GetFormatInfo(Format f) {
    FormatInfo i;
    auto plain = [&](uint8_t bytes) { i.bytesPerBlock = bytes; };
    auto block = [&](uint8_t bytes, uint8_t w, uint8_t h) {
        i.bytesPerBlock = bytes;
        i.blockWidth = w;
        i.blockHeight = h;
        i.compressed = true;
    };
    switch (f) {
    case Format::Unknown: case Format::Count: break;
    case Format::R8Unorm: case Format::R8Uint: plain(1); break;
    case Format::RG8Unorm: plain(2); break;
    case Format::RGBA8Unorm: case Format::BGRA8Unorm: case Format::RGBA8Uint: plain(4); break;
    case Format::RGBA8UnormSrgb: case Format::BGRA8UnormSrgb: plain(4); i.srgb = true; break;
    case Format::R16Float: case Format::R16Uint: plain(2); break;
    case Format::RG16Float: case Format::RG16Uint: plain(4); break;
    case Format::RGBA16Float: plain(8); break;
    case Format::R32Float: case Format::R32Uint: plain(4); break;
    case Format::RG32Float: case Format::RG32Uint: plain(8); break;
    case Format::RGB32Float: plain(12); break;
    case Format::RGBA32Float: case Format::RGBA32Uint: plain(16); break;
    case Format::RGB10A2Unorm: case Format::RG11B10Float: plain(4); break;
    case Format::D16Unorm: plain(2); i.depth = true; break;
    case Format::D24UnormS8Uint: plain(4); i.depth = i.stencil = true; break;
    case Format::D32Float: plain(4); i.depth = true; break;
    case Format::D32FloatS8Uint: plain(8); i.depth = i.stencil = true; break;
    case Format::BC1RGBAUnorm: block(8, 4, 4); break;
    case Format::BC1RGBAUnormSrgb: block(8, 4, 4); i.srgb = true; break;
    case Format::BC3RGBAUnorm: block(16, 4, 4); break;
    case Format::BC3RGBAUnormSrgb: block(16, 4, 4); i.srgb = true; break;
    case Format::BC4RUnorm: block(8, 4, 4); break;
    case Format::BC5RGUnorm: block(16, 4, 4); break;
    case Format::BC7RGBAUnorm: block(16, 4, 4); break;
    case Format::BC7RGBAUnormSrgb: block(16, 4, 4); i.srgb = true; break;
    case Format::ETC2RGB8Unorm: block(8, 4, 4); break;
    case Format::ETC2RGB8UnormSrgb: block(8, 4, 4); i.srgb = true; break;
    case Format::ETC2RGBA8Unorm: block(16, 4, 4); break;
    case Format::ETC2RGBA8UnormSrgb: block(16, 4, 4); i.srgb = true; break;
    case Format::ASTC4x4Unorm: block(16, 4, 4); break;
    case Format::ASTC4x4UnormSrgb: block(16, 4, 4); i.srgb = true; break;
    }
    return i;
}

const char* ToString(Format f) {
    switch (f) {
    case Format::Unknown: return "Unknown";
    case Format::R8Unorm: return "R8Unorm";
    case Format::RG8Unorm: return "RG8Unorm";
    case Format::RGBA8Unorm: return "RGBA8Unorm";
    case Format::RGBA8UnormSrgb: return "RGBA8UnormSrgb";
    case Format::BGRA8Unorm: return "BGRA8Unorm";
    case Format::BGRA8UnormSrgb: return "BGRA8UnormSrgb";
    case Format::R8Uint: return "R8Uint";
    case Format::RGBA8Uint: return "RGBA8Uint";
    case Format::R16Float: return "R16Float";
    case Format::RG16Float: return "RG16Float";
    case Format::RGBA16Float: return "RGBA16Float";
    case Format::R16Uint: return "R16Uint";
    case Format::RG16Uint: return "RG16Uint";
    case Format::R32Float: return "R32Float";
    case Format::RG32Float: return "RG32Float";
    case Format::RGB32Float: return "RGB32Float";
    case Format::RGBA32Float: return "RGBA32Float";
    case Format::R32Uint: return "R32Uint";
    case Format::RG32Uint: return "RG32Uint";
    case Format::RGBA32Uint: return "RGBA32Uint";
    case Format::RGB10A2Unorm: return "RGB10A2Unorm";
    case Format::RG11B10Float: return "RG11B10Float";
    case Format::D16Unorm: return "D16Unorm";
    case Format::D24UnormS8Uint: return "D24UnormS8Uint";
    case Format::D32Float: return "D32Float";
    case Format::D32FloatS8Uint: return "D32FloatS8Uint";
    case Format::BC1RGBAUnorm: return "BC1RGBAUnorm";
    case Format::BC1RGBAUnormSrgb: return "BC1RGBAUnormSrgb";
    case Format::BC3RGBAUnorm: return "BC3RGBAUnorm";
    case Format::BC3RGBAUnormSrgb: return "BC3RGBAUnormSrgb";
    case Format::BC4RUnorm: return "BC4RUnorm";
    case Format::BC5RGUnorm: return "BC5RGUnorm";
    case Format::BC7RGBAUnorm: return "BC7RGBAUnorm";
    case Format::BC7RGBAUnormSrgb: return "BC7RGBAUnormSrgb";
    case Format::ETC2RGB8Unorm: return "ETC2RGB8Unorm";
    case Format::ETC2RGB8UnormSrgb: return "ETC2RGB8UnormSrgb";
    case Format::ETC2RGBA8Unorm: return "ETC2RGBA8Unorm";
    case Format::ETC2RGBA8UnormSrgb: return "ETC2RGBA8UnormSrgb";
    case Format::ASTC4x4Unorm: return "ASTC4x4Unorm";
    case Format::ASTC4x4UnormSrgb: return "ASTC4x4UnormSrgb";
    case Format::Count: break;
    }
    return "?";
}

}
