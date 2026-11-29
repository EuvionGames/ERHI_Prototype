
#include <ERHI/CommandList.h>
#include <ERHI/Detail/State.h>

#include <cstring>
#include <string>

namespace ERHI {

using namespace detail;

namespace {

template <class T>
T* As(IObject* o) {
    return static_cast<T*>(o);
}

const Reporter& R(const ObjectRef& r) { return *r.Device()->reporter; }

uint32_t FindResource(const ShaderBundle& b, std::string_view name) {
    for (uint32_t i = 0; i < b.resourceCount; ++i) {
        if (name == b.resources[i].name) return i;
    }
    return ~0u;
}

bool CheckBufferSlot(const Reporter& r, const ISignature& sig, uint32_t slot, const Buffer& buffer, bool onSignature,
                     bool committed) {
    const ShaderBundle& b = *sig.desc.shader;
    if (slot >= b.resourceCount) {
        r.Error("Set: no such shader resource");
        return false;
    }
    const ShaderResource& res = b.resources[slot];
    if (res.kind != ResourceKind::UniformBuffer && res.kind != ResourceKind::StorageBuffer) {
        r.Error(std::string("Set: '") + res.name + "' is not a buffer");
        return false;
    }
    if (!buffer) {
        r.Error(std::string("Set: empty buffer for '") + res.name + "'");
        return false;
    }
    const uint32_t needed = res.kind == ResourceKind::UniformBuffer ? BindFlags::Uniform : BindFlags::Storage;
    if (!(buffer.Desc().bind & needed)) {
        r.Error(std::string("Set: the buffer for '") + res.name + "' lacks the right BindFlags");
        return false;
    }
    const VariableType t = sig.types[slot];
    if (onSignature && t != VariableType::Static) {
        r.Error(std::string("Signature::Set: '") + res.name + "' is not Static; set it on a binding");
        return false;
    }
    if (!onSignature && t == VariableType::Static) {
        r.Error(std::string("ShaderResourceBinding::Set: '") + res.name + "' is Static; set it on the signature");
        return false;
    }
    if (!onSignature && t == VariableType::Mutable && committed) {
        r.Error(std::string("ShaderResourceBinding::Set: '") + res.name +
                "' is Mutable and the binding was already committed; make it Dynamic or use a new binding");
        return false;
    }
    return true;
}

}


const BufferDesc& Buffer::Desc() const { return As<IBuffer>(ref_.Get())->Desc(); }


uint32_t Signature::Find(std::string_view name) const {
    return ref_ ? FindResource(*As<ISignature>(ref_.Get())->desc.shader, name) : ~0u;
}

const ShaderBundle& Signature::Shader() const { return *As<ISignature>(ref_.Get())->desc.shader; }

bool Signature::Set(std::string_view name, const Buffer& buffer, uint64_t offset, uint64_t size) {
    if (!ref_) return false;
    auto* sig = As<ISignature>(ref_.Get());
    const uint32_t slot = Find(name);
    if (slot == ~0u) {
        R(ref_).Error("Signature::Set: the shader has no '" + std::string(name) + "'");
        return false;
    }
    if (!CheckBufferSlot(R(ref_), *sig, slot, buffer, true, false)) return false;
    sig->SetStaticBuffer(slot, As<IBuffer>(buffer.Impl()), offset, size ? size : buffer.Desc().size - offset);
    return true;
}

ShaderResourceBinding Signature::CreateBinding(const char* name) {
    ShaderResourceBinding result;
    if (!ref_) return result;
    std::unique_ptr<IBinding> b = As<ISignature>(ref_.Get())->CreateBinding(name);
    if (!b) return result;
    ++ref_.Device()->liveObjects;
    result.ref_ = ObjectRef(ref_.Device(), b.release());
    result.signature_ = ref_.Get();
    return result;
}

bool ShaderResourceBinding::Set(std::string_view name, const Buffer& buffer, uint64_t offset, uint64_t size) {
    if (!ref_) return false;
    const uint32_t slot = FindResource(*As<ISignature>(signature_)->desc.shader, name);
    if (slot == ~0u) {
        R(ref_).Error("ShaderResourceBinding::Set: the shader has no '" + std::string(name) + "'");
        return false;
    }
    return Set(slot, buffer, offset, size);
}

bool ShaderResourceBinding::Set(uint32_t slot, const Buffer& buffer, uint64_t offset, uint64_t size) {
    if (!ref_) return false;
    if (!CheckBufferSlot(R(ref_), *As<ISignature>(signature_), slot, buffer, false, committed_)) return false;
    As<IBinding>(ref_.Get())->SetBuffer(slot, As<IBuffer>(buffer.Impl()), offset,
                                        size ? size : buffer.Desc().size - offset);
    return true;
}


Buffer Device::CreateBuffer(const BufferDesc& desc) {
    Buffer result;
    if (!s_) return result;
    if ((desc.bind & BindFlags::Storage) && SkipMissing(*s_, Feature::StorageResources, "CreateBuffer")) return result;
    const Reporter& r = *s_->reporter;
    if (desc.size == 0) {
        r.Error("CreateBuffer: size is 0");
        return result;
    }
    if (desc.usage == Usage::Immutable && !desc.initialData) {
        r.Error("CreateBuffer: an Immutable buffer needs initialData");
        return result;
    }
    std::unique_ptr<IBuffer> impl = s_->impl->CreateBuffer(desc);
    if (!impl) return result;
    ++s_->liveObjects;
    result.ref_ = ObjectRef(s_.get(), impl.release());
    return result;
}

void Device::Write(Buffer& buffer, uint64_t offset, const void* data, uint64_t size) {
    if (!s_ || !buffer) return;
    const BufferDesc& d = buffer.Desc();
    if (d.usage == Usage::Immutable) {
        s_->reporter->Error("Write: the buffer is Immutable");
        return;
    }
    if (offset + size > d.size) {
        s_->reporter->Error("Write: " + std::to_string(offset + size) + " bytes past a buffer of " +
                            std::to_string(d.size));
        return;
    }
    s_->impl->Write(As<IBuffer>(buffer.Impl()), offset, data, size);
}

void* Device::Map(Buffer& buffer, MapMode mode) {
    if (!s_ || !buffer) return nullptr;
    const Usage u = buffer.Desc().usage;
    if (mode == MapMode::WriteDiscard && u != Usage::Dynamic) {
        s_->reporter->Error("Map(WriteDiscard) needs a Dynamic buffer");
        return nullptr;
    }
    if (mode == MapMode::Read && u != Usage::Staging) {
        s_->reporter->Error("Map(Read) needs a Staging buffer");
        return nullptr;
    }
    return s_->impl->Map(As<IBuffer>(buffer.Impl()), mode);
}

void Device::Unmap(Buffer& buffer) {
    if (s_ && buffer) s_->impl->Unmap(As<IBuffer>(buffer.Impl()));
}

Signature Device::CreateSignature(const SignatureDesc& desc) {
    Signature result;
    if (!s_) return result;
    if (!desc.shader) {
        s_->reporter->Error("CreateSignature: SignatureDesc::shader is null");
        return result;
    }
    for (uint32_t i = 0; i < desc.shader->stageCount; ++i) {
        if (desc.shader->stages[i].stage == ShaderStage::Compute && SkipMissing(*s_, Feature::Compute, "CreateSignature")) {
            return result;
        }
    }
    for (const VariableOverride& o : desc.overrides) {
        if (FindResource(*desc.shader, o.name) == ~0u) {
            s_->reporter->Error("CreateSignature: the shader has no '" + o.name + "' to override");
            return result;
        }
    }
    std::unique_ptr<ISignature> impl = s_->impl->CreateSignature(desc);
    if (!impl) return result;
    impl->types.assign(desc.shader->resourceCount, desc.defaultType);
    for (const VariableOverride& o : desc.overrides) impl->types[FindResource(*desc.shader, o.name)] = o.type;
    ++s_->liveObjects;
    result.ref_ = ObjectRef(s_.get(), impl.release());
    return result;
}

void Device::CreatePipeline(const GraphicsPipelineDesc& desc, std::function<void(Pipeline)> done) {
    if (!s_) {
        done(Pipeline{});
        return;
    }
    const Reporter& r = *s_->reporter;
    auto fail = [&](const std::string& why) {
        r.Error("CreatePipeline" + (desc.name.empty() ? std::string() : " '" + desc.name + "'") + ": " + why);
        done(Pipeline{});
    };
    if (!desc.shader) return fail("no shader");
    if (!desc.signature || !*desc.signature) return fail("no signature");
    if (&desc.signature->Shader() != desc.shader) return fail("the signature was made for another shader");
    if (!desc.renderPass || !*desc.renderPass) return fail("no render pass");
    for (const VertexAttribute& a : desc.attributes) {
        if (a.buffer >= desc.buffers.size()) return fail("an attribute reads a vertex buffer slot with no layout");
        if (a.buffer >= 32) return fail("more than 32 vertex buffer slots");
    }
    if (!desc.blend.empty() && desc.blend.size() != desc.renderPass->Desc().colors.size()) {
        return fail("one BlendState per colour attachment, or none");
    }

    uint32_t mask = 0;
    for (const VertexAttribute& a : desc.attributes) mask |= 1u << a.buffer;
    bool constants = false, binding = false;
    for (uint32_t i = 0; i < desc.shader->resourceCount; ++i) {
        if (desc.shader->resources[i].kind == ResourceKind::Constants) {
            constants = true;
        } else if (As<ISignature>(desc.signature->Impl())->types[i] != VariableType::Static) {
            binding = true;
        }
    }

    DeviceState* ds = s_.get();
    IObject* sig = desc.signature->Impl();
    s_->impl->CreatePipeline(desc, As<ISignature>(sig), As<IRenderPass>(desc.renderPass->Impl()),
                             [ds, sig, mask, constants, binding, done](std::unique_ptr<IPipeline> impl) {
                                 Pipeline p;
                                 if (impl) {
                                     ++ds->liveObjects;
                                     p.ref_ = ObjectRef(ds, impl.release());
                                     p.signature_ = sig;
                                     p.vertexBufferMask_ = mask;
                                     p.needsConstants_ = constants;
                                     p.needsBinding_ = binding;
                                 }
                                 done(std::move(p));
                             });
}


void CommandList::SetPipeline(const Pipeline& p) {
    if (!ref_) return;
    if (!p) {
        R(ref_).Error("SetPipeline: empty pipeline");
        return;
    }
    hasPipeline_ = true;
    if (pipelineSignature_ != p.signature_) committedSignature_ = nullptr;
    pipelineSignature_ = p.signature_;
    requiredVertexBuffers_ = p.vertexBufferMask_;
    needsConstants_ = p.needsConstants_;
    needsBinding_ = p.needsBinding_;
    As<ICommandList>(ref_.Get())->SetPipeline(As<IPipeline>(p.Impl()));
}

void CommandList::Commit(const ShaderResourceBinding& b) {
    if (!ref_) return;
    if (!b) {
        R(ref_).Error("Commit: empty binding");
        return;
    }
    if (hasPipeline_ && b.signature_ != pipelineSignature_) {
        R(ref_).Error("Commit: the binding was made for another signature than the pipeline's");
        return;
    }
    const_cast<ShaderResourceBinding&>(b).committed_ = true;
    committedSignature_ = b.signature_;
    As<ICommandList>(ref_.Get())->Commit(As<IBinding>(b.Impl()));
}

void CommandList::SetVertexBuffers(uint32_t first, std::span<const VertexBufferBinding> buffers) {
    if (!ref_) return;
    IBuffer* raw[32];
    uint64_t offsets[32];
    if (first + buffers.size() > 32) {
        R(ref_).Error("SetVertexBuffers: more than 32 slots");
        return;
    }
    for (size_t i = 0; i < buffers.size(); ++i) {
        const Buffer* b = buffers[i].buffer;
        if (b && *b && !(b->Desc().bind & BindFlags::Vertex)) {
            R(ref_).Error("SetVertexBuffers: a buffer without BindFlags::Vertex");
            return;
        }
        raw[i] = (b && *b) ? As<IBuffer>(b->Impl()) : nullptr;
        offsets[i] = buffers[i].offset;
        const uint32_t bit = 1u << (first + i);
        boundVertexBuffers_ = raw[i] ? (boundVertexBuffers_ | bit) : (boundVertexBuffers_ & ~bit);
    }
    As<ICommandList>(ref_.Get())->SetVertexBuffers(first, std::span<IBuffer* const>(raw, buffers.size()),
                                                   std::span<const uint64_t>(offsets, buffers.size()));
}

void CommandList::SetIndexBuffer(const Buffer& buffer, IndexType type, uint64_t offset) {
    if (!ref_) return;
    if (!buffer || !(buffer.Desc().bind & BindFlags::Index)) {
        R(ref_).Error("SetIndexBuffer: empty buffer, or no BindFlags::Index");
        return;
    }
    indexBound_ = true;
    As<ICommandList>(ref_.Get())->SetIndexBuffer(As<IBuffer>(buffer.Impl()), type, offset);
}

void CommandList::SetConstants(const void* data, uint32_t size) {
    if (!ref_) return;
    const uint32_t max = ref_.Device()->limits[Limit::MaxConstantsSize];
    if (size > max) {
        R(ref_).Error("SetConstants: " + std::to_string(size) + " bytes, the limit is " + std::to_string(max));
        return;
    }
    constantsSet_ = true;
    As<ICommandList>(ref_.Get())->SetConstants(data, size);
}

bool CommandList::ReadyToDraw(bool indexed) {
    std::string missing;
    if (!inPass_) missing = "no render pass is open";
    else if (!hasPipeline_) missing = "no pipeline";
    else if (needsBinding_ && committedSignature_ != pipelineSignature_) missing = "no binding committed for the pipeline's signature";
    else if ((boundVertexBuffers_ & requiredVertexBuffers_) != requiredVertexBuffers_) missing = "a vertex buffer slot is empty";
    else if (needsConstants_ && !constantsSet_) missing = "the shader has constants and SetConstants wasn't called";
    else if (indexed && !indexBound_) missing = "no index buffer";
    if (missing.empty()) return true;
#ifdef NDEBUG
    R(ref_).Warn("draw skipped: " + missing);
#else
    R(ref_).Error("draw skipped: " + missing);
#endif
    return false;
}

void CommandList::Draw(const DrawArgs& args) {
    if (ref_ && ReadyToDraw(false)) As<ICommandList>(ref_.Get())->Draw(args);
}

void CommandList::DrawIndexed(const DrawIndexedArgs& args) {
    if (ref_ && ReadyToDraw(true)) As<ICommandList>(ref_.Get())->DrawIndexed(args);
}

void CommandList::Draw(const DrawItem& item) {
    if (!ref_ || !item.pipeline) return;
    SetPipeline(*item.pipeline);
    if (item.binding) Commit(*item.binding);
    if (!item.vertexBuffers.empty()) SetVertexBuffers(0, item.vertexBuffers);
    if (item.constants) SetConstants(item.constants, item.constantsSize);
    if (item.indexBuffer) {
        SetIndexBuffer(*item.indexBuffer, item.indexType, item.indexOffset);
        DrawIndexed(item.drawIndexed);
    } else {
        Draw(item.draw);
    }
}

}
