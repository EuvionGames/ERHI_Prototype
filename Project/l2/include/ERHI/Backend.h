#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace ERHI {

enum class BackendKind : uint8_t { Null, GL, Vulkan, D3D12, Metal, WebGPU };
const char* ToString(BackendKind);

enum class AdapterType : uint8_t { Unknown, Discrete, Integrated, Software };

struct AdapterInfo {
    BackendKind backend = BackendKind::Null;
    AdapterType type = AdapterType::Unknown;
    std::string name;
    std::string vendor;
    std::string apiVersion;
};

namespace detail {
class IBackendInstance;
struct BackendCreateInfo;
}

struct BackendEntry {
    const char* name = "";
    BackendKind kind = BackendKind::Null;
    uint32_t interfaceVersion = 0;
    std::function<std::unique_ptr<detail::IBackendInstance>(const detail::BackendCreateInfo&)> create;
};

}
