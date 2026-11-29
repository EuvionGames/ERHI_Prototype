
#include "Explicit.h"

#include <ERHI/Detail/State.h>
#include <ERHI/Instance.h>

namespace ERHI::Explicit {

using namespace detail;

namespace {

class XInstance;

class XAdapter final : public IAdapter {
public:
    XAdapter(L1::Adapter* a, BackendKind kind) : l1_(a), kind_(kind), checklist_(a->Features()) {}
    const AdapterInfo& Info() const override { return l1_->Info(); }
    const FeatureChecklist& Features() const override { return checklist_; }
    const Limits& GetLimits() const override { return l1_->GetLimits(); }
    ListMode DefaultListMode() const override { return ListMode::Recorded; }
    std::unique_ptr<IDevice> CreateDevice(const DeviceCreateInfo& info) override {
        L1::DeviceDesc dd;
        dd.validation = info.reporter->Validation();
        L1::Device* d = l1_->CreateDevice(dd);
        if (!d) return nullptr;
        return std::make_unique<Device>(d, info, kind_);
    }

private:
    L1::Adapter* l1_;
    BackendKind kind_;
    Checklist checklist_;
};

class XInstance final : public IBackendInstance {
public:
    XInstance(std::unique_ptr<L1::Instance> l1, BackendKind kind) : l1_(std::move(l1)), kind_(kind) {}
    std::unique_ptr<ISurface> CreateSurface(const NativeWindow& window) override {
        L1::Surface* s = l1_->CreateSurface(window);
        if (!s) return nullptr;
        return std::make_unique<Surface>(*l1_, s);
    }
    std::vector<std::unique_ptr<IAdapter>> EnumerateAdapters(ISurface* surface) override {
        std::vector<std::unique_ptr<IAdapter>> out;
        for (L1::Adapter* a : l1_->Adapters()) {
            if (surface && !a->CanPresent(static_cast<Surface*>(surface)->l1)) continue;
            out.push_back(std::make_unique<XAdapter>(a, kind_));
        }
        return out;
    }

private:
    std::unique_ptr<L1::Instance> l1_;
    BackendKind kind_;
};

}

BackendEntry MakeBackend(const char* name, BackendKind kind, L1::InstanceFactory factory) {
    BackendEntry e;
    e.name = name;
    e.kind = kind;
    e.interfaceVersion = InterfaceVersion;
    e.create = [factory, kind](const BackendCreateInfo& info) -> std::unique_ptr<IBackendInstance> {
        L1::InstanceCreateInfo ci;
        ci.reporter = info.reporter;
        ci.validation = info.reporter->Validation();
        ci.appName = info.desc->appName;
        std::unique_ptr<L1::Instance> l1 = factory(ci);
        if (!l1) return nullptr;
        return std::make_unique<XInstance>(std::move(l1), kind);
    };
    return e;
}

L1::Device* GetL1Device(const ERHI::Device& device) {
    if (!device) return nullptr;
    auto* d = dynamic_cast<Device*>(device.Internal()->impl.get());
    return d ? &d->L1Device() : nullptr;
}

L1::Buffer* GetL1Buffer(const ERHI::Buffer& buffer) {
    auto* b = dynamic_cast<Buffer*>(static_cast<IObject*>(buffer.Impl()));
    return b ? b->l1 : nullptr;
}

L1::Texture* GetL1Texture(const ERHI::Texture& texture) {
    auto* t = dynamic_cast<Texture*>(static_cast<IObject*>(texture.Impl()));
    return t ? t->l1 : nullptr;
}

}
