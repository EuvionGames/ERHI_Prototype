
#include "Vk.h"

#include <algorithm>

namespace ERHI::Vulkan {

Swapchain::Swapchain(Device& d, const L1::SwapchainDesc& desc) : device_(d), desc_(desc) { Create(VK_NULL_HANDLE); }

Swapchain::~Swapchain() {
    vkDeviceWaitIdle(device_.Handle());
    DestroyImages();
    for (VkSemaphore s : acquire_) vkDestroySemaphore(device_.Handle(), s, nullptr);
    for (VkSemaphore s : renderDone_) vkDestroySemaphore(device_.Handle(), s, nullptr);
    if (swapchain_) vkDestroySwapchainKHR(device_.Handle(), swapchain_, nullptr);
}

void Swapchain::DestroyImages() {
    for (auto& v : views_) vkDestroyImageView(device_.Handle(), v->view, nullptr);
    views_.clear();
    images_.clear();
}

bool Swapchain::Create(VkSwapchainKHR old) {
    const VkSurfaceKHR surface = static_cast<Surface*>(desc_.surface)->surface;
    VkSurfaceCapabilitiesKHR caps;
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device_.Physical(), surface, &caps);

    uint32_t n = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(device_.Physical(), surface, &n, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(n);
    vkGetPhysicalDeviceSurfaceFormatsKHR(device_.Physical(), surface, &n, formats.data());
    VkSurfaceFormatKHR chosen = formats.empty() ? VkSurfaceFormatKHR{VK_FORMAT_B8G8R8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR}
                                                : formats[0];
    for (VkFormat want : {ToVk(desc_.format), VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM}) {
        auto it = std::find_if(formats.begin(), formats.end(), [&](const VkSurfaceFormatKHR& f) { return f.format == want; });
        if (it != formats.end()) {
            chosen = *it;
            break;
        }
    }

    vkGetPhysicalDeviceSurfacePresentModesKHR(device_.Physical(), surface, &n, nullptr);
    std::vector<VkPresentModeKHR> modes(n);
    vkGetPhysicalDeviceSurfacePresentModesKHR(device_.Physical(), surface, &n, modes.data());
    VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR;
    const VkPresentModeKHR want = desc_.presentMode == PresentMode::Mailbox     ? VK_PRESENT_MODE_MAILBOX_KHR
                                  : desc_.presentMode == PresentMode::Immediate ? VK_PRESENT_MODE_IMMEDIATE_KHR
                                                                                : VK_PRESENT_MODE_FIFO_KHR;
    if (std::find(modes.begin(), modes.end(), want) != modes.end()) {
        mode = want;
    } else if (want != VK_PRESENT_MODE_FIFO_KHR) {
        device_.Report().Warn("Vulkan: that present mode isn't available for this window; using Fifo");
    }

    VkExtent2D extent = caps.currentExtent;
    if (extent.width == 0xFFFFFFFFu) {
        extent = {std::clamp(desc_.size.width, caps.minImageExtent.width, caps.maxImageExtent.width),
                  std::clamp(desc_.size.height, caps.minImageExtent.height, caps.maxImageExtent.height)};
    }
    uint32_t count = std::max(caps.minImageCount + 1, desc_.imageCount);
    if (caps.maxImageCount) count = std::min(count, caps.maxImageCount);

    VkSwapchainCreateInfoKHR ci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    ci.surface = surface;
    ci.minImageCount = count;
    ci.imageFormat = chosen.format;
    ci.imageColorSpace = chosen.colorSpace;
    ci.imageExtent = extent;
    ci.imageArrayLayers = 1;
    ci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ci.preTransform = caps.currentTransform;
    ci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    ci.presentMode = mode;
    ci.clipped = VK_TRUE;
    ci.oldSwapchain = old;
    VkSwapchainKHR created = VK_NULL_HANDLE;
    if (!Check(vkCreateSwapchainKHR(device_.Handle(), &ci, nullptr, &created), "vkCreateSwapchainKHR", device_.Report())) return false;
    if (old) vkDestroySwapchainKHR(device_.Handle(), old, nullptr);
    swapchain_ = created;
    format_ = FromVk(chosen.format);
    extent_ = {extent.width, extent.height};

    vkGetSwapchainImagesKHR(device_.Handle(), swapchain_, &n, nullptr);
    std::vector<VkImage> images(n);
    vkGetSwapchainImagesKHR(device_.Handle(), swapchain_, &n, images.data());
    for (VkImage image : images) {
        auto t = std::make_unique<Texture>();
        t->image = image;
        t->swapchain = true;
        t->desc.format = format_;
        t->desc.width = extent_.width;
        t->desc.height = extent_.height;
        t->desc.usage = L1::TextureUsage::RenderTarget;
        TextureViewDesc vd;
        vd.format = format_;
        vd.mipCount = 1;
        vd.layerCount = 1;
        views_.emplace_back(static_cast<TextureView*>(device_.CreateView(t.get(), vd)));
        images_.push_back(std::move(t));
    }
    VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    while (acquire_.size() < images.size() + 1) {
        VkSemaphore s = VK_NULL_HANDLE;
        vkCreateSemaphore(device_.Handle(), &si, nullptr, &s);
        acquire_.push_back(s);
    }
    while (renderDone_.size() < images.size()) {
        VkSemaphore s = VK_NULL_HANDLE;
        vkCreateSemaphore(device_.Handle(), &si, nullptr, &s);
        renderDone_.push_back(s);
    }
    return true;
}

uint32_t Swapchain::AcquireNext() {
    VkSemaphore s = acquire_[next_];
    next_ = (next_ + 1) % uint32_t(acquire_.size());
    uint32_t index = 0;
    const VkResult r = vkAcquireNextImageKHR(device_.Handle(), swapchain_, ~0ull, s, VK_NULL_HANDLE, &index);
    if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) return ~0u;
    acquired_ = s;
    index_ = index;
    return index;
}

bool Swapchain::Resize(Extent2D size) {
    vkDeviceWaitIdle(device_.Handle());
    desc_.size = size;
    DestroyImages();
    return Create(swapchain_);
}

}
