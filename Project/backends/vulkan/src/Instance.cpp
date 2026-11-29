
#include "Vk.h"

#if defined(_WIN32)
#include <windows.h>
#endif


#include <cstring>
#include <string>

namespace ERHI::Vulkan {

namespace {

VKAPI_ATTR VkBool32 VKAPI_CALL OnMessage(VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT,
                                         const VkDebugUtilsMessengerCallbackDataEXT* data, void* user) {
    const auto* r = static_cast<const Reporter*>(user);
    const std::string text = std::string("Vulkan: ") + data->pMessage;
    if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) {
        r->Error(text);
    } else if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) {
        r->Warn(text);
    }
    return VK_FALSE;
}

class Checklist final : public FeatureChecklist {
public:
    explicit Checklist(const VkPhysicalDeviceFeatures& f) : f_(f) {}
    FeatureState MemoryAliasing() const override { return FeatureState::Native; }
    FeatureState Compute() const override { return FeatureState::Native; }
    FeatureState StorageResources() const override { return FeatureState::Native; }
    FeatureState BaseVertex() const override { return FeatureState::Native; }
    FeatureState BaseInstance() const override { return FeatureState::Native; }
    FeatureState OcclusionQueries() const override { return FeatureState::Native; }
    FeatureState TimestampQueries() const override { return FeatureState::Native; }
    FeatureState TextureCopy() const override { return FeatureState::Native; }
    FeatureState Blit() const override { return FeatureState::Native; }
    FeatureState Multisampling() const override { return FeatureState::Native; }
    FeatureState TransientAttachments() const override { return FeatureState::Native; }
    FeatureState AnisotropicFiltering() const override { return Has(f_.samplerAnisotropy); }
    FeatureState CubeMapArrays() const override { return Has(f_.imageCubeArray); }
    FeatureState BorderClamp() const override { return FeatureState::Native; }
    FeatureState FloatRenderTargets() const override { return FeatureState::Native; }
    FeatureState DepthClamp() const override { return Has(f_.depthClamp); }
    FeatureState TextureBC() const override { return Has(f_.textureCompressionBC); }
    FeatureState TextureETC2() const override { return Has(f_.textureCompressionETC2); }
    FeatureState TextureASTC() const override { return Has(f_.textureCompressionASTC_LDR); }
    FeatureState PresentMailbox() const override { return FeatureState::Native; }
    FeatureState PresentImmediate() const override { return FeatureState::Native; }
    FeatureState Windowless() const override { return FeatureState::Native; }

private:
    static FeatureState Has(VkBool32 b) { return b ? FeatureState::Native : FeatureState::Missing; }
    VkPhysicalDeviceFeatures f_;
};

class Adapter final : public L1::Adapter {
public:
    Adapter(VkInstance instance, const AdapterCaps& caps, const Reporter& r, bool debugUtils)
        : instance_(instance), caps_(caps), reporter_(r), debugUtils_(debugUtils), checklist_(caps.features) {
        const VkPhysicalDeviceProperties& p = caps.properties;
        info_.backend = BackendKind::Vulkan;
        info_.name = p.deviceName;
        info_.vendor = std::to_string(p.vendorID);
        info_.apiVersion = "Vulkan " + std::to_string(VK_API_VERSION_MAJOR(p.apiVersion)) + "." +
                           std::to_string(VK_API_VERSION_MINOR(p.apiVersion)) + "." +
                           std::to_string(VK_API_VERSION_PATCH(p.apiVersion));
        info_.type = p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU   ? AdapterType::Discrete
                     : p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? AdapterType::Integrated
                     : p.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU          ? AdapterType::Software
                                                                            : AdapterType::Unknown;
        const VkPhysicalDeviceLimits& l = p.limits;
        limits_[Limit::MaxTextureSize2D] = l.maxImageDimension2D;
        limits_[Limit::MaxTextureSizeCube] = l.maxImageDimensionCube;
        limits_[Limit::MaxTextureLayers] = l.maxImageArrayLayers;
        limits_[Limit::MaxColorAttachments] = l.maxColorAttachments;
        limits_[Limit::MaxVertexAttributes] = l.maxVertexInputAttributes;
        limits_[Limit::MaxVertexBuffers] = l.maxVertexInputBindings;
        limits_[Limit::MaxUniformBufferSize] = l.maxUniformBufferRange;
        limits_[Limit::MaxConstantsSize] = std::min<uint32_t>(l.maxPushConstantsSize, 128);
        limits_[Limit::MaxSamples] = 8;
        limits_[Limit::MaxAnisotropy] = uint32_t(l.maxSamplerAnisotropy);
        limits_[Limit::MaxBoundTextures] = std::min<uint32_t>(l.maxPerStageDescriptorSampledImages, 32);
    }
    const AdapterInfo& Info() const override { return info_; }
    const FeatureChecklist& Features() const override { return checklist_; }
    const Limits& GetLimits() const override { return limits_; }
    uint32_t QueueCount(L1::QueueRole role) const override { return role == L1::QueueRole::Graphics ? 1 : 0; }
    bool CanPresent(L1::Surface* surface) const override {
        VkBool32 ok = VK_FALSE;
        vkGetPhysicalDeviceSurfaceSupportKHR(caps_.physical, caps_.graphicsFamily, static_cast<Surface*>(surface)->surface, &ok);
        return ok == VK_TRUE;
    }

    L1::Device* CreateDevice(const L1::DeviceDesc&) override {
        const float priority = 1.0f;
        VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        q.queueFamilyIndex = caps_.graphicsFamily;
        q.queueCount = 1;
        q.pQueuePriorities = &priority;

        VkPhysicalDeviceVulkan13Features v13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
        v13.dynamicRendering = VK_TRUE;
        v13.synchronization2 = VK_TRUE;
        VkPhysicalDeviceVulkan12Features v12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
        v12.timelineSemaphore = VK_TRUE;
        v12.hostQueryReset = VK_TRUE;
        v12.pNext = &v13;
        VkPhysicalDeviceFeatures2 f2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        f2.features = caps_.features;
        f2.pNext = &v12;

        const char* extensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
        VkDeviceCreateInfo ci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        ci.pNext = &f2;
        ci.queueCreateInfoCount = 1;
        ci.pQueueCreateInfos = &q;
        ci.enabledExtensionCount = 1;
        ci.ppEnabledExtensionNames = extensions;
        VkDevice device = VK_NULL_HANDLE;
        if (!Check(vkCreateDevice(caps_.physical, &ci, nullptr, &device), "vkCreateDevice", reporter_)) return nullptr;
        volkLoadDevice(device);
        return new Device(instance_, caps_, device, reporter_, debugUtils_);
    }

private:
    VkInstance instance_;
    AdapterCaps caps_;
    const Reporter& reporter_;
    bool debugUtils_;
    Checklist checklist_;
    AdapterInfo info_;
    Limits limits_;
};

class Instance final : public L1::Instance {
public:
    Instance(VkInstance i, VkDebugUtilsMessengerEXT m, const Reporter& r, bool debugUtils)
        : instance_(i), messenger_(m), reporter_(r) {
        uint32_t n = 0;
        vkEnumeratePhysicalDevices(instance_, &n, nullptr);
        std::vector<VkPhysicalDevice> physical(n);
        vkEnumeratePhysicalDevices(instance_, &n, physical.data());
        for (VkPhysicalDevice pd : physical) {
            AdapterCaps c{};
            c.physical = pd;
            vkGetPhysicalDeviceProperties(pd, &c.properties);
            if (c.properties.apiVersion < VK_API_VERSION_1_3) {
                reporter_.Info(std::string("Vulkan: ") + c.properties.deviceName + " is below Vulkan 1.3; skipped");
                continue;
            }
            vkGetPhysicalDeviceFeatures(pd, &c.features);
            vkGetPhysicalDeviceMemoryProperties(pd, &c.memory);
            uint32_t families = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(pd, &families, nullptr);
            std::vector<VkQueueFamilyProperties> props(families);
            vkGetPhysicalDeviceQueueFamilyProperties(pd, &families, props.data());
            c.graphicsFamily = ~0u;
            for (uint32_t f = 0; f < families; ++f) {
                if (props[f].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
                    c.graphicsFamily = f;
                    break;
                }
            }
            if (c.graphicsFamily == ~0u) continue;
            adapters_.push_back(std::make_unique<Adapter>(instance_, c, reporter_, debugUtils));
        }
    }
    ~Instance() override {
        adapters_.clear();
        if (messenger_) vkDestroyDebugUtilsMessengerEXT(instance_, messenger_, nullptr);
        vkDestroyInstance(instance_, nullptr);
    }
    std::vector<L1::Adapter*> Adapters() override {
        std::vector<L1::Adapter*> out;
        for (auto& a : adapters_) out.push_back(a.get());
        return out;
    }
    L1::Surface* CreateSurface(const NativeWindow& window) override {
        auto s = std::make_unique<Surface>();
        s->instance = instance_;
#if defined(VK_USE_PLATFORM_WIN32_KHR)
        if (window.kind != NativeWindow::Kind::Win32) return nullptr;
        VkWin32SurfaceCreateInfoKHR ci{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
        ci.hwnd = static_cast<HWND>(window.handle);
        ci.hinstance = window.instance ? static_cast<HINSTANCE>(window.instance) : GetModuleHandleA(nullptr);
        if (!Check(vkCreateWin32SurfaceKHR(instance_, &ci, nullptr, &s->surface), "vkCreateWin32SurfaceKHR", reporter_)) return nullptr;
#elif defined(VK_USE_PLATFORM_ANDROID_KHR)
        if (window.kind != NativeWindow::Kind::Android) return nullptr;
        VkAndroidSurfaceCreateInfoKHR ci{VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR};
        ci.window = static_cast<ANativeWindow*>(window.handle);
        if (!Check(vkCreateAndroidSurfaceKHR(instance_, &ci, nullptr, &s->surface), "vkCreateAndroidSurfaceKHR", reporter_)) return nullptr;
#else
        (void)window;
        return nullptr;
#endif
        return s.release();
    }
    void DestroySurface(L1::Surface* s) override { delete s; }

private:
    VkInstance instance_;
    VkDebugUtilsMessengerEXT messenger_;
    const Reporter& reporter_;
    std::vector<std::unique_ptr<Adapter>> adapters_;
};

bool HasLayer(const char* name) {
    uint32_t n = 0;
    vkEnumerateInstanceLayerProperties(&n, nullptr);
    std::vector<VkLayerProperties> layers(n);
    vkEnumerateInstanceLayerProperties(&n, layers.data());
    for (const auto& l : layers) {
        if (std::strcmp(l.layerName, name) == 0) return true;
    }
    return false;
}

bool HasExtension(const char* name) {
    uint32_t n = 0;
    vkEnumerateInstanceExtensionProperties(nullptr, &n, nullptr);
    std::vector<VkExtensionProperties> ext(n);
    vkEnumerateInstanceExtensionProperties(nullptr, &n, ext.data());
    for (const auto& e : ext) {
        if (std::strcmp(e.extensionName, name) == 0) return true;
    }
    return false;
}

}

std::unique_ptr<L1::Instance> CreateInstance(const L1::InstanceCreateInfo& info) {
    const Reporter& r = *info.reporter;
    if (volkInitialize() != VK_SUCCESS) {
        r.Info("Vulkan: no Vulkan driver on this system");
        return nullptr;
    }
    std::vector<const char*> extensions = {VK_KHR_SURFACE_EXTENSION_NAME};
#if defined(VK_USE_PLATFORM_WIN32_KHR)
    extensions.push_back(VK_KHR_WIN32_SURFACE_EXTENSION_NAME);
#elif defined(VK_USE_PLATFORM_ANDROID_KHR)
    extensions.push_back(VK_KHR_ANDROID_SURFACE_EXTENSION_NAME);
#endif
    const bool debugUtils = HasExtension(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    if (debugUtils) extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    std::vector<const char*> layers;
    const bool validation = info.validation && HasLayer("VK_LAYER_KHRONOS_validation");
    if (validation) layers.push_back("VK_LAYER_KHRONOS_validation");
    if (info.validation && !validation) r.Info("Vulkan: the validation layer isn't installed; running without it");

    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = info.appName;
    app.pEngineName = "ERHI";
    app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ci.pApplicationInfo = &app;
    ci.enabledExtensionCount = uint32_t(extensions.size());
    ci.ppEnabledExtensionNames = extensions.data();
    ci.enabledLayerCount = uint32_t(layers.size());
    ci.ppEnabledLayerNames = layers.data();
    VkInstance instance = VK_NULL_HANDLE;
    if (!Check(vkCreateInstance(&ci, nullptr, &instance), "vkCreateInstance", r)) return nullptr;
    volkLoadInstance(instance);

    VkDebugUtilsMessengerEXT messenger = VK_NULL_HANDLE;
    if (debugUtils && validation) {
        VkDebugUtilsMessengerCreateInfoEXT mi{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
        mi.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        mi.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                         VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        mi.pfnUserCallback = OnMessage;
        mi.pUserData = const_cast<Reporter*>(&r);
        vkCreateDebugUtilsMessengerEXT(instance, &mi, nullptr, &messenger);
    }
    return std::make_unique<Instance>(instance, messenger, r, debugUtils);
}

}
