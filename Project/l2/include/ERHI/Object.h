#pragma once

namespace ERHI::detail {

class IObject;
struct DeviceState;

void ReleaseObject(DeviceState* device, IObject* object);

class ObjectRef {
public:
    ObjectRef() = default;
    ObjectRef(DeviceState* device, IObject* object) : device_(device), object_(object) {}
    static ObjectRef Borrowed(IObject* object) {
        ObjectRef r(nullptr, object);
        r.borrowed_ = true;
        return r;
    }
    ~ObjectRef() { Reset(); }

    ObjectRef(const ObjectRef&) = delete;
    ObjectRef& operator=(const ObjectRef&) = delete;
    ObjectRef(ObjectRef&& o) noexcept : device_(o.device_), object_(o.object_), borrowed_(o.borrowed_) {
        o.device_ = nullptr;
        o.object_ = nullptr;
        o.borrowed_ = false;
    }
    ObjectRef& operator=(ObjectRef&& o) noexcept {
        if (this != &o) {
            Reset();
            device_ = o.device_;
            object_ = o.object_;
            borrowed_ = o.borrowed_;
            o.device_ = nullptr;
            o.object_ = nullptr;
            o.borrowed_ = false;
        }
        return *this;
    }

    void Reset() {
        if (object_ && !borrowed_) ReleaseObject(device_, object_);
        device_ = nullptr;
        object_ = nullptr;
        borrowed_ = false;
    }
    IObject* Detach() {
        IObject* o = object_;
        device_ = nullptr;
        object_ = nullptr;
        return o;
    }

    IObject* Get() const { return object_; }
    DeviceState* Device() const { return device_; }
    explicit operator bool() const { return object_ != nullptr; }

private:
    DeviceState* device_ = nullptr;
    IObject* object_ = nullptr;
    bool borrowed_ = false;
};

}
