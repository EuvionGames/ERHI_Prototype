#include "Vk.h"

#include <string>

namespace ERHI::Vulkan {

VkFormat ToVk(Format f) {
    switch (f) {
    case Format::R8Unorm: return VK_FORMAT_R8_UNORM;
    case Format::RG8Unorm: return VK_FORMAT_R8G8_UNORM;
    case Format::RGBA8Unorm: return VK_FORMAT_R8G8B8A8_UNORM;
    case Format::RGBA8UnormSrgb: return VK_FORMAT_R8G8B8A8_SRGB;
    case Format::BGRA8Unorm: return VK_FORMAT_B8G8R8A8_UNORM;
    case Format::BGRA8UnormSrgb: return VK_FORMAT_B8G8R8A8_SRGB;
    case Format::R8Uint: return VK_FORMAT_R8_UINT;
    case Format::RGBA8Uint: return VK_FORMAT_R8G8B8A8_UINT;
    case Format::R16Float: return VK_FORMAT_R16_SFLOAT;
    case Format::RG16Float: return VK_FORMAT_R16G16_SFLOAT;
    case Format::RGBA16Float: return VK_FORMAT_R16G16B16A16_SFLOAT;
    case Format::R16Uint: return VK_FORMAT_R16_UINT;
    case Format::RG16Uint: return VK_FORMAT_R16G16_UINT;
    case Format::R32Float: return VK_FORMAT_R32_SFLOAT;
    case Format::RG32Float: return VK_FORMAT_R32G32_SFLOAT;
    case Format::RGB32Float: return VK_FORMAT_R32G32B32_SFLOAT;
    case Format::RGBA32Float: return VK_FORMAT_R32G32B32A32_SFLOAT;
    case Format::R32Uint: return VK_FORMAT_R32_UINT;
    case Format::RG32Uint: return VK_FORMAT_R32G32_UINT;
    case Format::RGBA32Uint: return VK_FORMAT_R32G32B32A32_UINT;
    case Format::RGB10A2Unorm: return VK_FORMAT_A2B10G10R10_UNORM_PACK32;
    case Format::RG11B10Float: return VK_FORMAT_B10G11R11_UFLOAT_PACK32;
    case Format::D16Unorm: return VK_FORMAT_D16_UNORM;
    case Format::D24UnormS8Uint: return VK_FORMAT_D24_UNORM_S8_UINT;
    case Format::D32Float: return VK_FORMAT_D32_SFLOAT;
    case Format::D32FloatS8Uint: return VK_FORMAT_D32_SFLOAT_S8_UINT;
    case Format::BC1RGBAUnorm: return VK_FORMAT_BC1_RGBA_UNORM_BLOCK;
    case Format::BC1RGBAUnormSrgb: return VK_FORMAT_BC1_RGBA_SRGB_BLOCK;
    case Format::BC3RGBAUnorm: return VK_FORMAT_BC3_UNORM_BLOCK;
    case Format::BC3RGBAUnormSrgb: return VK_FORMAT_BC3_SRGB_BLOCK;
    case Format::BC4RUnorm: return VK_FORMAT_BC4_UNORM_BLOCK;
    case Format::BC5RGUnorm: return VK_FORMAT_BC5_UNORM_BLOCK;
    case Format::BC7RGBAUnorm: return VK_FORMAT_BC7_UNORM_BLOCK;
    case Format::BC7RGBAUnormSrgb: return VK_FORMAT_BC7_SRGB_BLOCK;
    case Format::ETC2RGB8Unorm: return VK_FORMAT_ETC2_R8G8B8_UNORM_BLOCK;
    case Format::ETC2RGB8UnormSrgb: return VK_FORMAT_ETC2_R8G8B8_SRGB_BLOCK;
    case Format::ETC2RGBA8Unorm: return VK_FORMAT_ETC2_R8G8B8A8_UNORM_BLOCK;
    case Format::ETC2RGBA8UnormSrgb: return VK_FORMAT_ETC2_R8G8B8A8_SRGB_BLOCK;
    case Format::ASTC4x4Unorm: return VK_FORMAT_ASTC_4x4_UNORM_BLOCK;
    case Format::ASTC4x4UnormSrgb: return VK_FORMAT_ASTC_4x4_SRGB_BLOCK;
    default: return VK_FORMAT_UNDEFINED;
    }
}

Format FromVk(VkFormat f) {
    for (int i = 1; i < int(Format::Count); ++i) {
        if (ToVk(Format(i)) == f) return Format(i);
    }
    return Format::Unknown;
}

VkImageAspectFlags AspectOf(Format f) {
    const FormatInfo i = GetFormatInfo(f);
    if (!i.depth) return VK_IMAGE_ASPECT_COLOR_BIT;
    return VK_IMAGE_ASPECT_DEPTH_BIT | (i.stencil ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
}

bool Check(VkResult r, const char* what, const Reporter& reporter) {
    if (r == VK_SUCCESS) return true;
    reporter.Error(std::string("Vulkan: ") + what + " failed (VkResult " + std::to_string(int(r)) + ")");
    return false;
}

}
