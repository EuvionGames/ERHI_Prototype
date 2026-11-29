#pragma once

#include <ERHI/Detail/Backend.h>
#include <ERHI/Types.h>
#include <ERHI/Window.h>

#include <memory>

namespace ERHI::GL {

enum class Flavor : uint8_t { Desktop, ES, Web };

class PlatformSurface {
public:
    virtual ~PlatformSurface() = default;
    virtual Extent2D Size() const = 0;
    virtual void SetSize(Extent2D) {}
    virtual void Suspend() {}
    virtual bool Resume(const NativeWindow&) { return true; }
};

class Context {
public:
    virtual ~Context() = default;
    virtual Flavor GetFlavor() const = 0;
    virtual bool MakeCurrent(PlatformSurface* target) = 0;
    virtual void Swap(PlatformSurface* target) = 0;
    virtual bool CanSetSwapInterval() const = 0;
    virtual void SetSwapInterval(PlatformSurface* target, int interval) = 0;
    virtual void* NativeHandle() const = 0;
    virtual bool SharesAcrossWindows() const = 0;
};

std::unique_ptr<PlatformSurface> CreatePlatformSurface(const NativeWindow& window, std::unique_ptr<Context>& context,
                                                       const detail::Reporter& r);

std::unique_ptr<Context> CreateWindowlessContext(const detail::Reporter& r);

}
