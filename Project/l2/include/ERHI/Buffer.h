#pragma once
#include <ERHI/Object.h>

#include <cstdint>
#include <string>

namespace ERHI {

enum class Usage : uint8_t {
    Immutable,
    Default,
    Dynamic,
    Staging,
};

namespace BindFlags {
inline constexpr uint32_t Vertex = 1u << 0;
inline constexpr uint32_t Index = 1u << 1;
inline constexpr uint32_t Uniform = 1u << 2;
inline constexpr uint32_t Storage = 1u << 3;
inline constexpr uint32_t Indirect = 1u << 4;
}

enum class MapMode : uint8_t {
    WriteDiscard,
    Read,
};

struct BufferDesc {
    uint64_t size = 0;
    Usage usage = Usage::Default;
    uint32_t bind = 0;
    const void* initialData = nullptr;
    std::string name;
};

class Buffer {
public:
    Buffer() = default;
    explicit operator bool() const { return bool(ref_); }
    const BufferDesc& Desc() const;

    detail::IObject* Impl() const { return ref_.Get(); }

private:
    friend class Device;
    detail::ObjectRef ref_;
};

enum class IndexType : uint8_t { UInt16, UInt32 };

}
