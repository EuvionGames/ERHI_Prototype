#pragma once
#include <cstdint>
#include <functional>
#include <string_view>

namespace ERHI {

enum class Severity : uint8_t { Info, Warning, Error };

using MessageCallback = std::function<void(Severity, std::string_view)>;

const char* ToString(Severity);

}
