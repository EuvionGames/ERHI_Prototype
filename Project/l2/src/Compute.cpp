
#include <ERHI/CommandList.h>
#include <ERHI/Detail/State.h>

#include <string>

namespace ERHI {

using namespace detail;

namespace {

template <class T>
T* As(IObject* o) {
    return static_cast<T*>(o);
}

const Reporter& R(const ObjectRef& r) { return *r.Device()->reporter; }

}

bool Device::Skip(Feature feature, const char* what) { return !s_ || SkipMissing(*s_, feature, what); }

void Device::CreateComputePipeline(const ComputePipelineDesc& desc, std::function<void(Pipeline)> done) {
    if (!s_ || SkipMissing(*s_, Feature::Compute, "CreateComputePipeline")) {
        done(Pipeline{});
        return;
    }
    const Reporter& r = *s_->reporter;
    auto fail = [&](const std::string& why) {
        r.Error("CreateComputePipeline" + (desc.name.empty() ? std::string() : " '" + desc.name + "'") + ": " + why);
        done(Pipeline{});
    };
    if (!desc.shader) return fail("no shader");
    bool hasCompute = false;
    for (uint32_t i = 0; i < desc.shader->stageCount; ++i) {
        hasCompute |= desc.shader->stages[i].stage == ShaderStage::Compute;
    }
    if (!hasCompute) return fail("the shader has no compute stage");
    if (!desc.signature || !*desc.signature) return fail("no signature");
    if (&desc.signature->Shader() != desc.shader) return fail("the signature was made for another shader");

    bool binding = false;
    for (uint32_t i = 0; i < desc.shader->resourceCount; ++i) {
        if (desc.shader->resources[i].kind != ResourceKind::Constants &&
            As<ISignature>(desc.signature->Impl())->types[i] != VariableType::Static) {
            binding = true;
        }
    }

    DeviceState* ds = s_.get();
    IObject* sig = desc.signature->Impl();
    s_->impl->CreateComputePipeline(desc, As<ISignature>(sig), [ds, sig, binding, done](std::unique_ptr<IPipeline> impl) {
        Pipeline p;
        if (impl) {
            ++ds->liveObjects;
            p.ref_ = ObjectRef(ds, impl.release());
            p.signature_ = sig;
            p.compute_ = true;
            p.needsBinding_ = binding;
        }
        done(std::move(p));
    });
}

void CommandList::SetComputePipeline(const Pipeline& p) {
    if (!ref_ || SkipMissing(*ref_.Device(), Feature::Compute, "SetComputePipeline")) return;
    if (inPass_) {
        R(ref_).Error("SetComputePipeline: compute runs outside render passes; call EndRenderPass first");
        return;
    }
    if (!p || !p.compute_) {
        R(ref_).Error("SetComputePipeline: needs a compute pipeline");
        return;
    }
    hasComputePipeline_ = true;
    if (computeSignature_ != p.signature_) committedComputeSignature_ = nullptr;
    computeSignature_ = p.signature_;
    needsComputeBinding_ = p.needsBinding_;
    As<ICommandList>(ref_.Get())->SetComputePipeline(As<IPipeline>(p.Impl()));
}

void CommandList::CommitCompute(const ShaderResourceBinding& b) {
    if (!ref_ || SkipMissing(*ref_.Device(), Feature::Compute, "CommitCompute")) return;
    if (!b) {
        R(ref_).Error("CommitCompute: empty binding");
        return;
    }
    if (hasComputePipeline_ && b.signature_ != computeSignature_) {
        R(ref_).Error("CommitCompute: the binding was made for another signature than the pipeline's");
        return;
    }
    const_cast<ShaderResourceBinding&>(b).committed_ = true;
    committedComputeSignature_ = b.signature_;
    As<ICommandList>(ref_.Get())->CommitCompute(As<IBinding>(b.Impl()));
}

void CommandList::Dispatch(uint32_t groupsX, uint32_t groupsY, uint32_t groupsZ) {
    if (!ref_ || SkipMissing(*ref_.Device(), Feature::Compute, "Dispatch")) return;
    std::string missing;
    if (inPass_) missing = "a render pass is open";
    else if (!hasComputePipeline_) missing = "no compute pipeline";
    else if (needsComputeBinding_ && committedComputeSignature_ != computeSignature_) {
        missing = "no binding committed for the pipeline's signature";
    }
    if (!missing.empty()) {
        R(ref_).Error("Dispatch skipped: " + missing);
        return;
    }
    if (!groupsX || !groupsY || !groupsZ) return;
    As<ICommandList>(ref_.Get())->Dispatch(groupsX, groupsY, groupsZ);
}

}
