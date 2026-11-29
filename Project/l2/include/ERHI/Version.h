#pragma once
#include <cstdint>

namespace ERHI {

inline constexpr uint32_t InterfaceVersion = 1;

struct PackageVersion {
    uint32_t major = 0, minor = 0, patch = 0;
};

PackageVersion GetPackageVersion();

}
