
#include "Vk.h"

#include <algorithm>
#include <cstring>

namespace ERHI::Vulkan {

Device::Device(VkInstance instance, const AdapterCaps& caps, VkDevice device, const Reporter& reporter, bool debugUtils)
    : instance_(instance), caps_(caps), device_(device), reporter_(reporter), debugUtils_(debugUtils) {
    VkQueue q = VK_NULL_HANDLE;
    vkGetDeviceQueue(device_, caps_.graphicsFamily, 0, &q);
    queue_ = std::make_unique<Queue>(*this, q);
    LoadPipelineCache({});
}

Device::~Device() {
    vkDeviceWaitIdle(device_);
    if (cache_) vkDestroyPipelineCache(device_, cache_, nullptr);
    vkDestroyDevice(device_, nullptr);
}

L1::Queue* Device::GetQueue(L1::QueueRole, uint32_t) { return queue_.get(); }


uint32_t Device::MemoryType(uint32_t typeMask, L1::MemoryLocation location) const {
    VkMemoryPropertyFlags want = 0, avoid = 0;
    switch (location) {
    case L1::MemoryLocation::Device: want = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT; break;
    case L1::MemoryLocation::Upload:
        want = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        avoid = VK_MEMORY_PROPERTY_HOST_CACHED_BIT;
        break;
    case L1::MemoryLocation::Readback:
        want = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT;
        break;
    }
    for (int pass = 0; pass < 3; ++pass) {
        for (uint32_t i = 0; i < caps_.memory.memoryTypeCount; ++i) {
            if (!(typeMask & (1u << i))) continue;
            const VkMemoryPropertyFlags f = caps_.memory.memoryTypes[i].propertyFlags;
            if (pass == 0 && (f & want) == want && !(f & avoid)) return i;
            if (pass == 1 && (f & want) == want) return i;
            if (pass == 2 && (location == L1::MemoryLocation::Device || (f & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT))) return i;
        }
    }
    return ~0u;
}

L1::MemoryRequirements Device::Requirements(L1::Buffer* b) {
    VkMemoryRequirements r;
    vkGetBufferMemoryRequirements(device_, static_cast<Buffer*>(b)->buffer, &r);
    return {r.size, r.alignment, r.memoryTypeBits};
}

L1::MemoryRequirements Device::Requirements(L1::Texture* t) {
    VkMemoryRequirements r;
    vkGetImageMemoryRequirements(device_, static_cast<Texture*>(t)->image, &r);
    return {r.size, r.alignment, r.memoryTypeBits};
}

L1::Memory* Device::AllocateMemory(const L1::MemoryDesc& d) {
    const uint32_t type = MemoryType(d.typeMask, d.location);
    if (type == ~0u) {
        reporter_.Error("Vulkan: no memory type fits");
        return nullptr;
    }
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = d.size;
    ai.memoryTypeIndex = type;
    auto m = std::make_unique<Memory>();
    if (!Check(vkAllocateMemory(device_, &ai, nullptr, &m->memory), "vkAllocateMemory", reporter_)) return nullptr;
    return m.release();
}

void Device::FreeMemory(L1::Memory* m) {
    vkFreeMemory(device_, static_cast<Memory*>(m)->memory, nullptr);
    delete m;
}

void* Device::Map(L1::Memory* m) {
    auto* mem = static_cast<Memory*>(m);
    if (!mem->mapped) vkMapMemory(device_, mem->memory, 0, VK_WHOLE_SIZE, 0, &mem->mapped);
    return mem->mapped;
}

void Device::Unmap(L1::Memory* m) {
    auto* mem = static_cast<Memory*>(m);
    if (mem->mapped) vkUnmapMemory(device_, mem->memory);
    mem->mapped = nullptr;
}


L1::Buffer* Device::CreateBuffer(const L1::BufferDesc& d) {
    VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    ci.size = d.size;
    if (d.usage & L1::BufferUsage::Vertex) ci.usage |= VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
    if (d.usage & L1::BufferUsage::Index) ci.usage |= VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
    if (d.usage & L1::BufferUsage::Uniform) ci.usage |= VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    if (d.usage & L1::BufferUsage::Storage) ci.usage |= VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    if (d.usage & L1::BufferUsage::Indirect) ci.usage |= VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT;
    if (d.usage & L1::BufferUsage::CopySrc) ci.usage |= VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    if (d.usage & L1::BufferUsage::CopyDst) ci.usage |= VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    auto b = std::make_unique<Buffer>();
    b->size = d.size;
    if (!Check(vkCreateBuffer(device_, &ci, nullptr, &b->buffer), "vkCreateBuffer", reporter_)) return nullptr;
    if (!d.name.empty()) SetObjectName(VK_OBJECT_TYPE_BUFFER, uint64_t(b->buffer), d.name.c_str());
    return b.release();
}

bool Device::BindMemory(L1::Buffer* b, L1::Memory* m, uint64_t offset) {
    return Check(vkBindBufferMemory(device_, static_cast<Buffer*>(b)->buffer, static_cast<Memory*>(m)->memory, offset),
                 "vkBindBufferMemory", reporter_);
}

void Device::DestroyBuffer(L1::Buffer* b) {
    vkDestroyBuffer(device_, static_cast<Buffer*>(b)->buffer, nullptr);
    delete b;
}

L1::Texture* Device::CreateTexture(const L1::TextureDesc& d) {
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType = d.type == TextureType::Tex3D ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
    ci.format = ToVk(d.format);
    ci.extent = {d.width, d.height, d.type == TextureType::Tex3D ? d.depthOrLayers : 1};
    ci.mipLevels = d.mipLevels;
    ci.arrayLayers = d.type == TextureType::Tex3D ? 1 : d.depthOrLayers;
    ci.samples = VkSampleCountFlagBits(d.samples);
    ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (d.type == TextureType::Cube) ci.flags |= VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
    if (d.usage & L1::TextureUsage::Sampled) ci.usage |= VK_IMAGE_USAGE_SAMPLED_BIT;
    if (d.usage & L1::TextureUsage::RenderTarget) ci.usage |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    if (d.usage & L1::TextureUsage::DepthStencil) ci.usage |= VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    if (d.usage & L1::TextureUsage::Storage) ci.usage |= VK_IMAGE_USAGE_STORAGE_BIT;
    if (d.usage & L1::TextureUsage::CopySrc) ci.usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    if (d.usage & L1::TextureUsage::CopyDst) ci.usage |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (d.usage & L1::TextureUsage::Transient) ci.usage |= VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT;
    auto t = std::make_unique<Texture>();
    t->desc = d;
    if (!Check(vkCreateImage(device_, &ci, nullptr, &t->image), "vkCreateImage", reporter_)) return nullptr;
    if (!d.name.empty()) SetObjectName(VK_OBJECT_TYPE_IMAGE, uint64_t(t->image), d.name.c_str());
    return t.release();
}

bool Device::BindMemory(L1::Texture* t, L1::Memory* m, uint64_t offset) {
    return Check(vkBindImageMemory(device_, static_cast<Texture*>(t)->image, static_cast<Memory*>(m)->memory, offset),
                 "vkBindImageMemory", reporter_);
}

void Device::DestroyTexture(L1::Texture* t) {
    vkDestroyImage(device_, static_cast<Texture*>(t)->image, nullptr);
    delete t;
}

L1::TextureView* Device::CreateView(L1::Texture* texture, const TextureViewDesc& d) {
    auto* t = static_cast<Texture*>(texture);
    VkImageViewCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    ci.image = t->image;
    switch (d.type) {
    case TextureType::Tex2D: ci.viewType = VK_IMAGE_VIEW_TYPE_2D; break;
    case TextureType::Tex2DArray: ci.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY; break;
    case TextureType::Cube: ci.viewType = VK_IMAGE_VIEW_TYPE_CUBE; break;
    case TextureType::Tex3D: ci.viewType = VK_IMAGE_VIEW_TYPE_3D; break;
    }
    ci.format = ToVk(d.format == Format::Unknown ? t->desc.format : d.format);
    ci.subresourceRange = {AspectOf(t->desc.format), d.baseMip, d.mipCount ? d.mipCount : VK_REMAINING_MIP_LEVELS,
                           d.baseLayer, d.layerCount ? d.layerCount : VK_REMAINING_ARRAY_LAYERS};
    if (ci.subresourceRange.aspectMask & VK_IMAGE_ASPECT_STENCIL_BIT) ci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
    auto v = std::make_unique<TextureView>();
    v->texture = t;
    if (!Check(vkCreateImageView(device_, &ci, nullptr, &v->view), "vkCreateImageView", reporter_)) return nullptr;
    return v.release();
}

void Device::DestroyView(L1::TextureView* v) {
    vkDestroyImageView(device_, static_cast<TextureView*>(v)->view, nullptr);
    delete v;
}

static VkSamplerAddressMode Address(AddressMode m) {
    switch (m) {
    case AddressMode::Repeat: return VK_SAMPLER_ADDRESS_MODE_REPEAT;
    case AddressMode::MirrorRepeat: return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
    case AddressMode::ClampToEdge: return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    case AddressMode::ClampToBorder: return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    }
    return VK_SAMPLER_ADDRESS_MODE_REPEAT;
}

static VkCompareOp Compare(CompareOp c) { return VkCompareOp(int(c)); }

L1::Sampler* Device::CreateSampler(const SamplerDesc& d) {
    VkSamplerCreateInfo ci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    ci.magFilter = d.magFilter == Filter::Linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
    ci.minFilter = d.minFilter == Filter::Linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
    ci.mipmapMode = d.mipFilter == Filter::Linear ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
    ci.addressModeU = Address(d.u);
    ci.addressModeV = Address(d.v);
    ci.addressModeW = Address(d.w);
    ci.anisotropyEnable = d.maxAnisotropy > 1.0f;
    ci.maxAnisotropy = d.maxAnisotropy;
    ci.compareEnable = d.compare;
    ci.compareOp = Compare(d.compareOp);
    ci.minLod = d.minLod;
    ci.maxLod = d.maxLod;
    ci.borderColor = d.border.a > 0.5f ? (d.border.r > 0.5f ? VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE : VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK)
                                       : VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
    auto s = std::make_unique<Sampler>();
    if (!Check(vkCreateSampler(device_, &ci, nullptr, &s->sampler), "vkCreateSampler", reporter_)) return nullptr;
    return s.release();
}

void Device::DestroySampler(L1::Sampler* s) {
    vkDestroySampler(device_, static_cast<Sampler*>(s)->sampler, nullptr);
    delete s;
}


static VkDescriptorType TypeOf(L1::DescriptorType t) {
    switch (t) {
    case L1::DescriptorType::UniformBuffer: return VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    case L1::DescriptorType::SampledTexture: return VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    case L1::DescriptorType::Sampler: return VK_DESCRIPTOR_TYPE_SAMPLER;
    case L1::DescriptorType::StorageBuffer: return VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    case L1::DescriptorType::StorageTexture: return VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    }
    return VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
}

static VkShaderStageFlags StagesOf(uint32_t s) {
    VkShaderStageFlags f = 0;
    if (s & StageBit::Vertex) f |= VK_SHADER_STAGE_VERTEX_BIT;
    if (s & StageBit::Fragment) f |= VK_SHADER_STAGE_FRAGMENT_BIT;
    if (s & StageBit::Compute) f |= VK_SHADER_STAGE_COMPUTE_BIT;
    return f;
}

L1::DescriptorLayout* Device::CreateDescriptorLayout(std::span<const L1::DescriptorBinding> bindings) {
    std::vector<VkDescriptorSetLayoutBinding> b;
    for (const L1::DescriptorBinding& x : bindings) b.push_back({x.binding, TypeOf(x.type), 1, StagesOf(x.stages), nullptr});
    VkDescriptorSetLayoutCreateInfo ci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    ci.bindingCount = uint32_t(b.size());
    ci.pBindings = b.data();
    auto l = std::make_unique<DescriptorLayout>();
    if (!Check(vkCreateDescriptorSetLayout(device_, &ci, nullptr, &l->layout), "vkCreateDescriptorSetLayout", reporter_)) return nullptr;
    return l.release();
}

void Device::DestroyDescriptorLayout(L1::DescriptorLayout* l) {
    vkDestroyDescriptorSetLayout(device_, static_cast<DescriptorLayout*>(l)->layout, nullptr);
    delete l;
}

L1::PipelineLayout* Device::CreatePipelineLayout(const L1::PipelineLayoutDesc& d) {
    std::vector<VkDescriptorSetLayout> sets;
    for (L1::DescriptorLayout* l : d.sets) sets.push_back(static_cast<DescriptorLayout*>(l)->layout);
    VkPushConstantRange range{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, d.pushConstantsSize};
    VkPipelineLayoutCreateInfo ci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    ci.setLayoutCount = uint32_t(sets.size());
    ci.pSetLayouts = sets.data();
    ci.pushConstantRangeCount = d.pushConstantsSize ? 1 : 0;
    ci.pPushConstantRanges = &range;
    auto l = std::make_unique<PipelineLayout>();
    l->pushConstantsSize = d.pushConstantsSize;
    if (!Check(vkCreatePipelineLayout(device_, &ci, nullptr, &l->layout), "vkCreatePipelineLayout", reporter_)) return nullptr;
    return l.release();
}

void Device::DestroyPipelineLayout(L1::PipelineLayout* l) {
    vkDestroyPipelineLayout(device_, static_cast<PipelineLayout*>(l)->layout, nullptr);
    delete l;
}

L1::DescriptorPool* Device::CreateDescriptorPool(const L1::DescriptorPoolDesc& d) {
    std::vector<VkDescriptorPoolSize> sizes;
    if (d.uniformBuffers) sizes.push_back({VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, d.uniformBuffers});
    if (d.sampledTextures) sizes.push_back({VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, d.sampledTextures});
    if (d.samplers) sizes.push_back({VK_DESCRIPTOR_TYPE_SAMPLER, d.samplers});
    if (d.storageBuffers) sizes.push_back({VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, d.storageBuffers});
    if (d.storageTextures) sizes.push_back({VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, d.storageTextures});
    VkDescriptorPoolCreateInfo ci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    ci.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    ci.maxSets = d.maxSets;
    ci.poolSizeCount = uint32_t(sizes.size());
    ci.pPoolSizes = sizes.data();
    auto p = std::make_unique<DescriptorPool>();
    if (!Check(vkCreateDescriptorPool(device_, &ci, nullptr, &p->pool), "vkCreateDescriptorPool", reporter_)) return nullptr;
    return p.release();
}

void Device::DestroyDescriptorPool(L1::DescriptorPool* p) {
    vkDestroyDescriptorPool(device_, static_cast<DescriptorPool*>(p)->pool, nullptr);
    delete p;
}

L1::DescriptorSet* Device::AllocateSet(L1::DescriptorPool* pool, L1::DescriptorLayout* layout) {
    auto* p = static_cast<DescriptorPool*>(pool);
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = p->pool;
    ai.descriptorSetCount = 1;
    ai.pSetLayouts = &static_cast<DescriptorLayout*>(layout)->layout;
    auto s = std::make_unique<DescriptorSet>();
    if (vkAllocateDescriptorSets(device_, &ai, &s->set) != VK_SUCCESS) return nullptr;
    p->sets.push_back(std::move(s));
    return p->sets.back().get();
}

void Device::FreeSet(L1::DescriptorPool* pool, L1::DescriptorSet* set) {
    auto* p = static_cast<DescriptorPool*>(pool);
    auto* s = static_cast<DescriptorSet*>(set);
    vkFreeDescriptorSets(device_, p->pool, 1, &s->set);
    p->sets.erase(std::find_if(p->sets.begin(), p->sets.end(), [s](const auto& x) { return x.get() == s; }));
}

void Device::UpdateSet(L1::DescriptorSet* set, std::span<const L1::DescriptorWrite> writes) {
    std::vector<VkWriteDescriptorSet> w(writes.size());
    std::vector<VkDescriptorBufferInfo> buffers(writes.size());
    std::vector<VkDescriptorImageInfo> images(writes.size());
    for (size_t i = 0; i < writes.size(); ++i) {
        const L1::DescriptorWrite& x = writes[i];
        w[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w[i].dstSet = static_cast<DescriptorSet*>(set)->set;
        w[i].dstBinding = x.binding;
        w[i].descriptorCount = 1;
        w[i].descriptorType = TypeOf(x.type);
        if (x.buffer) {
            buffers[i] = {static_cast<Buffer*>(x.buffer)->buffer, x.offset, x.size ? x.size : VK_WHOLE_SIZE};
            w[i].pBufferInfo = &buffers[i];
        } else {
            images[i].imageView = x.view ? static_cast<TextureView*>(x.view)->view : VK_NULL_HANDLE;
            images[i].sampler = x.sampler ? static_cast<Sampler*>(x.sampler)->sampler : VK_NULL_HANDLE;
            images[i].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            w[i].pImageInfo = &images[i];
        }
    }
    vkUpdateDescriptorSets(device_, uint32_t(w.size()), w.data(), 0, nullptr);
}


static VkFormat AttributeFormat(Format f) { return ToVk(f); }

static VkBlendFactor Factor(BlendFactor f) {
    switch (f) {
    case BlendFactor::Zero: return VK_BLEND_FACTOR_ZERO;
    case BlendFactor::One: return VK_BLEND_FACTOR_ONE;
    case BlendFactor::SrcColor: return VK_BLEND_FACTOR_SRC_COLOR;
    case BlendFactor::OneMinusSrcColor: return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
    case BlendFactor::DstColor: return VK_BLEND_FACTOR_DST_COLOR;
    case BlendFactor::OneMinusDstColor: return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
    case BlendFactor::SrcAlpha: return VK_BLEND_FACTOR_SRC_ALPHA;
    case BlendFactor::OneMinusSrcAlpha: return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    case BlendFactor::DstAlpha: return VK_BLEND_FACTOR_DST_ALPHA;
    case BlendFactor::OneMinusDstAlpha: return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
    }
    return VK_BLEND_FACTOR_ONE;
}

static VkBlendOp Op(BlendOp o) {
    switch (o) {
    case BlendOp::Add: return VK_BLEND_OP_ADD;
    case BlendOp::Subtract: return VK_BLEND_OP_SUBTRACT;
    case BlendOp::ReverseSubtract: return VK_BLEND_OP_REVERSE_SUBTRACT;
    case BlendOp::Min: return VK_BLEND_OP_MIN;
    case BlendOp::Max: return VK_BLEND_OP_MAX;
    }
    return VK_BLEND_OP_ADD;
}

L1::Pipeline* Device::CreatePipeline(const L1::GraphicsPipelineDesc& d) {
    std::vector<VkShaderModule> modules;
    std::vector<VkPipelineShaderStageCreateInfo> stages;
    for (const L1::ShaderCode& s : d.stages) {
        VkShaderModuleCreateInfo mi{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        mi.codeSize = s.size;
        mi.pCode = static_cast<const uint32_t*>(s.spirv);
        VkShaderModule m = VK_NULL_HANDLE;
        if (!Check(vkCreateShaderModule(device_, &mi, nullptr, &m), "vkCreateShaderModule", reporter_)) return nullptr;
        modules.push_back(m);
        VkPipelineShaderStageCreateInfo si{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        si.stage = s.stage == ShaderStage::Vertex ? VK_SHADER_STAGE_VERTEX_BIT : VK_SHADER_STAGE_FRAGMENT_BIT;
        si.module = m;
        si.pName = "main";
        stages.push_back(si);
    }

    std::vector<VkVertexInputBindingDescription> bindings;
    for (uint32_t i = 0; i < d.buffers.size(); ++i) {
        bindings.push_back({i, d.buffers[i].stride, d.buffers[i].perInstance ? VK_VERTEX_INPUT_RATE_INSTANCE : VK_VERTEX_INPUT_RATE_VERTEX});
    }
    std::vector<VkVertexInputAttributeDescription> attributes;
    for (const VertexAttribute& a : d.attributes) attributes.push_back({a.location, a.buffer, AttributeFormat(a.format), a.offset});
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vi.vertexBindingDescriptionCount = uint32_t(bindings.size());
    vi.pVertexBindingDescriptions = bindings.data();
    vi.vertexAttributeDescriptionCount = uint32_t(attributes.size());
    vi.pVertexAttributeDescriptions = attributes.data();

    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    switch (d.topology) {
    case Topology::Triangles: ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST; break;
    case Topology::TriangleStrip: ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP; break;
    case Topology::Lines: ia.topology = VK_PRIMITIVE_TOPOLOGY_LINE_LIST; break;
    case Topology::LineStrip: ia.topology = VK_PRIMITIVE_TOPOLOGY_LINE_STRIP; break;
    case Topology::Points: ia.topology = VK_PRIMITIVE_TOPOLOGY_POINT_LIST; break;
    }
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = 1;
    vp.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = d.raster.cull == CullMode::None ? VK_CULL_MODE_NONE
                  : d.raster.cull == CullMode::Back ? VK_CULL_MODE_BACK_BIT : VK_CULL_MODE_FRONT_BIT;
    rs.frontFace = d.raster.front == FrontFace::CounterClockwise ? VK_FRONT_FACE_COUNTER_CLOCKWISE : VK_FRONT_FACE_CLOCKWISE;
    rs.depthClampEnable = d.raster.depthClamp;
    rs.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VkSampleCountFlagBits(d.samples ? d.samples : 1);

    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    ds.depthTestEnable = d.depth.test;
    ds.depthWriteEnable = d.depth.write;
    ds.depthCompareOp = Compare(d.depth.compare);

    std::vector<VkPipelineColorBlendAttachmentState> blends;
    for (const BlendState& b : d.blend) {
        VkPipelineColorBlendAttachmentState a{};
        a.blendEnable = b.enable;
        a.srcColorBlendFactor = Factor(b.srcColor);
        a.dstColorBlendFactor = Factor(b.dstColor);
        a.colorBlendOp = Op(b.colorOp);
        a.srcAlphaBlendFactor = Factor(b.srcAlpha);
        a.dstAlphaBlendFactor = Factor(b.dstAlpha);
        a.alphaBlendOp = Op(b.alphaOp);
        a.colorWriteMask = b.writeMask;
        blends.push_back(a);
    }
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = uint32_t(blends.size());
    cb.pAttachments = blends.data();

    const VkDynamicState dynamics[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dy.dynamicStateCount = 2;
    dy.pDynamicStates = dynamics;

    std::vector<VkFormat> colors;
    for (Format f : d.colorFormats) colors.push_back(ToVk(f));
    VkPipelineRenderingCreateInfo ri{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    ri.colorAttachmentCount = uint32_t(colors.size());
    ri.pColorAttachmentFormats = colors.data();
    const VkFormat depth = ToVk(d.depthFormat);
    ri.depthAttachmentFormat = depth;
    if (GetFormatInfo(d.depthFormat).stencil) ri.stencilAttachmentFormat = depth;

    VkGraphicsPipelineCreateInfo ci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    ci.pNext = &ri;
    ci.stageCount = uint32_t(stages.size());
    ci.pStages = stages.data();
    ci.pVertexInputState = &vi;
    ci.pInputAssemblyState = &ia;
    ci.pViewportState = &vp;
    ci.pRasterizationState = &rs;
    ci.pMultisampleState = &ms;
    ci.pDepthStencilState = &ds;
    ci.pColorBlendState = &cb;
    ci.pDynamicState = &dy;
    ci.layout = static_cast<PipelineLayout*>(d.layout)->layout;
    auto p = std::make_unique<Pipeline>();
    const bool ok = Check(vkCreateGraphicsPipelines(device_, cache_, 1, &ci, nullptr, &p->pipeline), "vkCreateGraphicsPipelines", reporter_);
    for (VkShaderModule m : modules) vkDestroyShaderModule(device_, m, nullptr);
    if (!ok) return nullptr;
    if (!d.name.empty()) SetObjectName(VK_OBJECT_TYPE_PIPELINE, uint64_t(p->pipeline), d.name.c_str());
    return p.release();
}

void Device::DestroyPipeline(L1::Pipeline* p) {
    vkDestroyPipeline(device_, static_cast<Pipeline*>(p)->pipeline, nullptr);
    delete p;
}

L1::Pipeline* Device::CreateComputePipeline(const L1::ComputePipelineDesc& d) {
    VkShaderModuleCreateInfo mi{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    mi.codeSize = d.shader.size;
    mi.pCode = static_cast<const uint32_t*>(d.shader.spirv);
    VkShaderModule module = VK_NULL_HANDLE;
    if (!Check(vkCreateShaderModule(device_, &mi, nullptr, &module), "vkCreateShaderModule", reporter_)) return nullptr;

    VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    ci.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    ci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    ci.stage.module = module;
    ci.stage.pName = "main";
    ci.layout = static_cast<PipelineLayout*>(d.layout)->layout;
    auto p = std::make_unique<Pipeline>();
    const bool ok = Check(vkCreateComputePipelines(device_, cache_, 1, &ci, nullptr, &p->pipeline), "vkCreateComputePipelines", reporter_);
    vkDestroyShaderModule(device_, module, nullptr);
    if (!ok) return nullptr;
    return p.release();
}

std::vector<unsigned char> Device::SavePipelineCache() {
    size_t size = 0;
    vkGetPipelineCacheData(device_, cache_, &size, nullptr);
    std::vector<unsigned char> bytes(size);
    vkGetPipelineCacheData(device_, cache_, &size, bytes.data());
    return bytes;
}

void Device::LoadPipelineCache(std::span<const unsigned char> bytes) {
    if (cache_) vkDestroyPipelineCache(device_, cache_, nullptr);
    VkPipelineCacheCreateInfo ci{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
    ci.initialDataSize = bytes.size();
    ci.pInitialData = bytes.data();
    if (vkCreatePipelineCache(device_, &ci, nullptr, &cache_) != VK_SUCCESS) {
        ci.initialDataSize = 0;
        vkCreatePipelineCache(device_, &ci, nullptr, &cache_);
    }
}


L1::CommandPool* Device::CreateCommandPool(L1::QueueRole) {
    VkCommandPoolCreateInfo ci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    ci.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    ci.queueFamilyIndex = caps_.graphicsFamily;
    auto p = std::make_unique<CommandPool>();
    if (!Check(vkCreateCommandPool(device_, &ci, nullptr, &p->pool), "vkCreateCommandPool", reporter_)) return nullptr;
    return p.release();
}

void Device::ResetCommandPool(L1::CommandPool* pool) {
    auto* p = static_cast<CommandPool*>(pool);
    vkResetCommandPool(device_, p->pool, 0);
    p->used = 0;
}

void Device::DestroyCommandPool(L1::CommandPool* pool) {
    vkDestroyCommandPool(device_, static_cast<CommandPool*>(pool)->pool, nullptr);
    delete pool;
}

L1::CommandBuffer* Device::AllocateCommandBuffer(L1::CommandPool* pool) {
    auto* p = static_cast<CommandPool*>(pool);
    if (p->used < p->buffers.size()) return p->buffers[p->used++].get();
    VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ai.commandPool = p->pool;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = 1;
    VkCommandBuffer cb = VK_NULL_HANDLE;
    if (!Check(vkAllocateCommandBuffers(device_, &ai, &cb), "vkAllocateCommandBuffers", reporter_)) return nullptr;
    p->buffers.push_back(std::make_unique<CommandBuffer>(*this, cb));
    p->used = p->buffers.size();
    return p->buffers.back().get();
}

uint64_t Fence::CompletedValue() {
    uint64_t v = 0;
    vkGetSemaphoreCounterValue(device, semaphore, &v);
    return v;
}

bool Fence::Wait(uint64_t value, uint64_t timeoutNs) {
    VkSemaphoreWaitInfo wi{VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO};
    wi.semaphoreCount = 1;
    wi.pSemaphores = &semaphore;
    wi.pValues = &value;
    return vkWaitSemaphores(device, &wi, timeoutNs) == VK_SUCCESS;
}

L1::Fence* Device::CreateFence(uint64_t initial) {
    VkSemaphoreTypeCreateInfo ti{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};
    ti.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
    ti.initialValue = initial;
    VkSemaphoreCreateInfo ci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    ci.pNext = &ti;
    auto f = std::make_unique<Fence>();
    f->device = device_;
    if (!Check(vkCreateSemaphore(device_, &ci, nullptr, &f->semaphore), "vkCreateSemaphore (timeline)", reporter_)) return nullptr;
    return f.release();
}

void Device::DestroyFence(L1::Fence* f) {
    vkDestroySemaphore(device_, static_cast<Fence*>(f)->semaphore, nullptr);
    delete f;
}

L1::QueryPool* Device::CreateQueryPool(QueryType type, uint32_t count) {
    VkQueryPoolCreateInfo ci{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
    ci.queryType = type == QueryType::Occlusion ? VK_QUERY_TYPE_OCCLUSION : VK_QUERY_TYPE_TIMESTAMP;
    ci.queryCount = count;
    auto p = std::make_unique<QueryPool>();
    p->type = type;
    if (!Check(vkCreateQueryPool(device_, &ci, nullptr, &p->pool), "vkCreateQueryPool", reporter_)) return nullptr;
    vkResetQueryPool(device_, p->pool, 0, count);
    return p.release();
}

void Device::DestroyQueryPool(L1::QueryPool* p) {
    vkDestroyQueryPool(device_, static_cast<QueryPool*>(p)->pool, nullptr);
    delete p;
}

bool Device::QueryResults(L1::QueryPool* pool, uint32_t first, uint32_t count, uint64_t* out) {
    auto* p = static_cast<QueryPool*>(pool);
    const VkResult r = vkGetQueryPoolResults(device_, p->pool, first, count, sizeof(uint64_t) * count, out,
                                             sizeof(uint64_t), VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT);
    if (p->type == QueryType::Timestamp) {
        for (uint32_t i = 0; i < count; ++i) out[i] = uint64_t(double(out[i]) * caps_.properties.limits.timestampPeriod);
    }
    vkResetQueryPool(device_, p->pool, first, count);
    return r == VK_SUCCESS;
}

L1::Swapchain* Device::CreateSwapchain(const L1::SwapchainDesc& desc) {
    auto s = std::make_unique<Swapchain>(*this, desc);
    if (!s->Valid()) return nullptr;
    return s.release();
}

void Device::DestroySwapchain(L1::Swapchain* s) { delete s; }

void Device::SetObjectName(VkObjectType type, uint64_t handle, const char* name) {
    if (!debugUtils_ || !vkSetDebugUtilsObjectNameEXT) return;
    VkDebugUtilsObjectNameInfoEXT ni{VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT};
    ni.objectType = type;
    ni.objectHandle = handle;
    ni.pObjectName = name;
    vkSetDebugUtilsObjectNameEXT(device_, &ni);
}

void Device::SetName(L1::Buffer* b, const char* name) { SetObjectName(VK_OBJECT_TYPE_BUFFER, uint64_t(static_cast<Buffer*>(b)->buffer), name); }
void Device::SetName(L1::Texture* t, const char* name) { SetObjectName(VK_OBJECT_TYPE_IMAGE, uint64_t(static_cast<Texture*>(t)->image), name); }

}
