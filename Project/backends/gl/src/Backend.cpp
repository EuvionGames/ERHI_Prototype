#include "Debug.h"
#include "Device.h"

#include <ERHI/GL/Backend.h>
#include <ERHI/Instance.h>

namespace ERHI::GL {

using namespace detail;

class Instance final : public IBackendInstance {
public:
    explicit Instance(const Reporter& r) : reporter(r) {}

    std::unique_ptr<ISurface> CreateSurface(const NativeWindow& window) override {
        if (context && !context->SharesAcrossWindows()) {
            reporter.Info("GL: this platform has one window per context");
            return nullptr;
        }
        std::unique_ptr<PlatformSurface> p = CreatePlatformSurface(window, context, reporter);
        if (!p) return nullptr;
        if (!firstSurface) firstSurface = p.get();
        return std::make_unique<Surface>(std::move(p));
    }

    std::vector<std::unique_ptr<IAdapter>> EnumerateAdapters(ISurface* surface) override;

    bool Prepare(ISurface* surface, bool windowless) {
        if (!context) {
            if (!windowless) return false;
            context = CreateWindowlessContext(reporter);
            if (!context) return false;
        }
        PlatformSurface* target = surface ? static_cast<Surface*>(surface)->platform.get() : nullptr;
        if (!context->MakeCurrent(target)) {
            reporter.Error("GL: could not make the context current");
            return false;
        }
        if (!capsReady) {
            caps = QueryCaps(context->GetFlavor());
            caps.swapInterval = context->CanSetSwapInterval();
            caps.windowless = windowless;
            capsReady = true;
        }
        return true;
    }

    const Reporter& reporter;
    std::unique_ptr<Context> context;
    PlatformSurface* firstSurface = nullptr;
    Caps caps;
    bool capsReady = false;
    bool hasDevice = false;
};

class Adapter final : public IAdapter {
public:
    explicit Adapter(Instance& i) : instance_(i), checklist_(i.caps) {
        const Caps& c = i.caps;
        info_.backend = BackendKind::GL;
        info_.name = c.renderer;
        info_.vendor = c.vendor;
        info_.apiVersion = c.version;
        info_.type = (c.renderer.find("llvmpipe") != std::string::npos ||
                      c.renderer.find("SwiftShader") != std::string::npos)
                         ? AdapterType::Software
                         : AdapterType::Unknown;
    }
    const AdapterInfo& Info() const override { return info_; }
    const FeatureChecklist& Features() const override { return checklist_; }
    const Limits& GetLimits() const override { return instance_.caps.limits; }
    ListMode DefaultListMode() const override { return ListMode::Immediate; }

    std::unique_ptr<IDevice> CreateDevice(const DeviceCreateInfo& info) override {
        if (instance_.hasDevice) {
            info.reporter->Error("GL: one device per instance; the context is the device");
            return nullptr;
        }
        if (!instance_.Prepare(info.surface, info.surface == nullptr)) return nullptr;
        instance_.hasDevice = true;
        return std::make_unique<Device>(instance_, info);
    }

private:
    Instance& instance_;
    Checklist checklist_;
    AdapterInfo info_;
};

std::vector<std::unique_ptr<IAdapter>> Instance::EnumerateAdapters(ISurface* surface) {
    std::vector<std::unique_ptr<IAdapter>> out;
    if (Prepare(surface, surface == nullptr)) out.push_back(std::make_unique<Adapter>(*this));
    return out;
}


Device::Device(Instance& instance, const DeviceCreateInfo& info)
    : instance_(instance),
      reporter_(info.reporter),
      glThread_(std::this_thread::get_id()) {
    Debug::Install(instance.caps, reporter_);
    framesInFlight_ = info.desc->framesInFlight ? info.desc->framesInFlight : 1;
    frameFences_.assign(framesInFlight_, nullptr);
    cacheFolder_ = info.desc->pipelineCacheFolder;
    glGenVertexArrays(1, &drawVao_);
    glGenVertexArrays(1, &uploadVao_);
    glGetIntegerv(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, &constantsAlignment_);
    glGenBuffers(1, &constantsRing_);
    glBindBuffer(GL_UNIFORM_BUFFER, constantsRing_);
    glBufferData(GL_UNIFORM_BUFFER, kConstantsRingSize, nullptr, GL_DYNAMIC_DRAW);
}

Device::~Device() {
    if (OnGLThread()) {
        RunJobs();
        for (PendingRead& r : pendingReads_) {
            if (r.fence) glDeleteSync(r.fence);
            if (r.pbo) glDeleteBuffers(1, &r.pbo);
        }
        DeletePending();
        for (GLsync& f : frameFences_) {
            if (f) glDeleteSync(f);
        }
        glDeleteVertexArrays(1, &drawVao_);
        glDeleteVertexArrays(1, &uploadVao_);
        glDeleteBuffers(1, &constantsRing_);
    }
    instance_.hasDevice = false;
}

Context& Device::GetContext() const { return *instance_.context; }
const Caps& Device::GetCaps() const { return instance_.caps; }

bool Device::RequireGLThread(const char* what) const {
    if (OnGLThread()) return true;
    reporter_->Error(std::string(what) + ": GL calls must come from the thread that created the device");
    return false;
}

void Device::WaitIdle() {
    if (!RequireGLThread("WaitIdle")) return;
    RunJobs();
    glFinish();
    Poll(true);
}

std::unique_ptr<ISwapchain> Device::CreateSwapchain(const SwapchainDesc& desc, ISurface* surface) {
    if (!RequireGLThread("CreateSwapchain")) return nullptr;
    return std::make_unique<Swapchain>(*this, static_cast<Surface*>(surface)->platform.get(), desc);
}

std::unique_ptr<IRenderPass> Device::CreateRenderPass(const RenderPassDesc& desc) {
    return std::make_unique<RenderPass>(desc);
}

std::unique_ptr<ICommandList> Device::BeginList(ListMode mode, const char*) {
    if (mode == ListMode::Recorded) {
        return std::make_unique<RecordingList>();
    }
    if (!RequireGLThread("BeginList(Immediate)")) return nullptr;
    RunJobs();
    return std::make_unique<CommandList>(*this, mode);
}

void Device::Submit(std::span<ICommandList* const> lists) {
    if (!RequireGLThread("Submit")) {
        for (ICommandList* l : lists) delete l;
        return;
    }
    RunJobs();
    for (ICommandList* l : lists) {
        if (l->Mode() == ListMode::Recorded) {
            CommandList player(*this, ListMode::Immediate);
            static_cast<RecordingList*>(l)->stream.Replay(player);
        }
        delete l;
    }
}

void Device::Enqueue(std::function<void()> job) {
    std::lock_guard<std::mutex> lock(jobsMutex_);
    jobs_.push_back(std::move(job));
}

void Device::RunJobs() {
    std::vector<std::function<void()>> todo;
    {
        std::lock_guard<std::mutex> lock(jobsMutex_);
        todo.swap(jobs_);
    }
    for (auto& job : todo) job();
}

void Device::BeginFrame(uint64_t frame) {
    if (!RequireGLThread("BeginFrame")) return;
    RunJobs();
    GLsync& fence = frameFences_[frame % framesInFlight_];
    if (fence) {
        const GLuint64 timeout = GetCaps().flavor == Flavor::Web ? 0 : 1'000'000'000ull;
        glClientWaitSync(fence, GL_SYNC_FLUSH_COMMANDS_BIT, timeout);
        glDeleteSync(fence);
        fence = nullptr;
    }
    Poll(false);
    DeletePending();
}

void Device::EndFrame(uint64_t frame) {
    if (!RequireGLThread("EndFrame")) return;
    GLsync& fence = frameFences_[frame % framesInFlight_];
    if (fence) glDeleteSync(fence);
    fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
}

void Device::Release(std::unique_ptr<IObject> object) {
    std::lock_guard<std::mutex> lock(pendingMutex_);
    pending_.push_back(std::move(object));
}

void Device::DeletePending() {
    std::vector<std::unique_ptr<IObject>> doomed;
    {
        std::lock_guard<std::mutex> lock(pendingMutex_);
        doomed.swap(pending_);
    }
}

void Device::Suspend(ISurface* surface) {
    if (!RequireGLThread("Suspend")) return;
    glFinish();
    static_cast<Surface*>(surface)->platform->Suspend();
}

bool Device::Resume(ISurface* surface, const NativeWindow& window) {
    if (!RequireGLThread("Resume")) return false;
    PlatformSurface* p = static_cast<Surface*>(surface)->platform.get();
    return p->Resume(window) && GetContext().MakeCurrent(p);
}


Swapchain::Swapchain(Device& device, PlatformSurface* surface, const SwapchainDesc& desc)
    : device_(device),
      surface_(surface),
      mode_(desc.presentMode),
      pass_(RenderPassDesc{{{Format::RGBA8Unorm, desc.load, StoreOp::Store}},
                           {desc.depthFormat == Format::Unknown ? Format::Unknown : Format::D24UnormS8Uint,
                            LoadOp::Clear, StoreOp::DontCare},
                           desc.name.empty() ? "swapchain" : desc.name}),
      framebuffer_(0, desc.size.width ? desc.size : surface->Size()) {
    surface_->SetSize(framebuffer_.extent);
    device_.GetContext().SetSwapInterval(surface_, mode_ == PresentMode::Immediate ? 0 : 1);
}

bool Swapchain::AcquireNext() {
    if (!device_.RequireGLThread("AcquireNext")) return false;
    if (framebuffer_.extent.width == 0 || framebuffer_.extent.height == 0) return false;
    return device_.GetContext().MakeCurrent(surface_);
}

void Swapchain::Present() {
    if (device_.RequireGLThread("Present")) device_.GetContext().Swap(surface_);
}

void Swapchain::Resize(Extent2D size) {
    framebuffer_.extent = size;
    surface_->SetSize(size);
}


BackendEntry Backend() {
    BackendEntry e;
    e.name = "GL";
    e.kind = BackendKind::GL;
    e.interfaceVersion = InterfaceVersion;
    e.create = [](const BackendCreateInfo& info) -> std::unique_ptr<IBackendInstance> {
        return std::make_unique<Instance>(*info.reporter);
    };
    return e;
}

}
