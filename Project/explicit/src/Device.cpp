
#include "Explicit.h"

#include <ERHI/Instance.h>

#include <algorithm>
#include <cstring>
#include <fstream>

namespace ERHI::Explicit {

using namespace detail;

static constexpr uint64_t kStagingSize = 16ull << 20;

Device::Device(L1::Device* l1, const DeviceCreateInfo& info, BackendKind kind)
    : l1_(l1),
      reporter_(info.reporter),
      kind_(kind),
      allocator_(std::make_unique<Allocator>(*l1, *info.reporter)),
      queue_(l1->GetQueue(L1::QueueRole::Graphics)),
      fence_(l1->CreateFence(0)),
      framesInFlight_(info.desc->framesInFlight ? info.desc->framesInFlight : 1),
      frames_(framesInFlight_) {
    descriptorPools_.push_back(l1_->CreateDescriptorPool({1024, 1024, 1024, 1024, 1024, 0}));
    if (!info.desc->pipelineCacheFolder.empty()) {
        cacheFile_ = info.desc->pipelineCacheFolder + "/erhi_" + ToString(kind) + ".pipelinecache";
        std::ifstream in(cacheFile_, std::ios::binary);
        if (in) {
            std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            l1_->LoadPipelineCache(bytes);
        }
    }
}

Device::~Device() {
    WaitIdle();
    if (!cacheFile_.empty()) {
        const std::vector<unsigned char> bytes = l1_->SavePipelineCache();
        std::ofstream out(cacheFile_, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    upload_.reset();
    for (Frame& f : frames_) {
        for (auto& d : f.deletions) d();
        for (auto& [thread, pool] : f.pools) l1_->DestroyCommandPool(pool);
        for (auto& [buffer, memory] : f.extraStaging) {
            l1_->DestroyBuffer(buffer);
            allocator_->Free(memory);
        }
        if (f.staging) {
            l1_->DestroyBuffer(f.staging);
            allocator_->Free(f.stagingMemory);
        }
    }
    for (L1::DescriptorPool* p : descriptorPools_) l1_->DestroyDescriptorPool(p);
    l1_->DestroyFence(fence_);
    allocator_.reset();
    delete l1_;
}


void Device::BeginFrame(uint64_t frame) {
    SubmitLists({}, false, nullptr);
    std::vector<std::function<void()>> deletions;
    {
        std::lock_guard<std::mutex> lock(frameMutex_);
        frames_[slot_].fenceValue = std::max(frames_[slot_].fenceValue, submitted_);
        slot_ = static_cast<uint32_t>(frame % framesInFlight_);
        Frame& f = frames_[slot_];
        fence_->Wait(f.fenceValue, ~0ull);
        deletions.swap(f.deletions);
        for (auto& [thread, pool] : f.pools) l1_->ResetCommandPool(pool);
        f.stagingUsed = 0;
        for (auto& [buffer, memory] : f.extraStaging) {
            l1_->DestroyBuffer(buffer);
            allocator_->Free(memory);
        }
        f.extraStaging.clear();
    }
    for (auto& d : deletions) d();
    Poll(false);
}

void Device::EndFrame(uint64_t) {
    SubmitLists({}, false, nullptr);
    std::lock_guard<std::mutex> lock(frameMutex_);
    frames_[slot_].fenceValue = submitted_;
}

void Device::Defer(std::function<void()> what) {
    std::lock_guard<std::mutex> lock(frameMutex_);
    frames_[slot_].deletions.push_back(std::move(what));
}

void Device::Release(std::unique_ptr<IObject> object) {
    Defer([o = object.release()] { delete o; });
}

L1::CommandBuffer* Device::NewCommandBuffer() {
    std::lock_guard<std::mutex> lock(frameMutex_);
    L1::CommandPool*& pool = frames_[slot_].pools[std::this_thread::get_id()];
    if (!pool) pool = l1_->CreateCommandPool(L1::QueueRole::Graphics);
    return l1_->AllocateCommandBuffer(pool);
}

void Device::WaitIdle() {
    SubmitLists({}, false, nullptr);
    queue_->WaitIdle();
    fence_->Wait(submitted_, ~0ull);
    Poll(true);
}


std::unique_ptr<ICommandList> Device::BeginList(ListMode mode, const char*) {
    L1::CommandBuffer* cb = NewCommandBuffer();
    cb->Begin();
    return std::make_unique<CommandList>(*this, mode, cb);
}

void Device::Submit(std::span<ICommandList* const> lists) {
    std::vector<CommandList*> xs;
    for (ICommandList* l : lists) xs.push_back(static_cast<CommandList*>(l));
    SubmitLists(std::move(xs), true, nullptr);
}

void Device::SubmitLists(std::vector<CommandList*> lists, bool, Swapchain* present) {
    std::lock_guard<std::mutex> submit(submitMutex_);
    std::unique_ptr<CommandList> uploads;
    {
        std::lock_guard<std::mutex> lock(uploadMutex_);
        uploads = std::move(upload_);
    }
    if (uploads) lists.insert(lists.begin(), uploads.get());
    if (lists.empty() && !present) return;

    std::vector<L1::CommandBuffer*> cbs;
    for (CommandList* l : lists) {
        l->Close();
        std::vector<L1::TextureBarrier> tb;
        std::vector<L1::BufferBarrier> bb;
        for (auto& [t, use] : l->textures) {
            if (t->layout != use.first) tb.push_back({t->l1, t->layout, use.first});
            t->layout = use.current;
        }
        for (auto& [b, use] : l->buffers) {
            if (b->state != use.first) bb.push_back({b->l1, b->state, use.first});
            b->state = use.current;
        }
        if (!tb.empty() || !bb.empty()) {
            L1::CommandBuffer* fix = NewCommandBuffer();
            fix->Begin();
            fix->Barrier(tb, bb);
            fix->End();
            cbs.push_back(fix);
        }
        cbs.insert(cbs.end(), l->commandBuffers.begin(), l->commandBuffers.end());
    }
    if (present) {
        Texture* image = present->CurrentImage();
        L1::CommandBuffer* last = NewCommandBuffer();
        last->Begin();
        const L1::TextureBarrier b{image->l1, image->layout, L1::Layout::Present};
        last->Barrier({&b, 1}, {});
        last->End();
        image->layout = L1::Layout::Present;
        cbs.push_back(last);
    }

    const L1::FenceValue signal{fence_, ++submitted_};
    L1::SubmitDesc sd;
    sd.commandBuffers = cbs;
    sd.signals = {&signal, 1};
    sd.waitForImage = pendingAcquire_ ? pendingAcquire_->L1() : nullptr;
    sd.signalPresent = present ? present->L1() : nullptr;
    pendingAcquire_ = nullptr;
    queue_->Submit(sd);

    for (CommandList* l : lists) {
        if (l != uploads.get()) delete l;
    }
}

void Device::PresentSwapchain(Swapchain& s) {
    SubmitLists({}, true, &s);
    queue_->Present(s.L1());
}


CommandList& Device::UploadList() {
    if (!upload_) {
        L1::CommandBuffer* cb = NewCommandBuffer();
        cb->Begin();
        upload_ = std::make_unique<CommandList>(*this, ListMode::Recorded, cb);
    }
    return *upload_;
}

Device::Staging Device::StageUpload(uint64_t size, uint64_t alignment) {
    std::lock_guard<std::mutex> lock(frameMutex_);
    Frame& f = frames_[slot_];
    auto make = [&](uint64_t bytes, Allocation& memory) {
        L1::Buffer* b = l1_->CreateBuffer({bytes, L1::BufferUsage::CopySrc, "ERHI staging"});
        memory = allocator_->Allocate(l1_->Requirements(b), L1::MemoryLocation::Upload);
        l1_->BindMemory(b, memory.memory, memory.offset);
        return b;
    };
    if (!f.staging) {
        f.stagingSize = kStagingSize;
        f.staging = make(kStagingSize, f.stagingMemory);
    }
    const uint64_t at = (f.stagingUsed + alignment - 1) / alignment * alignment;
    if (at + size <= f.stagingSize) {
        f.stagingUsed = at + size;
        return {f.staging, at, f.stagingMemory.mapped + at};
    }
    Allocation memory;
    L1::Buffer* b = make(size, memory);
    f.extraStaging.emplace_back(b, memory);
    return {b, 0, memory.mapped};
}


Buffer::~Buffer() {
    if (ownsL1) device.L1Device().DestroyBuffer(l1);
    device.Memory().Free(memory);
}

std::unique_ptr<IBuffer> Device::CreateBuffer(const BufferDesc& desc) {
    if ((desc.bind & BindFlags::Storage) && !(desc.bind & BindFlags::Indirect)) return CreateStorageBuffer(desc);
    if (desc.bind & (BindFlags::Storage | BindFlags::Indirect)) {
        reporter_->Error("ERHI_Explicit: storage and indirect buffers come with compute, which isn't implemented yet");
        return nullptr;
    }
    auto b = std::make_unique<Buffer>(*this);
    b->desc = desc;
    uint32_t usage = L1::BufferUsage::CopySrc | L1::BufferUsage::CopyDst;
    if (desc.bind & BindFlags::Vertex) usage |= L1::BufferUsage::Vertex;
    if (desc.bind & BindFlags::Index) usage |= L1::BufferUsage::Index;
    if (desc.bind & BindFlags::Uniform) usage |= L1::BufferUsage::Uniform;
    b->l1 = l1_->CreateBuffer({desc.size, usage, desc.name});
    if (!b->l1) return nullptr;
    const L1::MemoryLocation where = desc.usage == Usage::Staging ? L1::MemoryLocation::Readback : L1::MemoryLocation::Device;
    b->memory = allocator_->Allocate(l1_->Requirements(b->l1), where);
    if (!b->memory.memory || !l1_->BindMemory(b->l1, b->memory.memory, b->memory.offset)) return nullptr;
    if (!desc.name.empty()) l1_->SetName(b->l1, desc.name.c_str());
    if (desc.initialData) Write(b.get(), 0, desc.initialData, desc.size);
    b->desc.initialData = nullptr;
    return b;
}

void Device::Write(IBuffer* buffer, uint64_t offset, const void* data, uint64_t size) {
    auto* b = static_cast<Buffer*>(buffer);
    const Staging s = StageUpload(size);
    std::memcpy(s.cpu, data, size);
    std::lock_guard<std::mutex> lock(uploadMutex_);
    CommandList& up = UploadList();
    up.Require(b, L1::Access::CopyDst);
    up.Current()->CopyBuffer(b->l1, offset, s.buffer, s.offset, size);
}

void* Device::Map(IBuffer* buffer, MapMode mode) {
    auto* b = static_cast<Buffer*>(buffer);
    if (mode == MapMode::Read) return b->memory.mapped;
    const Staging s = StageUpload(b->desc.size);
    b->mapBuffer = s.buffer;
    b->mapOffset = s.offset;
    return s.cpu;
}

void Device::Unmap(IBuffer* buffer) {
    auto* b = static_cast<Buffer*>(buffer);
    if (!b->mapBuffer) return;
    std::lock_guard<std::mutex> lock(uploadMutex_);
    CommandList& up = UploadList();
    up.Require(b, L1::Access::CopyDst);
    up.Current()->CopyBuffer(b->l1, 0, b->mapBuffer, b->mapOffset, b->desc.size);
    b->mapBuffer = nullptr;
}


void Device::ReadBuffer(IBuffer* buffer, uint64_t offset, uint64_t size, std::function<void(std::span<const std::byte>)> done) {
    auto* src = static_cast<Buffer*>(buffer);
    std::unique_ptr<IBuffer> dst = CreateBuffer({size, Usage::Staging, 0, nullptr, "ERHI readback"});
    auto* d = static_cast<Buffer*>(dst.get());
    {
        std::lock_guard<std::mutex> lock(uploadMutex_);
        CommandList& up = UploadList();
        up.Require(src, L1::Access::CopySrc);
        up.Require(d, L1::Access::CopyDst);
        up.Current()->CopyBuffer(d->l1, 0, src->l1, offset, size);
    }
    SubmitLists({}, false, nullptr);
    reads_.push_back({submitted_, static_cast<Buffer*>(dst.release()), size, 0, std::move(done), nullptr});
}

void Device::ReadTexture(ITexture* texture, const TextureRegion& r, std::function<void(std::span<const std::byte>, uint32_t)> done) {
    auto* src = static_cast<Texture*>(texture);
    const uint32_t pitch = r.width * GetFormatInfo(src->desc.format).bytesPerBlock;
    const uint64_t size = uint64_t(pitch) * r.height;
    std::unique_ptr<IBuffer> dst = CreateBuffer({size, Usage::Staging, 0, nullptr, "ERHI readback"});
    auto* d = static_cast<Buffer*>(dst.get());
    {
        std::lock_guard<std::mutex> lock(uploadMutex_);
        CommandList& up = UploadList();
        up.CopyTextureToBuffer(*d, 0, pitch, *src, r);
    }
    SubmitLists({}, false, nullptr);
    reads_.push_back({submitted_, static_cast<Buffer*>(dst.release()), size_t(size), pitch, nullptr, std::move(done)});
}

Query::~Query() { device.L1Device().DestroyQueryPool(pool); }

std::unique_ptr<IQuery> Device::CreateQuery(QueryType type, const char*) {
    auto q = std::make_unique<Query>(*this);
    q->type = type;
    q->pool = l1_->CreateQueryPool(type, 1);
    return q;
}

void Device::ReadQuery(IQuery* q, std::function<void(uint64_t)> done) {
    queries_.push_back({submitted_ + 1, static_cast<Query*>(q), std::move(done)});
}

void Device::Poll(bool wait) {
    const uint64_t done = fence_->CompletedValue();
    for (size_t i = 0; i < reads_.size();) {
        PendingRead& r = reads_[i];
        if (!wait && done < r.fenceValue) {
            ++i;
            continue;
        }
        const std::span<const std::byte> bytes(reinterpret_cast<const std::byte*>(r.buffer->memory.mapped), r.size);
        if (r.bufferDone) r.bufferDone(bytes);
        if (r.textureDone) r.textureDone(bytes, r.rowPitch);
        Release(std::unique_ptr<IObject>(r.buffer));
        reads_.erase(reads_.begin() + static_cast<std::ptrdiff_t>(i));
    }
    for (size_t i = 0; i < queries_.size();) {
        PendingQuery& q = queries_[i];
        if (!wait && done < q.fenceValue) {
            ++i;
            continue;
        }
        uint64_t value = 0;
        l1_->QueryResults(q.query->pool, 0, 1, &value);
        q.done(value);
        queries_.erase(queries_.begin() + static_cast<std::ptrdiff_t>(i));
    }
}


void Device::Suspend(ISurface*) { WaitIdle(); }

bool Device::Resume(ISurface*, const NativeWindow&) {
    reporter_->Error("ERHI_Explicit: Resume with a new window isn't implemented yet; recreate the device");
    return false;
}

}
