
#include "Explicit.h"

namespace ERHI::Explicit {

using namespace detail;

std::unique_ptr<ISwapchain> Device::CreateSwapchain(const SwapchainDesc& desc, ISurface* surface) {
    auto s = std::make_unique<Swapchain>(*this, static_cast<Surface*>(surface)->l1, desc);
    if (!s->Valid()) return nullptr;
    return s;
}

Swapchain::Swapchain(Device& d, L1::Surface* surface, const SwapchainDesc& desc)
    : device_(d), surface_(surface), desc_(desc), extent_(desc.size) {
    L1::SwapchainDesc sd;
    sd.surface = surface_;
    sd.presentQueue = device_.L1Device().GetQueue(L1::QueueRole::Graphics);
    sd.size = desc.size;
    sd.format = desc.format;
    sd.presentMode = desc.presentMode;
    l1_ = device_.L1Device().CreateSwapchain(sd);
    if (!l1_) {
        device_.Report().Error("ERHI_Explicit: the swapchain could not be created");
        return;
    }
    Build();
}

Swapchain::~Swapchain() {
    device_.WaitIdle();
    Release();
    if (l1_) device_.L1Device().DestroySwapchain(l1_);
}

void Swapchain::Release() {
    framebuffers_.clear();
    images_.clear();
    depth_.reset();
}

void Swapchain::Build() {
    format_ = l1_->GetFormat();
    extent_ = l1_->Extent();
    RenderPassDesc rp;
    rp.colors = {{format_, desc_.load, StoreOp::Store}};
    if (desc_.depthFormat != Format::Unknown) rp.depthStencil = {desc_.depthFormat, LoadOp::Clear, StoreOp::DontCare};
    rp.name = desc_.name.empty() ? "swapchain" : desc_.name;
    pass_ = std::make_unique<RenderPass>(rp);

    if (desc_.depthFormat != Format::Unknown) {
        TextureDesc td;
        td.format = desc_.depthFormat;
        td.width = extent_.width;
        td.height = extent_.height;
        td.bind = TextureBind::DepthStencil;
        td.name = "swapchain depth";
        depth_.reset(device_.MakeTexture(td, false));
    }
    for (uint32_t i = 0; i < l1_->ImageCount(); ++i) {
        auto t = std::make_unique<Texture>(device_);
        t->desc.format = format_;
        t->desc.width = extent_.width;
        t->desc.height = extent_.height;
        t->desc.bind = TextureBind::RenderTarget;
        t->desc.name = "window";
        t->l1 = l1_->Image(i);
        t->swapchainImage = true;
        TextureViewDesc vd;
        vd.format = format_;
        vd.mipCount = 1;
        vd.layerCount = 1;
        t->defaultView = std::make_unique<TextureView>(*t, vd);
        t->defaultView->l1 = l1_->ImageView(i);
        t->defaultView->ownsL1 = false;

        auto fb = std::make_unique<Framebuffer>();
        fb->colors = {t->defaultView.get()};
        fb->depth = depth_ ? depth_->defaultView.get() : nullptr;
        fb->extent = extent_;
        framebuffers_.push_back(std::move(fb));
        images_.push_back(std::move(t));
    }
}

bool Swapchain::AcquireNext() {
    if (!l1_ || extent_.width == 0 || extent_.height == 0) return false;
    uint32_t i = l1_->AcquireNext();
    if (i == ~0u) {
        Resize(extent_);
        i = l1_->AcquireNext();
        if (i == ~0u) return false;
    }
    index_ = i;
    images_[index_]->layout = L1::Layout::Undefined;
    device_.SetPendingAcquire(this);
    return true;
}

void Swapchain::Present() { device_.PresentSwapchain(*this); }

void Swapchain::Resize(Extent2D size) {
    if (size.width == 0 || size.height == 0) {
        extent_ = size;
        return;
    }
    device_.WaitIdle();
    Release();
    l1_->Resize(size);
    Build();
}

}
