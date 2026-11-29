#pragma once
#include <cstdint>

namespace ERHI {

struct ModuleInfo {
    const char* name;
    uint32_t interfaceVersion;
};

namespace L2 {
ModuleInfo Module();
}

}
