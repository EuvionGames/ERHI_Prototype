
#include <ERHI/CommandList.h>
#include <ERHI/Detail/State.h>

#include <string>
#include <vector>

namespace ERHI {

using namespace detail;

void CommandList::ExecuteLists(std::span<CommandList> lists) {
    if (!ref_) return;
    const Reporter& r = *ref_.Device()->reporter;
    if (!immediate_) {
        r.Error("ExecuteLists: only an Immediate list executes Recorded lists");
        return;
    }
    if (inPass_) {
        r.Error("ExecuteLists inside a render pass; Recorded lists bring their own passes");
        return;
    }
    std::vector<ICommandList*> raw;
    for (CommandList& l : lists) {
        if (!l) continue;
        if (l.ref_.Device() != ref_.Device() || l.Mode() != ListMode::Recorded || l.inPass_) {
            r.Error("ExecuteLists: every list must be a closed Recorded list of the same device");
            return;
        }
    }
    for (CommandList& l : lists) {
        if (!l) continue;
        --ref_.Device()->liveObjects;
        raw.push_back(static_cast<ICommandList*>(l.ref_.Detach()));
    }
    static_cast<ICommandList*>(ref_.Get())->ExecuteLists(raw);
}


void CommandList::Transition(Texture& t, ResourceState state) {
    if (!ref_ || !t) return;
    if (inPass_) {
        ref_.Device()->reporter->Error("Transition inside a render pass; transition before BeginRenderPass");
        return;
    }
    static_cast<ICommandList*>(ref_.Get())->Transition(static_cast<ITexture*>(t.Impl()), state);
}

void CommandList::Transition(Buffer& b, ResourceState state) {
    if (!ref_ || !b) return;
    if (inPass_) {
        ref_.Device()->reporter->Error("Transition inside a render pass; transition before BeginRenderPass");
        return;
    }
    static_cast<ICommandList*>(ref_.Get())->Transition(static_cast<IBuffer*>(b.Impl()), state);
}


Framebuffer Device::CreateFramebuffer(const FramebufferDesc& desc) {
    Framebuffer result;
    if (!s_) return result;
    const Reporter& r = *s_->reporter;
    auto fail = [&](const std::string& why) {
        r.Error("CreateFramebuffer" + (desc.name.empty() ? std::string() : " '" + desc.name + "'") + ": " + why);
        return Framebuffer{};
    };
    if (!desc.renderPass || !*desc.renderPass) return fail("no render pass");
    const RenderPassDesc& pass = desc.renderPass->Desc();
    if (desc.colors.size() != pass.colors.size()) return fail("one colour view per attachment of the pass");
    if ((pass.depthStencil.format != Format::Unknown) != (desc.depthStencil != nullptr)) {
        return fail("a depth view exactly when the pass has a depth attachment");
    }
    size_t resolvesWanted = 0;
    for (const AttachmentDesc& a : pass.colors) resolvesWanted += a.resolve ? 1 : 0;
    if (desc.resolves.size() != resolvesWanted) return fail("one resolve view per attachment with resolve = true");

    Extent2D extent{};
    std::string problem;
    auto check = [&](const TextureView* v, const AttachmentDesc* a, uint32_t bind, const char* what) {
        if (!v || !*v) {
            problem = std::string("empty ") + what + " view";
            return false;
        }
        auto* view = static_cast<ITextureView*>(v->Impl());
        if (a && view->Desc().format != a->format) problem = std::string(what) + " view format doesn't match the pass";
        else if (a && view->Samples() != a->samples) problem = std::string(what) + " view sample count doesn't match";
        else if (!(view->Bind() & bind)) problem = std::string(what) + " view's texture lacks the TextureBind flag";
        else if (view->Desc().mipCount != 1 || view->Desc().layerCount != 1) problem = std::string(what) + " view must be one mip, one layer";
        else if (extent.width && (view->Extent().width != extent.width || view->Extent().height != extent.height)) {
            problem = "the views differ in size";
        }
        if (!problem.empty()) return false;
        extent = view->Extent();
        return true;
    };
    std::vector<ITextureView*> colors, resolves;
    for (size_t i = 0; i < desc.colors.size(); ++i) {
        if (!check(desc.colors[i], &pass.colors[i], TextureBind::RenderTarget, "colour")) return fail(problem);
        colors.push_back(static_cast<ITextureView*>(desc.colors[i]->Impl()));
    }
    ITextureView* depth = nullptr;
    if (desc.depthStencil) {
        if (!check(desc.depthStencil, &pass.depthStencil, TextureBind::DepthStencil, "depth")) return fail(problem);
        depth = static_cast<ITextureView*>(desc.depthStencil->Impl());
    }
    for (const TextureView* v : desc.resolves) {
        if (!check(v, nullptr, TextureBind::ShaderResource | TextureBind::RenderTarget, "resolve")) return fail(problem);
        resolves.push_back(static_cast<ITextureView*>(v->Impl()));
    }
    std::unique_ptr<IFramebuffer> impl = s_->impl->CreateFramebuffer(
        desc, static_cast<IRenderPass*>(desc.renderPass->Impl()), colors, depth, resolves);
    if (!impl) return result;
    ++s_->liveObjects;
    result.ref_ = ObjectRef(s_.get(), impl.release());
    return result;
}

}
