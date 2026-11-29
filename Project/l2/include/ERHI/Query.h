#pragma once
#include <ERHI/Object.h>

#include <cstdint>
#include <string>

namespace ERHI {

enum class QueryType : uint8_t {
    Occlusion,
    Timestamp,
};

class Query {
public:
    Query() = default;
    explicit operator bool() const { return bool(ref_); }
    QueryType Type() const { return type_; }

    detail::IObject* Impl() const { return ref_.Get(); }

private:
    friend class Device;
    detail::ObjectRef ref_;
    QueryType type_ = QueryType::Occlusion;
};

}
