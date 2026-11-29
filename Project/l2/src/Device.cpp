#include "InstanceState.h"

#include <ERHI/CommandList.h>

#include <string>

namespace ERHI {

using namespace detail;

Device::Device() = default;
Device::~Device() {
    if (s_ && s_->liveObjects > 0) {
        s_->reporter->Error("Device destroyed while " + std::to_string(s_->liveObjects.load()) +
                            " of its objects still exist; destroy them first");
    }
}
Device::Device(Device&&) noexcept = default;
Device& Device::operator=(Device&&) noexcept = default;

BackendKind Device::Backend() const { return s_->adapter.backend; }
const AdapterInfo& Device::Adapter() const { return s_->adapter; }
FeatureState Device::State(Feature f) const { return s_->states[static_cast<size_t>(f)]; }
const Limits& Device::GetLimits() const { return s_->limits; }
ListMode Device::DefaultListMode() const { return s_->defaultListMode; }

void Device::WaitIdle() {
    if (s_) s_->impl->WaitIdle();
}


Swapchain Device::CreateSwapchain(const SwapchainDesc& desc) {
    Swapchain result;
    if (!s_) return result;
    const Reporter& r = *s_->reporter;
    if (!desc.surface || !*desc.surface) {
        r.Error("CreateSwapchain: SwapchainDesc::surface is empty");
        return result;
    }
    SurfaceState* surface = desc.surface->Internal();
    if (surface->instance != s_->instance) {
        r.Error("CreateSwapchain: the surface belongs to another instance");
        return result;
    }
    const size_t b = s_->backendIndex;
    if (!surface->tried[b]) {
        surface->tried[b] = true;
        surface->perBackend[b] = s_->instance->backends[b].instance->CreateSurface(surface->window);
    }
    if (!surface->perBackend[b]) {
        r.Error("CreateSwapchain: this backend cannot use the window");
        return result;
    }

    SwapchainDesc d = desc;
    if (d.presentMode == PresentMode::Mailbox && !Has(Feature::PresentMailbox)) {
        r.Warn("PresentMode::Mailbox is Missing on this device; using Fifo");
        d.presentMode = PresentMode::Fifo;
    }
    if (d.presentMode == PresentMode::Immediate && !Has(Feature::PresentImmediate)) {
        r.Warn("PresentMode::Immediate is Missing on this device; using Fifo");
        d.presentMode = PresentMode::Fifo;
    }

    std::unique_ptr<ISwapchain> impl = s_->impl->CreateSwapchain(d, surface->perBackend[b].get());
    if (!impl) return result;
    ++s_->liveObjects;
    result.ref_ = ObjectRef(s_.get(), impl.release());
    return result;
}

RenderPass Device::CreateRenderPass(const RenderPassDesc& desc) {
    RenderPass result;
    if (!s_) return result;
    const Reporter& r = *s_->reporter;
    if (desc.colors.size() > s_->limits[Limit::MaxColorAttachments]) {
        r.Error("CreateRenderPass: more colour attachments than MaxColorAttachments");
        return result;
    }
    for (const AttachmentDesc& a : desc.colors) {
        if (a.format == Format::Unknown || GetFormatInfo(a.format).depth) {
            r.Error("CreateRenderPass: a colour attachment needs a colour format");
            return result;
        }
        if (a.samples > 1 && !Has(Feature::Multisampling)) {
            r.Error("CreateRenderPass: Multisampling is Missing on this device");
            return result;
        }
    }
    if (desc.depthStencil.format != Format::Unknown && !GetFormatInfo(desc.depthStencil.format).depth) {
        r.Error("CreateRenderPass: the depth attachment needs a depth format");
        return result;
    }
    std::unique_ptr<IRenderPass> impl = s_->impl->CreateRenderPass(desc);
    if (!impl) return result;
    ++s_->liveObjects;
    result.ref_ = ObjectRef(s_.get(), impl.release());
    return result;
}

void Device::BeginFrame() {
    if (!s_) return;
    if (s_->inFrame) {
        s_->reporter->Error("BeginFrame called twice without EndFrame");
        return;
    }
    s_->inFrame = true;
    s_->impl->BeginFrame(s_->frame);
}

void Device::EndFrame() {
    if (!s_) return;
    if (!s_->inFrame) {
        s_->reporter->Error("EndFrame without BeginFrame");
        return;
    }
    s_->impl->EndFrame(s_->frame);
    s_->inFrame = false;
    ++s_->frame;
}

uint64_t Device::FrameIndex() const { return s_ ? s_->frame : 0; }

CommandList Device::BeginList(ListMode mode, const char* name) {
    CommandList result;
    if (!s_) return result;
    if (mode == ListMode::BackendDefault) mode = s_->defaultListMode;
    if (mode == ListMode::Recorded && !Has(Feature::RecordedLists)) {
        s_->reporter->Error("BeginList: Recorded lists are Missing on this device; use Immediate");
        return result;
    }
    std::unique_ptr<ICommandList> impl = s_->impl->BeginList(mode, name);
    if (!impl) return result;
    ++s_->liveObjects;
    result.ref_ = ObjectRef(s_.get(), impl.release());
    if (mode == ListMode::Immediate) {
        result.immediate_ = true;
        ++s_->openImmediate;
    }
    return result;
}

void Device::Submit(CommandList&& list) {
    if (!s_ || !list) return;
    if (list.ref_.Device() != s_.get()) {
        s_->reporter->Error("Submit: the list belongs to another device");
        return;
    }
    if (list.inPass_) {
        s_->reporter->Error("Submit: the list still has an open render pass; call EndRenderPass first");
        return;
    }
    if (!list.immediate_ && s_->openImmediate > 0) {
        s_->reporter->Error("Submit: a Recorded list while an Immediate list is open; use ExecuteLists on it");
        return;
    }
    if (list.immediate_) {
        list.immediate_ = false;
        --s_->openImmediate;
    }
    --s_->liveObjects;
    ICommandList* l = static_cast<ICommandList*>(list.ref_.Detach());
    ICommandList* const lists[] = {l};
    s_->impl->Submit(lists);
}


void Device::Suspend(Surface& surface) {
    if (!s_ || !surface) return;
    ISurface* native = surface.Internal()->perBackend[s_->backendIndex].get();
    if (native) s_->impl->Suspend(native);
    if (s_->events) s_->events(Event::Suspended, "");
}

bool Device::Resume(Surface& surface, const NativeWindow& window) {
    if (!s_ || !surface) return false;
    surface.Internal()->window = window;
    ISurface* native = surface.Internal()->perBackend[s_->backendIndex].get();
    const bool ok = native && s_->impl->Resume(native, window);
    if (!ok) s_->reporter->Error("Resume: the backend could not use the new window");
    if (s_->events) s_->events(ok ? Event::Resumed : Event::SurfaceLost, "");
    return ok;
}


void Device::Report(Severity severity, std::string_view message) const {
    if (s_) s_->reporter->Send(severity, message);
}

}
