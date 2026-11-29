
#include "Explicit.h"

#include <algorithm>

namespace ERHI::Explicit {

static constexpr uint64_t kDeviceBlock = 64ull << 20;
static constexpr uint64_t kHostBlock = 16ull << 20;

Allocator::~Allocator() {
    for (auto& b : blocks_) {
        if (b->mapped) device_.Unmap(b->memory);
        device_.FreeMemory(b->memory);
    }
}

Allocation Allocator::Allocate(const L1::MemoryRequirements& req, L1::MemoryLocation location) {
    std::lock_guard<std::mutex> lock(mutex_);
    const uint64_t blockSize = location == L1::MemoryLocation::Device ? kDeviceBlock : kHostBlock;
    const uint64_t align = std::max<uint64_t>(req.alignment, 1);

    auto mapIfHost = [&](Block& b) {
        if (location != L1::MemoryLocation::Device) b.mapped = static_cast<unsigned char*>(device_.Map(b.memory));
    };

    if (req.size > blockSize / 2) {
        auto b = std::make_unique<Block>();
        b->memory = device_.AllocateMemory({req.size, location, req.typeMask});
        if (!b->memory) {
            reporter_.Error("out of GPU memory (" + std::to_string(req.size >> 20) + " MB)");
            return {};
        }
        b->size = req.size;
        b->location = location;
        b->typeMask = req.typeMask;
        b->dedicated = true;
        mapIfHost(*b);
        Allocation a{b->memory, 0, req.size, b->mapped, b.get()};
        blocks_.push_back(std::move(b));
        return a;
    }

    for (int pass = 0; pass < 2; ++pass) {
        for (auto& b : blocks_) {
            if (b->dedicated || b->location != location || b->typeMask != req.typeMask) continue;
            for (size_t i = 0; i < b->free.size(); ++i) {
                Range& r = b->free[i];
                const uint64_t start = (r.offset + align - 1) / align * align;
                if (start + req.size > r.offset + r.size) continue;
                const Range before{r.offset, start - r.offset};
                const Range after{start + req.size, r.offset + r.size - (start + req.size)};
                b->free.erase(b->free.begin() + static_cast<std::ptrdiff_t>(i));
                if (after.size) b->free.insert(b->free.begin() + static_cast<std::ptrdiff_t>(i), after);
                if (before.size) b->free.insert(b->free.begin() + static_cast<std::ptrdiff_t>(i), before);
                return {b->memory, start, req.size, b->mapped ? b->mapped + start : nullptr, b.get()};
            }
        }
        if (pass == 0) {
            auto b = std::make_unique<Block>();
            b->memory = device_.AllocateMemory({blockSize, location, req.typeMask});
            if (!b->memory) {
                reporter_.Error("out of GPU memory (a " + std::to_string(blockSize >> 20) + " MB block)");
                return {};
            }
            b->size = blockSize;
            b->location = location;
            b->typeMask = req.typeMask;
            b->free.push_back({0, blockSize});
            mapIfHost(*b);
            blocks_.push_back(std::move(b));
        }
    }
    return {};
}

void Allocator::Free(const Allocation& a) {
    if (!a.block) return;
    std::lock_guard<std::mutex> lock(mutex_);
    Block* b = a.block;
    if (b->dedicated) {
        if (b->mapped) device_.Unmap(b->memory);
        device_.FreeMemory(b->memory);
        blocks_.erase(std::find_if(blocks_.begin(), blocks_.end(), [b](const auto& p) { return p.get() == b; }));
        return;
    }
    auto it = std::lower_bound(b->free.begin(), b->free.end(), a.offset,
                               [](const Range& r, uint64_t off) { return r.offset < off; });
    it = b->free.insert(it, {a.offset, a.size});
    if (it + 1 != b->free.end() && it->offset + it->size == (it + 1)->offset) {
        it->size += (it + 1)->size;
        b->free.erase(it + 1);
    }
    if (it != b->free.begin() && (it - 1)->offset + (it - 1)->size == it->offset) {
        (it - 1)->size += it->size;
        b->free.erase(it);
    }
}

}
