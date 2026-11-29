
#include "Vk.h"

#include <algorithm>

namespace ERHI::Vulkan {

namespace {

struct Sync {
    VkImageLayout layout;
    VkPipelineStageFlags2 stage;
    VkAccessFlags2 access;
};

Sync SyncOf(L1::Layout l) {
    switch (l) {
    case L1::Layout::Undefined: return {VK_IMAGE_LAYOUT_UNDEFINED, VK_PIPELINE_STAGE_2_NONE, 0};
    case L1::Layout::RenderTarget:
        return {VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT};
    case L1::Layout::DepthWrite:
        return {VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL,
                VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT};
    case L1::Layout::DepthRead:
        return {VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_SHADER_SAMPLED_READ_BIT};
    case L1::Layout::ShaderRead:
        return {VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT};
    case L1::Layout::Storage:
        return {VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT};
    case L1::Layout::CopySrc: return {VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT};
    case L1::Layout::CopyDst: return {VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT};
    case L1::Layout::Present: return {VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_PIPELINE_STAGE_2_NONE, 0};
    }
    return {VK_IMAGE_LAYOUT_UNDEFINED, VK_PIPELINE_STAGE_2_NONE, 0};
}

struct BufferSync {
    VkPipelineStageFlags2 stage;
    VkAccessFlags2 access;
};

BufferSync SyncOf(L1::Access a) {
    switch (a) {
    case L1::Access::None: return {VK_PIPELINE_STAGE_2_NONE, 0};
    case L1::Access::VertexOrIndex:
        return {VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT, VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_2_INDEX_READ_BIT};
    case L1::Access::Uniform:
        return {VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_UNIFORM_READ_BIT};
    case L1::Access::ShaderRead: return {VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT, VK_ACCESS_2_SHADER_STORAGE_READ_BIT};
    case L1::Access::ShaderWrite: return {VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT};
    case L1::Access::Indirect: return {VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT, VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT};
    case L1::Access::CopySrc: return {VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT};
    case L1::Access::CopyDst: return {VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT};
    case L1::Access::HostRead: return {VK_PIPELINE_STAGE_2_HOST_BIT, VK_ACCESS_2_HOST_READ_BIT};
    case L1::Access::ComputeRead:
        return {VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_UNIFORM_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT};
    case L1::Access::ComputeWrite:
        return {VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT};
    }
    return {VK_PIPELINE_STAGE_2_NONE, 0};
}

VkImageSubresourceLayers Layers(const Texture& t, uint32_t mip, uint32_t layer) {
    VkImageAspectFlags aspect = AspectOf(t.desc.format);
    return {aspect, mip, t.desc.type == TextureType::Tex3D ? 0 : layer, 1};
}

VkOffset3D Origin(const Texture& t, const TextureRegion& r) {
    return {int32_t(r.x), int32_t(r.y), t.desc.type == TextureType::Tex3D ? int32_t(r.layer) : 0};
}

VkAttachmentLoadOp Load(LoadOp l) {
    return l == LoadOp::Load ? VK_ATTACHMENT_LOAD_OP_LOAD : l == LoadOp::Clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_DONT_CARE;
}

VkAttachmentStoreOp Store(StoreOp s) { return s == StoreOp::Store ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE; }

}

void CommandBuffer::Begin() {
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cb_, &bi);
}

void CommandBuffer::End() { vkEndCommandBuffer(cb_); }

void CommandBuffer::Barrier(std::span<const L1::TextureBarrier> textures, std::span<const L1::BufferBarrier> buffers) {
    std::vector<VkImageMemoryBarrier2> ib;
    for (const L1::TextureBarrier& b : textures) {
        auto* t = static_cast<Texture*>(b.texture);
        const Sync from = SyncOf(b.before), to = SyncOf(b.after);
        VkImageMemoryBarrier2 x{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
        x.srcStageMask = from.stage ? from.stage : VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
        x.srcAccessMask = from.access;
        x.dstStageMask = to.stage ? to.stage : VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT;
        x.dstAccessMask = to.access;
        x.oldLayout = from.layout;
        x.newLayout = to.layout;
        x.srcQueueFamilyIndex = x.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        x.image = t->image;
        x.subresourceRange = {AspectOf(t->desc.format), b.baseMip, b.mipCount == ~0u ? VK_REMAINING_MIP_LEVELS : b.mipCount,
                              b.baseLayer, b.layerCount == ~0u ? VK_REMAINING_ARRAY_LAYERS : b.layerCount};
        ib.push_back(x);
    }
    std::vector<VkBufferMemoryBarrier2> bb;
    for (const L1::BufferBarrier& b : buffers) {
        const BufferSync from = SyncOf(b.before), to = SyncOf(b.after);
        VkBufferMemoryBarrier2 x{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
        x.srcStageMask = from.stage ? from.stage : VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
        x.srcAccessMask = from.access;
        x.dstStageMask = to.stage ? to.stage : VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT;
        x.dstAccessMask = to.access;
        x.srcQueueFamilyIndex = x.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        x.buffer = static_cast<Buffer*>(b.buffer)->buffer;
        x.size = VK_WHOLE_SIZE;
        bb.push_back(x);
    }
    VkDependencyInfo di{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    di.imageMemoryBarrierCount = uint32_t(ib.size());
    di.pImageMemoryBarriers = ib.data();
    di.bufferMemoryBarrierCount = uint32_t(bb.size());
    di.pBufferMemoryBarriers = bb.data();
    vkCmdPipelineBarrier2(cb_, &di);
}

void CommandBuffer::BeginRendering(const L1::RenderingDesc& d) {
    std::vector<VkRenderingAttachmentInfo> colors;
    for (const L1::RenderingAttachment& a : d.colors) {
        VkRenderingAttachmentInfo x{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        x.imageView = static_cast<TextureView*>(a.view)->view;
        x.imageLayout = VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL;
        x.loadOp = Load(a.load);
        x.storeOp = Store(a.store);
        x.clearValue.color = {{a.clear.color.r, a.clear.color.g, a.clear.color.b, a.clear.color.a}};
        if (a.resolve) {
            x.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
            x.resolveImageView = static_cast<TextureView*>(a.resolve)->view;
            x.resolveImageLayout = VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL;
        }
        colors.push_back(x);
    }
    VkRenderingAttachmentInfo depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    bool hasDepth = false, hasStencil = false;
    if (d.depthStencil.view) {
        auto* v = static_cast<TextureView*>(d.depthStencil.view);
        depth.imageView = v->view;
        depth.imageLayout = VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL;
        depth.loadOp = Load(d.depthStencil.load);
        depth.storeOp = Store(d.depthStencil.store);
        depth.clearValue.depthStencil = {d.depthStencil.clear.depth, d.depthStencil.clear.stencil};
        hasDepth = true;
        hasStencil = GetFormatInfo(v->texture->desc.format).stencil;
    }
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {d.extent.width, d.extent.height}};
    ri.layerCount = 1;
    ri.colorAttachmentCount = uint32_t(colors.size());
    ri.pColorAttachments = colors.data();
    ri.pDepthAttachment = hasDepth ? &depth : nullptr;
    ri.pStencilAttachment = hasStencil ? &depth : nullptr;
    vkCmdBeginRendering(cb_, &ri);
}

void CommandBuffer::EndRendering() { vkCmdEndRendering(cb_); }

void CommandBuffer::SetViewport(const Viewport& v) {
    const VkViewport vp{v.x, v.y + v.height, v.width, -v.height, v.minDepth, v.maxDepth};
    vkCmdSetViewport(cb_, 0, 1, &vp);
}

void CommandBuffer::SetScissor(const Rect2D& r) {
    const VkRect2D s{{r.offset.x, r.offset.y}, {r.extent.width, r.extent.height}};
    vkCmdSetScissor(cb_, 0, 1, &s);
}

void CommandBuffer::BindPipeline(L1::Pipeline* p) {
    vkCmdBindPipeline(cb_, VK_PIPELINE_BIND_POINT_GRAPHICS, static_cast<Pipeline*>(p)->pipeline);
}

void CommandBuffer::BindDescriptorSet(L1::PipelineLayout* layout, uint32_t index, L1::DescriptorSet* set) {
    vkCmdBindDescriptorSets(cb_, VK_PIPELINE_BIND_POINT_GRAPHICS, static_cast<PipelineLayout*>(layout)->layout, index, 1,
                            &static_cast<DescriptorSet*>(set)->set, 0, nullptr);
}

void CommandBuffer::PushConstants(L1::PipelineLayout* layout, const void* data, uint32_t size) {
    vkCmdPushConstants(cb_, static_cast<PipelineLayout*>(layout)->layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                       size, data);
}

void CommandBuffer::BindVertexBuffers(uint32_t first, std::span<L1::Buffer* const> buffers, std::span<const uint64_t> offsets) {
    std::vector<VkBuffer> b;
    std::vector<VkDeviceSize> o;
    for (size_t i = 0; i < buffers.size(); ++i) {
        if (!buffers[i]) continue;
        b.push_back(static_cast<Buffer*>(buffers[i])->buffer);
        o.push_back(offsets[i]);
    }
    if (!b.empty()) vkCmdBindVertexBuffers(cb_, first, uint32_t(b.size()), b.data(), o.data());
}

void CommandBuffer::BindIndexBuffer(L1::Buffer* buffer, uint64_t offset, IndexType type) {
    vkCmdBindIndexBuffer(cb_, static_cast<Buffer*>(buffer)->buffer, offset,
                         type == IndexType::UInt16 ? VK_INDEX_TYPE_UINT16 : VK_INDEX_TYPE_UINT32);
}

void CommandBuffer::Draw(uint32_t v, uint32_t i, uint32_t fv, uint32_t fi) { vkCmdDraw(cb_, v, i, fv, fi); }

void CommandBuffer::DrawIndexed(uint32_t ic, uint32_t i, uint32_t fi, int32_t bv, uint32_t finst) {
    vkCmdDrawIndexed(cb_, ic, i, fi, bv, finst);
}

void CommandBuffer::CopyBuffer(L1::Buffer* dst, uint64_t dstOffset, L1::Buffer* src, uint64_t srcOffset, uint64_t size) {
    const VkBufferCopy c{srcOffset, dstOffset, size};
    vkCmdCopyBuffer(cb_, static_cast<Buffer*>(src)->buffer, static_cast<Buffer*>(dst)->buffer, 1, &c);
}

static uint32_t RowLength(const Texture& t, uint32_t rowPitch) {
    const FormatInfo i = GetFormatInfo(t.desc.format);
    return rowPitch ? rowPitch / i.bytesPerBlock * i.blockWidth : 0;
}

void CommandBuffer::CopyBufferToTexture(L1::Texture* dst, const TextureRegion& r, L1::Buffer* src, uint64_t srcOffset, uint32_t rowPitch) {
    auto* t = static_cast<Texture*>(dst);
    VkBufferImageCopy c{};
    c.bufferOffset = srcOffset;
    c.bufferRowLength = RowLength(*t, rowPitch);
    c.imageSubresource = Layers(*t, r.mip, r.layer);
    c.imageOffset = Origin(*t, r);
    c.imageExtent = {r.width, r.height, 1};
    vkCmdCopyBufferToImage(cb_, static_cast<Buffer*>(src)->buffer, t->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
}

void CommandBuffer::CopyTextureToBuffer(L1::Buffer* dst, uint64_t dstOffset, uint32_t rowPitch, L1::Texture* src, const TextureRegion& r) {
    auto* t = static_cast<Texture*>(src);
    VkBufferImageCopy c{};
    c.bufferOffset = dstOffset;
    c.bufferRowLength = RowLength(*t, rowPitch);
    c.imageSubresource = Layers(*t, r.mip, r.layer);
    c.imageOffset = Origin(*t, r);
    c.imageExtent = {r.width, r.height, 1};
    vkCmdCopyImageToBuffer(cb_, t->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, static_cast<Buffer*>(dst)->buffer, 1, &c);
}

void CommandBuffer::CopyTexture(L1::Texture* dst, const TextureRegion& d, L1::Texture* src, const TextureRegion& s) {
    auto* td = static_cast<Texture*>(dst);
    auto* ts = static_cast<Texture*>(src);
    VkImageCopy c{};
    c.srcSubresource = Layers(*ts, s.mip, s.layer);
    c.srcOffset = Origin(*ts, s);
    c.dstSubresource = Layers(*td, d.mip, d.layer);
    c.dstOffset = Origin(*td, d);
    c.extent = {s.width, s.height, 1};
    vkCmdCopyImage(cb_, ts->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, td->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
}

void CommandBuffer::Blit(L1::Texture* dst, const TextureRegion& d, L1::Texture* src, const TextureRegion& s, Filter filter) {
    auto* td = static_cast<Texture*>(dst);
    auto* ts = static_cast<Texture*>(src);
    VkImageBlit b{};
    b.srcSubresource = Layers(*ts, s.mip, s.layer);
    b.srcOffsets[0] = Origin(*ts, s);
    b.srcOffsets[1] = {int32_t(s.x + s.width), int32_t(s.y + s.height), b.srcOffsets[0].z + 1};
    b.dstSubresource = Layers(*td, d.mip, d.layer);
    b.dstOffsets[0] = Origin(*td, d);
    b.dstOffsets[1] = {int32_t(d.x + d.width), int32_t(d.y + d.height), b.dstOffsets[0].z + 1};
    vkCmdBlitImage(cb_, ts->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, td->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &b,
                   filter == Filter::Linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST);
}

void CommandBuffer::BeginQuery(L1::QueryPool* p, uint32_t i) { vkCmdBeginQuery(cb_, static_cast<QueryPool*>(p)->pool, i, 0); }
void CommandBuffer::EndQuery(L1::QueryPool* p, uint32_t i) { vkCmdEndQuery(cb_, static_cast<QueryPool*>(p)->pool, i); }
void CommandBuffer::WriteTimestamp(L1::QueryPool* p, uint32_t i) {
    vkCmdWriteTimestamp2(cb_, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, static_cast<QueryPool*>(p)->pool, i);
}
void CommandBuffer::ResetQueries(L1::QueryPool* p, uint32_t first, uint32_t count) {
    vkCmdResetQueryPool(cb_, static_cast<QueryPool*>(p)->pool, first, count);
}

void CommandBuffer::BeginRegion(const char* name) {
    if (!device_.DebugUtils() || !vkCmdBeginDebugUtilsLabelEXT) return;
    VkDebugUtilsLabelEXT l{VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT};
    l.pLabelName = name;
    vkCmdBeginDebugUtilsLabelEXT(cb_, &l);
}

void CommandBuffer::EndRegion() {
    if (device_.DebugUtils() && vkCmdEndDebugUtilsLabelEXT) vkCmdEndDebugUtilsLabelEXT(cb_);
}


void CommandBuffer::BindComputePipeline(L1::Pipeline* p) {
    vkCmdBindPipeline(cb_, VK_PIPELINE_BIND_POINT_COMPUTE, static_cast<Pipeline*>(p)->pipeline);
}

void CommandBuffer::BindComputeDescriptorSet(L1::PipelineLayout* layout, uint32_t index, L1::DescriptorSet* set) {
    vkCmdBindDescriptorSets(cb_, VK_PIPELINE_BIND_POINT_COMPUTE, static_cast<PipelineLayout*>(layout)->layout, index, 1,
                            &static_cast<DescriptorSet*>(set)->set, 0, nullptr);
}

void CommandBuffer::Dispatch(uint32_t x, uint32_t y, uint32_t z) { vkCmdDispatch(cb_, x, y, z); }


void Queue::Submit(const L1::SubmitDesc& d) {
    std::vector<VkCommandBufferSubmitInfo> cbs;
    for (L1::CommandBuffer* cb : d.commandBuffers) {
        VkCommandBufferSubmitInfo ci{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
        ci.commandBuffer = static_cast<CommandBuffer*>(cb)->Handle();
        cbs.push_back(ci);
    }
    std::vector<VkSemaphoreSubmitInfo> waits, signals;
    for (const L1::FenceValue& f : d.waits) {
        VkSemaphoreSubmitInfo s{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
        s.semaphore = static_cast<Fence*>(f.fence)->semaphore;
        s.value = f.value;
        s.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        waits.push_back(s);
    }
    if (d.waitForImage) {
        VkSemaphoreSubmitInfo s{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
        s.semaphore = static_cast<Swapchain*>(d.waitForImage)->AcquireSemaphore();
        s.stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_2_TRANSFER_BIT;
        waits.push_back(s);
    }
    for (const L1::FenceValue& f : d.signals) {
        VkSemaphoreSubmitInfo s{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
        s.semaphore = static_cast<Fence*>(f.fence)->semaphore;
        s.value = f.value;
        s.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        signals.push_back(s);
    }
    if (d.signalPresent) {
        VkSemaphoreSubmitInfo s{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
        s.semaphore = static_cast<Swapchain*>(d.signalPresent)->PresentSemaphore();
        s.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        signals.push_back(s);
    }
    VkSubmitInfo2 si{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
    si.commandBufferInfoCount = uint32_t(cbs.size());
    si.pCommandBufferInfos = cbs.data();
    si.waitSemaphoreInfoCount = uint32_t(waits.size());
    si.pWaitSemaphoreInfos = waits.data();
    si.signalSemaphoreInfoCount = uint32_t(signals.size());
    si.pSignalSemaphoreInfos = signals.data();
    Check(vkQueueSubmit2(queue_, 1, &si, VK_NULL_HANDLE), "vkQueueSubmit2", device_.Report());
}

bool Queue::Present(L1::Swapchain* swapchain) {
    auto* s = static_cast<Swapchain*>(swapchain);
    VkSemaphore wait = s->PresentSemaphore();
    VkSwapchainKHR sc = s->Handle();
    uint32_t index = s->Index();
    VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    pi.waitSemaphoreCount = 1;
    pi.pWaitSemaphores = &wait;
    pi.swapchainCount = 1;
    pi.pSwapchains = &sc;
    pi.pImageIndices = &index;
    const VkResult r = vkQueuePresentKHR(queue_, &pi);
    return r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR;
}

}
