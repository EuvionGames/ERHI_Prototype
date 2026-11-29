
#include "Debug.h"
#include "Device.h"

#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#if defined(__EMSCRIPTEN__)
extern "C" void glGetBufferSubData(GLenum target, GLintptr offset, GLsizeiptr size, void* data);
#endif
#ifndef GL_SAMPLES_PASSED
#define GL_SAMPLES_PASSED 0x8914
#endif
#ifndef GL_TIMESTAMP
#define GL_TIMESTAMP 0x8E28
#endif
#ifndef GL_PROGRAM_BINARY_RETRIEVABLE_HINT
#define GL_PROGRAM_BINARY_RETRIEVABLE_HINT 0x8257
#endif

namespace ERHI::GL {

using namespace detail;


Query::~Query() { glDeleteQueries(1, &id); }

static GLenum OcclusionTarget(const Caps& c) {
    return c.flavor == Flavor::Desktop ? GL_SAMPLES_PASSED : GL_ANY_SAMPLES_PASSED;
}

std::unique_ptr<IQuery> Device::CreateQuery(QueryType type, const char* name) {
    if (!RequireGLThread("CreateQuery")) return nullptr;
    auto q = std::make_unique<Query>(type);
    glGenQueries(1, &q->id);
    (void)name;
    return q;
}

void CommandList::BeginQuery(IQuery* q) { glBeginQuery(OcclusionTarget(device_.GetCaps()), static_cast<Query*>(q)->id); }
void CommandList::EndQuery(IQuery*) { glEndQuery(OcclusionTarget(device_.GetCaps())); }
void CommandList::WriteTimestamp(IQuery* q) {
#if !ERHI_GLES
    glQueryCounter(static_cast<Query*>(q)->id, GL_TIMESTAMP);
#else
    (void)q;
#endif
}

void Device::ReadQuery(IQuery* q, std::function<void(uint64_t)> done) {
    pendingQueries_.push_back({static_cast<Query*>(q), std::move(done)});
}


void Device::ReadBuffer(IBuffer* buffer, uint64_t offset, uint64_t size,
                        std::function<void(std::span<const std::byte>)> done) {
    if (!RequireGLThread("Read")) return;
    RunJobs();
    auto* b = static_cast<Buffer*>(buffer);
    PendingRead r;
    r.bufferDone = std::move(done);
    r.size = size;
    if (GetCaps().flavor == Flavor::Web) {
#if defined(__EMSCRIPTEN__)
        r.cpu.resize(size);
        glGetBufferSubData(b->BindForUpload(), static_cast<GLintptr>(offset), static_cast<GLsizeiptr>(size), r.cpu.data());
#endif
    } else {
        glGenBuffers(1, &r.pbo);
        glBindBuffer(GL_COPY_WRITE_BUFFER, r.pbo);
        glBufferData(GL_COPY_WRITE_BUFFER, static_cast<GLsizeiptr>(size), nullptr, GL_STREAM_READ);
        glBindBuffer(GL_COPY_READ_BUFFER, b->id);
        glCopyBufferSubData(GL_COPY_READ_BUFFER, GL_COPY_WRITE_BUFFER, static_cast<GLintptr>(offset), 0,
                            static_cast<GLsizeiptr>(size));
        r.fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    }
    pendingReads_.push_back(std::move(r));
}

void Device::ReadTexture(ITexture* texture, const TextureRegion& reg,
                         std::function<void(std::span<const std::byte>, uint32_t)> done) {
    if (!RequireGLThread("Read")) return;
    RunJobs();
    auto* t = static_cast<Texture*>(texture);
    const FormatInfo fi = GetFormatInfo(t->desc.format);
    PendingRead r;
    r.textureDone = std::move(done);
    r.rowPitch = reg.width * fi.bytesPerBlock;
    r.size = size_t(r.rowPitch) * reg.height;

    if (!copyFbos_[0]) glGenFramebuffers(2, copyFbos_);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, copyFbos_[0]);
    AttachForCopy(GL_READ_FRAMEBUFFER, *t, reg.mip, reg.layer);
    if (!fi.depth) glReadBuffer(GL_COLOR_ATTACHMENT0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    const auto x = static_cast<GLint>(reg.x), y = static_cast<GLint>(reg.y);
    const auto w = static_cast<GLsizei>(reg.width), h = static_cast<GLsizei>(reg.height);
    if (GetCaps().flavor == Flavor::Web) {
        r.cpu.resize(r.size);
        glReadPixels(x, y, w, h, t->format.format, t->format.type, r.cpu.data());
    } else {
        glGenBuffers(1, &r.pbo);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, r.pbo);
        glBufferData(GL_PIXEL_PACK_BUFFER, static_cast<GLsizeiptr>(r.size), nullptr, GL_STREAM_READ);
        glReadPixels(x, y, w, h, t->format.format, t->format.type, nullptr);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        r.fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    pendingReads_.push_back(std::move(r));
}

void Device::Poll(bool wait) {
    for (size_t i = 0; i < pendingReads_.size();) {
        PendingRead& r = pendingReads_[i];
        if (r.fence) {
            const GLenum s = glClientWaitSync(r.fence, GL_SYNC_FLUSH_COMMANDS_BIT, wait ? 1'000'000'000ull : 0);
            if (s != GL_ALREADY_SIGNALED && s != GL_CONDITION_SATISFIED) {
                ++i;
                continue;
            }
            glDeleteSync(r.fence);
#if !defined(__EMSCRIPTEN__)
            glBindBuffer(GL_COPY_READ_BUFFER, r.pbo);
            const void* p = glMapBufferRange(GL_COPY_READ_BUFFER, 0, static_cast<GLsizeiptr>(r.size), GL_MAP_READ_BIT);
            const std::span<const std::byte> bytes(static_cast<const std::byte*>(p), p ? r.size : 0);
            if (r.bufferDone) r.bufferDone(bytes);
            if (r.textureDone) r.textureDone(bytes, r.rowPitch);
            glUnmapBuffer(GL_COPY_READ_BUFFER);
#endif
            glDeleteBuffers(1, &r.pbo);
        } else {
            if (r.bufferDone) r.bufferDone(r.cpu);
            if (r.textureDone) r.textureDone(r.cpu, r.rowPitch);
        }
        pendingReads_.erase(pendingReads_.begin() + static_cast<std::ptrdiff_t>(i));
    }
    for (size_t i = 0; i < pendingQueries_.size();) {
        const GLuint id = pendingQueries_[i].query->id;
        GLuint available = 0;
        glGetQueryObjectuiv(id, GL_QUERY_RESULT_AVAILABLE, &available);
        if (!available && !wait) {
            ++i;
            continue;
        }
        uint64_t value = 0;
#if !ERHI_GLES
        glGetQueryObjectui64v(id, GL_QUERY_RESULT, &value);
#else
        GLuint v = 0;
        glGetQueryObjectuiv(id, GL_QUERY_RESULT, &v);
        value = v;
#endif
        pendingQueries_[i].done(value);
        pendingQueries_.erase(pendingQueries_.begin() + static_cast<std::ptrdiff_t>(i));
    }
}


static uint64_t Hash(const std::string& text) {
    uint64_t h = 1469598103934665603ull;
    for (unsigned char c : text) {
        h ^= c;
        h *= 1099511628211ull;
    }
    return h;
}

std::string Device::CachePath(const char* vs, const char* fs) const {
    if (cacheFolder_.empty() || !GetCaps().programBinary || GetCaps().flavor == Flavor::Web) return {};
    const Caps& c = GetCaps();
    char name[32];
    snprintf(name, sizeof name, "%016llx.glprogram",
             static_cast<unsigned long long>(Hash(c.renderer + c.version + vs + "|" + fs)));
    return cacheFolder_ + "/" + name;
}

bool Device::LoadProgram(GLuint program, const std::string& path) {
    if (path.empty()) return false;
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::vector<char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (bytes.size() <= sizeof(GLenum)) return false;
    GLenum format = 0;
    std::memcpy(&format, bytes.data(), sizeof format);
#if !defined(__EMSCRIPTEN__)
    glProgramBinary(program, format, bytes.data() + sizeof format, static_cast<GLsizei>(bytes.size() - sizeof format));
    GLint linked = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    return linked == GL_TRUE;
#else
    (void)program;
    return false;
#endif
}

void Device::SaveProgram(GLuint program, const std::string& path) {
#if !defined(__EMSCRIPTEN__)
    if (path.empty()) return;
    GLint length = 0;
    glGetProgramiv(program, GL_PROGRAM_BINARY_LENGTH, &length);
    if (length <= 0) return;
    std::vector<char> bytes(sizeof(GLenum) + static_cast<size_t>(length));
    GLenum format = 0;
    glGetProgramBinary(program, length, nullptr, &format, bytes.data() + sizeof format);
    std::memcpy(bytes.data(), &format, sizeof format);
    std::ofstream out(path, std::ios::binary);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
#else
    (void)program;
    (void)path;
#endif
}

void Device::PrepareForBinary(GLuint program) {
#if !defined(__EMSCRIPTEN__)
    if (!cacheFolder_.empty() && GetCaps().programBinary) {
        glProgramParameteri(program, GL_PROGRAM_BINARY_RETRIEVABLE_HINT, GL_TRUE);
    }
#else
    (void)program;
#endif
}

}
