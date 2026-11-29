
#include <ERHI/CommandList.h>
#include <ERHI/Detail/State.h>

#include <algorithm>
#include <string>

namespace ERHI {

using namespace detail;

Query Device::CreateQuery(QueryType type, const char* name) {
    Query result;
    if (!s_) return result;
    const Feature needed = type == QueryType::Occlusion ? Feature::OcclusionQueries : Feature::TimestampQueries;
    if (!Has(needed)) {
        s_->reporter->Error(std::string("CreateQuery: ") + ToString(needed) + " is Missing on this device");
        return result;
    }
    std::unique_ptr<IQuery> impl = s_->impl->CreateQuery(type, name ? name : "");
    if (!impl) return result;
    ++s_->liveObjects;
    result.ref_ = ObjectRef(s_.get(), impl.release());
    result.type_ = type;
    return result;
}

void Device::ReadQuery(const Query& query, std::function<void(uint64_t)> done) {
    if (s_ && query) s_->impl->ReadQuery(static_cast<IQuery*>(query.Impl()), std::move(done));
}

void Device::Read(const Buffer& buffer, uint64_t offset, uint64_t size,
                  std::function<void(std::span<const std::byte>)> done) {
    if (!s_ || !buffer) return;
    if (!size) size = buffer.Desc().size - offset;
    if (offset + size > buffer.Desc().size) {
        s_->reporter->Error("Read: the range runs past the end of the buffer");
        return;
    }
    s_->impl->ReadBuffer(static_cast<IBuffer*>(buffer.Impl()), offset, size, std::move(done));
}

void Device::Read(const Texture& texture, const TextureRegion& in,
                  std::function<void(std::span<const std::byte>, uint32_t)> done) {
    if (!s_ || !texture) return;
    const TextureDesc& d = texture.Desc();
    if (GetFormatInfo(d.format).compressed || d.samples > 1 || d.transient) {
        s_->reporter->Error("Read: compressed, multisampled and transient textures can't be read back");
        return;
    }
    TextureRegion r = in;
    const uint32_t w = std::max(1u, d.width >> r.mip), h = std::max(1u, d.height >> r.mip);
    if (!r.width) r.width = w - std::min(r.x, w);
    if (!r.height) r.height = h - std::min(r.y, h);
    if (r.mip >= d.mipLevels || r.x + r.width > w || r.y + r.height > h) {
        s_->reporter->Error("Read: the region is outside the texture");
        return;
    }
    s_->impl->ReadTexture(static_cast<ITexture*>(texture.Impl()), r, std::move(done));
}

void CommandList::BeginQuery(Query& q) {
    if (!ref_ || !q) return;
    if (q.Type() != QueryType::Occlusion) {
        ref_.Device()->reporter->Error("BeginQuery: only occlusion queries have a begin and an end");
        return;
    }
    static_cast<ICommandList*>(ref_.Get())->BeginQuery(static_cast<IQuery*>(q.Impl()));
}

void CommandList::EndQuery(Query& q) {
    if (ref_ && q && q.Type() == QueryType::Occlusion) static_cast<ICommandList*>(ref_.Get())->EndQuery(static_cast<IQuery*>(q.Impl()));
}

void CommandList::WriteTimestamp(Query& q) {
    if (!ref_ || !q) return;
    if (q.Type() != QueryType::Timestamp) {
        ref_.Device()->reporter->Error("WriteTimestamp: needs a Timestamp query");
        return;
    }
    static_cast<ICommandList*>(ref_.Get())->WriteTimestamp(static_cast<IQuery*>(q.Impl()));
}

}
