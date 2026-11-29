#pragma once

#include "Caps.h"
#include "Context.h"
#include "GL.h"

#include <ERHI/Detail/Backend.h>
#include <ERHI/Detail/CommandStream.h>

#include <functional>
#include <string>

#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace ERHI::GL {

class Instance;

class Surface final : public detail::ISurface {
public:
    explicit Surface(std::unique_ptr<PlatformSurface> p) : platform(std::move(p)) {}
    std::unique_ptr<PlatformSurface> platform;
};

class RenderPass final : public detail::IRenderPass {
public:
    explicit RenderPass(const RenderPassDesc& d) : desc(d) {}
    const RenderPassDesc& Desc() const override { return desc; }
    RenderPassDesc desc;
};

class TextureView;

class Framebuffer final : public detail::IFramebuffer {
public:
    Framebuffer(GLuint f, Extent2D e) : fbo(f), extent(e) {}
    ~Framebuffer() override;
    Extent2D Extent() const override { return extent; }
    void Realize();

    GLuint fbo;
    Extent2D extent;
    std::vector<TextureView*> colors;
    TextureView* depth = nullptr;
    std::vector<TextureView*> resolves;
    std::vector<uint32_t> resolveFrom;
    GLuint resolveFbo = 0;
    std::string name;
};

class Device;


class Buffer final : public detail::IBuffer {
public:
    Buffer(Device& d, const BufferDesc& desc);
    ~Buffer() override;
    void Realize();
    const BufferDesc& Desc() const override { return desc; }
    GLenum BindForUpload();

    Device& device;
    BufferDesc desc;
    GLuint id = 0;
    std::vector<unsigned char> shadow;
    std::vector<unsigned char> initial;
};


struct GLFormat {
    GLenum internal = 0;
    GLenum format = 0;
    GLenum type = 0;
    bool compressed = false;
};
GLFormat ToGLFormat(Format f, Flavor flavor);

class TextureView;

class Texture final : public detail::ITexture {
public:
    Texture(Device& d, const TextureDesc& desc, GLFormat format);
    ~Texture() override;
    void Realize();
    const TextureDesc& Desc() const override { return desc; }
    detail::ITextureView* DefaultView() override;
    void ApplyMipRange(uint32_t base, uint32_t count);

    Device& device;
    TextureDesc desc;
    GLFormat format;
    GLenum target;
    GLuint id = 0;
    bool renderbuffer = false;
    uint32_t appliedBase = 0, appliedMax = 0;
    std::unique_ptr<TextureView> defaultView;
};

class TextureView final : public detail::ITextureView {
public:
    TextureView(Texture& t, const TextureViewDesc& d) : texture(t), desc(d) {}
    const TextureViewDesc& Desc() const override { return desc; }
    Extent2D Extent() const override;
    uint32_t Samples() const override;
    uint32_t Bind() const override;
    Texture& texture;
    TextureViewDesc desc;
};

class Sampler final : public detail::ISampler {
public:
    explicit Sampler(const SamplerDesc& d) : desc(d) {}
    ~Sampler() override;
    void Realize(const Caps& caps);
    SamplerDesc desc;
    GLuint id = 0;
};


class Query final : public detail::IQuery {
public:
    explicit Query(QueryType t) : type(t) {}
    ~Query() override;
    QueryType type;
    GLuint id = 0;
};

void AttachForCopy(GLenum fboTarget, Texture& t, uint32_t mip, uint32_t layer);

struct BoundBuffer {
    GLuint id = 0;
    GLintptr offset = 0;
    GLsizeiptr size = 0;
};

class Signature final : public detail::ISignature {
public:
    explicit Signature(const SignatureDesc& d);
    void SetStaticBuffer(uint32_t slot, detail::IBuffer* buffer, uint64_t offset, uint64_t size) override;
    void SetStaticView(uint32_t slot, detail::ITextureView* view) override;
    void SetStaticSampler(uint32_t slot, detail::ISampler* sampler) override;
    std::unique_ptr<detail::IBinding> CreateBinding(const char* name) override;

    std::vector<int> bindingPoint;
    int constantsPoint = -1;
    uint32_t constantsSize = 0;
    std::vector<BoundBuffer> statics;
    std::vector<TextureView*> staticViews;
    std::vector<Sampler*> staticSamplers;
    std::vector<uint32_t> combinedTexture, combinedSampler;
};

class Binding final : public detail::IBinding {
public:
    explicit Binding(Signature& s) : signature(s), buffers(s.bindingPoint.size()) {
        views.resize(s.bindingPoint.size());
        samplers.resize(s.bindingPoint.size());
    }
    void SetBuffer(uint32_t slot, detail::IBuffer* buffer, uint64_t offset, uint64_t size) override;
    void SetView(uint32_t slot, detail::ITextureView* view) override;
    void SetSampler(uint32_t slot, detail::ISampler* sampler) override;

    Signature& signature;
    std::vector<BoundBuffer> buffers;
    std::vector<TextureView*> views;
    std::vector<Sampler*> samplers;
};

void BindTextureUnits(const Signature& sig, const Binding* binding);

class Pipeline final : public detail::IPipeline {
public:
    ~Pipeline() override;
    GLuint program = 0;
    bool fromCache = false;
    GLint flipYLocation = -1;
    Signature* signature = nullptr;
    GLenum topology = GL_TRIANGLES;
    std::vector<VertexBufferLayout> buffers;
    std::vector<VertexAttribute> attributes;
    RasterState raster;
    DepthState depth;
    BlendState blend;
};

class Swapchain final : public detail::ISwapchain {
public:
    Swapchain(Device& device, PlatformSurface* surface, const SwapchainDesc& desc);
    Extent2D Extent() const override { return framebuffer_.extent; }
    Format GetFormat() const override { return Format::RGBA8Unorm; }
    PresentMode GetPresentMode() const override { return mode_; }
    detail::IRenderPass* GetRenderPass() override { return &pass_; }
    detail::IFramebuffer* CurrentFramebuffer() override { return &framebuffer_; }
    bool AcquireNext() override;
    void Present() override;
    void Resize(Extent2D size) override;

private:
    Device& device_;
    PlatformSurface* surface_;
    PresentMode mode_;
    RenderPass pass_;
    Framebuffer framebuffer_;
};

class CommandList final : public detail::ICommandList {
public:
    CommandList(Device& device, ListMode mode) : device_(device), mode_(mode) {}
    ListMode Mode() const override { return mode_; }
    void BeginRenderPass(detail::IRenderPass* pass, detail::IFramebuffer* fb, std::span<const ClearValue> clears) override;
    void EndRenderPass() override;
    void SetViewport(const Viewport& v) override;
    void SetScissor(const Rect2D& s) override;
    void BeginRegion(const char* name) override;
    void EndRegion() override;

    void SetPipeline(detail::IPipeline* pipeline) override;
    void Commit(detail::IBinding* binding) override;
    void SetVertexBuffers(uint32_t first, std::span<detail::IBuffer* const> buffers,
                          std::span<const uint64_t> offsets) override;
    void SetIndexBuffer(detail::IBuffer* buffer, IndexType type, uint64_t offset) override;
    void SetConstants(const void* data, uint32_t size) override;
    void Draw(const DrawArgs& args) override;
    void DrawIndexed(const DrawIndexedArgs& args) override;

    void CopyBuffer(detail::IBuffer* dst, uint64_t dstOffset, detail::IBuffer* src, uint64_t srcOffset,
                    uint64_t size) override;
    void CopyBufferToTexture(detail::ITexture* dst, const TextureRegion& region, detail::IBuffer* src,
                             uint64_t srcOffset, uint32_t rowPitch) override;
    void CopyTexture(detail::ITexture* dst, const TextureRegion& d, detail::ITexture* src,
                     const TextureRegion& s) override;
    void Blit(detail::ITexture* dst, const TextureRegion& d, detail::ITexture* src, const TextureRegion& s,
              Filter filter) override;
    void GenerateMips(detail::ITexture* texture) override;
    void ExecuteLists(std::span<detail::ICommandList* const> lists) override;
    void BeginQuery(detail::IQuery* q) override;
    void EndQuery(detail::IQuery* q) override;
    void WriteTimestamp(detail::IQuery* q) override;
    void Transition(detail::ITexture*, ResourceState) override {}
    void Transition(detail::IBuffer*, ResourceState) override {}

private:
    void ApplyFlip();
    bool flipped_ = false;
    detail::IRenderPass* pass_ = nullptr;
    Framebuffer* framebuffer_ = nullptr;

    void ApplyVertexLayout(int32_t baseVertex, uint32_t firstInstance);
    void FlushConstants();

    Device& device_;
    ListMode mode_;
    Extent2D target_{};

    Pipeline* pipeline_ = nullptr;
    BoundBuffer vertexBuffers_[32];
    GLuint indexBuffer_ = 0;
    IndexType indexType_ = IndexType::UInt16;
    uint64_t indexOffset_ = 0;
    bool layoutDirty_ = true;
    int32_t appliedBaseVertex_ = 0;
    uint32_t appliedFirstInstance_ = 0;
    unsigned char constants_[128] = {};
    uint32_t constantsSize_ = 0;
    bool constantsDirty_ = false;
};

class Device final : public detail::IDevice {
public:
    Device(Instance& instance, const detail::DeviceCreateInfo& info);
    ~Device() override;

    void WaitIdle() override;
    std::unique_ptr<detail::ISwapchain> CreateSwapchain(const SwapchainDesc& desc, detail::ISurface* surface) override;
    std::unique_ptr<detail::IRenderPass> CreateRenderPass(const RenderPassDesc& desc) override;
    std::unique_ptr<detail::ICommandList> BeginList(ListMode mode, const char* name) override;
    void Submit(std::span<detail::ICommandList* const> lists) override;
    void BeginFrame(uint64_t frame) override;
    void EndFrame(uint64_t frame) override;
    void Release(std::unique_ptr<detail::IObject> object) override;
    void Suspend(detail::ISurface* surface) override;
    bool Resume(detail::ISurface* surface, const NativeWindow& window) override;

    std::unique_ptr<detail::IBuffer> CreateBuffer(const BufferDesc& desc) override;
    void Write(detail::IBuffer* buffer, uint64_t offset, const void* data, uint64_t size) override;
    void* Map(detail::IBuffer* buffer, MapMode mode) override;
    void Unmap(detail::IBuffer* buffer) override;
    std::unique_ptr<detail::ISignature> CreateSignature(const SignatureDesc& desc) override;
    void CreatePipeline(const GraphicsPipelineDesc& desc, detail::ISignature* signature, detail::IRenderPass* pass,
                        PipelineDone done) override;

    std::unique_ptr<detail::ITexture> CreateTexture(const TextureDesc& desc) override;
    void WriteTexture(detail::ITexture* texture, const TextureRegion& region, const void* data,
                      uint32_t rowPitch) override;
    std::unique_ptr<detail::ITextureView> CreateView(detail::ITexture* texture, const TextureViewDesc& desc) override;
    std::unique_ptr<detail::ISampler> CreateSampler(const SamplerDesc& desc) override;
    std::unique_ptr<detail::IFramebuffer> CreateFramebuffer(const FramebufferDesc& desc, detail::IRenderPass* pass,
                                                            std::span<detail::ITextureView* const> colors,
                                                            detail::ITextureView* depthStencil,
                                                            std::span<detail::ITextureView* const> resolves) override;

    std::unique_ptr<detail::IQuery> CreateQuery(QueryType type, const char* name) override;
    void ReadQuery(detail::IQuery* q, std::function<void(uint64_t)> done) override;
    void ReadBuffer(detail::IBuffer* b, uint64_t offset, uint64_t size,
                    std::function<void(std::span<const std::byte>)> done) override;
    void ReadTexture(detail::ITexture* t, const TextureRegion& r,
                     std::function<void(std::span<const std::byte>, uint32_t)> done) override;
    void Poll(bool wait);
    std::string CachePath(const char* vs, const char* fs) const;
    bool LoadProgram(GLuint program, const std::string& path);
    void SaveProgram(GLuint program, const std::string& path);
    void PrepareForBinary(GLuint program);

    void Enqueue(std::function<void()> job);
    void RunJobs();

    void UploadRegion(Texture& t, const TextureRegion& r, const void* data, uint32_t rowPitch);
    void BlitTextures(Texture& dst, const TextureRegion& d, Texture& src, const TextureRegion& s, GLenum filter);

    GLuint DrawVao() const { return drawVao_; }
    GLuint UploadVao() const { return uploadVao_; }
    void PushConstants(int bindingPoint, const void* data, uint32_t size);
    bool BuildProgram(Pipeline& p, const char* vsSource, const char* fsSource, const std::string& name);
    uint32_t enabledAttributes = 0;

    bool OnGLThread() const { return std::this_thread::get_id() == glThread_; }
    bool RequireGLThread(const char* what) const;

    Context& GetContext() const;
    const Caps& GetCaps() const;
    const detail::Reporter& Report() const { return *reporter_; }

private:
    void DeletePending();

    Instance& instance_;
    const detail::Reporter* reporter_;
    std::thread::id glThread_;
    uint32_t framesInFlight_ = 1;
    std::vector<GLsync> frameFences_;

    GLuint copyFbos_[2] = {0, 0};
    GLuint drawVao_ = 0;
    GLuint uploadVao_ = 0;
    GLuint constantsRing_ = 0;
    GLint constantsAlignment_ = 256;
    uint32_t constantsCursor_ = 0;
    static constexpr uint32_t kConstantsRingSize = 256 * 1024;

    std::mutex pendingMutex_;
    std::vector<std::unique_ptr<detail::IObject>> pending_;
    struct PendingRead {
        GLsync fence = nullptr;
        GLuint pbo = 0;
        size_t size = 0;
        uint32_t rowPitch = 0;
        std::vector<std::byte> cpu;
        std::function<void(std::span<const std::byte>)> bufferDone;
        std::function<void(std::span<const std::byte>, uint32_t)> textureDone;
    };
    struct PendingQuery {
        Query* query;
        std::function<void(uint64_t)> done;
    };
    std::vector<PendingRead> pendingReads_;
    std::vector<PendingQuery> pendingQueries_;
    std::string cacheFolder_;

    std::mutex jobsMutex_;
    std::vector<std::function<void()>> jobs_;
};

}
