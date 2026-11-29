#include <ERHI/CommandList.h>
#include <ERHI/Detail/State.h>

#include <memory>
#include <string>

namespace ERHI {
namespace detail {

void ReleaseObject(DeviceState* device, IObject* object) {
    if (!object) return;
    if (device && device->impl) {
        --device->liveObjects;
        device->impl->Release(std::unique_ptr<IObject>(object));
    } else {
        delete object;
    }
}

template <class T>
static T* As(IObject* o) {
    return static_cast<T*>(o);
}

}

using namespace detail;


const RenderPassDesc& RenderPass::Desc() const { return As<IRenderPass>(ref_.Get())->Desc(); }
Extent2D Framebuffer::Extent() const { return As<IFramebuffer>(ref_.Get())->Extent(); }


Extent2D Swapchain::Extent() const { return As<ISwapchain>(ref_.Get())->Extent(); }
Format Swapchain::GetFormat() const { return As<ISwapchain>(ref_.Get())->GetFormat(); }
PresentMode Swapchain::GetPresentMode() const { return As<ISwapchain>(ref_.Get())->GetPresentMode(); }

const RenderPass& Swapchain::GetRenderPass() const {
    pass_.ref_ = ObjectRef::Borrowed(As<ISwapchain>(ref_.Get())->GetRenderPass());
    return pass_;
}

const Framebuffer& Swapchain::CurrentFramebuffer() const {
    framebuffer_.ref_ = ObjectRef::Borrowed(As<ISwapchain>(ref_.Get())->CurrentFramebuffer());
    return framebuffer_;
}

bool Swapchain::AcquireNext() { return ref_ && As<ISwapchain>(ref_.Get())->AcquireNext(); }
void Swapchain::Present() {
    if (ref_) As<ISwapchain>(ref_.Get())->Present();
}
void Swapchain::Resize(Extent2D size) {
    if (ref_) As<ISwapchain>(ref_.Get())->Resize(size);
}


CommandList::~CommandList() {
    if (immediate_ && ref_) --ref_.Device()->openImmediate;
}

CommandList::CommandList(CommandList&& o) noexcept { *this = std::move(o); }

CommandList& CommandList::operator=(CommandList&& o) noexcept {
    if (this == &o) return *this;
    if (immediate_ && ref_) --ref_.Device()->openImmediate;
    ref_ = std::move(o.ref_);
    inPass_ = o.inPass_;
    hasPipeline_ = o.hasPipeline_;
    pipelineSignature_ = o.pipelineSignature_;
    requiredVertexBuffers_ = o.requiredVertexBuffers_;
    needsConstants_ = o.needsConstants_;
    needsBinding_ = o.needsBinding_;
    committedSignature_ = o.committedSignature_;
    boundVertexBuffers_ = o.boundVertexBuffers_;
    indexBound_ = o.indexBound_;
    constantsSet_ = o.constantsSet_;
    hasComputePipeline_ = o.hasComputePipeline_;
    needsComputeBinding_ = o.needsComputeBinding_;
    computeSignature_ = o.computeSignature_;
    committedComputeSignature_ = o.committedComputeSignature_;
    immediate_ = o.immediate_;
    o.immediate_ = false;
    return *this;
}


static const Reporter& R(const ObjectRef& r) { return *r.Device()->reporter; }

ListMode CommandList::Mode() const { return As<ICommandList>(ref_.Get())->Mode(); }

void CommandList::BeginRenderPass(const RenderPass& pass, const Framebuffer& framebuffer,
                                  std::span<const ClearValue> clears) {
    if (!ref_) return;
    if (inPass_) {
        R(ref_).Error("BeginRenderPass: a render pass is already open in this list");
        return;
    }
    if (!pass || !framebuffer) {
        R(ref_).Error("BeginRenderPass: empty render pass or framebuffer");
        return;
    }
    inPass_ = true;
    As<ICommandList>(ref_.Get())->BeginRenderPass(As<IRenderPass>(pass.Impl()), As<IFramebuffer>(framebuffer.Impl()),
                                                  clears);
}

void CommandList::EndRenderPass() {
    if (!ref_) return;
    if (!inPass_) {
        R(ref_).Error("EndRenderPass without BeginRenderPass");
        return;
    }
    inPass_ = false;
    As<ICommandList>(ref_.Get())->EndRenderPass();
}

void CommandList::SetViewport(const Viewport& v) {
    if (ref_) As<ICommandList>(ref_.Get())->SetViewport(v);
}
void CommandList::SetScissor(const Rect2D& s) {
    if (ref_) As<ICommandList>(ref_.Get())->SetScissor(s);
}
void CommandList::BeginRegion(const char* name) {
    if (ref_) As<ICommandList>(ref_.Get())->BeginRegion(name ? name : "");
}
void CommandList::EndRegion() {
    if (ref_) As<ICommandList>(ref_.Get())->EndRegion();
}

}
