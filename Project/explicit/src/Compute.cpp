
#include "Explicit.h"

#include <ERHI/Detail/State.h>

namespace ERHI::Explicit {

using namespace detail;


std::unique_ptr<IBuffer> Device::CreateStorageBuffer(const BufferDesc& desc) {
    auto b = std::make_unique<Buffer>(*this);
    b->desc = desc;
    const uint32_t usage = L1::BufferUsage::Storage | L1::BufferUsage::CopySrc | L1::BufferUsage::CopyDst;
    b->l1 = l1_->CreateBuffer({desc.size, usage, desc.name});
    if (!b->l1) return nullptr;
    b->memory = allocator_->Allocate(l1_->Requirements(b->l1), L1::MemoryLocation::Device);
    if (!b->memory.memory || !l1_->BindMemory(b->l1, b->memory.memory, b->memory.offset)) return nullptr;
    if (desc.initialData) Write(b.get(), 0, desc.initialData, desc.size);
    b->desc.initialData = nullptr;
    return b;
}

void Device::CreateComputePipeline(const ComputePipelineDesc& desc, ISignature* signature, PipelineDone done) {
    auto* sig = static_cast<Signature*>(signature);
    L1::ComputePipelineDesc pd;
    pd.layout = sig->layout;
    for (uint32_t i = 0; i < desc.shader->stageCount; ++i) {
        const ShaderStageCode& s = desc.shader->stages[i];
        if (s.stage == ShaderStage::Compute) pd.shader = {s.stage, s.spirv, s.spirvSize, s.entry};
    }
    pd.name = desc.name.empty() ? desc.shader->name : desc.name;
    L1::Pipeline* l1 = l1_->CreateComputePipeline(pd);
    if (!l1) {
        reporter_->Error("ERHI_Explicit: compute pipeline '" + pd.name + "' failed");
        done(nullptr);
        return;
    }
    auto p = std::make_unique<Pipeline>(*this);
    p->l1 = l1;
    p->signature = sig;
    done(std::move(p));
}


void CommandList::SetComputePipeline(IPipeline* p) { cb_->BindComputePipeline(static_cast<Pipeline*>(p)->l1); }

void CommandList::CommitCompute(IBinding* binding) {
    auto* b = static_cast<Binding*>(binding);
    b->Prepare();
    for (size_t i = 0; i < b->written.size(); ++i) {
        const Written& w = b->signature.statics[i].valid ? b->signature.statics[i] : b->written[i];
        if (!w.buffer) continue;
        const bool storage = b->signature.slots[i].type == L1::DescriptorType::StorageBuffer;
        Require(w.buffer, storage ? L1::Access::ComputeWrite : L1::Access::ComputeRead);
    }
    for (size_t s = 0; s < b->sets.size(); ++s) cb_->BindComputeDescriptorSet(b->signature.layout, uint32_t(s), b->sets[s]);
    b->committed = true;
}

void CommandList::Dispatch(uint32_t groupsX, uint32_t groupsY, uint32_t groupsZ) {
    cb_->Dispatch(groupsX, groupsY, groupsZ);
}


bool WithL1(const ERHI::Device& device, const std::function<void(L1::Device&)>& code) {
    if (L1::Device* l1 = GetL1Device(device)) {
        code(*l1);
        return true;
    }
    if (device) {
        WarnOnce(*device.Internal(), Feature::L1Access,
                 std::string("L1 code skipped: the ") + ToString(device.Backend()) + " backend has no L1");
    }
    return false;
}

}
