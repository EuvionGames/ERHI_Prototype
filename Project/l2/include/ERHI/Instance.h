#pragma once
#include <ERHI/Backend.h>
#include <ERHI/Device.h>
#include <ERHI/Features.h>
#include <ERHI/Limits.h>
#include <ERHI/Message.h>
#include <ERHI/Window.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace ERHI {

namespace detail {
struct InstanceState;
struct SurfaceState;
struct AdapterRecord;
}

struct InstanceDesc {
    std::vector<BackendEntry> backends;
    MessageCallback messages;
    bool validation = true;
    const char* appName = "ERHI app";
};

class Surface {
public:
    Surface();
    ~Surface();
    Surface(Surface&&) noexcept;
    Surface& operator=(Surface&&) noexcept;

    explicit operator bool() const { return s_ != nullptr; }
    const NativeWindow& Window() const;

    detail::SurfaceState* Internal() const { return s_.get(); }

private:
    friend class Instance;
    std::unique_ptr<detail::SurfaceState> s_;
};

class Adapter {
public:
    const AdapterInfo& Info() const;
    const FeatureChecklist& Features() const;
    const Limits& GetLimits() const;

private:
    friend class Instance;
    explicit Adapter(const detail::AdapterRecord* r) : r_(r) {}
    const detail::AdapterRecord* r_;
};

struct DeviceDesc {
    const Surface* surface = nullptr;
    const Adapter* adapter = nullptr;
    std::vector<FeatureRequest> features;
    std::vector<LimitRequest> limits;
    uint32_t framesInFlight = 2;
    ListMode defaultListMode = ListMode::BackendDefault;
    std::string pipelineCacheFolder;
    EventCallback events;
};

class Instance {
public:
    Instance();
    ~Instance();
    Instance(Instance&&) noexcept;
    Instance& operator=(Instance&&) noexcept;

    static Instance Create(const InstanceDesc& desc);

    explicit operator bool() const { return s_ != nullptr; }

    Surface CreateSurface(const NativeWindow& window);

    std::vector<Adapter> EnumerateAdapters(const Surface* compatible = nullptr);

    void CreateDevice(const DeviceDesc& desc, std::function<void(Device)> done);

private:
    std::unique_ptr<detail::InstanceState> s_;
};

}
