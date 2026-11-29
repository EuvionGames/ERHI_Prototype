
#include "Debug.h"
#include "Device.h"

#include <cstring>
#include <string>
#include <vector>

namespace ERHI::GL {

using namespace detail;

namespace {

GLenum UsageHint(Usage u) {
    switch (u) {
    case Usage::Immutable: case Usage::Default: return GL_STATIC_DRAW;
    case Usage::Dynamic: return GL_DYNAMIC_DRAW;
    case Usage::Staging: return GL_STREAM_READ;
    }
    return GL_STATIC_DRAW;
}

GLuint Compile(GLenum stage, const char* source, const std::string& name, const Reporter& r) {
    GLuint s = glCreateShader(stage);
    glShaderSource(s, 1, &source, nullptr);
    glCompileShader(s);
    GLint ok = GL_FALSE;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048] = {};
        glGetShaderInfoLog(s, sizeof log, nullptr, log);
        r.Error("GL: compiling " + name + (stage == GL_VERTEX_SHADER ? " (vertex)" : " (fragment)") + " failed:\n" + log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

GLenum ToGL(Topology t) {
    switch (t) {
    case Topology::Triangles: return GL_TRIANGLES;
    case Topology::TriangleStrip: return GL_TRIANGLE_STRIP;
    case Topology::Lines: return GL_LINES;
    case Topology::LineStrip: return GL_LINE_STRIP;
    case Topology::Points: return GL_POINTS;
    }
    return GL_TRIANGLES;
}

}


Buffer::Buffer(Device& d, const BufferDesc& bd) : device(d), desc(bd) {}

void Buffer::Realize() {
    glGenBuffers(1, &id);
    const GLenum target = BindForUpload();
    const void* data = initial.empty() ? desc.initialData : initial.data();
    glBufferData(target, static_cast<GLsizeiptr>(desc.size), data, UsageHint(desc.usage));
    Debug::Label(device.GetCaps(), 0x82E0 , id, desc.name.c_str());
    desc.initialData = nullptr;
    initial.clear();
}

Buffer::~Buffer() { glDeleteBuffers(1, &id); }

GLenum Buffer::BindForUpload() {
    if (desc.bind & BindFlags::Index) {
        glBindVertexArray(device.UploadVao());
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, id);
        return GL_ELEMENT_ARRAY_BUFFER;
    }
    glBindBuffer(GL_COPY_WRITE_BUFFER, id);
    return GL_COPY_WRITE_BUFFER;
}

std::unique_ptr<IBuffer> Device::CreateBuffer(const BufferDesc& desc) {
    if (desc.bind & (BindFlags::Storage | BindFlags::Indirect)) {
        reporter_->Error("GL: storage and indirect buffers are Missing on GL 3.3 / GLES 3.0");
        return nullptr;
    }
    auto b = std::make_unique<Buffer>(*this, desc);
    if (OnGLThread()) {
        RunJobs();
        b->Realize();
    } else {
        if (desc.initialData) {
            const auto* bytes = static_cast<const unsigned char*>(desc.initialData);
            b->initial.assign(bytes, bytes + desc.size);
        }
        b->desc.initialData = nullptr;
        Enqueue([raw = b.get()] { raw->Realize(); });
    }
    return b;
}

void Device::Write(IBuffer* buffer, uint64_t offset, const void* data, uint64_t size) {
    auto* b = static_cast<Buffer*>(buffer);
    if (!OnGLThread()) {
        const auto* bytes = static_cast<const unsigned char*>(data);
        Enqueue([b, offset, copy = std::vector<unsigned char>(bytes, bytes + size)] {
            glBufferSubData(b->BindForUpload(), static_cast<GLintptr>(offset), static_cast<GLsizeiptr>(copy.size()),
                            copy.data());
        });
        return;
    }
    RunJobs();
    glBufferSubData(b->BindForUpload(), static_cast<GLintptr>(offset), static_cast<GLsizeiptr>(size), data);
}

void* Device::Map(IBuffer* buffer, MapMode mode) {
    if (!RequireGLThread("Map")) return nullptr;
    auto* b = static_cast<Buffer*>(buffer);
    if (GetCaps().flavor == Flavor::Web) {
        if (mode == MapMode::Read) {
            reporter_->Error("GL: WebGL can't map for reading; use Device::Read");
            return nullptr;
        }
        b->shadow.resize(b->desc.size);
        return b->shadow.data();
    }
#if defined(__EMSCRIPTEN__)
    return nullptr;
#else
    const GLenum target = b->BindForUpload();
    const GLbitfield access =
        mode == MapMode::Read ? GL_MAP_READ_BIT : (GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_BUFFER_BIT);
    return glMapBufferRange(target, 0, static_cast<GLsizeiptr>(b->desc.size), access);
#endif
}

void Device::Unmap(IBuffer* buffer) {
    if (!RequireGLThread("Unmap")) return;
    auto* b = static_cast<Buffer*>(buffer);
    const GLenum target = b->BindForUpload();
    if (GetCaps().flavor == Flavor::Web) {
        glBufferSubData(target, 0, static_cast<GLsizeiptr>(b->shadow.size()), b->shadow.data());
        return;
    }
#if !defined(__EMSCRIPTEN__)
    glUnmapBuffer(target);
#endif
}


Signature::Signature(const SignatureDesc& d) : ISignature(d) {
    const ShaderBundle& b = *d.shader;
    bindingPoint.assign(b.resourceCount, -1);
    statics.resize(b.resourceCount);
    staticViews.assign(b.resourceCount, nullptr);
    staticSamplers.assign(b.resourceCount, nullptr);
    auto find = [&](const char* name) {
        for (uint32_t i = 0; i < b.resourceCount; ++i) {
            if (std::string(b.resources[i].name) == name) return i;
        }
        return 0u;
    };
    for (uint32_t k = 0; k < b.combinedCount; ++k) {
        combinedTexture.push_back(find(b.combined[k].texture));
        combinedSampler.push_back(find(b.combined[k].sampler));
    }
    int next = 0;
    for (uint32_t i = 0; i < b.resourceCount; ++i) {
        const ResourceKind k = b.resources[i].kind;
        if (k == ResourceKind::UniformBuffer || k == ResourceKind::Constants) bindingPoint[i] = next++;
        if (k == ResourceKind::Constants) constantsPoint = bindingPoint[i];
    }
}

void Signature::SetStaticBuffer(uint32_t slot, IBuffer* buffer, uint64_t offset, uint64_t size) {
    statics[slot] = {static_cast<Buffer*>(buffer)->id, static_cast<GLintptr>(offset), static_cast<GLsizeiptr>(size)};
}

std::unique_ptr<IBinding> Signature::CreateBinding(const char*) { return std::make_unique<Binding>(*this); }

void Binding::SetBuffer(uint32_t slot, IBuffer* buffer, uint64_t offset, uint64_t size) {
    buffers[slot] = {static_cast<Buffer*>(buffer)->id, static_cast<GLintptr>(offset), static_cast<GLsizeiptr>(size)};
}

std::unique_ptr<ISignature> Device::CreateSignature(const SignatureDesc& desc) {
    for (uint32_t i = 0; i < desc.shader->resourceCount; ++i) {
        const ResourceKind k = desc.shader->resources[i].kind;
        if (k == ResourceKind::StorageBuffer || k == ResourceKind::StorageTexture) {
            reporter_->Error(std::string("GL: '") + desc.shader->resources[i].name +
                             "' is a storage resource; StorageResources is Missing on GL 3.3 / GLES 3.0");
            return nullptr;
        }
    }
    return std::make_unique<Signature>(desc);
}


Pipeline::~Pipeline() { glDeleteProgram(program); }

bool Device::BuildProgram(Pipeline& p, const char* vsSource, const char* fsSource, const std::string& name) {
    const std::string cachePath = CachePath(vsSource, fsSource);
    if (LoadProgram(p.program, cachePath)) {
        p.fromCache = true;
        return true;
    }
    GLuint v = Compile(GL_VERTEX_SHADER, vsSource, name, *reporter_);
    GLuint f = Compile(GL_FRAGMENT_SHADER, fsSource, name, *reporter_);
    if (!v || !f) {
        if (v) glDeleteShader(v);
        if (f) glDeleteShader(f);
        return false;
    }
    glAttachShader(p.program, v);
    glAttachShader(p.program, f);
    PrepareForBinary(p.program);
    glLinkProgram(p.program);
    glDeleteShader(v);
    glDeleteShader(f);
    GLint linked = GL_FALSE;
    glGetProgramiv(p.program, GL_LINK_STATUS, &linked);
    if (!linked) {
        char log[2048] = {};
        glGetProgramInfoLog(p.program, sizeof log, nullptr, log);
        reporter_->Error("GL: linking " + name + " failed:\n" + log);
        return false;
    }
    SaveProgram(p.program, cachePath);
    return true;
}

void Device::CreatePipeline(const GraphicsPipelineDesc& desc, ISignature* signature, IRenderPass* pass, PipelineDone done) {
    if (!OnGLThread()) {
        Enqueue([this, desc, signature, pass, done] { CreatePipeline(desc, signature, pass, done); });
        return;
    }
    const bool es = GetCaps().flavor != Flavor::Desktop;
    const std::string name = desc.name.empty() ? desc.shader->name : desc.name;
    const ShaderStageCode* vs = nullptr;
    const ShaderStageCode* fs = nullptr;
    for (uint32_t i = 0; i < desc.shader->stageCount; ++i) {
        const ShaderStageCode& s = desc.shader->stages[i];
        if (s.stage == ShaderStage::Vertex) vs = &s;
        if (s.stage == ShaderStage::Fragment) fs = &s;
    }
    if (!vs || !fs) {
        reporter_->Error("GL: " + name + " needs a vertex and a fragment stage");
        done(nullptr);
        return;
    }

    const char* vsSource = es ? vs->essl300 : vs->glsl330;
    const char* fsSource = es ? fs->essl300 : fs->glsl330;
    auto p = std::make_unique<Pipeline>();
    p->program = glCreateProgram();

    if (!BuildProgram(*p, vsSource, fsSource, name)) {
        done(nullptr);
        return;
    }
    Debug::Label(GetCaps(), 0x82E2 , p->program, name.c_str());

    auto* sig = static_cast<Signature*>(signature);
    glUseProgram(p->program);
    for (uint32_t i = 0; i < desc.shader->resourceCount; ++i) {
        const ShaderResource& res = desc.shader->resources[i];
        if (sig->bindingPoint[i] < 0 || !res.glBlock) continue;
        const GLuint block = glGetUniformBlockIndex(p->program, res.glBlock);
        if (block != GL_INVALID_INDEX) glUniformBlockBinding(p->program, block, static_cast<GLuint>(sig->bindingPoint[i]));
    }
    for (uint32_t k = 0; k < desc.shader->combinedCount; ++k) {
        const GLint loc = glGetUniformLocation(p->program, desc.shader->combined[k].glName);
        if (loc >= 0) glUniform1i(loc, static_cast<GLint>(k));
    }
    p->flipYLocation = glGetUniformLocation(p->program, "erhi_FlipY");
    if (p->flipYLocation >= 0) glUniform1f(p->flipYLocation, 1.0f);
    glUseProgram(0);

    p->signature = sig;
    p->topology = ToGL(desc.topology);
    p->buffers = desc.buffers;
    p->attributes = desc.attributes;
    p->raster = desc.raster;
    p->depth = desc.depth;
    if (!desc.blend.empty()) p->blend = desc.blend[0];
    done(std::move(p));
}


void Device::PushConstants(int bindingPoint, const void* data, uint32_t size) {
    const uint32_t step = (128 + static_cast<uint32_t>(constantsAlignment_) - 1) / static_cast<uint32_t>(constantsAlignment_) *
                          static_cast<uint32_t>(constantsAlignment_);
    if (constantsCursor_ + step > kConstantsRingSize) constantsCursor_ = 0;
    glBindBuffer(GL_UNIFORM_BUFFER, constantsRing_);
    glBufferSubData(GL_UNIFORM_BUFFER, constantsCursor_, size, data);
    glBindBufferRange(GL_UNIFORM_BUFFER, static_cast<GLuint>(bindingPoint), constantsRing_, constantsCursor_, 128);
    constantsCursor_ += step;
}

}
